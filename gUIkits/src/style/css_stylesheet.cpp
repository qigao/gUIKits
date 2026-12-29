#include <gUIkits/css_stylesheet.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace gUIkits {
namespace {

bool css_space(char c) noexcept {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f';
}

bool ident_start(char c) noexcept {
  const auto u = static_cast<unsigned char>(c);
  return c == '_' || c == '-' || std::isalpha(u) != 0;
}

bool ident_char(char c) noexcept {
  const auto u = static_cast<unsigned char>(c);
  return ident_start(c) || std::isdigit(u) != 0;
}

std::string_view trim(std::string_view value) noexcept {
  while (!value.empty() && css_space(value.front())) value.remove_prefix(1);
  while (!value.empty() && css_space(value.back())) value.remove_suffix(1);
  return value;
}

class Parser {
 public:
  Parser(std::string_view source, const CssCompileLimits& limits)
      : source_(source), limits_(limits) {}

  CssCompileResult run() {
    if (source_.size() > limits_.max_source_bytes) {
      fail(CssCompileErrorCode::ResourceLimit, 0,
           "CSS source exceeds max_source_bytes");
      return finish();
    }
    parse_rule_list(std::nullopt, false);
    skip_trivia();
    if (!error_ && pos_ != source_.size()) {
      fail(CssCompileErrorCode::MalformedSyntax, pos_,
           "unexpected trailing CSS input");
    }
    return finish();
  }

 private:
  CssCompileResult finish() {
    if (error_) return {{}, std::move(*error_)};
    return {std::move(layer_), {}};
  }

  void fail(CssCompileErrorCode code, std::size_t offset,
            std::string message) {
    if (!error_) error_ = CssCompileError{code, offset, std::move(message)};
  }

  void skip_trivia() {
    for (;;) {
      while (pos_ < source_.size() && css_space(source_[pos_])) ++pos_;
      if (pos_ + 1 >= source_.size() || source_[pos_] != '/' ||
          source_[pos_ + 1] != '*') {
        return;
      }
      const auto end = source_.find("*/", pos_ + 2);
      if (end == std::string_view::npos) {
        fail(CssCompileErrorCode::MalformedSyntax, pos_,
             "unterminated CSS comment");
        return;
      }
      pos_ = end + 2;
    }
  }

  bool consume(char expected) {
    skip_trivia();
    if (pos_ >= source_.size() || source_[pos_] != expected) return false;
    ++pos_;
    return true;
  }

  std::string_view read_balanced_until(char first, char second = '\0') {
    const std::size_t begin = pos_;
    std::vector<char> closing;
    char quote = 0;
    bool escaped = false;
    for (; pos_ < source_.size(); ++pos_) {
      const char c = source_[pos_];
      if (escaped) {
        escaped = false;
        continue;
      }
      if (c == '\\') {
        escaped = true;
        continue;
      }
      if (quote) {
        if (c == quote) quote = 0;
        continue;
      }
      if (c == '\'' || c == '"') {
        quote = c;
        continue;
      }
      if (closing.empty() && (c == first || (second && c == second))) {
        return source_.substr(begin, pos_ - begin);
      }
      if (c == '(') closing.push_back(')');
      else if (c == '[') closing.push_back(']');
      else if (c == '{') closing.push_back('}');
      else if (!closing.empty() && c == closing.back()) closing.pop_back();
    }
    return source_.substr(begin);
  }

  void parse_rule_list(std::optional<StyleMediaQuery> media,
                       bool stop_at_brace) {
    while (!error_) {
      skip_trivia();
      if (pos_ >= source_.size()) {
        if (stop_at_brace) {
          fail(CssCompileErrorCode::MalformedSyntax, pos_,
               "unterminated CSS block");
        }
        return;
      }
      if (stop_at_brace && source_[pos_] == '}') {
        ++pos_;
        return;
      }
      if (source_[pos_] == '@') {
        parse_at_rule(media);
      } else {
        parse_style_rule(media);
      }
    }
  }

  void parse_at_rule(std::optional<StyleMediaQuery> inherited_media) {
    const std::size_t at = pos_++;
    const std::size_t name_begin = pos_;
    while (pos_ < source_.size() && ident_char(source_[pos_])) ++pos_;
    const auto name = source_.substr(name_begin, pos_ - name_begin);
    if (name == "import") {
      const auto prelude = trim(read_balanced_until(';'));
      if (pos_ >= source_.size() || source_[pos_] != ';') {
        fail(CssCompileErrorCode::MalformedSyntax, at,
             "unterminated @import rule");
        return;
      }
      ++pos_;
      if (prelude != "\"tailwindcss\"" && prelude != "'tailwindcss'") {
        fail(CssCompileErrorCode::UnsupportedAtRule, at,
             "only @import \"tailwindcss\" is supported");
      }
      return;
    }
    if (name == "media") {
      const auto prelude = trim(read_balanced_until('{'));
      if (!consume('{')) {
        fail(CssCompileErrorCode::MalformedSyntax, at,
             "@media requires a block");
        return;
      }
      auto parsed = parse_media(prelude, at);
      if (!parsed) return;
      if (inherited_media) merge_media(*parsed, *inherited_media);
      parse_rule_list(std::move(parsed), true);
      return;
    }
    if (name == "keyframes") {
      if (inherited_media) {
        fail(CssCompileErrorCode::UnsupportedAtRule, at,
             "@keyframes cannot be nested in @media");
        return;
      }
      parse_keyframes(at);
      return;
    }
    fail(CssCompileErrorCode::UnsupportedAtRule, at,
         "unsupported CSS at-rule @" + std::string(name));
  }

  static void merge_media(StyleMediaQuery& into,
                          const StyleMediaQuery& outer) {
    auto max_assign = [](std::optional<float>& dst,
                         const std::optional<float>& src) {
      if (src) dst = dst ? (std::max)(*dst, *src) : *src;
    };
    auto min_assign = [](std::optional<float>& dst,
                         const std::optional<float>& src) {
      if (src) dst = dst ? (std::min)(*dst, *src) : *src;
    };
    max_assign(into.min_width, outer.min_width);
    min_assign(into.max_width, outer.max_width);
    max_assign(into.min_height, outer.min_height);
    min_assign(into.max_height, outer.max_height);
  }

  std::optional<StyleMediaQuery> parse_media(std::string_view text,
                                              std::size_t offset) {
    StyleMediaQuery media;
    while (!text.empty()) {
      text = trim(text);
      if (text.substr(0, 3) == "and") text = trim(text.substr(3));
      if (text.empty() || text.front() != '(') {
        fail(CssCompileErrorCode::UnsupportedAtRule, offset,
             "@media supports parenthesized min/max width or height only");
        return std::nullopt;
      }
      const auto close = text.find(')');
      if (close == std::string_view::npos) {
        fail(CssCompileErrorCode::MalformedSyntax, offset,
             "unterminated @media condition");
        return std::nullopt;
      }
      const auto expr = trim(text.substr(1, close - 1));
      const auto colon = expr.find(':');
      if (colon == std::string_view::npos) {
        fail(CssCompileErrorCode::UnsupportedAtRule, offset,
             "@media condition requires a value");
        return std::nullopt;
      }
      const auto key = trim(expr.substr(0, colon));
      const auto value = trim(expr.substr(colon + 1));
      if (key == "prefers-reduced-motion") {
        if (value == "reduce") media.reduce_motion = true;
        else if (value == "no-preference") media.reduce_motion = false;
        else {
          fail(CssCompileErrorCode::UnsupportedAtRule, offset,
               "prefers-reduced-motion must be reduce or no-preference");
          return std::nullopt;
        }
        text.remove_prefix(close + 1);
        continue;
      }
      const auto px = parse_px(value);
      if (!px) {
        fail(CssCompileErrorCode::UnsupportedAtRule, offset,
             "@media dimensions must use finite px values");
        return std::nullopt;
      }
      if (key == "min-width") media.min_width = *px;
      else if (key == "max-width") media.max_width = *px;
      else if (key == "min-height") media.min_height = *px;
      else if (key == "max-height") media.max_height = *px;
      else {
        fail(CssCompileErrorCode::UnsupportedAtRule, offset,
             "unsupported @media condition " + std::string(key));
        return std::nullopt;
      }
      text.remove_prefix(close + 1);
    }
    return media;
  }

  static std::optional<float> parse_keyframe_offset(std::string_view value) {
    value = trim(value);
    if (value == "from") return 0.0f;
    if (value == "to") return 1.0f;
    if (value.empty() || value.back() != '%') return std::nullopt;
    value.remove_suffix(1);
    try {
      std::size_t used = 0;
      const float percent = std::stof(std::string(value), &used);
      if (used != value.size() || !std::isfinite(percent) || percent < 0.0f ||
          percent > 100.0f) {
        return std::nullopt;
      }
      return percent / 100.0f;
    } catch (...) {
      return std::nullopt;
    }
  }

  static std::variant<double, std::string> parse_keyframe_value(
      std::string_view value) {
    try {
      std::size_t used = 0;
      const double number = std::stod(std::string(value), &used);
      if (used == value.size() && std::isfinite(number)) return number;
    } catch (...) {
    }
    return std::string(value);
  }

  void parse_keyframes(std::size_t at) {
    skip_trivia();
    const std::size_t name_begin = pos_;
    while (pos_ < source_.size() && ident_char(source_[pos_])) ++pos_;
    const auto name = source_.substr(name_begin, pos_ - name_begin);
    if (name.empty() || !consume('{')) {
      fail(CssCompileErrorCode::MalformedSyntax, at,
           "@keyframes requires a name and block");
      return;
    }
    if (layer_.keyframes.size() >= limits_.max_keyframes) {
      fail(CssCompileErrorCode::ResourceLimit, at,
           "keyframe count exceeds max_keyframes");
      return;
    }

    KeyframeSpec keyframes;
    keyframes.name = std::string(name);
    std::map<std::string, std::size_t> track_indices;
    std::size_t total_stops = 0;
    while (!error_) {
      skip_trivia();
      if (pos_ >= source_.size()) {
        fail(CssCompileErrorCode::MalformedSyntax, at,
             "unterminated @keyframes block");
        return;
      }
      if (source_[pos_] == '}') {
        ++pos_;
        if (keyframes.tracks.empty()) {
          fail(CssCompileErrorCode::InvalidDeclaration, at,
               "@keyframes requires at least one declaration");
          return;
        }
        layer_.keyframes.push_back(std::move(keyframes));
        return;
      }

      const std::size_t stop_offset = pos_;
      const auto stop_text = trim(read_balanced_until('{'));
      if (!consume('{')) {
        fail(CssCompileErrorCode::MalformedSyntax, stop_offset,
             "keyframe stop requires a declaration block");
        return;
      }
      std::vector<float> offsets;
      std::size_t begin = 0;
      for (std::size_t i = 0; i <= stop_text.size(); ++i) {
        if (i != stop_text.size() && stop_text[i] != ',') continue;
        const auto parsed = parse_keyframe_offset(stop_text.substr(begin, i - begin));
        if (!parsed) {
          fail(CssCompileErrorCode::InvalidDeclaration, stop_offset,
               "keyframe stops must be from, to, or percentages");
          return;
        }
        offsets.push_back(*parsed);
        begin = i + 1;
      }

      StyleRuleSpec declarations;
      parse_declarations(declarations);
      if (error_) return;
      if (!declarations.apply_tokens.empty()) {
        fail(CssCompileErrorCode::InvalidDeclaration, stop_offset,
             "@apply is not supported inside @keyframes");
        return;
      }
      for (const auto offset : offsets) {
        for (const auto& declaration : declarations.declarations) {
          if (++total_stops > limits_.max_keyframe_stops) {
            fail(CssCompileErrorCode::ResourceLimit, stop_offset,
                 "keyframe stops exceed max_keyframe_stops");
            return;
          }
          auto [it, inserted] = track_indices.emplace(
              declaration.property, keyframes.tracks.size());
          if (inserted) keyframes.tracks.push_back({declaration.property, {}});
          KeyframeStopSpec stop;
          stop.offset = offset;
          stop.value = parse_keyframe_value(declaration.value);
          keyframes.tracks[it->second].stops.push_back(std::move(stop));
        }
      }
    }
  }

  static std::optional<float> parse_px(std::string_view value) {
    value = trim(value);
    if (value.size() < 3 || value.substr(value.size() - 2) != "px") {
      return std::nullopt;
    }
    value.remove_suffix(2);
    try {
      std::size_t used = 0;
      const float number = std::stof(std::string(value), &used);
      if (used != value.size() || !std::isfinite(number) || number < 0.0f) {
        return std::nullopt;
      }
      return number;
    } catch (...) {
      return std::nullopt;
    }
  }

  void parse_style_rule(const std::optional<StyleMediaQuery>& media) {
    const std::size_t selector_offset = pos_;
    const auto selector_text = trim(read_balanced_until('{'));
    if (selector_text.empty() || selector_text.size() > limits_.max_selector_bytes) {
      fail(selector_text.empty() ? CssCompileErrorCode::MalformedSyntax
                                 : CssCompileErrorCode::ResourceLimit,
           selector_offset, "invalid or oversized CSS selector");
      return;
    }
    if (!consume('{')) {
      fail(CssCompileErrorCode::MalformedSyntax, selector_offset,
           "CSS rule requires a declaration block");
      return;
    }
    if (layer_.rules.size() >= limits_.max_rules) {
      fail(CssCompileErrorCode::ResourceLimit, selector_offset,
           "CSS rule count exceeds max_rules");
      return;
    }
    StyleRuleSpec rule;
    if (!parse_selector_list(selector_text, selector_offset, rule.targets)) return;
    if (media) rule.media = *media;
    parse_declarations(rule);
    if (!error_) layer_.rules.push_back(std::move(rule));
  }

  void parse_declarations(StyleRuleSpec& rule) {
    std::size_t declaration_count = 0;
    while (!error_) {
      skip_trivia();
      if (pos_ >= source_.size()) {
        fail(CssCompileErrorCode::MalformedSyntax, pos_,
             "unterminated declaration block");
        return;
      }
      if (source_[pos_] == '}') {
        ++pos_;
        return;
      }
      if (declaration_count >= limits_.max_declarations_per_rule) {
        fail(CssCompileErrorCode::ResourceLimit, pos_,
             "declaration count exceeds max_declarations_per_rule");
        return;
      }
      ++declaration_count;
      if (source_.substr(pos_, 6) == "@apply" &&
          (pos_ + 6 == source_.size() || css_space(source_[pos_ + 6]))) {
        const std::size_t apply_offset = pos_;
        pos_ += 6;
        const auto tokens = trim(read_balanced_until(';', '}'));
        if (tokens.empty() || tokens.size() > limits_.max_value_bytes) {
          fail(CssCompileErrorCode::InvalidDeclaration, apply_offset,
               "@apply requires a bounded Tailwind class list");
          return;
        }
        rule.apply(std::string(tokens));
        if (pos_ < source_.size() && source_[pos_] == ';') ++pos_;
        continue;
      }

      const std::size_t property_offset = pos_;
      while (pos_ < source_.size() && ident_char(source_[pos_])) ++pos_;
      const auto property = trim(source_.substr(property_offset, pos_ - property_offset));
      if (property.empty() || !consume(':')) {
        fail(CssCompileErrorCode::InvalidDeclaration, property_offset,
             "CSS declaration requires property: value");
        return;
      }
      auto value = trim(read_balanced_until(';', '}'));
      bool important = false;
      constexpr std::string_view important_suffix = "!important";
      if (value.size() >= important_suffix.size() &&
          trim(value.substr(value.size() - important_suffix.size())) == important_suffix) {
        value = trim(value.substr(0, value.size() - important_suffix.size()));
        important = true;
      }
      if (value.empty() || value.size() > limits_.max_value_bytes) {
        fail(CssCompileErrorCode::InvalidDeclaration, property_offset,
             "CSS declaration value is empty or oversized");
        return;
      }
      rule.set(std::string(property), std::string(value), important);
      if (pos_ < source_.size() && source_[pos_] == ';') ++pos_;
    }
  }

  bool parse_selector_list(std::string_view text, std::size_t offset,
                           std::vector<StyleTarget>& targets) {
    std::size_t begin = 0;
    unsigned bracket_depth = 0;
    char quote = 0;
    for (std::size_t i = 0; i <= text.size(); ++i) {
      const char c = i < text.size() ? text[i] : ',';
      if (quote) {
        if (c == quote) quote = 0;
      } else if (c == '\'' || c == '"') {
        quote = c;
      } else if (c == '[' || c == '(') {
        ++bracket_depth;
      } else if (c == ']' || c == ')') {
        if (!bracket_depth) {
          fail(CssCompileErrorCode::UnsupportedSelector, offset + i,
               "unbalanced CSS selector");
          return false;
        }
        --bracket_depth;
      } else if (c == ',' && !bracket_depth) {
        if (targets.size() >= limits_.max_selectors_per_rule) {
          fail(CssCompileErrorCode::ResourceLimit, offset,
               "selector count exceeds max_selectors_per_rule");
          return false;
        }
        StyleTarget target;
        if (!parse_selector(trim(text.substr(begin, i - begin)), offset + begin,
                            target)) {
          return false;
        }
        targets.push_back(std::move(target));
        begin = i + 1;
      }
    }
    return !targets.empty();
  }

  bool parse_selector(std::string_view text, std::size_t offset,
                      StyleTarget& target) {
    if (text.empty()) {
      fail(CssCompileErrorCode::UnsupportedSelector, offset,
           "empty CSS selector");
      return false;
    }
    std::size_t i = 0;
    StyleRelation next_relation = StyleRelation::Ancestor;
    while (i < text.size()) {
      while (i < text.size() && css_space(text[i])) ++i;
      if (i >= text.size()) break;
      if (text[i] == '>') {
        next_relation = StyleRelation::Parent;
        ++i;
        continue;
      }
      StyleTargetStep step;
      step.via = target.empty() ? StyleRelation::Ancestor : next_relation;
      next_relation = StyleRelation::Ancestor;
      bool any = false;
      while (i < text.size() && !css_space(text[i]) && text[i] != '>') {
        if (text[i] == '#') {
          ++i;
          auto value = read_ident(text, i);
          if (value.empty() || !step.id.empty()) return selector_error(offset + i);
          step.id = std::string(value);
        } else if (text[i] == '.') {
          ++i;
          auto value = read_ident(text, i);
          if (value.empty()) return selector_error(offset + i);
          step.classes.emplace_back(value);
        } else if (text[i] == '[') {
          const auto close = text.find(']', i + 1);
          if (close == std::string_view::npos) return selector_error(offset + i);
          auto expr = trim(text.substr(i + 1, close - i - 1));
          const auto eq = expr.find('=');
          if (eq == std::string_view::npos) {
            step.attrs.push_back(StyleAttr::exists(std::string(expr)));
          } else {
            auto name = trim(expr.substr(0, eq));
            auto value = trim(expr.substr(eq + 1));
            if (value.size() >= 2 &&
                ((value.front() == '"' && value.back() == '"') ||
                 (value.front() == '\'' && value.back() == '\''))) {
              value = value.substr(1, value.size() - 2);
            }
            if (name.empty() || value.empty()) return selector_error(offset + i);
            step.attrs.push_back(StyleAttr::eq(std::string(name), std::string(value)));
          }
          i = close + 1;
        } else if (text[i] == ':') {
          ++i;
          const bool pseudo_element = i < text.size() && text[i] == ':';
          if (pseudo_element) ++i;
          auto state = read_ident(text, i);
          if (state.empty()) return selector_error(offset + i);
          if (pseudo_element || state == "before" || state == "after" ||
              state == "placeholder" || state == "selection") {
            step.part = std::string(state);
          } else if (state == "not" && i < text.size() && text[i] == '(') {
            const auto close = text.find(')', i + 1);
            if (close == std::string_view::npos) return selector_error(offset + i);
            const auto excluded = trim(text.substr(i + 1, close - i - 1));
            if (excluded.size() > 1 && excluded.front() == '.') {
              step.except_class = std::string(excluded.substr(1));
            } else if (excluded.size() > 2 && excluded.front() == '[' &&
                       excluded.back() == ']' && excluded.find('=') == std::string_view::npos) {
              step.unless_attr = std::string(trim(excluded.substr(1, excluded.size() - 2)));
            } else {
              return selector_error(offset + i);
            }
            i = close + 1;
          } else if ((state == "nth-child" || state == "nth-of-type") &&
                     i < text.size() && text[i] == '(') {
            const auto close = text.find(')', i + 1);
            if (close == std::string_view::npos) return selector_error(offset + i);
            const auto position = trim(text.substr(i + 1, close - i - 1));
            if (position.empty()) return selector_error(offset + i);
            if (state == "nth-child") step.nth_child = std::string(position);
            else step.nth_of_type = std::string(position);
            i = close + 1;
          } else if (!pseudo_element &&
                     (state == "hover" || state == "focus" ||
                     state == "focus-visible" || state == "focus-within" ||
                     state == "active" || state == "disabled" ||
                     state == "checked")) {
            step.states.emplace_back(state);
          } else {
            fail(CssCompileErrorCode::UnsupportedSelector, offset + i,
                 "unsupported CSS pseudo selector " +
                     std::string(pseudo_element ? "::" : ":") +
                     std::string(state));
            return false;
          }
        } else if (text[i] == '*') {
          step.tag = "*";
          ++i;
        } else if (ident_start(text[i])) {
          auto value = read_ident(text, i);
          if (!step.tag.empty()) return selector_error(offset + i);
          step.tag = std::string(value);
        } else {
          return selector_error(offset + i);
        }
        any = true;
      }
      if (!any) return selector_error(offset + i);
      target.push_back(std::move(step));
    }
    return !target.empty();
  }

  bool selector_error(std::size_t offset) {
    fail(CssCompileErrorCode::UnsupportedSelector, offset,
         "unsupported or malformed CSS selector");
    return false;
  }

  static std::string_view read_ident(std::string_view text, std::size_t& i) {
    const std::size_t begin = i;
    while (i < text.size() && ident_char(text[i])) ++i;
    return text.substr(begin, i - begin);
  }

  std::string_view source_;
  const CssCompileLimits& limits_;
  std::size_t pos_ = 0;
  StyleLayerSpec layer_;
  std::optional<CssCompileError> error_;
};

}  // namespace

CssCompileResult compile_css_style_layer(std::string_view source,
                                         const CssCompileLimits& limits) {
  return Parser(source, limits).run();
}

}  // namespace gUIkits
