/*
 * gUIkits - StyleEngine internal shared declarations
 *
 * Splits selector/query
 * matching (style_engine_selectors.cpp) and CSS property application
 * (style_engine_properties.cpp) into focused translation units.
 */

#ifndef GUIKITS_STYLE_ENGINE_INTERNAL_H
#define GUIKITS_STYLE_ENGINE_INTERNAL_H

#include <gUIkits/computed_style.h>
#include <gUIkits/detail/css_semantic_value.h>
#include <gUIkits/detail/css_typed_value.h>
#include <gUIkits/core/element.h>
#include <gUIkits/style_engine.h>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace gUIkits {
namespace style_detail {

struct ComplexSelector;
struct ParsedSelector {
  struct AttributeSelector {
    Symbol name;
    std::string value;
    bool has_value = false;
  };

  Symbol type, id;
  std::string id_text;
  std::unordered_set<Symbol, SymbolHash> classes;
  std::vector<AttributeSelector> attributes;
  std::vector<Symbol> excluded_classes;
  Symbol excluded_attribute;
  std::shared_ptr<const ComplexSelector> excluded;
  bool direct_child = false;
  std::shared_ptr<const ComplexSelector> descendant;
  std::vector<Symbol> pseudo_classes;
  std::vector<std::string> pseudo_functions;
  std::vector<std::vector<std::string>> is_groups;
  std::vector<std::vector<std::string>> has_groups;
  std::vector<std::vector<std::string>> where_groups;
  std::vector<std::vector<std::string>> not_groups;
};

enum class SelectorCombinator {
  None,
  Descendant,
  Child,
  AdjacentSibling,
  GeneralSibling,
};

struct SelectorStep {
  ParsedSelector selector;
  SelectorCombinator combinator_to_left = SelectorCombinator::None;
};

struct ComplexSelector {
  std::vector<SelectorStep> steps;
};

enum class MediaConstraintType {
  MinWidth,
  MinWidthExclusive,
  MaxWidth,
  MaxWidthExclusive,
  MinHeight,
  MinHeightExclusive,
  MaxHeight,
  MaxHeightExclusive,
  MinAspectRatio,
  MinAspectRatioExclusive,
  MaxAspectRatio,
  MaxAspectRatioExclusive,
  OrientationPortrait,
  OrientationLandscape,
  HoverHover,
  HoverNone,
  AnyHoverHover,
  AnyHoverNone,
  PointerNone,
  PointerCoarse,
  PointerFine,
  AnyPointerNone,
  AnyPointerCoarse,
  AnyPointerFine,
  PrefersReducedMotionReduce,
  PrefersReducedMotionNoPreference,
  PrefersColorSchemeDark,
  PrefersColorSchemeLight,
  PrefersContrastMore,
  PrefersContrastLess,
  PrefersContrastNoPreference,
  ForcedColorsActive,
  ForcedColorsNone,
};

struct MediaConstraint {
  MediaConstraintType type = MediaConstraintType::MinWidth;
  float value = 0.0f;
};

struct MediaQuery {
  std::vector<MediaConstraint> constraints;
  bool always_match = false;
};

struct MediaQueryList {
  std::vector<MediaQuery> queries;
};

enum class ContainerConstraintType {
  MinWidth,
  MinWidthExclusive,
  MaxWidth,
  MaxWidthExclusive,
};

struct ContainerConstraint {
  ContainerConstraintType type = ContainerConstraintType::MinWidth;
  float value = 0.0f;
};

struct ContainerQuery {
  std::string name;
  std::vector<ContainerConstraint> constraints;
  bool always_match = false;
};

struct ContainerQueryList {
  std::vector<ContainerQuery> queries;
};

struct ContainerRegistration {
  ContainerType type = ContainerType::None;
  std::vector<std::string> names;
};

enum class DeclarationTarget : uint8_t {
  Element,
  Placeholder,
  Selection,
  Before,
  After,
};

struct CSSDeclaration {
  std::string property;
  std::string value;
  bool important = false;
  uint64_t source_order = 0;
  DeclarationTarget target = DeclarationTarget::Element;
  const detail::StylePropertyDesc* resolved_property = nullptr;
  detail::CompiledCssLiteral compiled_value{};
  detail::CompiledPropertyWriteList compiled_writes{};

  CSSDeclaration(std::string property_value, std::string value_value,
                 bool important_value, uint64_t source_order_value,
                 DeclarationTarget target_value = DeclarationTarget::Element)
      : property(std::move(property_value)),
        value(std::move(value_value)),
        important(important_value),
        source_order(source_order_value),
        target(target_value),
        resolved_property(target == DeclarationTarget::Element
                              ? detail::style_property_find(property)
                              : nullptr),
        compiled_value(detail::compile_css_literal(resolved_property, value)),
        compiled_writes(target == DeclarationTarget::Element
                            ? detail::compile_css_property_writes(property, value)
                            : detail::CompiledPropertyWriteList{}) {}
};

using DeclarationList = std::vector<CSSDeclaration>;

struct CSSRule {
  ComplexSelector selector;
  DeclarationList properties;
  uint32_t specificity;
  std::vector<MediaQueryList> media_conditions;
  std::vector<ContainerQueryList> container_conditions;
};

// Shared string / token / CSS value utilities (style_engine_selectors.cpp)
bool ends_with_copy(const std::string& value, const std::string& suffix);
std::string transition_trim_copy(const std::string& value);
float gradient_direction_to_angle(bool to_top, bool to_bottom, bool to_left,
                                  bool to_right);
std::vector<std::string> split_top_level_csv(const std::string& value);
std::vector<std::string> split_css_tokens(const std::string& value);
std::vector<std::string> split_background_shorthand_tokens(
    const std::string& value);
bool is_numeric_token(const std::string& value);
bool is_length_or_percentage_token(const std::string& value);
bool is_background_repeat_token(const std::string& value);
bool is_background_box_token(const std::string& value);
bool is_background_position_token(const std::string& value);
bool is_background_size_token(const std::string& value);
bool is_background_url_token(const std::string& value);
bool is_background_image_token(const std::string& value);
std::string join_space_separated_tokens(const std::vector<std::string>& tokens);
std::string compose_background_position_axes(const std::string& x_axis,
                                             const std::string& y_axis);
std::string merge_background_position_axis(const std::string& current,
                                           const std::string& axis_value,
                                           bool horizontal);
std::vector<std::string> split_transform_arguments(const std::string& value);
std::string rebuild_transition_shorthand(const ComputedStyle* style);

bool apply_compiled_declaration(const CSSDeclaration& declaration,
                                ComputedStyle* style);
std::string trim_copy(const std::string& value);
std::vector<std::string> split_selector_list(const std::string& selector_text);
std::string to_lower_copy(std::string value);
size_t skip_selector_ws(const std::string& s, size_t i);
std::string parse_identifier_token(const std::string& s, size_t& i);
std::string parse_balanced_token(const std::string& s, size_t& i,
                                 char open_ch, char close_ch);
std::string strip_quotes_copy(const std::string& value);
bool is_color_value_token(const std::string& value);

// Selector, media query, and container query evaluation (style_engine_selectors.cpp)
ComplexSelector parse_complex_selector(const std::string& selector);
uint32_t calculate_specificity(const ComplexSelector& sel);
bool matches_selector(const ComplexSelector& sel, const Element* elem);
bool rule_matches_media_conditions(const CSSRule& rule, const Element* elem);
bool rule_matches_container_conditions(
    const CSSRule& rule, const Element* elem,
    const std::unordered_map<const Element*, ContainerRegistration>&
        container_registrations);
struct SelectorDependencies {
  std::unordered_set<Symbol, SymbolHash> states;
  SelectorScope scope = SelectorScope::Subtree;
};
void collect_selector_dependencies(const ComplexSelector& sel, SelectorDependencies& out);

// CSS property parsing and application (style_engine_properties.cpp)
bool is_border_style_token(const std::string& token);
bool is_border_style_hidden(const std::string& token);
Color parse_css_color(const std::string& value);
void apply_css_property(
    const std::string& prop, const std::string& raw_value,
    ComputedStyle* style, const Element* current_element,
    std::unordered_map<const Element*, ContainerRegistration>*
        container_registrations);
void apply_pseudo_css_property(
    DeclarationTarget target, const std::string& prop,
    const std::string& raw_value, ComputedStyle* style);

} // namespace style_detail
} // namespace gUIkits

#endif // GUIKITS_STYLE_ENGINE_INTERNAL_H
