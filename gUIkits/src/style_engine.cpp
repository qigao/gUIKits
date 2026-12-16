/*
 * gUIkits - StyleEngine stylesheet lifecycle, Lexbor frontend, and cascade
 */

#include "style_engine_internal.h"

#include <gUIkits/box.h>
#include <gUIkits/detail/css_length.h>
#include <gUIkits/detail/css_semantic_value.h>
#include <gUIkits/detail/css_typed_value.h>
#include <gUIkits/detail/tailwind_style_apply.h>
#include <gUIkits/transition.h>
#include <graphics/cmeta_types.h>
#include <lexbor/css/css.h>
#include <lexbor/css/rule.h>
#include <lexbor/css/selectors/selectors.h>
#include <lexbor/css/stylesheet.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

namespace gUIkits {

using namespace style_detail;

class LexborCSSParser {
public:
  LexborCSSParser() {
    parser_ = lxb_css_parser_create();
    if (!parser_)
      throw std::runtime_error("Failed to create lexbor");
    if (lxb_css_parser_init(parser_, nullptr) != LXB_STATUS_OK) {
      lxb_css_parser_destroy(parser_, true);
      throw std::runtime_error("Failed to init lexbor");
    }
  }
  ~LexborCSSParser() {
    if (parser_)
      lxb_css_parser_destroy(parser_, true);
  }
  LexborCSSParser(const LexborCSSParser &) = delete;
  LexborCSSParser &operator=(const LexborCSSParser &) = delete;
  lxb_css_stylesheet_t *parse(const char *css, size_t len) {
    auto *sheet = lxb_css_stylesheet_create(nullptr);
    if (!sheet)
      throw std::runtime_error("Failed to create CSS stylesheet");
    const auto status =
        lxb_css_stylesheet_parse(sheet, parser_,
                                 reinterpret_cast<const lxb_char_t *>(css), len);
    if (status != LXB_STATUS_OK) {
      lxb_css_stylesheet_destroy(sheet, true);
      throw std::runtime_error("Failed to parse CSS");
    }
    return sheet;
  }
  lxb_css_log_t* log() const { return lxb_css_parser_log(parser_); }

private:
  lxb_css_parser_t *parser_ = nullptr;
};


static bool serialize_rule_to_string(const lxb_css_rule_t* rule,
                                     std::string& out) {
  if (!rule) {
    return false;
  }

  lexbor_str_t str = {0};
  const auto status = lxb_css_rule_serialize(
      rule,
      [](const lxb_char_t* data, size_t len, void* ctx) -> lxb_status_t {
        auto* s = static_cast<lexbor_str_t*>(ctx);
        const size_t current = s->length ? s->length : 0;
        const size_t new_len = current + len;
        auto* new_data =
            static_cast<lxb_char_t*>(realloc(s->data, new_len + 1));
        if (!new_data) {
          return LXB_STATUS_ERROR_MEMORY_ALLOCATION;
        }
        memcpy(new_data + current, data, len);
        new_data[new_len] = 0;
        s->data = new_data;
        s->length = new_len;
        return LXB_STATUS_OK;
      },
      &str);
  if (status != LXB_STATUS_OK || !str.data) {
    if (str.data) {
      free(str.data);
    }
    return false;
  }

  out.assign(reinterpret_cast<char*>(str.data), str.length);
  free(str.data);
  return true;
}

static bool extract_media_prelude_and_block(const lxb_css_rule_at_t* at_rule,
                                            const std::string& source_css,
                                            std::string& prelude,
                                            std::string& block) {
  std::string serialized;
  (void) source_css;
  if (!serialize_rule_to_string(&at_rule->rule, serialized)) {
    return false;
  }

  const std::string lowered = to_lower_copy(serialized);
  const size_t media_pos = lowered.find("@media");
  if (media_pos == std::string::npos) {
    return false;
  }

  const size_t brace_pos = serialized.find('{', media_pos + 6);
  if (brace_pos == std::string::npos) {
    return false;
  }

  prelude = trim_copy(serialized.substr(media_pos + 6, brace_pos - (media_pos + 6)));

  int brace_depth = 1;
  const size_t block_start = brace_pos + 1;
  size_t i = block_start;
  for (; i < serialized.size(); ++i) {
    if (serialized[i] == '{') {
      ++brace_depth;
    } else if (serialized[i] == '}') {
      --brace_depth;
      if (brace_depth == 0) {
        break;
      }
    }
  }

  if (brace_depth != 0 || i <= block_start) {
    return false;
  }

  block = serialized.substr(block_start, i - block_start);
  return true;
}


class StyleEngine::Impl {
public:
  void parse_css(const std::string &css) {
    stylesheets_.clear();
    const StylesheetId id = next_stylesheet_id_++;
    stylesheets_.push_back({id, css, "<inline>"});
    rebuild_stylesheets();
  }

  void append_css(const std::string& css) {
    const StylesheetId id = next_stylesheet_id_++;
    stylesheets_.push_back({id, css, "<inline>"});
    const std::string normalized_css = normalize_css_for_parser(css);
    parse_css_fragment(normalized_css, {});
  }

  CssLoadResult load_stylesheet(const std::string& css,
                                const CssLoadOptions& options) {
    const StylesheetId id = next_stylesheet_id_++;
    CssLoadResult result;
    result.stylesheet_id = id;
    stylesheets_.push_back({id, css, options.source});
    collect_diagnostics_for_ = id;
    active_diagnostics_ = &result.diagnostics;
    try {
      rebuild_stylesheets();
    } catch (const std::exception& error) {
      active_source_css_ = nullptr;
      add_diagnostic(CssDiagnosticSeverity::Error, {}, {}, {}, error.what());
    }
    active_diagnostics_ = nullptr;
    collect_diagnostics_for_ = 0;

    if ((options.strict && !result.diagnostics.empty()) ||
        result.has_errors()) {
      stylesheets_.pop_back();
      rebuild_stylesheets();
      return result;
    }
    result.applied = true;
    return result;
  }

  CssLoadResult replace_stylesheet(StylesheetId stylesheet_id,
                                   const std::string& css,
                                   const CssLoadOptions& options) {
    CssLoadResult result;
    result.stylesheet_id = stylesheet_id;
    auto it = std::find_if(stylesheets_.begin(), stylesheets_.end(),
                           [stylesheet_id](const StylesheetRecord& sheet) {
                             return sheet.id == stylesheet_id;
                           });
    if (it == stylesheets_.end()) {
      result.diagnostics.push_back(
          {CssDiagnosticSeverity::Error, options.source, 0, 0, {}, {}, {},
           "unknown stylesheet id"});
      return result;
    }

    const StylesheetRecord previous = *it;
    it->css = css;
    it->source = options.source;
    collect_diagnostics_for_ = stylesheet_id;
    active_diagnostics_ = &result.diagnostics;
    try {
      rebuild_stylesheets();
    } catch (const std::exception& error) {
      active_source_css_ = nullptr;
      add_diagnostic(CssDiagnosticSeverity::Error, {}, {}, {}, error.what());
    }
    active_diagnostics_ = nullptr;
    collect_diagnostics_for_ = 0;

    if ((options.strict && !result.diagnostics.empty()) ||
        result.has_errors()) {
      *it = previous;
      rebuild_stylesheets();
      return result;
    }
    result.applied = true;
    return result;
  }

  bool remove_stylesheet(StylesheetId stylesheet_id) {
    auto it = std::find_if(stylesheets_.begin(), stylesheets_.end(),
                           [stylesheet_id](const StylesheetRecord& sheet) {
                             return sheet.id == stylesheet_id;
                           });
    if (it == stylesheets_.end()) {
      return false;
    }
    stylesheets_.erase(it);
    rebuild_stylesheets();
    return true;
  }

  void apply_styles(Element *elem) {
    if (!elem || !elem->computed_style)
      return;

    current_element_ = elem;
    container_registrations_[elem] = ContainerRegistration{};

    auto [baseline_it, inserted] = baseline_styles_.emplace(elem, *elem->computed_style);
    *elem->computed_style = baseline_it->second;

    // Step 1: Inherit properties from parent
    if (elem->parent_elem() && elem->parent_elem()->computed_style) {
      auto* parent_style = elem->parent_elem()->computed_style;
      auto* style = elem->computed_style;

      // Inherit variables
      for (const auto &[name, value] : parent_style->variables) {
        if (!is_non_inherited_property_projection(name) &&
            !pseudo_element_properties_.count(name)) {
          style->variables[name] = value;
        }
      }

      // Inherit typographic properties
      style->text_color = parent_style->text_color;
      style->font_family = parent_style->font_family;
      style->font_size = parent_style->font_size;
      style->font_weight = parent_style->font_weight;
      style->font_style = parent_style->font_style;
      style->direction = parent_style->direction;
      style->text_align = parent_style->text_align;
      style->has_text_shadow = parent_style->has_text_shadow;
      style->text_shadow = parent_style->text_shadow;
      style->text_shadows = parent_style->text_shadows;
      style->visibility = parent_style->visibility;
    }

    struct MatchedDeclaration {
      uint32_t specificity = 0;
      const CSSDeclaration* declaration = nullptr;
    };

    // The cascade is declaration-based because !important can differ inside a rule.
    std::vector<MatchedDeclaration> matched_declarations;
    for (const auto &rule : rules_) {
      if (rule_matches_media_conditions(rule, elem) &&
          rule_matches_container_conditions(rule, elem, container_registrations_) &&
          matches_selector(rule.selector, elem)) {
        for (const auto& declaration : rule.properties) {
          matched_declarations.push_back({rule.specificity, &declaration});
        }
      }
    }
    std::stable_sort(
        matched_declarations.begin(), matched_declarations.end(),
        [](const MatchedDeclaration& lhs, const MatchedDeclaration& rhs) {
          if (lhs.declaration->important != rhs.declaration->important) {
            return !lhs.declaration->important;
          }
          if (lhs.specificity != rhs.specificity) {
            return lhs.specificity < rhs.specificity;
          }
          return lhs.declaration->source_order < rhs.declaration->source_order;
        });

    // Step 3: Pass 1 - Apply CSS Variables (--*)
    for (const auto& matched : matched_declarations) {
      const auto& declaration = *matched.declaration;
      if (declaration.property.size() > 2 && declaration.property[0] == '-' &&
          declaration.property[1] == '-') {
        apply_property(declaration.property, declaration.value,
                       elem->computed_style);
      }
    }

    // Element custom properties are the inline declaration layer consumed by
    // C++ bindings and designers. They remain separate from ComputedStyle so
    // recomputing the cascade cannot discard their source values.
    for (const auto& [name, value] : elem->custom_properties()) {
      elem->computed_style->variables[name] = value;
    }

    // Pass 1b: direction must be stable before logical properties map to
    // physical sides, regardless of declaration order.
    for (const auto& matched : matched_declarations) {
      const auto& declaration = *matched.declaration;
      if (declaration.property == "direction") {
        apply_property(declaration.property, declaration.value,
                       elem->computed_style);
      }
    }

    // Pass 2a: Resolve final text color before properties that consume currentColor.
    for (const auto& matched : matched_declarations) {
      const auto& declaration = *matched.declaration;
      if (declaration.property == "color") {
        apply_property(declaration.property, declaration.value,
                       elem->computed_style);
      }
    }

    // Pass 2b: Apply other properties after currentColor has a stable source.
    for (const auto& matched : matched_declarations) {
      const auto& declaration = *matched.declaration;
      const auto& prop = declaration.property;
      if (!(prop.size() > 2 && prop[0] == '-' && prop[1] == '-') &&
          prop != "color" && prop != "direction") {
        if (!apply_compiled_declaration(declaration, elem->computed_style)) {
          apply_property(prop, declaration.value, elem->computed_style);
        }
      }
    }

    // The explicitly admitted native image paint program is immutable and
    // evaluated from this style baseline, never from the last hover result.
    // Runtime typed controller/binding overrides retain the last precedence.
    if (const auto* native = elem->native_paint_program()) {
      tailwind::NativeState state;
      state.hover = elem->is_hover();
      state.hover_capable = elem->owner_box_ &&
                            elem->owner_box_->media_environment().hover_available;
      auto applied = tailwind::apply_native_style(*native, *elem->computed_style, state);
      if (!applied) {
        throw std::runtime_error("admitted native-paint evaluation failed: " +
                                 applied.diagnostic.message);
      }
      *elem->computed_style = std::move(*applied.style);
    }

    // Binding/controller overrides are already typed and descriptor-validated.
    // Apply them after the CSS cascade so recomputation cannot discard them.
    for (const auto& [property_id, value] :
         elem->registered_style_numbers()) {
      if (const auto* property =
              detail::style_property_descriptor(property_id)) {
        (void)detail::style_property_write(
            *property, *elem->computed_style, &cmeta_type_float, &value);
      }
    }

    for (const auto& [property_id, value] : elem->registered_style_colors()) {
      if (const auto* property = detail::style_property_descriptor(property_id)) {
        (void)detail::style_property_write(
            *property, *elem->computed_style, &stun::graphics::cmeta_type_color, &value);
      }
    }

    // Composite controls paint their visible control surface through stable
    // child parts. Project author-facing host box properties into inherited
    // internal tokens so normal CSS remains useful without overriding a
    // directly styled part or a legacy widget variable.
    const std::string* role = elem->attribute("role");
    if (role && (*role == "checkbox" || *role == "switch")) {
      bool has_background = false;
      bool has_border_color = false;
      bool has_border_width = false;
      bool has_border_radius = false;
      for (const auto& matched : matched_declarations) {
        const auto& prop = matched.declaration->property;
        has_background = has_background || prop == "background" ||
                         prop == "background-color";
        has_border_color = has_border_color || prop == "border" ||
                           prop == "border-color" ||
                           prop == "border-top-color" ||
                           prop == "border-right-color" ||
                           prop == "border-bottom-color" ||
                           prop == "border-left-color";
        has_border_width = has_border_width || prop == "border" ||
                           prop == "border-width" ||
                           prop == "border-top-width" ||
                           prop == "border-right-width" ||
                           prop == "border-bottom-width" ||
                           prop == "border-left-width";
        has_border_radius = has_border_radius || prop == "border-radius" ||
                            prop == "border-top-left-radius" ||
                            prop == "border-top-right-radius" ||
                            prop == "border-bottom-right-radius" ||
                            prop == "border-bottom-left-radius";
      }
      auto* style = elem->computed_style;
      if (has_background) {
        style->variables[Symbol("--host-control-background")] =
            color_to_css_variable_value(style->background_color);
      }
      if (has_border_color) {
        style->variables[Symbol("--host-control-border-color")] =
            color_to_css_variable_value(style->border_color);
      }
      if (has_border_width) {
        style->variables[Symbol("--host-control-border-width")] =
            std::to_string(*std::max_element(std::begin(style->border_width),
                                             std::end(style->border_width))) +
            "px";
      }
      if (has_border_radius) {
        style->variables[Symbol("--host-control-border-radius")] =
            std::to_string(style->border_radius[0]) + "px";
      }
    }

    current_element_ = nullptr;
  }

  void clear() {
    stylesheets_.clear();
    rules_.clear();
    pseudo_dependencies_.clear();
    pseudo_element_properties_.clear();
    keyframes_.clear();
    container_registrations_.clear();
  }

  void clear_baseline_styles() {
    baseline_styles_.clear();
  }

  void forget_element(const Element* element) noexcept {
    if (!element) return;
    baseline_styles_.erase(element);
    container_registrations_.erase(element);
    if (current_element_ == element) current_element_ = nullptr;
  }

  size_t tracked_element_count() const noexcept {
    return baseline_styles_.size();
  }

  const CompiledAnimationProgram* keyframes(const std::string& name) const {
    auto it = keyframes_.find(name);
    return it != keyframes_.end() ? &it->second : nullptr;
  }

  bool uses_pseudo_class(Symbol pseudo) const {
    return pseudo_dependencies_.count(pseudo) > 0;
  }

  bool matches(const Element* elem, const std::string& selector) const {
    if (!elem) {
      return false;
    }
    const std::string trimmed = trim_copy(selector);
    if (trimmed.empty()) {
      return false;
    }
    for (const auto& item : split_selector_list(trimmed)) {
      const std::string candidate = trim_copy(item);
      if (!candidate.empty() &&
          matches_selector(parse_complex_selector(candidate), elem)) {
        return true;
      }
    }
    return false;
  }

private:
  struct StylesheetRecord {
    StylesheetId id = 0;
    std::string css;
    std::string source;
  };

  std::vector<StylesheetRecord> stylesheets_;
  std::vector<CSSRule> rules_;
  std::unordered_set<Symbol, SymbolHash> pseudo_dependencies_;
  std::unordered_set<Symbol, SymbolHash> pseudo_element_properties_;
  std::unordered_map<std::string, CompiledAnimationProgram> keyframes_;
  std::unordered_map<const Element *, ComputedStyle> baseline_styles_;
  std::unordered_map<const Element*, ContainerRegistration> container_registrations_;
  const Element* current_element_ = nullptr;
  uint64_t next_declaration_order_ = 0;
  StylesheetId next_stylesheet_id_ = 1;
  StylesheetId active_stylesheet_id_ = 0;
  StylesheetId collect_diagnostics_for_ = 0;
  std::string active_source_ = "<inline>";
  const std::string* active_source_css_ = nullptr;
  std::vector<CssDiagnostic>* active_diagnostics_ = nullptr;

  void rebuild_stylesheets() {
    rules_.clear();
    keyframes_.clear();
    pseudo_dependencies_.clear();
    pseudo_element_properties_.clear();
    container_registrations_.clear();
    next_declaration_order_ = 0;
    for (const auto& sheet : stylesheets_) {
      active_stylesheet_id_ = sheet.id;
      active_source_ = sheet.source.empty() ? "<inline>" : sheet.source;
      const std::string normalized_css = normalize_css_for_parser(sheet.css);
      active_source_css_ = &normalized_css;
      parse_css_fragment(normalized_css, {});
      active_source_css_ = nullptr;
    }
    active_stylesheet_id_ = 0;
  }

  std::pair<size_t, size_t> source_position(const lxb_char_t* position) const {
    if (!active_source_css_ || !position || active_source_css_->empty()) {
      return {0, 0};
    }
    const auto* begin = reinterpret_cast<const lxb_char_t*>(active_source_css_->data());
    const auto* end = begin + active_source_css_->size();
    if (position < begin || position > end) {
      return {0, 0};
    }
    const size_t offset = static_cast<size_t>(position - begin);
    size_t line = 1;
    size_t column = 1;
    for (size_t i = 0; i < offset; ++i) {
      if ((*active_source_css_)[i] == '\n') {
        ++line;
        column = 1;
      } else {
        ++column;
      }
    }
    return {line, column};
  }

  void add_diagnostic(CssDiagnosticSeverity severity,
                      const std::string& selector,
                      const std::string& property,
                      const std::string& value,
                      const std::string& message,
                      const lxb_char_t* position = nullptr) {
    if (!active_diagnostics_ || active_stylesheet_id_ != collect_diagnostics_for_) {
      return;
    }
    const auto [line, column] = source_position(position);
    active_diagnostics_->push_back({severity, active_source_, line, column,
                                    selector, property, value, message});
  }

  static bool starts_with_at_rule_keyword(const std::string& css, size_t pos,
                                          const std::string& keyword) {
    if (pos + keyword.size() > css.size()) {
      return false;
    }
    for (size_t i = 0; i < keyword.size(); ++i) {
      if (std::tolower(static_cast<unsigned char>(css[pos + i])) !=
          std::tolower(static_cast<unsigned char>(keyword[i]))) {
        return false;
      }
    }
    return true;
  }

  static bool starts_with_media_at_rule(const std::string& css, size_t pos) {
    return starts_with_at_rule_keyword(css, pos, "@media");
  }

  static bool starts_with_container_at_rule(const std::string& css, size_t pos) {
    return starts_with_at_rule_keyword(css, pos, "@container");
  }

  static bool starts_with_supports_at_rule(const std::string& css, size_t pos) {
    return starts_with_at_rule_keyword(css, pos, "@supports");
  }

  static bool starts_with_keyframes_at_rule(const std::string& css, size_t pos) {
    return starts_with_at_rule_keyword(css, pos, "@keyframes") ||
           starts_with_at_rule_keyword(css, pos, "@-webkit-keyframes");
  }

  static bool has_outer_parentheses(const std::string& expr) {
    if (expr.size() < 2 || expr.front() != '(' || expr.back() != ')') {
      return false;
    }
    int depth = 0;
    for (size_t i = 0; i < expr.size(); ++i) {
      if (expr[i] == '(') {
        ++depth;
      } else if (expr[i] == ')') {
        --depth;
        if (depth == 0 && i + 1 < expr.size()) {
          return false;
        }
      }
      if (depth < 0) {
        return false;
      }
    }
    return depth == 0;
  }

  static bool split_supports_expression(const std::string& expr,
                                        const std::string& op,
                                        std::vector<std::string>& parts) {
    const std::string lowered = to_lower_copy(expr);
    const std::string needle = " " + op + " ";
    std::string current;
    int paren_depth = 0;

    for (size_t i = 0; i < expr.size(); ++i) {
      const char ch = expr[i];
      if (ch == '(') {
        ++paren_depth;
      } else if (ch == ')' && paren_depth > 0) {
        --paren_depth;
      }

      if (paren_depth == 0 &&
          i + needle.size() <= lowered.size() &&
          lowered.compare(i, needle.size(), needle) == 0) {
        const std::string trimmed = trim_copy(current);
        if (trimmed.empty()) {
          return false;
        }
        parts.push_back(trimmed);
        current.clear();
        i += needle.size() - 1;
        continue;
      }

      current.push_back(ch);
    }

    const std::string tail = trim_copy(current);
    if (tail.empty()) {
      return false;
    }
    parts.push_back(tail);
    return parts.size() > 1;
  }

  static bool supports_property_name(std::string property) {
    property = to_lower_copy(trim_copy(property));
    if (property.empty()) {
      return false;
    }
    if (property.rfind("--", 0) == 0) {
      return true;
    }
    if (property == "-webkit-backdrop-filter") {
      property = "backdrop-filter";
    } else if (property == "-webkit-appearance") {
      property = "appearance";
    }

    static const std::unordered_set<std::string> supported = {
        "width",        "height",        "inline-size",     "block-size",
        "aspect-ratio", "min-width",     "max-width",       "min-height",
        "max-height",   "min-inline-size","max-inline-size", "min-block-size",
        "max-block-size","padding",
        "padding-top",  "padding-right", "padding-bottom",  "padding-left",
        "padding-inline", "padding-inline-start", "padding-inline-end",
        "padding-block", "padding-block-start", "padding-block-end",
        "margin",       "margin-top",    "margin-right",    "margin-bottom",
        "margin-left",  "margin-inline", "margin-inline-start",
        "margin-inline-end", "margin-block", "margin-block-start",
        "margin-block-end", "border",        "border-top",      "border-right",
        "border-bottom","border-left",   "border-inline",   "border-inline-start",
        "border-inline-end","border-block","border-block-start","border-block-end",
        "border-style", "border-width",  "border-top-width","border-right-width",
        "border-bottom-width","border-left-width","border-top-style","border-right-style",
        "border-bottom-style","border-left-style","border-top-color","border-right-color",
        "border-bottom-color","border-left-color","border-inline-width",
        "border-inline-start-width","border-inline-end-width","border-block-width",
        "border-block-start-width","border-block-end-width","border-inline-style",
        "border-inline-start-style","border-inline-end-style","border-block-style",
        "border-block-start-style","border-block-end-style","border-inline-color",
        "border-inline-start-color","border-inline-end-color","border-block-color",
        "border-block-start-color","border-block-end-color","border-radius",
        "border-top-left-radius","border-top-right-radius",
        "border-bottom-right-radius","border-bottom-left-radius",
        "border-start-start-radius","border-start-end-radius",
        "border-end-end-radius","border-end-start-radius",
        "border-color","box-sizing",   "display",
        "position",     "inset",         "inset-x",         "inset-y",
        "inset-inline", "inset-inline-start", "inset-inline-end",
        "inset-block", "inset-block-start", "inset-block-end",
        "top",          "right",         "bottom",          "left",
        "z-index",      "flex-direction","justify-content", "align-items",
        "align-content","align-self",    "justify-items",   "justify-self",
        "place-content","place-items",   "place-self",      "gap",
        "flex-grow",    "flex-shrink",   "flex-basis",      "flex-wrap",
        "flex",         "grid-template-columns",            "grid-template-rows",
        "grid-template-areas", "grid-auto-flow","grid-auto-columns", "grid-auto-rows",
        "grid-column",  "grid-row",      "grid-area",       "row-gap",         "column-gap",
        "font-size",    "font-family",   "font-weight",     "font-style",
        "line-height",  "direction",     "unicode-bidi",    "text-align",
        "text-align-last",
        "text-decoration",
        "text-decoration-line",
        "text-decoration-color","text-decoration-style","text-decoration-thickness",
        "text-underline-offset","text-transform",
        "letter-spacing","word-spacing","text-indent","tab-size","text-shadow","font-variant-numeric","vertical-align","white-space",    "text-wrap",    "text-wrap-mode",    "text-overflow",
        "overflow-wrap","word-break",   "max-lines",    "line-clamp",
        "-webkit-line-clamp",
        "object-fit",   "object-position","caret-color",    "accent-color",
        "color",        "background-color","background-image","background-position",
        "background-position-x","background-position-y",
        "background-size","background-repeat","background-clip","background-origin",
        "background", "clip-path", "filter",
        "backdrop-filter","-webkit-backdrop-filter","cursor",      "appearance",
        "-webkit-appearance","user-select","-webkit-user-select","touch-action","color-scheme",
        "-webkit-color-scheme","opacity",
        "visibility",   "pointer-events","overflow",        "overflow-x",
        "overflow-y",   "scrollbar-width","scrollbar-color","translate",
        "scale",        "rotate",       "transform",       "transform-origin","box-shadow",
        "outline",      "outline-width", "outline-style", "outline-color",
        "outline-offset", "content",
        "ring",         "ring-width",    "ring-color",      "ring-offset",
        "ring-offset-color",
        "scroll-padding","scroll-padding-top","scroll-padding-right",
        "scroll-padding-bottom","scroll-padding-left","scroll-padding-inline",
        "scroll-padding-inline-start","scroll-padding-inline-end",
        "scroll-padding-block","scroll-padding-block-start",
        "scroll-padding-block-end","scroll-margin","scroll-margin-top",
        "scroll-margin-right","scroll-margin-bottom","scroll-margin-left",
        "scroll-margin-inline","scroll-margin-inline-start",
        "scroll-margin-inline-end","scroll-margin-block",
        "scroll-margin-block-start","scroll-margin-block-end",
        "transition",   "transition-property","transition-duration",
        "transition-delay","transition-timing-function",    "animation",
        "animation-name","animation-duration","animation-delay",
        "animation-timing-function","animation-iteration-count",
        "animation-fill-mode","animation-direction","animation-play-state",
        "container-type","container-name"};
    return supported.count(property) > 0;
  }

  static bool supports_selector_query(const std::string& query) {
    const std::string trimmed = trim_copy(query);
    if (trimmed.empty()) {
      return false;
    }
    return !parse_complex_selector(trimmed).steps.empty();
  }

  static bool evaluate_supports_condition(const std::string& raw) {
    std::string expr = trim_copy(raw);
    if (expr.empty()) {
      return false;
    }

    while (has_outer_parentheses(expr)) {
      expr = trim_copy(expr.substr(1, expr.size() - 2));
    }

    const std::string lowered = to_lower_copy(expr);
    if (lowered.rfind("not ", 0) == 0) {
      return !evaluate_supports_condition(expr.substr(4));
    }

    std::vector<std::string> parts;
    if (split_supports_expression(expr, "or", parts)) {
      for (const auto& part : parts) {
        if (evaluate_supports_condition(part)) {
          return true;
        }
      }
      return false;
    }

    parts.clear();
    if (split_supports_expression(expr, "and", parts)) {
      for (const auto& part : parts) {
        if (!evaluate_supports_condition(part)) {
          return false;
        }
      }
      return true;
    }

    const std::string atom = trim_copy(expr);
    if (atom.size() > 10 &&
        to_lower_copy(atom).rfind("selector(", 0) == 0 &&
        atom.back() == ')') {
      return supports_selector_query(atom.substr(9, atom.size() - 10));
    }

    const size_t colon = find_top_level_colon(atom);
    if (colon == std::string::npos) {
      return false;
    }
    const std::string property = trim_copy(atom.substr(0, colon));
    const std::string value = trim_copy(atom.substr(colon + 1));
    return !value.empty() && supports_property_name(property);
  }

  static bool extract_at_rule_block(const std::string& css, size_t at_pos,
                                    size_t keyword_len, std::string& prelude,
                                    std::string& block, size_t& rule_end) {
    const size_t prelude_start = at_pos + keyword_len;
    const size_t block_open = css.find('{', prelude_start);
    if (block_open == std::string::npos) {
      return false;
    }

    int block_depth = 1;
    size_t block_close = block_open + 1;
    for (; block_close < css.size(); ++block_close) {
      if (css[block_close] == '{') {
        ++block_depth;
      } else if (css[block_close] == '}') {
        --block_depth;
        if (block_depth == 0) {
          break;
        }
      }
    }
    if (block_depth != 0 || block_close >= css.size()) {
      return false;
    }

    prelude = trim_copy(css.substr(prelude_start, block_open - prelude_start));
    block = css.substr(block_open + 1, block_close - block_open - 1);
    rule_end = block_close + 1;
    return true;
  }

  static void parse_declarations_from_block(
      const std::string& block, DeclarationList& props) {
    std::string current;
    int paren_depth = 0;

    auto flush_current = [&]() {
      const std::string decl = trim_copy(current);
      current.clear();
      if (decl.empty()) {
        return;
      }

      size_t colon = std::string::npos;
      int nested_paren_depth = 0;
      for (size_t i = 0; i < decl.size(); ++i) {
        if (decl[i] == '(') {
          ++nested_paren_depth;
        } else if (decl[i] == ')' && nested_paren_depth > 0) {
          --nested_paren_depth;
        } else if (decl[i] == ':' && nested_paren_depth == 0) {
          colon = i;
          break;
        }
      }
      if (colon == std::string::npos) {
        return;
      }

      const std::string name = trim_copy(decl.substr(0, colon));
      const std::string value = trim_copy(decl.substr(colon + 1));
      if (!name.empty() && !value.empty()) {
        props.push_back({name, value, false, 0});
      }
    };

    for (char ch : block) {
      if (ch == '(') {
        ++paren_depth;
      } else if (ch == ')' && paren_depth > 0) {
        --paren_depth;
      }

      if (ch == ';' && paren_depth == 0) {
        flush_current();
        continue;
      }

      current.push_back(ch);
    }

    flush_current();
  }

  static void parse_declarations_from_block(
      const std::string& block, std::map<std::string, std::string>& props) {
    std::string current;
    int paren_depth = 0;

    auto flush_current = [&]() {
      const std::string decl = trim_copy(current);
      current.clear();
      if (decl.empty()) {
        return;
      }

      size_t colon = std::string::npos;
      int nested_paren_depth = 0;
      for (size_t i = 0; i < decl.size(); ++i) {
        if (decl[i] == '(') {
          ++nested_paren_depth;
        } else if (decl[i] == ')' && nested_paren_depth > 0) {
          --nested_paren_depth;
        } else if (decl[i] == ':' && nested_paren_depth == 0) {
          colon = i;
          break;
        }
      }
      if (colon == std::string::npos) {
        return;
      }

      const std::string name = trim_copy(decl.substr(0, colon));
      const std::string value = trim_copy(decl.substr(colon + 1));
      if (!name.empty() && !value.empty()) {
        props[name] = value;
      }
    };

    for (char ch : block) {
      if (ch == '(') {
        ++paren_depth;
      } else if (ch == ')' && paren_depth > 0) {
        --paren_depth;
      }

      if (ch == ';' && paren_depth == 0) {
        flush_current();
        continue;
      }

      current.push_back(ch);
    }

    flush_current();
  }

  static std::vector<float> parse_keyframe_offsets(
      const std::string& selector_text) {
    std::vector<float> offsets;
    for (const auto& token : split_selector_list(selector_text)) {
      const std::string lowered = to_lower_copy(trim_copy(token));
      if (lowered == "from") {
        offsets.push_back(0.0f);
      } else if (lowered == "to") {
        offsets.push_back(1.0f);
      } else if (!lowered.empty() && lowered.back() == '%') {
        offsets.push_back(std::stof(lowered.substr(0, lowered.size() - 1)) /
                          100.0f);
      }
    }
    return offsets;
  }

  void parse_keyframes_rule(const std::string& name, const std::string& block) {
    if (name.empty() || block.empty()) {
      return;
    }

    struct TrackBuilder {
      const detail::StylePropertyDesc* property = nullptr;
      std::map<float, TransitionValue> values;
    };
    std::map<detail::StylePropertyId, TrackBuilder> compiled_tracks;

    const auto descriptor = [](detail::StylePropertyId id) {
      return detail::style_property_descriptor(id);
    };
    const auto append_value = [&](float offset,
                                  const detail::StylePropertyDesc& property,
                                  const ComputedStyle& style) {
      TransitionValue value;
      if (detail::style_value_type_matches(property.type,
                                           &cmeta_type_float)) {
        float scalar = 0.0f;
        if (!detail::style_property_read(property, style, &cmeta_type_float,
                                         &scalar)) {
          return false;
        }
        value = {&cmeta_type_float, TransitionStorage{scalar}};
      } else if (detail::style_value_type_matches(
                     property.type, &stun::graphics::cmeta_type_color)) {
        Color color;
        if (!detail::style_property_read(
                property, style, &stun::graphics::cmeta_type_color, &color)) {
          return false;
        }
        value = {&stun::graphics::cmeta_type_color, TransitionStorage{color}};
      } else {
        return false;
      }

      auto& track = compiled_tracks[property.id];
      track.property = &property;
      track.values[offset] = std::move(value);
      return true;
    };
    const auto report_invalid = [&](const std::string& property,
                                    const std::string& value) {
      add_diagnostic(CssDiagnosticSeverity::Error, "@keyframes " + name,
                     property, value,
                     "invalid value for typed animation property");
    };
    const auto is_concrete_length = [](const std::string& token) {
      return detail::parse_css_context_independent_length_literal(token)
          .is_concrete();
    };
    const auto is_concrete_number = [](const std::string& token) {
      return detail::parse_css_number_literal(token).is_concrete();
    };
    const auto is_concrete_angle = [](const std::string& token) {
      return detail::parse_css_angle_literal(token).is_concrete();
    };
    const auto valid_transform = [&](const std::string& raw_value) {
      const std::string value = trim_copy(raw_value);
      if (to_lower_copy(value) == "none") {
        return true;
      }

      bool parsed_function = false;
      size_t position = 0;
      while (position < value.size()) {
        position = skip_selector_ws(value, position);
        if (position >= value.size()) {
          break;
        }
        const std::string function =
            to_lower_copy(parse_identifier_token(value, position));
        position = skip_selector_ws(value, position);
        if (function.empty() || position >= value.size() ||
            value[position] != '(') {
          return false;
        }
        const std::string inner =
            parse_balanced_token(value, position, '(', ')');
        const auto args = split_transform_arguments(inner);
        const auto all_lengths = [&] {
          return std::all_of(args.begin(), args.end(), is_concrete_length);
        };
        const auto all_numbers = [&] {
          return std::all_of(args.begin(), args.end(), is_concrete_number);
        };

        bool valid = false;
        if (function == "translate") {
          valid = args.size() >= 1 && args.size() <= 2 && all_lengths();
        } else if (function == "translate3d") {
          valid = args.size() == 3 && is_concrete_length(args[0]) &&
                  is_concrete_length(args[1]) && is_concrete_number(args[2]);
        } else if (function == "translatex" || function == "translatey") {
          valid = args.size() == 1 && is_concrete_length(args[0]);
        } else if (function == "scale") {
          valid = args.size() >= 1 && args.size() <= 2 && all_numbers();
        } else if (function == "scale3d") {
          valid = args.size() == 3 && all_numbers();
        } else if (function == "scalex" || function == "scaley") {
          valid = args.size() == 1 && is_concrete_number(args[0]);
        } else if (function == "rotate" || function == "rotatez") {
          valid = args.size() == 1 && is_concrete_angle(args[0]);
        } else if (function == "matrix") {
          valid = args.size() == 6 && is_concrete_number(args[0]) &&
                  is_concrete_number(args[1]) &&
                  is_concrete_number(args[2]) &&
                  is_concrete_number(args[3]) &&
                  is_concrete_length(args[4]) &&
                  is_concrete_length(args[5]);
        } else if (function == "skewx" || function == "skewy") {
          valid = args.size() == 1 && is_concrete_angle(args[0]);
        } else if (function == "skew") {
          valid = args.size() >= 1 && args.size() <= 2 &&
                  std::all_of(args.begin(), args.end(), is_concrete_angle);
        }
        if (!valid) {
          return false;
        }
        parsed_function = true;
      }
      return parsed_function;
    };
    const auto compile_declaration = [&](float offset,
                                         const std::string& raw_property,
                                         const std::string& raw_value) {
      const std::string property = to_lower_copy(trim_copy(raw_property));
      const std::string value = trim_copy(raw_value);
      std::vector<const detail::StylePropertyDesc*> targets;

      const auto append_target = [&](detail::StylePropertyId id) {
        const auto* target = descriptor(id);
        if (target &&
            (target->flags & detail::STYLE_PROPERTY_ANIMATABLE) != 0u) {
          targets.push_back(target);
        }
      };

      if (property == "transform") {
        append_target(detail::StylePropertyId::TransformX);
        append_target(detail::StylePropertyId::TransformY);
        append_target(detail::StylePropertyId::TransformScale);
        append_target(detail::StylePropertyId::TransformScaleX);
        append_target(detail::StylePropertyId::TransformScaleY);
        append_target(detail::StylePropertyId::TransformRotate);
      } else if (property == "box-shadow") {
        append_target(detail::StylePropertyId::BoxShadowOffsetX);
        append_target(detail::StylePropertyId::BoxShadowOffsetY);
        append_target(detail::StylePropertyId::BoxShadowBlur);
        append_target(detail::StylePropertyId::BoxShadowSpread);
        append_target(detail::StylePropertyId::BoxShadowColor);
      } else if (property == "background") {
        append_target(detail::StylePropertyId::BackgroundColor);
      } else if (const auto* exact =
                     detail::style_property_find(raw_property)) {
        switch (exact->id) {
        case detail::StylePropertyId::Opacity:
        case detail::StylePropertyId::BackgroundColor:
        case detail::StylePropertyId::TextColor:
        case detail::StylePropertyId::BorderColor:
        case detail::StylePropertyId::FontSize:
        case detail::StylePropertyId::OutlineWidth:
        case detail::StylePropertyId::OutlineOffset:
        case detail::StylePropertyId::OutlineColor:
        case detail::StylePropertyId::RingWidth:
        case detail::StylePropertyId::RingOffset:
        case detail::StylePropertyId::RingColor:
        case detail::StylePropertyId::RingOffsetColor:
          append_target(exact->id);
          break;
        default:
          break;
        }
      }

      if (targets.empty()) {
        return;
      }

      if (property == "opacity") {
        const auto literal =
            detail::compile_css_literal(targets.front(), value);
        if (!literal.has_value() ||
            !detail::style_value_type_matches(literal.type,
                                              &cmeta_type_float)) {
          report_invalid(raw_property, raw_value);
          return;
        }
      }
      if (property == "transform" && !valid_transform(value)) {
        report_invalid(raw_property, raw_value);
        return;
      }
      const bool color_target = std::all_of(
          targets.begin(), targets.end(), [](const auto* target) {
            return target && detail::style_value_type_matches(
                                 target->type, &stun::graphics::cmeta_type_color);
          });
      if (color_target && property != "box-shadow" &&
          !detail::parse_css_color_literal(value).is_concrete()) {
        report_invalid(raw_property, raw_value);
        return;
      }

      ComputedStyle parsed;
      try {
        apply_property(property, value, &parsed);
      } catch (...) {
        report_invalid(raw_property, raw_value);
        return;
      }
      if (property == "box-shadow" &&
          to_lower_copy(value) != "none" && !parsed.has_shadow) {
        report_invalid(raw_property, raw_value);
        return;
      }

      for (const auto* target : targets) {
        if (!append_value(offset, *target, parsed)) {
          report_invalid(raw_property, raw_value);
          return;
        }
      }
    };

    size_t segment_start = 0;
    size_t i = 0;
    int brace_depth = 0;

    while (i < block.size()) {
      if (block[i] == '{') {
        if (brace_depth == 0) {
          const std::string selector_text =
              trim_copy(block.substr(segment_start, i - segment_start));
          int inner_depth = 1;
          const size_t content_start = i + 1;
          size_t block_close = content_start;
          for (; block_close < block.size(); ++block_close) {
            if (block[block_close] == '{') {
              ++inner_depth;
            } else if (block[block_close] == '}') {
              --inner_depth;
              if (inner_depth == 0) {
                break;
              }
            }
          }
          if (inner_depth != 0 || block_close >= block.size()) {
            break;
          }

          std::map<std::string, std::string> props;
          parse_declarations_from_block(
              block.substr(content_start, block_close - content_start), props);
          if (!props.empty()) {
            for (float offset : parse_keyframe_offsets(selector_text)) {
              for (const auto& [property, value] : props) {
                compile_declaration(offset, property, value);
              }
            }
          }

          i = block_close + 1;
          segment_start = i;
          continue;
        }
        ++brace_depth;
      } else if (block[i] == '}' && brace_depth > 0) {
        --brace_depth;
      }
      ++i;
    }

    if (compiled_tracks.empty()) {
      return;
    }

    CompiledAnimationProgram program;
    program.tracks.reserve(compiled_tracks.size());
    for (auto& [property_id, builder] : compiled_tracks) {
      (void)property_id;
      CompiledAnimationTrack track;
      track.property = builder.property;
      track.keyframes.reserve(builder.values.size());
      for (auto& [offset, value] : builder.values) {
        track.keyframes.push_back({offset, std::move(value)});
      }
      program.tracks.push_back(std::move(track));
    }
    keyframes_[name] = std::move(program);
  }

  void parse_plain_css_fragment(
      const std::string& css,
      const std::vector<MediaQueryList>& media_conditions,
      const std::vector<ContainerQueryList>& container_conditions) {
    if (trim_copy(css).empty()) {
      return;
    }

    LexborCSSParser parser;
    auto* sheet = parser.parse(css.c_str(), css.size());
    extract_rules(sheet, media_conditions, container_conditions, css);
    if (auto* log = parser.log()) {
      for (size_t i = 0; i < lxb_css_log_length(log); ++i) {
        auto* message = static_cast<lxb_css_log_message_t*>(
            lexbor_array_obj_get(&log->messages, i));
        if (!message || !message->text.data) {
          continue;
        }
        const CssDiagnosticSeverity severity =
            message->type == LXB_CSS_LOG_ERROR ||
                    message->type == LXB_CSS_LOG_SYNTAX_ERROR
                ? CssDiagnosticSeverity::Error
                : CssDiagnosticSeverity::Warning;
        add_diagnostic(
            severity, {}, {}, {},
            std::string(reinterpret_cast<const char*>(message->text.data),
                        message->text.length));
      }
    }
    lxb_css_stylesheet_destroy(sheet, true);
  }

  void parse_css_fragment(const std::string& css,
                          const std::vector<MediaQueryList>& media_conditions,
                          const std::vector<ContainerQueryList>&
                              container_conditions = {}) {
    size_t segment_start = 0;
    size_t i = 0;
    int brace_depth = 0;

    while (i < css.size()) {
      const char ch = css[i];
      if (ch == '{') {
        ++brace_depth;
        ++i;
        continue;
      }
      if (ch == '}') {
        if (brace_depth > 0) {
          --brace_depth;
        }
        ++i;
        continue;
      }

      if (brace_depth == 0 && starts_with_media_at_rule(css, i)) {
        parse_plain_css_fragment(css.substr(segment_start, i - segment_start),
                                 media_conditions, container_conditions);

        std::string prelude;
        std::string block;
        size_t rule_end = i;
        if (!extract_at_rule_block(css, i, 6, prelude, block, rule_end)) {
          break;
        }
        MediaQueryList media_list = parse_media_query_list(prelude);
        if (!media_list.queries.empty()) {
          std::vector<MediaQueryList> nested_media_conditions =
              media_conditions;
          nested_media_conditions.push_back(std::move(media_list));
          parse_css_fragment(block, nested_media_conditions, container_conditions);
        }

        i = rule_end;
        segment_start = i;
        continue;
      }

      if (brace_depth == 0 && starts_with_container_at_rule(css, i)) {
        parse_plain_css_fragment(css.substr(segment_start, i - segment_start),
                                 media_conditions, container_conditions);

        std::string prelude;
        std::string block;
        size_t rule_end = i;
        if (!extract_at_rule_block(css, i, 10, prelude, block, rule_end)) {
          break;
        }
        ContainerQueryList container_list = parse_container_query_list(prelude);
        if (!container_list.queries.empty()) {
          std::vector<ContainerQueryList> nested_container_conditions =
              container_conditions;
          nested_container_conditions.push_back(std::move(container_list));
          parse_css_fragment(block, media_conditions, nested_container_conditions);
        }

        i = rule_end;
        segment_start = i;
        continue;
      }

      if (brace_depth == 0 && starts_with_supports_at_rule(css, i)) {
        parse_plain_css_fragment(css.substr(segment_start, i - segment_start),
                                 media_conditions, container_conditions);

        std::string prelude;
        std::string block;
        size_t rule_end = i;
        if (!extract_at_rule_block(css, i, 9, prelude, block, rule_end)) {
          break;
        }
        if (evaluate_supports_condition(prelude)) {
          parse_css_fragment(block, media_conditions, container_conditions);
        }

        i = rule_end;
        segment_start = i;
        continue;
      }

      if (brace_depth == 0 && starts_with_keyframes_at_rule(css, i)) {
        parse_plain_css_fragment(css.substr(segment_start, i - segment_start),
                                 media_conditions, container_conditions);

        const size_t keyword_len =
            starts_with_at_rule_keyword(css, i, "@-webkit-keyframes") ? 18 : 10;
        std::string prelude;
        std::string block;
        size_t rule_end = i;
        if (!extract_at_rule_block(css, i, keyword_len, prelude, block,
                                   rule_end)) {
          break;
        }

        parse_keyframes_rule(prelude, block);
        i = rule_end;
        segment_start = i;
        continue;
      }

      ++i;
    }

    parse_plain_css_fragment(css.substr(segment_start), media_conditions,
                             container_conditions);
  }

  void extract_rules(lxb_css_stylesheet_t *sheet,
                     const std::vector<MediaQueryList>& media_conditions = {},
                     const std::vector<ContainerQueryList>&
                         container_conditions = {},
                     const std::string& source_css = "") {
    if (!sheet || !sheet->root)
      return;
    lxb_css_rule_t *rule = nullptr;
    if (sheet->root->type == LXB_CSS_RULE_LIST) {
      rule = lxb_css_rule_list(sheet->root)->first;
    } else {
      rule = sheet->root;
    }
    while (rule) {
      if (rule->type == LXB_CSS_RULE_STYLE) {
        extract_style_rule(lxb_css_rule_style(rule), media_conditions,
                           container_conditions);
      } else if (rule->type == LXB_CSS_RULE_AT_RULE) {
        extract_at_rule(lxb_css_rule_at(rule), media_conditions,
                        container_conditions, source_css);
      }
      rule = rule->next;
    }
  }

  void extract_style_rule(
      lxb_css_rule_style_t *style_rule,
      const std::vector<MediaQueryList>& media_conditions,
      const std::vector<ContainerQueryList>& container_conditions) {
    if (!style_rule)
      return;
    std::string selector_text = get_selector_text(style_rule);
    if (selector_text.empty())
      return;

    DeclarationList props;
    extract_declarations(style_rule, props);
    props.erase(std::remove_if(props.begin(), props.end(),
                               [&](const CSSDeclaration& declaration) {
      if (!supports_property_name(declaration.property)) {
        add_diagnostic(CssDiagnosticSeverity::Warning, selector_text,
                       declaration.property, declaration.value,
                       "unsupported CSS property");
      }
      const std::string property = to_lower_copy(declaration.property);
      const std::string value = to_lower_copy(trim_copy(declaration.value));
      const bool is_size = property == "width" || property == "height" ||
                           property == "inline-size" || property == "block-size";
      if (is_size && value != "auto" && value.find("var(") == std::string::npos &&
          std::isnan(detail::parse_css_length(value))) {
        add_diagnostic(CssDiagnosticSeverity::Warning, selector_text,
                       declaration.property, declaration.value,
                       "invalid CSS size value");
        return true;
      }
      return false;
    }), props.end());
    if (!props.empty()) {
      for (const auto& selector : split_selector_list(selector_text)) {
        collect_selector_text_pseudo_classes(selector, pseudo_dependencies_);
        collect_selector_pseudo_classes(parse_complex_selector(selector),
                                        pseudo_dependencies_);
        std::string normalized_selector = selector;
        DeclarationList normalized_props = props;
        normalize_selector_props(normalized_selector, normalized_props);
        collect_selector_text_pseudo_classes(normalized_selector,
                                             pseudo_dependencies_);
        if (normalized_selector.empty() || normalized_props.empty()) {
          continue;
        }
        ComplexSelector parsed_sel = parse_complex_selector(normalized_selector);
        CSSRule rule{parsed_sel, normalized_props,
                     calculate_specificity(parsed_sel), media_conditions,
                     container_conditions};
        collect_selector_pseudo_classes(parsed_sel, pseudo_dependencies_);
        rules_.push_back(rule);
      }
    }
  }

  void extract_at_rule(
      lxb_css_rule_at_t* at_rule,
      const std::vector<MediaQueryList>& parent_media_conditions,
      const std::vector<ContainerQueryList>& parent_container_conditions,
      const std::string& source_css) {
    if (!at_rule || at_rule->type != LXB_CSS_AT_RULE_MEDIA) {
      return;
    }

    std::string prelude;
    std::string block;
    if (!extract_media_prelude_and_block(at_rule, source_css, prelude, block)) {
      return;
    }

    MediaQueryList media_list = parse_media_query_list(prelude);
    if (media_list.queries.empty()) {
      return;
    }

    std::vector<MediaQueryList> nested_media_conditions = parent_media_conditions;
    nested_media_conditions.push_back(std::move(media_list));

    LexborCSSParser parser;
    const std::string normalized_block = normalize_css_for_parser(block);
    auto* nested_sheet =
        parser.parse(normalized_block.c_str(), normalized_block.size());
    extract_rules(nested_sheet, nested_media_conditions,
                  parent_container_conditions, normalized_block);
    lxb_css_stylesheet_destroy(nested_sheet, true);
  }

  std::string get_selector_text(lxb_css_rule_style_t *style_rule) {
    if (!style_rule || !style_rule->selector)
      return "";
    lexbor_str_t str = {0};
    auto append = [](const lxb_char_t *data, size_t len, void *ctx) -> lxb_status_t {
      auto *s = static_cast<lexbor_str_t *>(ctx);
      size_t new_len = (s->length ? s->length : 0) + len;
      auto *new_data = static_cast<lxb_char_t *>(realloc(s->data, new_len + 1));
      if (!new_data)
        return LXB_STATUS_ERROR_MEMORY_ALLOCATION;
      memcpy(new_data + (s->length ? s->length : 0), data, len);
      new_data[new_len] = 0;
      s->data = new_data;
      s->length = new_len;
      return LXB_STATUS_OK;
    };

    size_t selector_count = 0;
    for (auto *list = style_rule->selector; list != nullptr && selector_count < 64;
         list = list->next, ++selector_count) {
      if (selector_count > 0) {
        append(reinterpret_cast<const lxb_char_t *>(", "), 2, &str);
      }
      lxb_css_selector_serialize_list(list, append, &str);
    }

    std::string result;
    if (str.data) {
      result = std::string(reinterpret_cast<char *>(str.data), str.length);
      free(str.data);
    }
    return result;
  }

  void extract_declarations(lxb_css_rule_style_t *style_rule,
                            DeclarationList &props) {
    if (!style_rule || !style_rule->declarations)
      return;
    lxb_css_rule_t *rule = style_rule->declarations->first;
    while (rule) {
      if (rule->type == LXB_CSS_RULE_DECLARATION) {
        auto *decl = lxb_css_rule_declaration(rule);
        std::string serialized = serialize_declaration(decl);
        size_t colon = serialized.find(':');
        if (colon != std::string::npos) {
          std::string name = serialized.substr(0, colon);
          std::string value = serialized.substr(colon + 1);
          auto trim = [](std::string &s) {
            size_t start = s.find_first_not_of(" \t\n\r");
            size_t end = s.find_last_not_of(" \t\n\r");
            if (start != std::string::npos)
              s = s.substr(start, end - start + 1);
          };
          trim(name);
          trim(value);
          if (!name.empty() && !value.empty()) {
            if (decl->important) {
              const std::string marker = "!important";
              const std::string lowered = to_lower_copy(value);
              if (lowered.size() >= marker.size() &&
                  lowered.compare(lowered.size() - marker.size(), marker.size(),
                                  marker) == 0) {
                value = trim_copy(value.substr(0, value.size() - marker.size()));
              }
            }
            props.push_back(
                {name, value, decl->important, next_declaration_order_++});
          }
        }
      }
      rule = rule->next;
    }
  }

  void normalize_selector_props(std::string& selector,
                                DeclarationList& props) {
    enum class PseudoKind {
      None,
      Placeholder,
      Before,
      After,
      Selection,
    };

    auto detect_pseudo = [&](const std::string* tokens, size_t count,
                             PseudoKind kind, size_t& out_pos,
                             size_t& out_len) -> PseudoKind {
      for (size_t i = 0; i < count; ++i) {
        out_pos = selector.find(tokens[i]);
        if (out_pos != std::string::npos) {
          out_len = tokens[i].size();
          return kind;
        }
      }
      return PseudoKind::None;
    };

    const std::string placeholder_tokens[] = {
        "[__flex_pseudo_placeholder]", "::placeholder", ":placeholder"};
    const std::string before_tokens[] = {"[__flex_pseudo_before]", "::before", ":before"};
    const std::string after_tokens[] = {"[__flex_pseudo_after]", "::after", ":after"};
    const std::string selection_tokens[] = {
        "[__flex_pseudo_selection]", "::selection", ":selection"};

    size_t pseudo_pos = std::string::npos;
    size_t pseudo_len = 0;
    PseudoKind pseudo = detect_pseudo(placeholder_tokens,
                                      sizeof(placeholder_tokens) /
                                          sizeof(placeholder_tokens[0]),
                                      PseudoKind::Placeholder, pseudo_pos,
                                      pseudo_len);
    if (pseudo == PseudoKind::None) {
      pseudo = detect_pseudo(before_tokens,
                             sizeof(before_tokens) / sizeof(before_tokens[0]),
                             PseudoKind::Before, pseudo_pos, pseudo_len);
    }
    if (pseudo == PseudoKind::None) {
      pseudo = detect_pseudo(after_tokens,
                             sizeof(after_tokens) / sizeof(after_tokens[0]),
                             PseudoKind::After, pseudo_pos, pseudo_len);
    }
    if (pseudo == PseudoKind::None) {
      pseudo = detect_pseudo(selection_tokens,
                             sizeof(selection_tokens) / sizeof(selection_tokens[0]),
                             PseudoKind::Selection, pseudo_pos, pseudo_len);
    }
    if (pseudo == PseudoKind::None) {
      return;
    }

    selector.erase(pseudo_pos, pseudo_len);
    selector = trim_copy(selector);

    DeclarationList remapped;
    for (const auto& declaration : props) {
      const auto& prop = declaration.property;
      const auto& value = declaration.value;
      const auto remap = [&](std::string name, std::string mapped_value) {
        // Generated boxes belong only to the matching element. Keep their
        // internal properties local while normal CSS variables still cascade.
        if (pseudo == PseudoKind::Before || pseudo == PseudoKind::After)
          pseudo_element_properties_.insert(Symbol(name));
        remapped.push_back({std::move(name), std::move(mapped_value),
                            declaration.important, declaration.source_order});
      };
      if (pseudo == PseudoKind::Placeholder) {
        if (prop == "color") {
          const auto serialized = color_to_css_variable_value(parse_color(value));
          remap("--input-placeholder", serialized);
          remap("--textarea-placeholder", serialized);
        }
        continue;
      }

      if (pseudo == PseudoKind::Selection) {
        if (prop == "color") {
          const auto serialized = color_to_css_variable_value(parse_color(value));
          remap("--selection-color", serialized);
          remap("--input-selection-color", serialized);
          remap("--textarea-selection-color", serialized);
        } else if (prop == "background-color" || prop == "background") {
          const auto serialized = color_to_css_variable_value(parse_color(value));
          remap("--selection-bg", serialized);
          remap("--input-selection-bg", serialized);
          remap("--textarea-selection-bg", serialized);
        }
        continue;
      }

      const std::string prefix =
          pseudo == PseudoKind::Before ? "--before-" : "--after-";
      if (prop == "color" || prop == "background-color" || prop == "background") {
        remap(prefix + prop, color_to_css_variable_value(parse_color(value)));
      } else if (prop == "border-color") {
        remap(prefix + prop, color_to_css_variable_value(parse_color(value)));
      } else if (prop == "border") {
        bool hidden_style = false;
        for (const auto& token : split_css_tokens(value)) {
          if (is_border_style_token(token)) {
            hidden_style = hidden_style || is_border_style_hidden(token);
            continue;
          }
          if (is_color_value_token(token)) {
            remap(prefix + "border-color",
                  color_to_css_variable_value(parse_color(token)));
            continue;
          }
          remap(prefix + "border-width", token);
        }
        if (hidden_style) {
          remap(prefix + "border-width", "0");
        }
      } else if (prop == "content") {
        remap(prefix + prop, strip_quotes_copy(value));
      } else if (prop == "width" || prop == "height" || prop == "top" ||
                 prop == "left" || prop == "right" || prop == "bottom" ||
                 prop == "font-size" || prop == "display" ||
                 prop == "border-width" || prop == "border-radius" ||
                 prop == "opacity" || prop == "inset" ||
                 prop == "inset-x" || prop == "inset-y") {
        remap(prefix + prop, value);
      }
    }
    props = std::move(remapped);
  }

  std::string serialize_declaration(lxb_css_rule_declaration_t *decl) {
    if (!decl)
      return "";
    lexbor_str_t str = {0};
    lxb_css_rule_declaration_serialize(
        decl,
        [](const lxb_char_t *data, size_t len, void *ctx) -> lxb_status_t {
          auto *s = static_cast<lexbor_str_t *>(ctx);
          size_t new_len = (s->length ? s->length : 0) + len;
          auto *new_data = static_cast<lxb_char_t *>(realloc(s->data, new_len + 1));
          if (!new_data)
            return LXB_STATUS_ERROR_MEMORY_ALLOCATION;
          memcpy(new_data + (s->length ? s->length : 0), data, len);
          new_data[new_len] = 0;
          s->data = new_data;
          s->length = new_len;
          return LXB_STATUS_OK;
        },
        &str);
    std::string result;
    if (str.data) {
      result = std::string(reinterpret_cast<char *>(str.data), str.length);
      free(str.data);
    }
    return result;
  }


  void apply_property(const std::string& prop, const std::string& raw_value,
                      ComputedStyle* style) {
    style_detail::apply_css_property(prop, raw_value, style, current_element_,
                                     &container_registrations_);
  }

  static Color parse_color(const std::string& value) {
    return style_detail::parse_css_color(value);
  }
};

StyleEngine::StyleEngine() : impl_(new Impl()) {}
StyleEngine::~StyleEngine() = default;
void StyleEngine::parse_css(const std::string &css) { impl_->parse_css(css); }
void StyleEngine::append_css(const std::string& css) { impl_->append_css(css); }
bool StyleEngine::matches(const Element* elem, const std::string& selector) const {
  return impl_->matches(elem, selector);
}
CssLoadResult StyleEngine::load_stylesheet(const std::string& css,
                                           const CssLoadOptions& options) {
  return impl_->load_stylesheet(css, options);
}
CssLoadResult StyleEngine::replace_stylesheet(
    StylesheetId stylesheet_id, const std::string& css,
    const CssLoadOptions& options) {
  return impl_->replace_stylesheet(stylesheet_id, css, options);
}
bool StyleEngine::remove_stylesheet(StylesheetId stylesheet_id) {
  return impl_->remove_stylesheet(stylesheet_id);
}
void StyleEngine::apply_styles(Element *elem) { impl_->apply_styles(elem); }
const CompiledAnimationProgram* StyleEngine::keyframes(
    const std::string& name) const {
  return impl_->keyframes(name);
}
bool StyleEngine::uses_pseudo_class(Symbol pseudo) const {
  return impl_->uses_pseudo_class(pseudo);
}
void StyleEngine::clear() { impl_->clear(); }
void StyleEngine::clear_baseline_styles() { impl_->clear_baseline_styles(); }
void StyleEngine::forget_element(const Element* element) noexcept {
  impl_->forget_element(element);
}
size_t StyleEngine::tracked_element_count() const noexcept {
  return impl_->tracked_element_count();
}

bool CssLoadResult::has_errors() const {
  return std::any_of(diagnostics.begin(), diagnostics.end(),
                     [](const CssDiagnostic& diagnostic) {
                       return diagnostic.severity == CssDiagnosticSeverity::Error;
                     });
}

} // namespace gUIkits
