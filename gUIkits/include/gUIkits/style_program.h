/*
 * gUIkits - Typed C++ Style Layer Specification
 *
 * Zero-JSON, zero-CSS-text style rules, themes, and keyframes compiled
 * directly into StyleEngine's native layer index.
 */

#ifndef GUIKITS_STYLE_PROGRAM_H
#define GUIKITS_STYLE_PROGRAM_H

#include <gUIkits/export.h>

#include <initializer_list>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace gUIkits {

enum class StyleRelation {
  Ancestor,
  Parent,
  Previous,
  Sibling,
};

struct StyleAttr {
  std::string name;
  std::string value;
  bool has_value = false;

  static StyleAttr exists(std::string attr_name) {
    return StyleAttr{std::move(attr_name), {}, false};
  }
  static StyleAttr eq(std::string attr_name, std::string attr_value) {
    return StyleAttr{std::move(attr_name), std::move(attr_value), true};
  }
};

struct GUIKITS_API StyleTargetStep {
  StyleRelation via = StyleRelation::Ancestor;
  std::string id;
  std::string tag;
  std::vector<std::string> classes;
  std::vector<std::string> states;
  std::vector<StyleAttr> attrs;
  std::string part; // Pseudo-element: "before", "after", "placeholder", "selection"
  std::string except_class;
  std::string unless_attr;
  std::string nth_child;   // Positive integer, "even", or "odd"
  std::string nth_of_type; // Positive integer, "even", or "odd"
  std::vector<StyleTargetStep> has;
  bool has_direct = false;
  std::vector<StyleTargetStep> not_match;

  StyleTargetStep& with_via(StyleRelation rel) & {
    via = rel;
    return *this;
  }
  StyleTargetStep&& with_via(StyleRelation rel) && {
    via = rel;
    return std::move(*this);
  }
  StyleTargetStep& with_id(std::string v) & {
    id = std::move(v);
    return *this;
  }
  StyleTargetStep&& with_id(std::string v) && {
    id = std::move(v);
    return std::move(*this);
  }
  StyleTargetStep& with_tag(std::string v) & {
    tag = std::move(v);
    return *this;
  }
  StyleTargetStep&& with_tag(std::string v) && {
    tag = std::move(v);
    return std::move(*this);
  }
  StyleTargetStep& cls(std::string name) & {
    classes.push_back(std::move(name));
    return *this;
  }
  StyleTargetStep&& cls(std::string name) && {
    classes.push_back(std::move(name));
    return std::move(*this);
  }
  StyleTargetStep& state(std::string name) & {
    states.push_back(std::move(name));
    return *this;
  }
  StyleTargetStep&& state(std::string name) && {
    states.push_back(std::move(name));
    return std::move(*this);
  }
  StyleTargetStep& attr(std::string name, std::string value) & {
    attrs.push_back(StyleAttr::eq(std::move(name), std::move(value)));
    return *this;
  }
  StyleTargetStep&& attr(std::string name, std::string value) && {
    attrs.push_back(StyleAttr::eq(std::move(name), std::move(value)));
    return std::move(*this);
  }
  StyleTargetStep& has_attr(std::string name) & {
    attrs.push_back(StyleAttr::exists(std::move(name)));
    return *this;
  }
  StyleTargetStep&& has_attr(std::string name) && {
    attrs.push_back(StyleAttr::exists(std::move(name)));
    return std::move(*this);
  }
  StyleTargetStep& pseudo(std::string pseudo_part) & {
    part = std::move(pseudo_part);
    return *this;
  }
  StyleTargetStep&& pseudo(std::string pseudo_part) && {
    part = std::move(pseudo_part);
    return std::move(*this);
  }
  StyleTargetStep& except(std::string name) & {
    except_class = std::move(name);
    return *this;
  }
  StyleTargetStep&& except(std::string name) && {
    except_class = std::move(name);
    return std::move(*this);
  }
  StyleTargetStep& without_attr(std::string name) & {
    unless_attr = std::move(name);
    return *this;
  }
  StyleTargetStep&& without_attr(std::string name) && {
    unless_attr = std::move(name);
    return std::move(*this);
  }
  StyleTargetStep& with_nth_child(std::string spec) & {
    nth_child = std::move(spec);
    return *this;
  }
  StyleTargetStep&& with_nth_child(std::string spec) && {
    nth_child = std::move(spec);
    return std::move(*this);
  }
  StyleTargetStep& with_nth_of_type(std::string spec) & {
    nth_of_type = std::move(spec);
    return *this;
  }
  StyleTargetStep&& with_nth_of_type(std::string spec) && {
    nth_of_type = std::move(spec);
    return std::move(*this);
  }
  StyleTargetStep& with_has(std::vector<StyleTargetStep> steps, bool direct = false) & {
    has = std::move(steps);
    has_direct = direct;
    return *this;
  }
  StyleTargetStep&& with_has(std::vector<StyleTargetStep> steps, bool direct = false) && {
    has = std::move(steps);
    has_direct = direct;
    return std::move(*this);
  }
  StyleTargetStep& with_not(std::vector<StyleTargetStep> steps) & {
    not_match = std::move(steps);
    return *this;
  }
  StyleTargetStep&& with_not(std::vector<StyleTargetStep> steps) && {
    not_match = std::move(steps);
    return std::move(*this);
  }
};

using StyleTarget = std::vector<StyleTargetStep>;

struct GUIKITS_API StyleMediaQuery {
  std::optional<float> min_width;
  std::optional<float> max_width;
  std::optional<float> width_above;
  std::optional<float> width_below;
  std::optional<float> min_height;
  std::optional<float> max_height;
  std::optional<float> height_above;
  std::optional<float> height_below;
  std::optional<float> min_aspect_ratio;
  std::optional<float> max_aspect_ratio;
  std::optional<float> aspect_ratio_above;
  std::optional<float> aspect_ratio_below;
  std::optional<bool> dark;
  std::optional<bool> reduce_motion;
  std::string orientation;      // "portrait" | "landscape"
  std::string hover;            // "hover" | "none"
  std::string any_hover;        // "hover" | "none"
  std::string pointer;          // "none" | "coarse" | "fine"
  std::string any_pointer;      // "none" | "coarse" | "fine"
  std::string prefers_contrast; // "more" | "less" | "no-preference"
  std::string forced_colors;    // "active" | "none"
};

struct StyleContainerQuery {
  std::string name;
  std::optional<float> min_width;
  std::optional<float> max_width;
};

struct StyleDecl {
  std::string property;
  std::string value;
  bool important = false;
};

struct StyleRuleSpec {
  std::vector<StyleTarget> targets;
  std::string apply_tokens;
  std::vector<StyleDecl> declarations;
  StyleMediaQuery media;
  std::optional<StyleContainerQuery> container;

  StyleRuleSpec& apply(std::string tokens) {
    if (!apply_tokens.empty() && !tokens.empty()) apply_tokens.push_back(' ');
    apply_tokens += std::move(tokens);
    return *this;
  }
  StyleRuleSpec& set(std::string property, std::string value, bool important = false) {
    declarations.push_back({std::move(property), std::move(value), important});
    return *this;
  }
  StyleRuleSpec& set(std::initializer_list<StyleDecl> decls) {
    declarations.insert(declarations.end(), decls.begin(), decls.end());
    return *this;
  }
  StyleRuleSpec& min_width(float v) { media.min_width = v; return *this; }
  StyleRuleSpec& max_width(float v) { media.max_width = v; return *this; }
  StyleRuleSpec& width_above(float v) { media.width_above = v; return *this; }
  StyleRuleSpec& width_below(float v) { media.width_below = v; return *this; }
  StyleRuleSpec& min_height(float v) { media.min_height = v; return *this; }
  StyleRuleSpec& max_height(float v) { media.max_height = v; return *this; }
  StyleRuleSpec& height_above(float v) { media.height_above = v; return *this; }
  StyleRuleSpec& height_below(float v) { media.height_below = v; return *this; }
  StyleRuleSpec& min_aspect_ratio(float v) { media.min_aspect_ratio = v; return *this; }
  StyleRuleSpec& max_aspect_ratio(float v) { media.max_aspect_ratio = v; return *this; }
  StyleRuleSpec& aspect_ratio_above(float v) { media.aspect_ratio_above = v; return *this; }
  StyleRuleSpec& aspect_ratio_below(float v) { media.aspect_ratio_below = v; return *this; }
  StyleRuleSpec& dark(bool v = true) { media.dark = v; return *this; }
  StyleRuleSpec& reduce_motion(bool v = true) { media.reduce_motion = v; return *this; }
  StyleRuleSpec& orientation(std::string v) { media.orientation = std::move(v); return *this; }
  StyleRuleSpec& hover(std::string v) { media.hover = std::move(v); return *this; }
  StyleRuleSpec& any_hover(std::string v) { media.any_hover = std::move(v); return *this; }
  StyleRuleSpec& pointer(std::string v) { media.pointer = std::move(v); return *this; }
  StyleRuleSpec& any_pointer(std::string v) { media.any_pointer = std::move(v); return *this; }
  StyleRuleSpec& prefers_contrast(std::string v) { media.prefers_contrast = std::move(v); return *this; }
  StyleRuleSpec& forced_colors(std::string v) { media.forced_colors = std::move(v); return *this; }
  StyleRuleSpec& container_min_width(float v, std::string name = {}) {
    if (!container) container = StyleContainerQuery{};
    container->name = std::move(name);
    container->min_width = v;
    return *this;
  }
  StyleRuleSpec& container_max_width(float v, std::string name = {}) {
    if (!container) container = StyleContainerQuery{};
    container->name = std::move(name);
    container->max_width = v;
    return *this;
  }
};

struct KeyframeStopSpec {
  float offset = 0.0f;
  std::variant<double, std::string> value = 0.0;

  KeyframeStopSpec() = default;
  KeyframeStopSpec(float off, double val) : offset(off), value(val) {}
  KeyframeStopSpec(float off, int val) : offset(off), value(static_cast<double>(val)) {}
  KeyframeStopSpec(float off, const char* val) : offset(off), value(std::string(val)) {}
  KeyframeStopSpec(float off, std::string val) : offset(off), value(std::move(val)) {}
};

struct KeyframeTrackSpec {
  std::string property;
  std::vector<KeyframeStopSpec> stops;
};

struct KeyframeSpec {
  std::string name;
  std::vector<KeyframeTrackSpec> tracks;
};

struct GUIKITS_API StyleLayerSpec {
  std::vector<StyleRuleSpec> rules;
  std::vector<KeyframeSpec> keyframes;

  StyleRuleSpec& rule(std::initializer_list<StyleTarget> targets) {
    auto& spec = rules.emplace_back();
    spec.targets.assign(targets.begin(), targets.end());
    return spec;
  }
  StyleRuleSpec& rule(StyleTarget target) {
    auto& spec = rules.emplace_back();
    spec.targets.push_back(std::move(target));
    return spec;
  }
  StyleLayerSpec& keyframe(std::string name, std::initializer_list<KeyframeTrackSpec> tracks) {
    keyframes.push_back({std::move(name), std::vector<KeyframeTrackSpec>(tracks.begin(), tracks.end())});
    return *this;
  }
  StyleLayerSpec& keyframe(KeyframeSpec spec) {
    keyframes.push_back(std::move(spec));
    return *this;
  }
  void append(StyleLayerSpec other) {
    rules.insert(rules.end(), std::make_move_iterator(other.rules.begin()),
                 std::make_move_iterator(other.rules.end()));
    keyframes.insert(keyframes.end(), std::make_move_iterator(other.keyframes.begin()),
                     std::make_move_iterator(other.keyframes.end()));
  }
  bool empty() const noexcept { return rules.empty() && keyframes.empty(); }
};

namespace style {

inline StyleTargetStep step() { return {}; }
inline StyleTargetStep id(std::string v) {
  StyleTargetStep s;
  s.id = std::move(v);
  return s;
}
inline StyleTargetStep tag(std::string v) {
  StyleTargetStep s;
  s.tag = std::move(v);
  return s;
}
inline StyleTargetStep cls(std::string v) {
  StyleTargetStep s;
  s.classes.push_back(std::move(v));
  return s;
}
inline StyleTargetStep classes(std::initializer_list<std::string> v) {
  StyleTargetStep s;
  s.classes.assign(v.begin(), v.end());
  return s;
}
inline StyleTargetStep attr(std::string name, std::string value) {
  StyleTargetStep s;
  s.attrs.push_back(StyleAttr::eq(std::move(name), std::move(value)));
  return s;
}
inline StyleTargetStep has_attr(std::string name) {
  StyleTargetStep s;
  s.attrs.push_back(StyleAttr::exists(std::move(name)));
  return s;
}
inline StyleTargetStep role(std::string v) { return attr("role", std::move(v)); }
inline StyleTargetStep child_tag(std::string v) {
  StyleTargetStep s;
  s.via = StyleRelation::Parent;
  s.tag = std::move(v);
  return s;
}
inline StyleTargetStep child_part(std::string v) {
  StyleTargetStep s;
  s.via = StyleRelation::Parent;
  s.attrs.push_back(StyleAttr::eq("part", std::move(v)));
  return s;
}
inline StyleTargetStep child_attr(std::string name, std::string value) {
  StyleTargetStep s;
  s.via = StyleRelation::Parent;
  s.attrs.push_back(StyleAttr::eq(std::move(name), std::move(value)));
  return s;
}
inline StyleTargetStep child_cls(std::string v) {
  StyleTargetStep s;
  s.via = StyleRelation::Parent;
  s.classes.push_back(std::move(v));
  return s;
}
inline StyleTargetStep child_id(std::string v) {
  StyleTargetStep s;
  s.via = StyleRelation::Parent;
  s.id = std::move(v);
  return s;
}

} // namespace style

} // namespace gUIkits

#endif // GUIKITS_STYLE_PROGRAM_H
