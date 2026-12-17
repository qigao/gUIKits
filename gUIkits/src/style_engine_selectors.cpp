/*
 * gUIkits - StyleEngine selectors, media/container queries, and CSS helpers
 */

#include "style_engine_internal.h"

#include <gUIkits/box.h>
#include <gUIkits/detail/css_length.h>
#include <gUIkits/transition.h>
#include <gUIkits/widgets/input_widget.h>
#include <gUIkits/widgets/textarea_widget.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

namespace gUIkits {
namespace style_detail {


bool is_non_inherited_property_projection(Symbol name) {
  static const Symbol names[] = {
      Symbol("aspect-ratio"),          Symbol("min-width"),
      Symbol("max-width"),             Symbol("min-height"),
      Symbol("max-height"),            Symbol("justify-content"),
      Symbol("align-items"),           Symbol("align-content"),
      Symbol("align-self"),            Symbol("justify-items"),
      Symbol("justify-self"),          Symbol("flex-grow"),
      Symbol("flex-shrink"),           Symbol("flex-basis"),
      Symbol("flex-wrap"),             Symbol("grid-template-columns"),
      Symbol("grid-template-rows"),    Symbol("grid-template-areas"),
      Symbol("grid-auto-flow"),        Symbol("grid-auto-columns"),
      Symbol("grid-auto-rows"),        Symbol("grid-column"),
      Symbol("grid-row"),              Symbol("grid-area"),
      Symbol("row-gap"),               Symbol("column-gap"),
      Symbol("container-type"),        Symbol("container-name"),
  };
  return std::find(std::begin(names), std::end(names), name) !=
         std::end(names);
}

bool ends_with_copy(const std::string& value, const std::string& suffix) {
  return value.size() >= suffix.size() &&
         value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::string transition_trim_copy(const std::string& value) {
  size_t start = 0;
  while (start < value.size() &&
         std::isspace(static_cast<unsigned char>(value[start]))) {
    ++start;
  }

  size_t end = value.size();
  while (end > start &&
         std::isspace(static_cast<unsigned char>(value[end - 1]))) {
    --end;
  }

  return value.substr(start, end - start);
}

float gradient_direction_to_angle(bool to_top, bool to_bottom, bool to_left,
                                  bool to_right) {
  const bool has_vertical = to_top || to_bottom;
  const bool has_horizontal = to_left || to_right;
  if (has_vertical && has_horizontal) {
    if (to_top && to_right) return 45.0f;
    if (to_bottom && to_right) return 135.0f;
    if (to_bottom && to_left) return 225.0f;
    if (to_top && to_left) return 315.0f;
  }
  if (to_top) return 0.0f;
  if (to_right) return 90.0f;
  if (to_bottom) return 180.0f;
  if (to_left) return 270.0f;
  return 180.0f;
}

std::vector<std::string> split_top_level_csv(const std::string& value) {
  std::vector<std::string> items;
  std::string current;
  int paren_depth = 0;

  for (char ch : value) {
    if (ch == '(') {
      ++paren_depth;
      current.push_back(ch);
      continue;
    }
    if (ch == ')') {
      if (paren_depth > 0) {
        --paren_depth;
      }
      current.push_back(ch);
      continue;
    }
    if (ch == ',' && paren_depth == 0) {
      const std::string item = transition_trim_copy(current);
      if (!item.empty()) {
        items.push_back(item);
      }
      current.clear();
      continue;
    }
    current.push_back(ch);
  }

  const std::string tail = transition_trim_copy(current);
  if (!tail.empty()) {
    items.push_back(tail);
  }
  return items;
}

std::vector<std::string> split_css_tokens(const std::string& value) {
  std::vector<std::string> tokens;
  std::string current;
  int paren_depth = 0;

  for (char ch : value) {
    if (ch == '(') {
      ++paren_depth;
    } else if (ch == ')' && paren_depth > 0) {
      --paren_depth;
    }

    if (std::isspace(static_cast<unsigned char>(ch)) && paren_depth == 0) {
      const std::string token = transition_trim_copy(current);
      if (!token.empty()) {
        tokens.push_back(token);
      }
      current.clear();
      continue;
    }

    current.push_back(ch);
  }

  const std::string tail = transition_trim_copy(current);
  if (!tail.empty()) {
    tokens.push_back(tail);
  }
  return tokens;
}

std::vector<std::string> split_background_shorthand_tokens(
    const std::string& value) {
  std::vector<std::string> tokens;
  std::string current;
  int paren_depth = 0;

  for (char ch : value) {
    if (ch == '(') {
      ++paren_depth;
    } else if (ch == ')' && paren_depth > 0) {
      --paren_depth;
    }

    if (paren_depth == 0 && ch == '/') {
      const std::string token = transition_trim_copy(current);
      if (!token.empty()) {
        tokens.push_back(token);
      }
      tokens.push_back("/");
      current.clear();
      continue;
    }

    if (std::isspace(static_cast<unsigned char>(ch)) && paren_depth == 0) {
      const std::string token = transition_trim_copy(current);
      if (!token.empty()) {
        tokens.push_back(token);
      }
      current.clear();
      continue;
    }

    current.push_back(ch);
  }

  const std::string tail = transition_trim_copy(current);
  if (!tail.empty()) {
    tokens.push_back(tail);
  }
  return tokens;
}

bool is_numeric_token(const std::string& value) {
  if (value.empty()) {
    return false;
  }

  char* end = nullptr;
  std::strtof(value.c_str(), &end);
  return end != value.c_str() && end && *end == '\0';
}

bool is_length_or_percentage_token(const std::string& value) {
  return is_numeric_token(value) || detail::is_css_length_token(value);
}

bool is_background_repeat_token(const std::string& value) {
  return value == "repeat" || value == "no-repeat" || value == "repeat-x" ||
         value == "repeat-y" || value == "space" || value == "round";
}

bool is_background_box_token(const std::string& value) {
  return value == "border-box" || value == "padding-box" ||
         value == "content-box";
}

bool is_background_position_token(const std::string& value) {
  return value == "left" || value == "right" || value == "top" ||
         value == "bottom" || value == "center" ||
         is_length_or_percentage_token(value);
}

bool is_background_size_token(const std::string& value) {
  return value == "auto" || value == "cover" || value == "contain" ||
         is_length_or_percentage_token(value);
}

bool is_background_url_token(const std::string& value) {
  return value.rfind("url(", 0) == 0 && !value.empty() && value.back() == ')';
}

bool is_background_image_token(const std::string& value) {
  return value == "none" || is_background_url_token(value) ||
         value.rfind("linear-gradient(", 0) == 0 ||
         value.rfind("radial-gradient(", 0) == 0;
}

std::string join_space_separated_tokens(const std::vector<std::string>& tokens) {
  std::string joined;
  for (const auto& token : tokens) {
    if (!joined.empty()) {
      joined.push_back(' ');
    }
    joined += token;
  }
  return joined;
}

bool is_background_horizontal_position_token(const std::string& value) {
  return value == "left" || value == "right";
}

bool is_background_vertical_position_token(const std::string& value) {
  return value == "top" || value == "bottom";
}

std::pair<std::string, std::string>
split_background_position_axes(const std::string& value) {
  std::string normalized = transition_trim_copy(value);
  std::transform(normalized.begin(), normalized.end(), normalized.begin(),
                 [](unsigned char c) {
                   return static_cast<char>(std::tolower(c));
                 });
  const auto tokens = split_css_tokens(normalized);
  std::string x_axis = "center";
  std::string y_axis = "center";
  if (tokens.empty()) {
    return {x_axis, y_axis};
  }
  if (tokens.size() == 1) {
    if (is_background_vertical_position_token(tokens[0])) {
      y_axis = tokens[0];
    } else {
      x_axis = tokens[0];
    }
    return {x_axis, y_axis};
  }
  if (tokens.size() == 2) {
    if (is_background_vertical_position_token(tokens[0]) &&
        (is_background_horizontal_position_token(tokens[1]) ||
         tokens[1] == "center")) {
      x_axis = tokens[1];
      y_axis = tokens[0];
    } else {
      x_axis = tokens[0];
      y_axis = tokens[1];
    }
    return {x_axis, y_axis};
  }

  bool has_x = false;
  bool has_y = false;
  std::vector<std::string> x_tokens;
  std::vector<std::string> y_tokens;
  for (size_t i = 0; i < tokens.size(); ++i) {
    const auto& token = tokens[i];
    if (is_background_horizontal_position_token(token)) {
      x_tokens = {token};
      has_x = true;
      if (i + 1 < tokens.size() && is_length_or_percentage_token(tokens[i + 1])) {
        x_tokens.push_back(tokens[++i]);
      }
      continue;
    }
    if (is_background_vertical_position_token(token)) {
      y_tokens = {token};
      has_y = true;
      if (i + 1 < tokens.size() && is_length_or_percentage_token(tokens[i + 1])) {
        y_tokens.push_back(tokens[++i]);
      }
      continue;
    }
    if (token == "center") {
      if (!has_x) {
        x_tokens = {token};
        has_x = true;
      } else {
        y_tokens = {token};
        has_y = true;
      }
      continue;
    }
    if (!has_x) {
      x_tokens = {token};
      has_x = true;
    } else if (!has_y) {
      y_tokens = {token};
      has_y = true;
    }
  }
  if (!x_tokens.empty()) {
    x_axis = join_space_separated_tokens(x_tokens);
  }
  if (!y_tokens.empty()) {
    y_axis = join_space_separated_tokens(y_tokens);
  }
  return {x_axis, y_axis};
}

std::string compose_background_position_axes(const std::string& x_axis,
                                             const std::string& y_axis) {
  const std::string x =
      transition_trim_copy(x_axis.empty() ? std::string("center") : x_axis);
  const std::string y =
      transition_trim_copy(y_axis.empty() ? std::string("center") : y_axis);
  return x + " " + y;
}

std::string merge_background_position_axis(const std::string& current,
                                           const std::string& axis_value,
                                           bool horizontal) {
  auto axes = split_background_position_axes(current);
  if (horizontal) {
    axes.first = transition_trim_copy(axis_value);
  } else {
    axes.second = transition_trim_copy(axis_value);
  }
  return compose_background_position_axes(axes.first, axes.second);
}

std::vector<std::string> split_transform_arguments(const std::string& value) {
  auto args = split_top_level_csv(value);
  if (args.size() > 1) {
    return args;
  }
  return split_css_tokens(value);
}

std::string transition_time_to_css(float value_ms) {
  std::ostringstream out;
  const float rounded = std::round(value_ms);
  if (std::fabs(value_ms - rounded) < 0.001f) {
    out << static_cast<int>(rounded);
  } else {
    out.setf(std::ios::fixed);
    out.precision(3);
    out << value_ms;
    std::string text = out.str();
    while (!text.empty() && text.back() == '0') {
      text.pop_back();
    }
    if (!text.empty() && text.back() == '.') {
      text.pop_back();
    }
    return text + "ms";
  }
  return out.str() + "ms";
}

std::string easing_to_css(EasingType easing) {
  switch (easing) {
  case EasingType::Linear:
    return "linear";
  case EasingType::Ease:
    return "ease";
  case EasingType::EaseIn:
    return "ease-in";
  case EasingType::EaseOut:
    return "ease-out";
  case EasingType::EaseInOut:
    return "ease-in-out";
  default:
    return "ease";
  }
}

std::string rebuild_transition_shorthand(const ComputedStyle* style) {
  auto base_defs = style->transition.empty()
                       ? std::vector<TransitionDef>{TransitionDef{}}
                       : parse_transition_list(style->transition);
  if (base_defs.empty()) {
    base_defs.push_back(TransitionDef{});
  }

  const auto& longhands = style->transition_longhands;
  const auto property_items =
      !longhands.has_property
          ? std::vector<std::string>{}
          : split_top_level_csv(longhands.property);
  const auto duration_items =
      !longhands.has_duration
          ? std::vector<std::string>{}
          : split_top_level_csv(longhands.duration);
  const auto delay_items =
      !longhands.has_delay
          ? std::vector<std::string>{}
          : split_top_level_csv(longhands.delay);
  const auto timing_items =
      !longhands.has_timing_function
          ? std::vector<std::string>{}
          : split_top_level_csv(longhands.timing_function);

  const size_t count =
      !property_items.empty() ? property_items.size() : base_defs.size();

  std::ostringstream out;
  for (size_t i = 0; i < count; ++i) {
    if (i > 0) {
      out << ", ";
    }

    const auto& base = base_defs[i % base_defs.size()];
    const std::string property =
        !property_items.empty() ? property_items[i % property_items.size()]
                                : base.property;
    const std::string duration =
        !duration_items.empty()
            ? duration_items[i % duration_items.size()]
            : transition_time_to_css(base.duration_ms);
    const std::string timing =
        !timing_items.empty() ? timing_items[i % timing_items.size()]
                              : easing_to_css(base.easing);
    const std::string delay =
        !delay_items.empty() ? delay_items[i % delay_items.size()]
                             : transition_time_to_css(base.delay_ms);

    out << property << ' ' << duration << ' ' << timing << ' ' << delay;
  }

  return out.str();
}


static const void* compiled_literal_data(
    const detail::CompiledCssLiteral& literal) {
  if (!literal.has_value()) {
    return nullptr;
  }
  if (const auto* value = std::get_if<float>(&literal.value)) {
    return value;
  }
  if (const auto* value = std::get_if<Color>(&literal.value)) {
    return value;
  }
  return nullptr;
}

static bool apply_compiled_writes(
    const detail::CompiledPropertyWriteList& writes,
    ComputedStyle* style) {
  if (!style || writes.empty()) {
    return false;
  }

  // Preflight the complete write set before mutating ComputedStyle. Compound
  // declarations never partially enter the typed path.
  for (std::size_t i = 0; i < writes.size(); ++i) {
    const auto& write = writes[i];
    if (!write.property || !write.property->write ||
        !write.value.has_value() ||
        !detail::style_property_accepts_type(*write.property, write.value.type) ||
        !compiled_literal_data(write.value)) {
      return false;
    }
  }

  for (std::size_t i = 0; i < writes.size(); ++i) {
    const auto& write = writes[i];
    if (!detail::style_property_write(*write.property, *style,
                                      write.value.type,
                                      compiled_literal_data(write.value))) {
      return false;
    }
  }
  return true;
}

bool apply_compiled_declaration(const CSSDeclaration& declaration,
                                       ComputedStyle* style) {
  if (!style) {
    return false;
  }
  if (!declaration.compiled_writes.empty()) {
    return apply_compiled_writes(declaration.compiled_writes, style);
  }
  if (!declaration.resolved_property ||
      !declaration.compiled_value.has_value() ||
      !detail::style_property_accepts_type(*declaration.resolved_property,
                                           declaration.compiled_value.type)) {
    return false;
  }

  switch (declaration.resolved_property->id) {
  case detail::StylePropertyId::Opacity:
  case detail::StylePropertyId::OutlineWidth:
  case detail::StylePropertyId::OutlineOffset:
  case detail::StylePropertyId::RingWidth:
  case detail::StylePropertyId::RingOffset: {
    const auto* value = std::get_if<float>(&declaration.compiled_value.value);
    return value &&
           detail::style_property_write(*declaration.resolved_property, *style,
                                        declaration.compiled_value.type, value);
  }
  case detail::StylePropertyId::Visibility: {
    const auto* value =
        std::get_if<Visibility>(&declaration.compiled_value.value);
    return value &&
           detail::style_property_write(*declaration.resolved_property, *style,
                                        declaration.compiled_value.type, value);
  }
  case detail::StylePropertyId::BackgroundColor:
  case detail::StylePropertyId::OutlineColor:
  case detail::StylePropertyId::RingColor:
  case detail::StylePropertyId::RingOffsetColor: {
    const auto* value = std::get_if<Color>(&declaration.compiled_value.value);
    return value &&
           detail::style_property_write(*declaration.resolved_property, *style,
                                        declaration.compiled_value.type, value);
  }
  default:
    // Text color, border color, shadow values and all other properties keep
    // their existing computed-value/string path until separately qualified.
    return false;
  }
}


size_t find_top_level_colon(const std::string& value) {
  int paren_depth = 0;
  int bracket_depth = 0;
  for (size_t i = 0; i < value.size(); ++i) {
    const char ch = value[i];
    if (ch == '(') {
      ++paren_depth;
    } else if (ch == ')' && paren_depth > 0) {
      --paren_depth;
    } else if (ch == '[') {
      ++bracket_depth;
    } else if (ch == ']' && bracket_depth > 0) {
      --bracket_depth;
    } else if (ch == ':' && paren_depth == 0 && bracket_depth == 0) {
      return i;
    }
  }
  return std::string::npos;
}

std::string trim_copy(const std::string &value) {
  const size_t start = value.find_first_not_of(" \t\n\r");
  if (start == std::string::npos)
    return "";
  const size_t end = value.find_last_not_of(" \t\n\r");
  return value.substr(start, end - start + 1);
}

std::vector<std::string> split_selector_list(const std::string &selector_text) {
  std::vector<std::string> selectors;
  std::string current;
  int paren_depth = 0;
  int bracket_depth = 0;

  bool escaped = false;
  for (char c : selector_text) {
    if (escaped) {
      current += c;
      escaped = false;
      continue;
    }
    if (c == '\\') {
      current += c;
      escaped = true;
      continue;
    }
    if (c == '(')
      paren_depth++;
    else if (c == ')' && paren_depth > 0)
      paren_depth--;
    else if (c == '[')
      bracket_depth++;
    else if (c == ']' && bracket_depth > 0)
      bracket_depth--;

    if (c == ',' && paren_depth == 0 && bracket_depth == 0) {
      auto trimmed = trim_copy(current);
      if (!trimmed.empty())
        selectors.push_back(trimmed);
      current.clear();
      continue;
    }

    current += c;
  }

  auto trimmed = trim_copy(current);
  if (!trimmed.empty())
    selectors.push_back(trimmed);
  return selectors;
}

std::string to_lower_copy(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(),
                 [](unsigned char ch) {
                   return static_cast<char>(std::tolower(ch));
                 });
  return value;
}

static bool is_identifier_char(char c) {
  const unsigned char uc = static_cast<unsigned char>(c);
  return std::isalnum(uc) || c == '_' || c == '-';
}

static int hex_digit_value(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static void append_utf8_codepoint(std::string& out, uint32_t value) {
  if (value == 0) {
    return;
  }
  if (value <= 0x7F) {
    out.push_back(static_cast<char>(value));
  } else if (value <= 0x7FF) {
    out.push_back(static_cast<char>(0xC0 | ((value >> 6) & 0x1F)));
    out.push_back(static_cast<char>(0x80 | (value & 0x3F)));
  } else if (value <= 0xFFFF) {
    out.push_back(static_cast<char>(0xE0 | ((value >> 12) & 0x0F)));
    out.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (value & 0x3F)));
  } else if (value <= 0x10FFFF) {
    out.push_back(static_cast<char>(0xF0 | ((value >> 18) & 0x07)));
    out.push_back(static_cast<char>(0x80 | ((value >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (value & 0x3F)));
  }
}

size_t skip_selector_ws(const std::string& s, size_t i) {
  while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) {
    ++i;
  }
  return i;
}

std::string parse_identifier_token(const std::string& s, size_t& i) {
  std::string out;
  while (i < s.size()) {
    if (is_identifier_char(s[i])) {
      out.push_back(s[i]);
      ++i;
      continue;
    }
    if (s[i] != '\\') {
      break;
    }

    ++i;
    if (i >= s.size()) {
      break;
    }

    const int first_hex = hex_digit_value(s[i]);
    if (first_hex >= 0) {
      uint32_t value = 0;
      size_t digits = 0;
      while (i < s.size() && digits < 6) {
        const int digit = hex_digit_value(s[i]);
        if (digit < 0) {
          break;
        }
        value = (value << 4) | static_cast<uint32_t>(digit);
        ++i;
        ++digits;
      }
      if (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) {
        ++i;
      }
      append_utf8_codepoint(out, value);
      continue;
    }

    out.push_back(s[i]);
    ++i;
  }
  return out;
}

static bool is_selector_pseudo_name(const std::string& name) {
  return name == "active" || name == "checked" || name == "disabled" ||
         name == "empty" || name == "enabled" || name == "first-child" ||
         name == "first-of-type" || name == "focus" ||
         name == "focus-visible" || name == "focus-within" ||
         name == "has" || name == "hover" || name == "indeterminate" ||
         name == "invalid" || name == "is" || name == "last-child" ||
         name == "last-of-type" || name == "modal" || name == "not" ||
         name == "nth-child" || name == "nth-of-type" ||
         name == "open" || name == "optional" || name == "placeholder" ||
         name == "placeholder-shown" || name == "read-only" ||
         name == "read-write" || name == "required" ||
         name == "selected" || name == "valid" || name == "where";
}

static std::string parse_class_selector_token(const std::string& s, size_t& i) {
  std::string out;
  int bracket_depth = 0;
  int paren_depth = 0;

  auto append_class_char = [&](char c) {
    out.push_back(c);
    if (c == '[') {
      ++bracket_depth;
    } else if (c == ']' && bracket_depth > 0) {
      --bracket_depth;
    } else if (c == '(') {
      ++paren_depth;
    } else if (c == ')' && paren_depth > 0) {
      --paren_depth;
    }
  };

  while (i < s.size()) {
    if (is_identifier_char(s[i])) {
      append_class_char(s[i]);
      ++i;
      continue;
    }

    if (s[i] == '\\') {
      ++i;
      if (i >= s.size()) {
        break;
      }

      const int first_hex = hex_digit_value(s[i]);
      if (first_hex >= 0) {
        uint32_t value = 0;
        size_t digits = 0;
        while (i < s.size() && digits < 6) {
          const int digit = hex_digit_value(s[i]);
          if (digit < 0) {
            break;
          }
          value = (value << 4) | static_cast<uint32_t>(digit);
          ++i;
          ++digits;
        }
        if (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) {
          ++i;
        }
        const size_t before = out.size();
        append_utf8_codepoint(out, value);
        if (out.size() == before + 1) {
          const char decoded = out.back();
          out.pop_back();
          append_class_char(decoded);
        }
        continue;
      }

      append_class_char(s[i]);
      ++i;
      continue;
    }

    if (s[i] == '[' && (out.empty() || out.back() == '-')) {
      append_class_char(s[i]);
      ++i;
      continue;
    }

    if (bracket_depth == 0 && paren_depth == 0 && s[i] == ':') {
      size_t name_start = i + 1;
      if (name_start < s.size() && s[name_start] == ':') {
        break;
      }
      size_t name_end = name_start;
      while (name_end < s.size() && is_identifier_char(s[name_end])) {
        ++name_end;
      }
      if (name_end == name_start ||
          is_selector_pseudo_name(s.substr(name_start, name_end - name_start))) {
        break;
      }
      append_class_char(s[i]);
      ++i;
      continue;
    }

    if (bracket_depth == 0 && paren_depth == 0) {
      break;
    }

    append_class_char(s[i]);
    ++i;
  }

  return out;
}

std::string parse_balanced_token(const std::string& s, size_t& i,
                                 char open_ch, char close_ch) {
  if (i >= s.size() || s[i] != open_ch) {
    return "";
  }

  const size_t content_start = ++i;
  int depth = 1;
  while (i < s.size()) {
    if (s[i] == open_ch) {
      ++depth;
    } else if (s[i] == close_ch) {
      --depth;
      if (depth == 0) {
        const std::string result = s.substr(content_start, i - content_start);
        ++i;
        return result;
      }
    }
    ++i;
  }

  return "";
}

std::string strip_quotes_copy(const std::string& value) {
  if (value.size() >= 2 &&
      ((value.front() == '"' && value.back() == '"') ||
       (value.front() == '\'' && value.back() == '\''))) {
    return value.substr(1, value.size() - 2);
  }
  return value;
}

static float parse_media_length(const std::string& value) {
  const std::string trimmed = trim_copy(to_lower_copy(value));
  if (trimmed.empty()) {
    return 0.0f;
  }

  std::string num = trimmed;
  if (num.size() >= 3 && num.substr(num.size() - 3) == "rem") {
    return std::stof(num.substr(0, num.size() - 3)) * 16.0f;
  }
  if (num.size() >= 2 && num.substr(num.size() - 2) == "em") {
    return std::stof(num.substr(0, num.size() - 2)) * 16.0f;
  }
  if (num.size() >= 2 && num.substr(num.size() - 2) == "px") {
    return std::stof(num.substr(0, num.size() - 2));
  }
  return std::stof(num);
}

static float parse_media_ratio(const std::string& value) {
  const std::string trimmed = trim_copy(to_lower_copy(value));
  if (trimmed.empty()) {
    return 0.0f;
  }

  const size_t slash = trimmed.find('/');
  if (slash == std::string::npos) {
    return std::stof(trimmed);
  }

  const float numerator = std::stof(trimmed.substr(0, slash));
  const float denominator = std::stof(trimmed.substr(slash + 1));
  if (std::fabs(denominator) <= 0.0001f) {
    return 0.0f;
  }
  return numerator / denominator;
}

static std::vector<std::string> split_media_query_terms(const std::string& query) {
  std::vector<std::string> terms;
  std::string current;
  int paren_depth = 0;
  const std::string lowered = to_lower_copy(query);

  auto flush_current = [&]() {
    const std::string trimmed = trim_copy(current);
    if (!trimmed.empty()) {
      terms.push_back(trimmed);
    }
    current.clear();
  };

  for (size_t i = 0; i < lowered.size(); ++i) {
    const char ch = lowered[i];
    if (ch == '(') {
      ++paren_depth;
      current.push_back(query[i]);
      continue;
    }
    if (ch == ')') {
      if (paren_depth > 0) {
        --paren_depth;
      }
      current.push_back(query[i]);
      continue;
    }

    if (paren_depth == 0 && lowered.compare(i, 3, "and") == 0) {
      const bool left_ok =
          i == 0 || std::isspace(static_cast<unsigned char>(lowered[i - 1]));
      const bool right_ok =
          i + 3 >= lowered.size() ||
          std::isspace(static_cast<unsigned char>(lowered[i + 3])) ||
          lowered[i + 3] == '(';
      if (left_ok && right_ok) {
        flush_current();
        i += 2;
        continue;
      }
    }

    current.push_back(query[i]);
  }

  flush_current();
  return terms;
}

static std::vector<std::string> split_media_feature_tokens(
    const std::string& value) {
  std::vector<std::string> tokens;
  std::string current;

  auto flush_current = [&]() {
    const std::string trimmed = trim_copy(current);
    if (!trimmed.empty()) {
      tokens.push_back(trimmed);
    }
    current.clear();
  };

  for (size_t i = 0; i < value.size(); ++i) {
    const char ch = value[i];
    if (std::isspace(static_cast<unsigned char>(ch))) {
      flush_current();
      continue;
    }

    if (ch == '<' || ch == '>' || ch == '=') {
      flush_current();
      std::string op(1, ch);
      if (i + 1 < value.size() && value[i + 1] == '=') {
        op.push_back('=');
        ++i;
      }
      tokens.push_back(op);
      continue;
    }

    current.push_back(ch);
  }

  flush_current();
  return tokens;
}

static bool is_ignorable_media_term(const std::string& term) {
  const std::string lowered = trim_copy(to_lower_copy(term));
  return lowered.empty() || lowered == "all" || lowered == "screen" ||
         lowered == "only" || lowered == "only all" ||
         lowered == "only screen";
}

static bool is_range_media_feature_name(const std::string& feature) {
  return feature == "width" || feature == "height" || feature == "aspect-ratio";
}

static bool append_range_media_constraint(const std::string& feature,
                                          const std::string& op,
                                          const std::string& value,
                                          std::vector<MediaConstraint>& out) {
  MediaConstraint constraint;
  if (feature == "width") {
    if (op == ">=") {
      constraint.type = MediaConstraintType::MinWidth;
    } else if (op == ">") {
      constraint.type = MediaConstraintType::MinWidthExclusive;
    } else if (op == "<=") {
      constraint.type = MediaConstraintType::MaxWidth;
    } else if (op == "<") {
      constraint.type = MediaConstraintType::MaxWidthExclusive;
    } else {
      return false;
    }
    constraint.value = parse_media_length(value);
  } else if (feature == "height") {
    if (op == ">=") {
      constraint.type = MediaConstraintType::MinHeight;
    } else if (op == ">") {
      constraint.type = MediaConstraintType::MinHeightExclusive;
    } else if (op == "<=") {
      constraint.type = MediaConstraintType::MaxHeight;
    } else if (op == "<") {
      constraint.type = MediaConstraintType::MaxHeightExclusive;
    } else {
      return false;
    }
    constraint.value = parse_media_length(value);
  } else if (feature == "aspect-ratio") {
    if (op == ">=") {
      constraint.type = MediaConstraintType::MinAspectRatio;
    } else if (op == ">") {
      constraint.type = MediaConstraintType::MinAspectRatioExclusive;
    } else if (op == "<=") {
      constraint.type = MediaConstraintType::MaxAspectRatio;
    } else if (op == "<") {
      constraint.type = MediaConstraintType::MaxAspectRatioExclusive;
    } else {
      return false;
    }
    constraint.value = parse_media_ratio(value);
  } else {
    return false;
  }

  out.push_back(constraint);
  return true;
}

static std::string invert_range_operator(const std::string& op) {
  if (op == "<") return ">";
  if (op == "<=") return ">=";
  if (op == ">") return "<";
  if (op == ">=") return "<=";
  return "";
}

static bool parse_media_feature(const std::string& term,
                                std::vector<MediaConstraint>& out) {
  const std::string trimmed = trim_copy(term);
  if (trimmed.size() < 2 || trimmed.front() != '(' || trimmed.back() != ')') {
    return false;
  }

  const std::string inner =
      trim_copy(to_lower_copy(trimmed.substr(1, trimmed.size() - 2)));
  const size_t colon = inner.find(':');
  if (colon == std::string::npos) {
    const auto tokens = split_media_feature_tokens(inner);
    if (tokens.size() == 3 && is_range_media_feature_name(tokens[0])) {
      return append_range_media_constraint(tokens[0], tokens[1], tokens[2], out);
    }
    if (tokens.size() == 5 && is_range_media_feature_name(tokens[2])) {
      const std::string left_op = invert_range_operator(tokens[1]);
      if (left_op.empty() ||
          !append_range_media_constraint(tokens[2], left_op, tokens[0], out) ||
          !append_range_media_constraint(tokens[2], tokens[3], tokens[4], out)) {
        return false;
      }
      return true;
    }
    return false;
  }

  const std::string feature = trim_copy(inner.substr(0, colon));
  const std::string value = trim_copy(inner.substr(colon + 1));
  if (value.empty()) {
    return false;
  }

  MediaConstraint constraint;
  if (feature == "min-width") {
    constraint.type = MediaConstraintType::MinWidth;
  } else if (feature == "max-width") {
    constraint.type = MediaConstraintType::MaxWidth;
  } else if (feature == "min-height") {
    constraint.type = MediaConstraintType::MinHeight;
  } else if (feature == "max-height") {
    constraint.type = MediaConstraintType::MaxHeight;
  } else if (feature == "min-aspect-ratio") {
    constraint.type = MediaConstraintType::MinAspectRatio;
  } else if (feature == "max-aspect-ratio") {
    constraint.type = MediaConstraintType::MaxAspectRatio;
  } else if (feature == "orientation") {
    if (value == "portrait") {
      constraint.type = MediaConstraintType::OrientationPortrait;
      constraint.value = 0.0f;
    } else if (value == "landscape") {
      constraint.type = MediaConstraintType::OrientationLandscape;
      constraint.value = 0.0f;
    } else {
      return false;
    }
  } else if (feature == "hover") {
    if (value == "hover") {
      constraint.type = MediaConstraintType::HoverHover;
      constraint.value = 0.0f;
    } else if (value == "none") {
      constraint.type = MediaConstraintType::HoverNone;
      constraint.value = 0.0f;
    } else {
      return false;
    }
  } else if (feature == "any-hover") {
    if (value == "hover") {
      constraint.type = MediaConstraintType::AnyHoverHover;
      constraint.value = 0.0f;
    } else if (value == "none") {
      constraint.type = MediaConstraintType::AnyHoverNone;
      constraint.value = 0.0f;
    } else {
      return false;
    }
  } else if (feature == "pointer") {
    if (value == "none") {
      constraint.type = MediaConstraintType::PointerNone;
      constraint.value = 0.0f;
    } else if (value == "coarse") {
      constraint.type = MediaConstraintType::PointerCoarse;
      constraint.value = 0.0f;
    } else if (value == "fine") {
      constraint.type = MediaConstraintType::PointerFine;
      constraint.value = 0.0f;
    } else {
      return false;
    }
  } else if (feature == "any-pointer") {
    if (value == "none") {
      constraint.type = MediaConstraintType::AnyPointerNone;
      constraint.value = 0.0f;
    } else if (value == "coarse") {
      constraint.type = MediaConstraintType::AnyPointerCoarse;
      constraint.value = 0.0f;
    } else if (value == "fine") {
      constraint.type = MediaConstraintType::AnyPointerFine;
      constraint.value = 0.0f;
    } else {
      return false;
    }
  } else if (feature == "prefers-reduced-motion") {
    if (value == "reduce") {
      constraint.type = MediaConstraintType::PrefersReducedMotionReduce;
      constraint.value = 0.0f;
    } else if (value == "no-preference") {
      constraint.type = MediaConstraintType::PrefersReducedMotionNoPreference;
      constraint.value = 0.0f;
    } else {
      return false;
    }
  } else if (feature == "prefers-color-scheme") {
    if (value == "dark") {
      constraint.type = MediaConstraintType::PrefersColorSchemeDark;
      constraint.value = 0.0f;
    } else if (value == "light") {
      constraint.type = MediaConstraintType::PrefersColorSchemeLight;
      constraint.value = 0.0f;
    } else {
      return false;
    }
  } else if (feature == "prefers-contrast") {
    if (value == "more") {
      constraint.type = MediaConstraintType::PrefersContrastMore;
      constraint.value = 0.0f;
    } else if (value == "less") {
      constraint.type = MediaConstraintType::PrefersContrastLess;
      constraint.value = 0.0f;
    } else if (value == "no-preference") {
      constraint.type = MediaConstraintType::PrefersContrastNoPreference;
      constraint.value = 0.0f;
    } else {
      return false;
    }
  } else if (feature == "forced-colors") {
    if (value == "active") {
      constraint.type = MediaConstraintType::ForcedColorsActive;
      constraint.value = 0.0f;
    } else if (value == "none") {
      constraint.type = MediaConstraintType::ForcedColorsNone;
      constraint.value = 0.0f;
    } else {
      return false;
    }
  } else {
    return false;
  }

  if (constraint.type == MediaConstraintType::MinWidth ||
      constraint.type == MediaConstraintType::MinWidthExclusive ||
      constraint.type == MediaConstraintType::MaxWidth ||
      constraint.type == MediaConstraintType::MaxWidthExclusive ||
      constraint.type == MediaConstraintType::MinHeight ||
      constraint.type == MediaConstraintType::MinHeightExclusive ||
      constraint.type == MediaConstraintType::MaxHeight ||
      constraint.type == MediaConstraintType::MaxHeightExclusive) {
    constraint.value = parse_media_length(value);
  } else if (constraint.type == MediaConstraintType::MinAspectRatio ||
             constraint.type == MediaConstraintType::MinAspectRatioExclusive ||
             constraint.type == MediaConstraintType::MaxAspectRatio ||
             constraint.type == MediaConstraintType::MaxAspectRatioExclusive) {
    constraint.value = parse_media_ratio(value);
  }
  out.push_back(constraint);
  return true;
}

static bool parse_single_media_query(const std::string& query, MediaQuery& out) {
  const std::string trimmed = trim_copy(query);
  if (trimmed.empty()) {
    return false;
  }

  bool saw_supported_feature = false;
  for (const auto& term : split_media_query_terms(trimmed)) {
    if (is_ignorable_media_term(term)) {
      continue;
    }

    std::vector<MediaConstraint> constraints;
    if (!parse_media_feature(term, constraints)) {
      return false;
    }

    out.constraints.insert(out.constraints.end(), constraints.begin(),
                           constraints.end());
    saw_supported_feature = true;
  }

  out.always_match = !saw_supported_feature;
  return true;
}

MediaQueryList parse_media_query_list(const std::string& prelude) {
  MediaQueryList list;
  for (const auto& query_text : split_top_level_csv(prelude)) {
    MediaQuery query;
    if (parse_single_media_query(query_text, query)) {
      list.queries.push_back(std::move(query));
    }
  }
  return list;
}

static bool parse_container_feature(const std::string& raw,
                                    std::vector<ContainerConstraint>& out) {
  std::string expr = trim_copy(raw);
  if (expr.size() >= 2 && expr.front() == '(' && expr.back() == ')') {
    expr = trim_copy(expr.substr(1, expr.size() - 2));
  }
  const std::string lowered = to_lower_copy(expr);
  if (lowered.empty()) {
    return false;
  }

  auto push_constraint = [&](ContainerConstraintType type,
                             const std::string& value_text) {
    out.push_back({type, parse_media_length(value_text)});
  };

  const size_t colon = lowered.find(':');
  if (colon != std::string::npos) {
    const std::string feature = trim_copy(lowered.substr(0, colon));
    const std::string value = trim_copy(lowered.substr(colon + 1));
    if (value.empty()) {
      return false;
    }
    if (feature == "min-width" || feature == "min-inline-size") {
      push_constraint(ContainerConstraintType::MinWidth, value);
      return true;
    }
    if (feature == "max-width" || feature == "max-inline-size") {
      push_constraint(ContainerConstraintType::MaxWidth, value);
      return true;
    }
    return false;
  }

  const auto tokens = split_media_feature_tokens(lowered);
  const auto is_inline_size_feature = [](const std::string& token) {
    return token == "width" || token == "inline-size";
  };
  if (tokens.size() == 3 && is_inline_size_feature(tokens[0])) {
    if (tokens[1] == ">=") {
      push_constraint(ContainerConstraintType::MinWidth, tokens[2]);
      return true;
    }
    if (tokens[1] == ">") {
      push_constraint(ContainerConstraintType::MinWidthExclusive, tokens[2]);
      return true;
    }
    if (tokens[1] == "<=") {
      push_constraint(ContainerConstraintType::MaxWidth, tokens[2]);
      return true;
    }
    if (tokens[1] == "<") {
      push_constraint(ContainerConstraintType::MaxWidthExclusive, tokens[2]);
      return true;
    }
  }
  if (tokens.size() == 3 && is_inline_size_feature(tokens[2])) {
    if (tokens[1] == "<=") {
      push_constraint(ContainerConstraintType::MinWidth, tokens[0]);
      return true;
    }
    if (tokens[1] == "<") {
      push_constraint(ContainerConstraintType::MinWidthExclusive, tokens[0]);
      return true;
    }
    if (tokens[1] == ">=") {
      push_constraint(ContainerConstraintType::MaxWidth, tokens[0]);
      return true;
    }
    if (tokens[1] == ">") {
      push_constraint(ContainerConstraintType::MaxWidthExclusive, tokens[0]);
      return true;
    }
  }
  if (tokens.size() == 5 && is_inline_size_feature(tokens[2])) {
    if (tokens[1] == "<=") {
      push_constraint(ContainerConstraintType::MinWidth, tokens[0]);
    } else if (tokens[1] == "<") {
      push_constraint(ContainerConstraintType::MinWidthExclusive, tokens[0]);
    } else if (tokens[1] == ">=") {
      push_constraint(ContainerConstraintType::MaxWidth, tokens[0]);
    } else if (tokens[1] == ">") {
      push_constraint(ContainerConstraintType::MaxWidthExclusive, tokens[0]);
    } else {
      return false;
    }

    if (tokens[3] == ">=") {
      push_constraint(ContainerConstraintType::MinWidth, tokens[4]);
      return true;
    }
    if (tokens[3] == ">") {
      push_constraint(ContainerConstraintType::MinWidthExclusive, tokens[4]);
      return true;
    }
    if (tokens[3] == "<=") {
      push_constraint(ContainerConstraintType::MaxWidth, tokens[4]);
      return true;
    }
    if (tokens[3] == "<") {
      push_constraint(ContainerConstraintType::MaxWidthExclusive, tokens[4]);
      return true;
    }
    return false;
  }

  return false;
}

static bool parse_single_container_query(const std::string& query_text,
                                         ContainerQuery& out) {
  const std::string trimmed = trim_copy(query_text);
  if (trimmed.empty()) {
    return false;
  }

  const size_t first_paren = trimmed.find('(');
  if (first_paren == std::string::npos) {
    return false;
  }

  out.name = strip_quotes_copy(trim_copy(trimmed.substr(0, first_paren)));
  bool saw_supported_feature = false;
  for (const auto& term : split_media_query_terms(trimmed.substr(first_paren))) {
    if (is_ignorable_media_term(term)) {
      continue;
    }
    std::vector<ContainerConstraint> constraints;
    if (!parse_container_feature(term, constraints)) {
      return false;
    }
    out.constraints.insert(out.constraints.end(), constraints.begin(),
                           constraints.end());
    saw_supported_feature = true;
  }

  out.always_match = !saw_supported_feature;
  return true;
}

ContainerQueryList parse_container_query_list(
    const std::string& prelude) {
  ContainerQueryList list;
  for (const auto& query_text : split_top_level_csv(prelude)) {
    ContainerQuery query;
    if (parse_single_container_query(query_text, query)) {
      list.queries.push_back(std::move(query));
    }
  }
  return list;
}

static float element_content_inline_size(const Element* elem) {
  if (!elem) {
    return 0.0f;
  }

  float width = elem->layout_width();
  if (width <= 0.0f && elem->computed_style &&
      !elem->computed_style->width_is_percent) {
    width = elem->computed_style->width;
  }
  if (auto* style = elem->computed_style) {
    width -= style->padding[1] + style->padding[3] + style->border_width[1] +
             style->border_width[3];
  }
  return std::max(width, 0.0f);
}

static bool is_inline_size_container(const ContainerRegistration& registration) {
  return registration.type == ContainerType::InlineSize;
}

static bool container_name_matches(const ContainerRegistration& registration,
                                   const std::string& name) {
  if (name.empty()) {
    return true;
  }
  for (const auto& token : registration.names) {
    if (token == name) {
      return true;
    }
  }
  return false;
}

static const Element* find_matching_container_ancestor(
    const Element* elem, const ContainerQuery& query,
    const std::unordered_map<const Element*, ContainerRegistration>&
        container_registrations) {
  for (auto* ancestor = elem ? elem->parent_elem() : nullptr; ancestor;
       ancestor = ancestor->parent_elem()) {
    const auto it = container_registrations.find(ancestor);
    if (it == container_registrations.end() ||
        !is_inline_size_container(it->second)) {
      continue;
    }
    if (container_name_matches(it->second, query.name)) {
      return ancestor;
    }
  }
  return nullptr;
}

static bool container_query_matches(
    const ContainerQuery& query, const Element* elem,
    const std::unordered_map<const Element*, ContainerRegistration>&
        container_registrations) {
  if (query.always_match) {
    return true;
  }

  const Element* container =
      find_matching_container_ancestor(elem, query, container_registrations);
  if (!container) {
    return false;
  }

  const float inline_size = element_content_inline_size(container);
  for (const auto& constraint : query.constraints) {
    switch (constraint.type) {
    case ContainerConstraintType::MinWidth:
      if (inline_size < constraint.value) {
        return false;
      }
      break;
    case ContainerConstraintType::MinWidthExclusive:
      if (inline_size <= constraint.value) {
        return false;
      }
      break;
    case ContainerConstraintType::MaxWidth:
      if (inline_size > constraint.value) {
        return false;
      }
      break;
    case ContainerConstraintType::MaxWidthExclusive:
      if (inline_size >= constraint.value) {
        return false;
      }
      break;
    }
  }

  return true;
}

static bool container_query_list_matches(
    const ContainerQueryList& list, const Element* elem,
    const std::unordered_map<const Element*, ContainerRegistration>&
        container_registrations) {
  for (const auto& query : list.queries) {
    if (container_query_matches(query, elem, container_registrations)) {
      return true;
    }
  }
  return false;
}

static bool media_query_matches(const MediaQuery& query, float viewport_width,
                                float viewport_height,
                                const MediaEnvironment& env) {
  if (query.always_match) {
    return true;
  }

  const float viewport_ratio =
      viewport_height > 0.0f ? viewport_width / viewport_height : 0.0f;
  for (const auto& constraint : query.constraints) {
    switch (constraint.type) {
    case MediaConstraintType::MinWidth:
      if (viewport_width < constraint.value) {
        return false;
      }
      break;
    case MediaConstraintType::MinWidthExclusive:
      if (viewport_width <= constraint.value) {
        return false;
      }
      break;
    case MediaConstraintType::MaxWidth:
      if (viewport_width > constraint.value) {
        return false;
      }
      break;
    case MediaConstraintType::MaxWidthExclusive:
      if (viewport_width >= constraint.value) {
        return false;
      }
      break;
    case MediaConstraintType::MinHeight:
      if (viewport_height < constraint.value) {
        return false;
      }
      break;
    case MediaConstraintType::MinHeightExclusive:
      if (viewport_height <= constraint.value) {
        return false;
      }
      break;
    case MediaConstraintType::MaxHeight:
      if (viewport_height > constraint.value) {
        return false;
      }
      break;
    case MediaConstraintType::MaxHeightExclusive:
      if (viewport_height >= constraint.value) {
        return false;
      }
      break;
    case MediaConstraintType::MinAspectRatio:
      if (viewport_ratio < constraint.value) {
        return false;
      }
      break;
    case MediaConstraintType::MinAspectRatioExclusive:
      if (viewport_ratio <= constraint.value) {
        return false;
      }
      break;
    case MediaConstraintType::MaxAspectRatio:
      if (viewport_ratio > constraint.value) {
        return false;
      }
      break;
    case MediaConstraintType::MaxAspectRatioExclusive:
      if (viewport_ratio >= constraint.value) {
        return false;
      }
      break;
    case MediaConstraintType::OrientationPortrait:
      if (viewport_height < viewport_width) {
        return false;
      }
      break;
    case MediaConstraintType::OrientationLandscape:
      if (viewport_width < viewport_height) {
        return false;
      }
      break;
    case MediaConstraintType::HoverHover:
      if (!env.hover_available) {
        return false;
      }
      break;
    case MediaConstraintType::HoverNone:
      if (env.hover_available) {
        return false;
      }
      break;
    case MediaConstraintType::AnyHoverHover:
      if (!env.any_hover_available) {
        return false;
      }
      break;
    case MediaConstraintType::AnyHoverNone:
      if (env.any_hover_available) {
        return false;
      }
      break;
    case MediaConstraintType::PointerNone:
      if (env.pointer_precision != PointerPrecision::None) {
        return false;
      }
      break;
    case MediaConstraintType::PointerCoarse:
      if (env.pointer_precision != PointerPrecision::Coarse) {
        return false;
      }
      break;
    case MediaConstraintType::PointerFine:
      if (env.pointer_precision != PointerPrecision::Fine) {
        return false;
      }
      break;
    case MediaConstraintType::AnyPointerNone:
      if (env.any_pointer_precision != PointerPrecision::None) {
        return false;
      }
      break;
    case MediaConstraintType::AnyPointerCoarse:
      if (env.any_pointer_precision != PointerPrecision::Coarse) {
        return false;
      }
      break;
    case MediaConstraintType::AnyPointerFine:
      if (env.any_pointer_precision != PointerPrecision::Fine) {
        return false;
      }
      break;
    case MediaConstraintType::PrefersReducedMotionReduce:
      if (!env.prefers_reduced_motion) {
        return false;
      }
      break;
    case MediaConstraintType::PrefersReducedMotionNoPreference:
      if (env.prefers_reduced_motion) {
        return false;
      }
      break;
    case MediaConstraintType::PrefersColorSchemeDark:
      if (!env.prefers_dark_scheme) {
        return false;
      }
      break;
    case MediaConstraintType::PrefersColorSchemeLight:
      if (env.prefers_dark_scheme) {
        return false;
      }
      break;
    case MediaConstraintType::PrefersContrastMore:
      if (env.contrast_preference != ContrastPreference::More) {
        return false;
      }
      break;
    case MediaConstraintType::PrefersContrastLess:
      if (env.contrast_preference != ContrastPreference::Less) {
        return false;
      }
      break;
    case MediaConstraintType::PrefersContrastNoPreference:
      if (env.contrast_preference != ContrastPreference::NoPreference) {
        return false;
      }
      break;
    case MediaConstraintType::ForcedColorsActive:
      if (!env.forced_colors_active) {
        return false;
      }
      break;
    case MediaConstraintType::ForcedColorsNone:
      if (env.forced_colors_active) {
        return false;
      }
      break;
    }
  }

  return true;
}

static bool media_query_list_matches(const MediaQueryList& list,
                                     float viewport_width,
                                     float viewport_height,
                                     const MediaEnvironment& env) {
  if (list.queries.empty()) {
    return false;
  }

  for (const auto& query : list.queries) {
    if (media_query_matches(query, viewport_width, viewport_height, env)) {
      return true;
    }
  }

  return false;
}



bool is_color_value_token(const std::string& value) {
  if (value.empty()) {
    return false;
  }
  if (value[0] == '#') {
    return true;
  }
  if (value.find("rgb(") == 0 || value.find("rgba(") == 0 ||
      value.find("hsl(") == 0 || value.find("hsla(") == 0 ||
      value.find("oklch(") == 0 || value.find("oklab(") == 0 ||
      value.find("color-mix(") == 0 || value.find("light-dark(") == 0) {
    return true;
  }
  return value == "currentcolor" || value == "currentColor" ||
         value == "transparent" || value == "black" || value == "white" ||
         value == "red" || value == "green" || value == "blue" ||
         value == "yellow" || value == "gray" || value == "grey";
}

std::string color_to_css_variable_value(const Color& color) {
  const auto clamp_u8 = [](float channel) {
    const float scaled = std::round(std::clamp(channel, 0.0f, 1.0f) * 255.0f);
    return static_cast<int>(scaled);
  };
  const auto format_alpha = [](float alpha) {
    const float clamped = std::clamp(alpha, 0.0f, 1.0f);
    if (clamped <= 0.0f) {
      return std::string("0");
    }
    if (clamped >= 1.0f) {
      return std::string("255");
    }

    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(3);
    out << clamped;
    std::string text = out.str();
    while (!text.empty() && text.back() == '0') {
      text.pop_back();
    }
    if (!text.empty() && text.back() == '.') {
      text.pop_back();
    }
    return text.empty() ? std::string("0") : text;
  };

  std::ostringstream out;
  out << clamp_u8(color.r) << ", " << clamp_u8(color.g) << ", "
      << clamp_u8(color.b) << ", " << format_alpha(color.a);
  return out.str();
}

std::string normalize_css_for_parser(std::string css) {
  char quote = 0;
  for (size_t i = 0; i < css.size(); ++i) {
    const char ch = css[i];
    if (ch == '\\') { ++i; continue; }
    if (quote) { if (quote == ch) quote = 0; continue; }
    if (ch == '"' || ch == '\'') { quote = ch; continue; }
    if (ch != '/' || i + 1 >= css.size() || css[i + 1] != '*') continue;
    const auto end = css.find("*/", i + 2);
    if (end == std::string::npos) throw std::runtime_error("unclosed comment");
    for (; i <= end + 1; ++i) if (css[i] != '\n') css[i] = ' ';
    --i;
  }
  struct ReplacementRule {
    const char* needle;
    const char* replacement;
  };

  static const ReplacementRule replacements[] = {
      {":focus-visible", "[__flex_state_focus_visible]"},
      {":focus-within", "[__flex_state_focus_within]"},
      {":selected", "[__flex_state_selected]"},
      {":open", "[__flex_state_open]"},
      {":modal", "[__flex_state_modal]"},
      {":indeterminate", "[__flex_state_indeterminate]"},
      {":placeholder-shown", "[__flex_state_placeholder_shown]"},
      {":required", "[__flex_state_required]"},
      {":optional", "[__flex_state_optional]"},
      {":invalid", "[__flex_state_invalid]"},
      {":valid", "[__flex_state_valid]"},
      {":read-only", "[__flex_state_read_only]"},
      {":read-write", "[__flex_state_read_write]"},
      {"::before", "[__flex_pseudo_before]"},
      {":before", "[__flex_pseudo_before]"},
      {"::after", "[__flex_pseudo_after]"},
      {":after", "[__flex_pseudo_after]"},
      {"::placeholder", "[__flex_pseudo_placeholder]"},
      {"::selection", "[__flex_pseudo_selection]"},
      {":selection", "[__flex_pseudo_selection]"},
  };

  for (const auto& replacement_rule : replacements) {
    const std::string needle = replacement_rule.needle;
    const std::string replacement = replacement_rule.replacement;
    size_t pos = 0;
    while ((pos = css.find(needle, pos)) != std::string::npos) {
      css.replace(pos, needle.size(), replacement);
      pos += replacement.size();
    }
  }

  const auto normalize_color_slash_alpha = [&](const char* function_name) {
    const std::string needle = function_name;
    size_t pos = 0;
    while ((pos = css.find(needle, pos)) != std::string::npos) {
      const size_t open = pos + needle.size() - 1;
      if (open >= css.size() || css[open] != '(') {
        pos += needle.size();
        continue;
      }

      int depth = 1;
      for (size_t i = open + 1; i < css.size(); ++i) {
        if (css[i] == '(') {
          ++depth;
        } else if (css[i] == ')' && depth > 0) {
          --depth;
          if (depth == 0) {
            pos = i + 1;
            break;
          }
        } else if (css[i] == '/' && depth == 1) {
          css[i] = ',';
        }
      }
      if (depth != 0) {
        break;
      }
    }
  };

  normalize_color_slash_alpha("rgb(");
  normalize_color_slash_alpha("rgba(");
  normalize_color_slash_alpha("hsl(");
  normalize_color_slash_alpha("hsla(");
  normalize_color_slash_alpha("oklch(");
  normalize_color_slash_alpha("oklab(");
  return css;
}

ComplexSelector parse_complex_selector(const std::string& selector);
uint32_t calculate_specificity(const ComplexSelector& sel);
bool matches_selector(const ComplexSelector& sel, const Element* elem);
static bool matches_relative_has_selector(const std::string& selector,
                                          const Element* elem);
bool rule_matches_media_conditions(const CSSRule& rule,
                                          const Element* elem);
bool rule_matches_container_conditions(
    const CSSRule& rule, const Element* elem,
    const std::unordered_map<const Element*, ContainerRegistration>&
        container_registrations);

static ParsedSelector parse_selector_simple(const std::string &selector) {
  ParsedSelector result;
  const std::string s = trim_copy(selector);
  size_t i = 0;
  while (i < s.size()) {
    i = skip_selector_ws(s, i);
    if (i >= s.size()) {
      break;
    }

    char c = s[i];
    if (c == '#') {
      ++i;
      result.id = Symbol(parse_identifier_token(s, i));
    } else if (c == '.') {
      ++i;
      result.classes.insert(Symbol(parse_class_selector_token(s, i)));
    } else if (c == ':') {
      ++i;
      const std::string pseudo = parse_identifier_token(s, i);
      if (pseudo.empty()) {
        continue;
      }

      if (i < s.size() && s[i] == '(') {
        const std::string inner = parse_balanced_token(s, i, '(', ')');
        auto inner_selectors = split_selector_list(inner);
        std::vector<std::string> parsed_group;
        parsed_group.reserve(inner_selectors.size());
        for (const auto& inner_selector : inner_selectors) {
          const std::string trimmed_inner = trim_copy(inner_selector);
          if (!trimmed_inner.empty()) {
            parsed_group.push_back(trimmed_inner);
          }
        }

        if (pseudo == "not") {
          if (!parsed_group.empty()) {
            result.not_groups.push_back(std::move(parsed_group));
          }
        } else if (pseudo == "has") {
          if (!parsed_group.empty()) {
            result.has_groups.push_back(std::move(parsed_group));
          }
        } else if (pseudo == "is") {
          if (!parsed_group.empty()) {
            result.is_groups.push_back(std::move(parsed_group));
          }
        } else if (pseudo == "where") {
          if (!parsed_group.empty()) {
            result.where_groups.push_back(std::move(parsed_group));
          }
        } else if (pseudo == "nth-child" || pseudo == "nth-of-type") {
          result.pseudo_functions.push_back(pseudo + "(" + trim_copy(inner) + ")");
        }
      } else {
        result.pseudo_classes.push_back(Symbol(pseudo));
      }
    } else if (c == '[') {
      ++i;
      ParsedSelector::AttributeSelector attr;
      i = skip_selector_ws(s, i);
      attr.name = Symbol(parse_identifier_token(s, i));
      i = skip_selector_ws(s, i);
      if (i < s.size() && s[i] == '=') {
        ++i;
        i = skip_selector_ws(s, i);
        size_t value_start = i;
        if (i < s.size() && (s[i] == '"' || s[i] == '\'')) {
          const char quote = s[i++];
          while (i < s.size() && s[i] != quote) {
            ++i;
          }
          if (i < s.size() && s[i] == quote) {
            ++i;
          }
        } else {
          while (i < s.size() && s[i] != ']') {
            ++i;
          }
        }
        attr.value = trim_copy(strip_quotes_copy(s.substr(value_start, i - value_start)));
        attr.has_value = true;
      }
      while (i < s.size() && s[i] != ']') {
        ++i;
      }
      if (i < s.size() && s[i] == ']') {
        ++i;
      }
      if (attr.name.id != 0) {
        result.attributes.push_back(std::move(attr));
      }
    } else if (c == '*') {
      result.type = Symbol("*");
      ++i;
    } else if (std::isalpha(static_cast<unsigned char>(c))) {
      result.type = Symbol(parse_identifier_token(s, i));
    } else {
      ++i;
    }
  }
  return result;
}

static const Element* previous_element_sibling(const Element* elem);
static const Element* next_element_sibling(const Element* elem);

static bool parse_nth_pseudo_argument(const std::string& value, int& out_index,
                                      bool& out_odd, bool& out_even,
                                      int& out_step) {
  const std::string lowered = to_lower_copy(trim_copy(value));
  if (lowered == "odd") {
    out_odd = true;
    out_even = false;
    out_index = 0;
    out_step = 0;
    return true;
  }
  if (lowered == "even") {
    out_odd = false;
    out_even = true;
    out_index = 0;
    out_step = 0;
    return true;
  }
  if (lowered.empty()) {
    return false;
  }

  const size_t n_pos = lowered.find('n');
  if (n_pos == std::string::npos) {
    size_t parsed = 0;
    try {
      out_index = std::stoi(lowered, &parsed);
    } catch (...) {
      return false;
    }
    if (parsed != lowered.size()) {
      return false;
    }

    out_odd = false;
    out_even = false;
    out_step = 0;
    return true;
  }

  const std::string a_text = lowered.substr(0, n_pos);
  const std::string b_text = lowered.substr(n_pos + 1);
  auto parse_coeff = [](const std::string& text, int default_value,
                        int& out_value) -> bool {
    if (text.empty() || text == "+") {
      out_value = default_value;
      return true;
    }
    if (text == "-") {
      out_value = -default_value;
      return true;
    }

    size_t parsed = 0;
    try {
      out_value = std::stoi(text, &parsed);
    } catch (...) {
      return false;
    }
    return parsed == text.size();
  };

  int step = 0;
  if (!parse_coeff(a_text, 1, step)) {
    return false;
  }

  int offset = 0;
  if (!b_text.empty() && !parse_coeff(b_text, 0, offset)) {
    return false;
  }

  out_odd = false;
  out_even = false;
  out_index = offset;
  out_step = step;
  return true;
}

static int child_index_in_parent(const Element* elem, bool same_type_only) {
  const Element* parent = elem ? elem->parent_elem() : nullptr;
  if (!parent || !elem) {
    return -1;
  }

  int index = 0;
  for (size_t i = 0; i < parent->child_count(); ++i) {
    const auto* child = parent->child_at(i);
    if (!child) {
      continue;
    }
    if (!same_type_only || child->tag_name() == elem->tag_name()) {
      ++index;
    }
    if (child == elem) {
      return index;
    }
  }
  return -1;
}

static bool matches_nth_position(int index, const std::string& argument) {
  if (index <= 0) {
    return false;
  }

  int target = 0;
  bool odd = false;
  bool even = false;
  int step = 0;
  if (!parse_nth_pseudo_argument(argument, target, odd, even, step)) {
    return false;
  }
  if (odd) {
    return (index % 2) == 1;
  }
  if (even) {
    return (index % 2) == 0;
  }
  if (step == 0) {
    return index == target;
  }

  const int delta = index - target;
  if ((step > 0 && delta < 0) || (step < 0 && delta > 0)) {
    return false;
  }
  return delta % step == 0;
}

static bool matches_structural_pseudo_class(Symbol pseudo, const Element* elem) {
  if (!elem) {
    return false;
  }

  static const Symbol first_child("first-child");
  static const Symbol last_child("last-child");
  static const Symbol only_child("only-child");
  static const Symbol empty("empty");

  if (pseudo == first_child) {
    return previous_element_sibling(elem) == nullptr;
  }
  if (pseudo == last_child) {
    return next_element_sibling(elem) == nullptr;
  }
  if (pseudo == only_child) {
    return previous_element_sibling(elem) == nullptr &&
           next_element_sibling(elem) == nullptr;
  }
  if (pseudo == empty) {
    return elem->child_count() == 0 && elem->text().empty();
  }

  return false;
}

static bool matches_parameterized_pseudo_class(const std::string& pseudo,
                                               const Element* elem) {
  if (!elem) {
    return false;
  }

  static const std::string nth_child_prefix = "nth-child(";
  static const std::string nth_of_type_prefix = "nth-of-type(";
  if (pseudo.size() > nth_child_prefix.size() &&
      pseudo.rfind(nth_child_prefix, 0) == 0 && pseudo.back() == ')') {
    return matches_nth_position(
        child_index_in_parent(elem, false),
        pseudo.substr(nth_child_prefix.size(),
                      pseudo.size() - nth_child_prefix.size() - 1));
  }
  if (pseudo.size() > nth_of_type_prefix.size() &&
      pseudo.rfind(nth_of_type_prefix, 0) == 0 && pseudo.back() == ')') {
    return matches_nth_position(
        child_index_in_parent(elem, true),
        pseudo.substr(nth_of_type_prefix.size(),
                      pseudo.size() - nth_of_type_prefix.size() - 1));
  }

  return false;
}

ComplexSelector parse_complex_selector(const std::string& selector) {
  ComplexSelector result;
  std::vector<std::string> parts;
  std::vector<SelectorCombinator> combinators;
  std::string current;
  int paren_depth = 0;
  int bracket_depth = 0;

  auto flush_current = [&]() {
    const std::string trimmed = trim_copy(current);
    if (!trimmed.empty()) {
      parts.push_back(trimmed);
    }
    current.clear();
  };

  bool escaped = false;
  for (size_t i = 0; i < selector.size(); ++i) {
    const char c = selector[i];
    if (escaped) {
      current.push_back(c);
      escaped = false;
      continue;
    }
    if (c == '\\') {
      current.push_back(c);
      escaped = true;
      continue;
    }
    if (c == '(') {
      ++paren_depth;
      current.push_back(c);
      continue;
    }
    if (c == ')') {
      if (paren_depth > 0) --paren_depth;
      current.push_back(c);
      continue;
    }
    if (c == '[') {
      ++bracket_depth;
      current.push_back(c);
      continue;
    }
    if (c == ']') {
      if (bracket_depth > 0) --bracket_depth;
      current.push_back(c);
      continue;
    }

    if (paren_depth == 0 && bracket_depth == 0) {
      if (c == '>' || c == '+' || c == '~') {
        flush_current();
        if (!parts.empty()) {
          if (c == '>') combinators.push_back(SelectorCombinator::Child);
          else if (c == '+') combinators.push_back(SelectorCombinator::AdjacentSibling);
          else combinators.push_back(SelectorCombinator::GeneralSibling);
        }
        continue;
      }

      if (std::isspace(static_cast<unsigned char>(c))) {
        const bool had_current = !trim_copy(current).empty();
        flush_current();
        size_t j = i + 1;
        while (j < selector.size() &&
               std::isspace(static_cast<unsigned char>(selector[j]))) {
          ++j;
        }
        if (had_current && !parts.empty() && j < selector.size() &&
            selector[j] != '>' && selector[j] != '+' && selector[j] != '~') {
          combinators.push_back(SelectorCombinator::Descendant);
        }
        i = j - 1;
        continue;
      }
    }

    current.push_back(c);
  }

  flush_current();

  if (parts.empty()) {
    return result;
  }

  result.steps.reserve(parts.size());
  for (size_t i = 0; i < parts.size(); ++i) {
    SelectorStep step;
    step.selector = parse_selector_simple(parts[i]);
    step.combinator_to_left =
        i == 0 ? SelectorCombinator::None : combinators[i - 1];
    result.steps.push_back(std::move(step));
  }
  return result;
}

static bool matches_pseudo_class(Symbol pseudo, const Element* elem) {
  static const Symbol disabled("disabled");
  static const Symbol checked("checked");
  static const Symbol selected("selected");
  static const Symbol open("open");
  static const Symbol modal("modal");
  static const Symbol indeterminate("indeterminate");
  static const Symbol focusvisible("focusvisible");
  static const Symbol focuswithin("focuswithin");
  static const Symbol focus_within("focus-within");
  static const Symbol placeholdershown("placeholdershown");
  static const Symbol placeholder_shown("placeholder-shown");
  static const Symbol required("required");
  static const Symbol optional("optional");
  static const Symbol valid("valid");
  static const Symbol invalid("invalid");
  static const Symbol readonly_compact("readonly");
  static const Symbol read_only("read-only");
  static const Symbol readwrite_compact("readwrite");
  static const Symbol read_write("read-write");
  if (matches_structural_pseudo_class(pseudo, elem)) {
    return true;
  }
  if (pseudo == disabled) {
    if (elem->has_state(disabled) || elem->has_attribute(disabled)) {
      return true;
    }
    const std::string* aria_disabled = elem->attribute(Symbol("aria-disabled"));
    return aria_disabled != nullptr && *aria_disabled == "true";
  }
  if (pseudo == checked) {
    if (elem->has_state(checked)) {
      return true;
    }
    const std::string* aria_checked = elem->attribute(Symbol("aria-checked"));
    return aria_checked != nullptr && *aria_checked == "true";
  }
  if (pseudo == selected) {
    if (elem->has_state(selected)) {
      return true;
    }
    const std::string* aria_selected = elem->attribute(Symbol("aria-selected"));
    if (aria_selected != nullptr && *aria_selected == "true") {
      return true;
    }
    const std::string* data_state = elem->attribute(Symbol("data-state"));
    return data_state != nullptr && *data_state == "selected";
  }
  if (pseudo == open) {
    const std::string* data_state = elem->attribute(Symbol("data-state"));
    if (data_state != nullptr && *data_state == "open") {
      return true;
    }
    const std::string* aria_expanded = elem->attribute(Symbol("aria-expanded"));
    return aria_expanded != nullptr && *aria_expanded == "true";
  }
  if (pseudo == modal) {
    const std::string* aria_modal = elem->attribute(Symbol("aria-modal"));
    return aria_modal != nullptr && *aria_modal == "true";
  }
  if (pseudo == indeterminate) {
    return elem->has_state(indeterminate);
  }
  if (pseudo == focusvisible) {
    return elem->has_state(Symbol("focus-visible"));
  }
  if (pseudo == focuswithin || pseudo == focus_within) {
    return elem->has_state(Symbol("focus-within"));
  }
  if (pseudo == placeholdershown || pseudo == placeholder_shown) {
    if (const auto* input = elem->widget_as<InputWidget>()) {
      return input->text().empty() && !input->placeholder().empty();
    }
    if (const auto* textarea = elem->widget_as<TextAreaWidget>()) {
      return textarea->text().empty() && !textarea->placeholder().empty();
    }
    return false;
  }
  const auto is_required = [&]() {
    if (elem->has_state(required) || elem->has_attribute(required)) {
      return true;
    }
    const std::string* aria_required = elem->attribute(Symbol("aria-required"));
    return aria_required != nullptr && *aria_required == "true";
  };
  const auto is_invalid = [&]() {
    if (elem->has_state(invalid) || elem->has_attribute(invalid) ||
        elem->has_attribute(Symbol("data-invalid"))) {
      return true;
    }
    const std::string* aria_invalid = elem->attribute(Symbol("aria-invalid"));
    return aria_invalid != nullptr && *aria_invalid != "false";
  };
  const auto is_read_only = [&]() {
    if (elem->has_state(read_only) || elem->has_state(readonly_compact) ||
        elem->has_attribute(Symbol("readonly")) ||
        elem->has_attribute(Symbol("read-only"))) {
      return true;
    }
    const std::string* aria_readonly = elem->attribute(Symbol("aria-readonly"));
    return aria_readonly != nullptr && *aria_readonly == "true";
  };
  if (pseudo == required) {
    return is_required();
  }
  if (pseudo == optional) {
    return !is_required();
  }
  if (pseudo == invalid) {
    return is_invalid();
  }
  if (pseudo == valid) {
    return !is_invalid();
  }
  if (pseudo == readonly_compact || pseudo == read_only) {
    return is_read_only();
  }
  if (pseudo == readwrite_compact || pseudo == read_write) {
    return !is_read_only() && !matches_pseudo_class(disabled, elem);
  }
  return elem->has_state(pseudo);
}

static bool subtree_has_match(const Element* elem, const ComplexSelector& selector);

static bool matches_compound_selector(const ParsedSelector &sel,
                                      const Element *elem) {
  if (sel.id.id != 0 && sel.id != elem->element_id())
    return false;
  static const Symbol wildcard("*");
  if (sel.type.id != 0 && sel.type != wildcard && sel.type != elem->tag_name())
    return false;

  if (sel.excluded_attribute.id && elem->attribute(sel.excluded_attribute)) return false;
  if (sel.descendant && !subtree_has_match(elem, *sel.descendant)) return false;
  for (auto cls : sel.excluded_classes) if (elem->has_class(cls)) return false;
  for (const auto &cls : sel.classes) {
    if (!elem->has_class(cls))
      return false;
  }

  for (const auto& attr : sel.attributes) {
    static const Symbol focus_visible_attr("__flex_state_focus_visible");
    static const Symbol focus_within_attr("__flex_state_focus_within");
    static const Symbol selected_attr("__flex_state_selected");
    static const Symbol open_attr("__flex_state_open");
    static const Symbol modal_attr("__flex_state_modal");
    static const Symbol indeterminate_attr("__flex_state_indeterminate");
    static const Symbol placeholder_shown_attr("__flex_state_placeholder_shown");
    static const Symbol required_attr("__flex_state_required");
    static const Symbol optional_attr("__flex_state_optional");
    static const Symbol invalid_attr("__flex_state_invalid");
    static const Symbol valid_attr("__flex_state_valid");
    static const Symbol read_only_attr("__flex_state_read_only");
    static const Symbol read_write_attr("__flex_state_read_write");
    if (attr.name == focus_visible_attr) {
      const bool matched = elem->has_state(Symbol("focus-visible"));
      if (!matched) {
        return false;
      }
      if (attr.has_value && attr.value != "true") {
        return false;
      }
      continue;
    }
    if (attr.name == focus_within_attr) {
      const bool matched = elem->has_state(Symbol("focus-within"));
      if (!matched) {
        return false;
      }
      if (attr.has_value && attr.value != "true") {
        return false;
      }
      continue;
    }
    if (attr.name == selected_attr) {
      const bool matched = matches_pseudo_class(Symbol("selected"), elem);
      if (!matched) {
        return false;
      }
      if (attr.has_value && attr.value != "true") {
        return false;
      }
      continue;
    }
    if (attr.name == open_attr) {
      const bool matched = matches_pseudo_class(Symbol("open"), elem);
      if (!matched) {
        return false;
      }
      if (attr.has_value && attr.value != "true") {
        return false;
      }
      continue;
    }
    if (attr.name == modal_attr) {
      const bool matched = matches_pseudo_class(Symbol("modal"), elem);
      if (!matched) {
        return false;
      }
      if (attr.has_value && attr.value != "true") {
        return false;
      }
      continue;
    }
    if (attr.name == indeterminate_attr) {
      const bool matched = matches_pseudo_class(Symbol("indeterminate"), elem);
      if (!matched) {
        return false;
      }
      if (attr.has_value && attr.value != "true") {
        return false;
      }
      continue;
    }
    if (attr.name == placeholder_shown_attr) {
      bool matched = false;
      if (const auto* input = elem->widget_as<InputWidget>()) {
        matched = input->text().empty() && !input->placeholder().empty();
      } else if (const auto* textarea = elem->widget_as<TextAreaWidget>()) {
        matched = textarea->text().empty() && !textarea->placeholder().empty();
      }
      if (!matched) {
        return false;
      }
      if (attr.has_value && attr.value != "true") {
        return false;
      }
      continue;
    }
    if (attr.name == required_attr || attr.name == optional_attr ||
        attr.name == invalid_attr || attr.name == valid_attr ||
        attr.name == read_only_attr || attr.name == read_write_attr) {
      Symbol pseudo("required");
      if (attr.name == optional_attr) pseudo = Symbol("optional");
      else if (attr.name == invalid_attr) pseudo = Symbol("invalid");
      else if (attr.name == valid_attr) pseudo = Symbol("valid");
      else if (attr.name == read_only_attr) pseudo = Symbol("read-only");
      else if (attr.name == read_write_attr) pseudo = Symbol("read-write");

      const bool matched = matches_pseudo_class(pseudo, elem);
      if (!matched) {
        return false;
      }
      if (attr.has_value && attr.value != "true") {
        return false;
      }
      continue;
    }
    const std::string* value = elem->attribute(attr.name);
    if (!value) {
      return false;
    }
    if (attr.has_value && *value != attr.value) {
      return false;
    }
  }

  for (const auto& pseudo : sel.pseudo_classes) {
    if (!matches_pseudo_class(pseudo, elem)) {
      return false;
    }
  }
  for (const auto& pseudo : sel.pseudo_functions) {
    if (!matches_parameterized_pseudo_class(pseudo, elem)) {
      return false;
    }
  }

  for (const auto& group : sel.is_groups) {
    bool matched = false;
    for (const auto& option : group) {
      if (matches_selector(parse_complex_selector(option), elem)) {
        matched = true;
        break;
      }
    }
    if (!matched) {
      return false;
    }
  }

  for (const auto& group : sel.where_groups) {
    bool matched = false;
    for (const auto& option : group) {
      if (matches_selector(parse_complex_selector(option), elem)) {
        matched = true;
        break;
      }
    }
    if (!matched) {
      return false;
    }
  }

  for (const auto& group : sel.has_groups) {
    bool matched = false;
    for (const auto& option : group) {
      if (matches_relative_has_selector(option, elem)) {
        matched = true;
        break;
      }
    }
    if (!matched) {
      return false;
    }
  }

  for (const auto& group : sel.not_groups) {
    for (const auto& option : group) {
      if (matches_selector(parse_complex_selector(option), elem)) {
        return false;
      }
    }
  }

  return true;
}

static const Element* previous_element_sibling(const Element* elem) {
  const Element* parent = elem ? elem->parent_elem() : nullptr;
  if (!parent) {
    return nullptr;
  }

  for (size_t i = 0; i < parent->child_count(); ++i) {
    if (parent->child_at(i) == elem) {
      return i > 0 ? parent->child_at(i - 1) : nullptr;
    }
  }
  return nullptr;
}

static const Element* next_element_sibling(const Element* elem) {
  const Element* parent = elem ? elem->parent_elem() : nullptr;
  if (!parent) {
    return nullptr;
  }

  for (size_t i = 0; i < parent->child_count(); ++i) {
    if (parent->child_at(i) == elem) {
      return i + 1 < parent->child_count() ? parent->child_at(i + 1) : nullptr;
    }
  }
  return nullptr;
}

static bool subtree_has_match(const Element* elem, const ComplexSelector& selector) {
  if (!elem) {
    return false;
  }

  for (size_t i = 0; i < elem->child_count(); ++i) {
    const auto* child = elem->child_at(i);
    if (!child) {
      continue;
    }
    if (matches_selector(selector, child) || subtree_has_match(child, selector)) {
      return true;
    }
  }

  return false;
}

static bool matches_relative_has_selector(const std::string& selector,
                                          const Element* elem) {
  const std::string trimmed = trim_copy(selector);
  if (trimmed.empty() || !elem) {
    return false;
  }

  const char first = trimmed.front();
  if (first == '>') {
    const auto child_selector =
        parse_complex_selector(trim_copy(trimmed.substr(1)));
    for (size_t i = 0; i < elem->child_count(); ++i) {
      const auto* child = elem->child_at(i);
      if (child && matches_selector(child_selector, child)) {
        return true;
      }
    }
    return false;
  }

  if (first == '+') {
    const auto sibling_selector =
        parse_complex_selector(trim_copy(trimmed.substr(1)));
    return matches_selector(sibling_selector, next_element_sibling(elem));
  }

  if (first == '~') {
    const auto sibling_selector =
        parse_complex_selector(trim_copy(trimmed.substr(1)));
    for (auto* sibling = next_element_sibling(elem); sibling;
         sibling = next_element_sibling(sibling)) {
      if (matches_selector(sibling_selector, sibling)) {
        return true;
      }
    }
    return false;
  }

  return subtree_has_match(elem, parse_complex_selector(trimmed));
}

static bool matches_selector_step(const ComplexSelector& sel, size_t step_index,
                                  const Element* elem) {
  if (!elem || step_index >= sel.steps.size()) {
    return false;
  }
  if (!matches_compound_selector(sel.steps[step_index].selector, elem)) {
    return false;
  }
  if (step_index == 0) {
    return true;
  }

  switch (sel.steps[step_index].combinator_to_left) {
  case SelectorCombinator::Child:
    return matches_selector_step(sel, step_index - 1, elem->parent_elem());
  case SelectorCombinator::Descendant:
    for (auto* parent = elem->parent_elem(); parent; parent = parent->parent_elem()) {
      if (matches_selector_step(sel, step_index - 1, parent)) {
        return true;
      }
    }
    return false;
  case SelectorCombinator::AdjacentSibling:
    return matches_selector_step(sel, step_index - 1, previous_element_sibling(elem));
  case SelectorCombinator::GeneralSibling:
    for (auto* sibling = previous_element_sibling(elem); sibling;
         sibling = previous_element_sibling(sibling)) {
      if (matches_selector_step(sel, step_index - 1, sibling)) {
        return true;
      }
    }
    return false;
  case SelectorCombinator::None:
  default:
    return false;
  }
}

bool matches_selector(const ComplexSelector& sel, const Element* elem) {
  if (sel.steps.empty()) {
    return false;
  }
  return matches_selector_step(sel, sel.steps.size() - 1, elem);
}

bool rule_matches_media_conditions(const CSSRule& rule,
                                          const Element* elem) {
  if (rule.media_conditions.empty()) {
    return true;
  }

  const Box* box = elem ? elem->owner_box_ : nullptr;
  if (!box) {
    return false;
  }

  const float viewport_width = box->viewport_width();
  const float viewport_height = box->viewport_height();
  const MediaEnvironment& media_environment = box->media_environment();
  for (const auto& media_list : rule.media_conditions) {
    if (!media_query_list_matches(media_list, viewport_width,
                                  viewport_height, media_environment)) {
      return false;
    }
  }

  return true;
}

bool rule_matches_container_conditions(
    const CSSRule& rule, const Element* elem,
    const std::unordered_map<const Element*, ContainerRegistration>&
        container_registrations) {
  if (rule.container_conditions.empty()) {
    return true;
  }

  for (const auto& container_list : rule.container_conditions) {
    if (!container_query_list_matches(container_list, elem,
                                      container_registrations)) {
      return false;
    }
  }

  return true;
}

uint32_t calculate_specificity(const ParsedSelector &sel) {
  uint32_t spec = 0;
  if (sel.id.id != 0)
    spec += 100;
  spec += static_cast<uint32_t>(sel.classes.size() + sel.excluded_classes.size()) * 10;
  spec += static_cast<uint32_t>(sel.attributes.size()) * 10;
  if (sel.excluded_attribute.id) spec += 10;
  if (sel.descendant) spec += calculate_specificity(*sel.descendant);
  spec += static_cast<uint32_t>(sel.pseudo_classes.size()) * 10;
  spec += static_cast<uint32_t>(sel.pseudo_functions.size()) * 10;
  for (const auto& group : sel.is_groups) {
    uint32_t group_spec = 0;
    for (const auto& option : group) {
      group_spec = std::max(group_spec,
                            calculate_specificity(parse_complex_selector(option)));
    }
    spec += group_spec;
  }
  for (const auto& group : sel.has_groups) {
    uint32_t group_spec = 0;
    for (const auto& option : group) {
      group_spec = std::max(group_spec,
                            calculate_specificity(parse_complex_selector(option)));
    }
    spec += group_spec;
  }
  for (const auto& group : sel.not_groups) {
    uint32_t group_spec = 0;
    for (const auto& option : group) {
      group_spec = std::max(group_spec,
                            calculate_specificity(parse_complex_selector(option)));
    }
    spec += group_spec;
  }
  static const Symbol wildcard("*");
  if (sel.type.id != 0 && sel.type != wildcard)
    spec += 1;
  return spec;
}

uint32_t calculate_specificity(const ComplexSelector& sel) {
  uint32_t spec = 0;
  for (const auto& step : sel.steps) {
    spec += calculate_specificity(step.selector);
  }
  return spec;
}

void collect_selector_pseudo_classes(
    const ComplexSelector& sel,
    std::unordered_set<Symbol, SymbolHash>& out);

void collect_selector_pseudo_classes(
    const ParsedSelector& sel,
    std::unordered_set<Symbol, SymbolHash>& out) {
  for (const auto& pseudo : sel.pseudo_classes) {
    out.insert(pseudo);
  }
  for (const auto& attr : sel.attributes) {
    static const std::pair<Symbol, Symbol> state_attrs[] = {
        {Symbol("__flex_state_focus_visible"), Symbol("focus-visible")},
        {Symbol("__flex_state_focus_within"), Symbol("focus-within")},
        {Symbol("__flex_state_selected"), Symbol("selected")},
        {Symbol("__flex_state_open"), Symbol("open")},
        {Symbol("__flex_state_modal"), Symbol("modal")},
        {Symbol("__flex_state_indeterminate"), Symbol("indeterminate")},
        {Symbol("__flex_state_placeholder_shown"), Symbol("placeholder-shown")},
        {Symbol("__flex_state_required"), Symbol("required")},
        {Symbol("__flex_state_optional"), Symbol("optional")},
        {Symbol("__flex_state_invalid"), Symbol("invalid")},
        {Symbol("__flex_state_valid"), Symbol("valid")},
        {Symbol("__flex_state_read_only"), Symbol("read-only")},
        {Symbol("__flex_state_read_write"), Symbol("read-write")},
    };
    for (const auto& [attr_name, pseudo] : state_attrs) {
      if (attr.name == attr_name) {
        out.insert(pseudo);
        break;
      }
    }
  }

  if (sel.descendant) collect_selector_pseudo_classes(*sel.descendant, out);
  const auto collect_group =
      [&](const std::vector<std::vector<std::string>>& groups) {
        for (const auto& group : groups) {
          for (const auto& option : group) {
            collect_selector_pseudo_classes(parse_complex_selector(option), out);
          }
        }
      };

  collect_group(sel.is_groups);
  collect_group(sel.has_groups);
  collect_group(sel.where_groups);
  collect_group(sel.not_groups);
}

void collect_selector_pseudo_classes(
    const ComplexSelector& sel,
    std::unordered_set<Symbol, SymbolHash>& out) {
  for (const auto& step : sel.steps) {
    collect_selector_pseudo_classes(step.selector, out);
  }
}

void collect_selector_text_pseudo_classes(
    const std::string& selector,
    std::unordered_set<Symbol, SymbolHash>& out) {
  static const char* names[] = {
      "hover", "active", "focus", "focus-visible", "focus-within",
      "disabled", "checked", "selected", "open", "modal", "indeterminate",
      "placeholder-shown", "required", "optional", "invalid", "valid",
      "read-only", "read-write", "readonly", "readwrite"};

  for (const char* name : names) {
    const std::string token = std::string(":") + name;
    if (selector.find(token) != std::string::npos) {
      out.insert(Symbol(name));
    }
  }
}


} // namespace style_detail
} // namespace gUIkits
