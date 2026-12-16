/*
 * gUIkits - Box Implementation
 */

#include <gUIkits/box.h>
#include <gUIkits/renderer.h>
#include <gUIkits/layout_manager.h>
#include <gUIkits/render_manager.h>
#include <gUIkits/text_layout.h>
#include <gUIkits/view_pipeline.h>
#include <gUIkits/tailwindcss.h>
#include <gUIkits/detail/css_typed_value.h>
#include <gUIkits/widgets/input_widget.h>
#include <gUIkits/widgets/tabs_widget.h>
#include <gUIkits/widgets/textarea_widget.h>
#include <graphics/cmeta_types.h>
#include "default_style_assets.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <typeinfo>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace gUIkits {

namespace {

CssLoadOptions tailwind_jit_load_options() {
  CssLoadOptions options;
  options.source = "<tailwind-jit>";
  options.strict = true;
  return options;
}

CssLoadOptions default_theme_load_options() {
  CssLoadOptions options;
  options.source = "<guikits-default-theme>";
  options.strict = true;
  return options;
}

Color resolved_element_background(const Element& elem,
                                  const ComputedStyle& style) {
  return elem.is_widget_owned()
             ? style.background_color
             : style.get_variable_color("--bg", style.background_color);
}

bool is_scroll_overflow(Overflow value) {
  return value == Overflow::Auto || value == Overflow::Scroll;
}

float element_content_width(const Element* elem) {
  if (!elem) {
    return 0.0f;
  }

  float width = elem->layout_width();
  if (auto* style = elem->computed_style) {
    width -= style->padding[1] + style->padding[3] + style->border_width[1] +
             style->border_width[3];
  }
  return std::max(width, 0.0f);
}

bool is_inline_size_container(const Element* elem) {
  return elem && elem->computed_style &&
         elem->computed_style->get_variable(Symbol("container-type"), "") ==
             "inline-size";
}

bool is_visible_in_tree(const Element* elem) {
  for (const Element* current = elem; current;
       current = current->parent_elem()) {
    if (!current->is_visible()) {
      return false;
    }
  }
  return true;
}

void mark_visible_active_effects_dirty(Element* elem,
                                       TransitionManager& transitions,
                                       AnimationManager& animations,
                                       float time_ms) {
  if (!elem || !elem->is_visible()) {
    return;
  }

  const auto element_id = reinterpret_cast<std::uintptr_t>(elem);
  const bool transition_active =
      transitions.has_active(element_id, time_ms);
  const bool animation_active =
      animations.has_active(element_id, time_ms);
  const std::uint32_t transition_impact =
      transitions.active_impact(element_id, time_ms);
  const std::uint32_t animation_impact =
      animations.active_impact(element_id, time_ms);
  const std::uint32_t typed_impact =
      transition_impact | animation_impact;

  if (typed_impact != detail::STYLE_IMPACT_NONE) {
    detail::mark_style_impact(*elem, typed_impact);
  }

  // Legacy string-keyed keyframes are still paint-only until #94 completes.
  // Keep their old behavior while typed tracks use reflected impact metadata.
  if (animation_active ||
      (transition_active &&
       transition_impact == detail::STYLE_IMPACT_NONE)) {
    elem->mark_paint_dirty();
  }

  for (auto* child : elem->children()) {
    mark_visible_active_effects_dirty(static_cast<Element*>(child), transitions,
                                      animations, time_ms);
  }
}

void snapshot_container_widths(
    const Element* elem, std::unordered_map<const Element*, float>& widths) {
  if (!elem) {
    return;
  }

  if (is_inline_size_container(elem)) {
    widths[elem] = element_content_width(elem);
  }

  for (auto* node : elem->children()) {
    if (auto* child = static_cast<Element*>(node)) {
      snapshot_container_widths(child, widths);
    }
  }
}

bool reconcile_container_queries(
    Element* root, std::unordered_map<const Element*, float>& previous) {
  if (!root) {
    return false;
  }

  std::unordered_map<const Element*, float> current;
  snapshot_container_widths(root, current);

  bool changed = false;
  for (const auto& [elem, width] : current) {
    const auto it = previous.find(elem);
    if (it == previous.end() || std::fabs(it->second - width) > 0.001f) {
      const_cast<Element*>(elem)->mark_style_dirty();
      changed = true;
    }
  }

  for (const auto& [elem, width] : previous) {
    if (current.find(elem) == current.end()) {
      const_cast<Element*>(elem)->mark_style_dirty();
      changed = true;
    }
  }

  previous = std::move(current);
  return changed;
}

void snapshot_sticky_layout(Element* elem) {
  if (!elem) {
    return;
  }

  auto* style = elem->computed_style;
  if (style && style->position == Position::Sticky) {
    elem->set_sticky_base(elem->x(), elem->y());
  } else {
    elem->clear_sticky_base();
  }

  for (auto* node : elem->children()) {
    if (auto* child = static_cast<Element*>(node)) {
      snapshot_sticky_layout(child);
    }
  }
}

void sync_layout_dependent_widget_semantics(Element* elem) {
  if (!elem) {
    return;
  }

  if (elem->widget) {
    elem->widget->sync_host_semantics_for_layout(*elem);
  }

  for (auto* node : elem->children()) {
    if (auto* child = static_cast<Element*>(node)) {
      sync_layout_dependent_widget_semantics(child);
    }
  }
}

Element* nearest_scroll_ancestor(Element* elem, bool horizontal) {
  for (auto* parent = elem ? elem->parent_elem() : nullptr; parent;
       parent = parent->parent_elem()) {
    auto* style = parent->computed_style;
    if (!style) {
      continue;
    }
    const Overflow axis_overflow =
        horizontal ? style->overflow_x : style->overflow_y;
    if (is_scroll_overflow(axis_overflow)) {
      return parent;
    }
  }
  return nullptr;
}

void adjust_fixed_layout(Element* elem, float viewport_width, float viewport_height) {
  if (!elem) return;

  auto* style = elem->computed_style;
  if (style && style->position == Position::Fixed) {
    float width = elem->layout_width();
    float height = elem->layout_height();
    const bool auto_width = style->width_size.kind == CssSizeKind::Auto;
    const bool auto_height = style->height_size.kind == CssSizeKind::Auto;

    if (style->width_is_percent && style->width > 0) {
      width = viewport_width * style->width / 100.0f;
      elem->set_layout_width(width);
    }
    if (style->height_is_percent && style->height > 0) {
      height = viewport_height * style->height / 100.0f;
      elem->set_layout_height(height);
    }

    if (!std::isnan(style->left) && !std::isnan(style->right) && auto_width) {
      width = viewport_width - style->left - style->right;
      elem->set_layout_width(width);
    }
    if (!std::isnan(style->top) && !std::isnan(style->bottom) && auto_height) {
      height = viewport_height - style->top - style->bottom;
      elem->set_layout_height(height);
    }

    float x = elem->x();
    float y = elem->y();
    if (!std::isnan(style->left)) {
      x = style->left;
    } else if (!std::isnan(style->right)) {
      x = viewport_width - style->right - width;
    }

    if (!std::isnan(style->top)) {
      y = style->top;
    } else if (!std::isnan(style->bottom)) {
      y = viewport_height - style->bottom - height;
    }

    elem->set_x(x);
    elem->set_y(y);
  }

  for (auto* node : elem->children()) {
    if (auto* child = static_cast<Element*>(node)) {
      adjust_fixed_layout(child, viewport_width, viewport_height);
    }
  }
}

void adjust_sticky_layout(Element* elem) {
  if (!elem) {
    return;
  }

  auto* style = elem->computed_style;
  if (style && style->position == Position::Sticky) {
    const float base_x = elem->has_sticky_base() ? elem->sticky_base_x() : elem->x();
    const float base_y = elem->has_sticky_base() ? elem->sticky_base_y() : elem->y();

    elem->set_x(base_x);
    elem->set_y(base_y);
    const float base_abs_x = elem->absolute_x();
    const float base_abs_y = elem->absolute_y();

    float sticky_x = base_x;
    float sticky_y = base_y;

    if (!std::isnan(style->top)) {
      if (Element* scroll_parent = nearest_scroll_ancestor(elem, false)) {
        const float desired_abs_y =
            std::max(base_abs_y, scroll_parent->absolute_y() + style->top);
        sticky_y = base_y + (desired_abs_y - base_abs_y);
      }
    }

    if (!std::isnan(style->left)) {
      if (Element* scroll_parent = nearest_scroll_ancestor(elem, true)) {
        const float desired_abs_x =
            std::max(base_abs_x, scroll_parent->absolute_x() + style->left);
        sticky_x = base_x + (desired_abs_x - base_abs_x);
      }
    }

    elem->set_x(sticky_x);
    elem->set_y(sticky_y);
  }

  for (auto* node : elem->children()) {
    if (auto* child = static_cast<Element*>(node)) {
      adjust_sticky_layout(child);
    }
  }
}

void adjust_positioned_layout(Element* elem, float viewport_width,
                              float viewport_height) {
  adjust_fixed_layout(elem, viewport_width, viewport_height);
  adjust_sticky_layout(elem);
}

bool transition_def_matches_property(
    const TransitionDef& def,
    const detail::StylePropertyDesc& property) {
  if ((property.flags & detail::STYLE_PROPERTY_TRANSITIONABLE) == 0u) {
    return false;
  }
  if (def.property == "all") {
    return true;
  }
  if (const auto* exact = detail::style_property_find(def.property)) {
    return exact->id == property.id;
  }
  return property.transition_group &&
         std::string_view(property.transition_group) == def.property;
}

bool start_reflected_transition(
    TransitionManager& transitions,
    std::uintptr_t element_id,
    const detail::StylePropertyDesc& property,
    const ComputedStyle& previous_style,
    const ComputedStyle& target_style,
    const Color& previous_resolved_background,
    const Color& target_resolved_background,
    const TransitionDef& def,
    float current_time_ms) {
  if ((property.flags & detail::STYLE_PROPERTY_TRANSITIONABLE) == 0u) {
    return false;
  }

  if (detail::style_value_type_matches(property.type, &cmeta_type_float)) {
    float previous_value = 0.0f;
    float target_value = 0.0f;
    if (!detail::style_property_read(property, previous_style,
                                     &cmeta_type_float, &previous_value) ||
        !detail::style_property_read(property, target_style,
                                     &cmeta_type_float, &target_value)) {
      return false;
    }
    const float current_value = transitions.get_float(
        element_id, property, previous_value, current_time_ms);
    if (std::fabs(current_value - target_value) <= 0.0001f) {
      return false;
    }
    return transitions.start_float(element_id, property, current_value,
                                   target_value, def, current_time_ms);
  }

  if (detail::style_value_type_matches(property.type,
                                       &stun::graphics::cmeta_type_color)) {
    Color previous_value;
    Color target_value;
    if (property.id == detail::StylePropertyId::BackgroundColor) {
      previous_value = previous_resolved_background;
      target_value = target_resolved_background;
    } else if (!detail::style_property_read(
                   property, previous_style, &stun::graphics::cmeta_type_color,
                   &previous_value) ||
               !detail::style_property_read(
                   property, target_style, &stun::graphics::cmeta_type_color,
                   &target_value)) {
      return false;
    }
    return transitions.start_color(element_id, property, previous_value,
                                   target_value, def, current_time_ms);
  }

  return false;
}

bool animation_spec_changed(const ComputedStyle& previous_style,
                            const ComputedStyle& current_style) {
  const auto entries_equal_ignoring_play_state =
      [](const std::vector<AnimationStyleEntry>& lhs,
         const std::vector<AnimationStyleEntry>& rhs) {
        if (lhs.size() != rhs.size()) {
          return false;
        }
        for (size_t i = 0; i < lhs.size(); ++i) {
          if (!lhs[i].equals_ignoring_play_state(rhs[i])) {
            return false;
          }
        }
        return true;
      };

  return previous_style.animation_name != current_style.animation_name ||
         std::fabs(previous_style.animation_duration_ms -
                   current_style.animation_duration_ms) > 0.001f ||
         std::fabs(previous_style.animation_delay_ms -
                   current_style.animation_delay_ms) > 0.001f ||
         previous_style.animation_timing != current_style.animation_timing ||
         std::fabs(previous_style.animation_iteration_count -
                   current_style.animation_iteration_count) > 0.001f ||
         previous_style.animation_infinite != current_style.animation_infinite ||
         previous_style.animation_fill_mode != current_style.animation_fill_mode ||
         previous_style.animation_direction != current_style.animation_direction ||
         !entries_equal_ignoring_play_state(previous_style.animations,
                                            current_style.animations);
}

bool animation_play_state_changed(const ComputedStyle& previous_style,
                                  const ComputedStyle& current_style) {
  if (previous_style.animation_play_state != current_style.animation_play_state) {
    return true;
  }
  if (previous_style.animations.size() != current_style.animations.size()) {
    return false;
  }
  for (size_t i = 0; i < previous_style.animations.size(); ++i) {
    if (previous_style.animations[i].play_state !=
        current_style.animations[i].play_state) {
      return true;
    }
  }
  return false;
}

TransitionValue animation_base_value(
    const Element& element, const ComputedStyle& style,
    const detail::StylePropertyDesc& property) {
  if (detail::style_value_type_matches(property.type, &cmeta_type_float)) {
    float value = 0.0f;
    if (detail::style_property_read(property, style, &cmeta_type_float,
                                    &value)) {
      return {&cmeta_type_float, TransitionStorage{value}};
    }
  } else if (detail::style_value_type_matches(
                 property.type, &stun::graphics::cmeta_type_color)) {
    Color value;
    if (property.id == detail::StylePropertyId::BackgroundColor) {
      value = resolved_element_background(element, style);
    } else if (!detail::style_property_read(
                   property, style, &stun::graphics::cmeta_type_color, &value)) {
      return {};
    }
    return {&stun::graphics::cmeta_type_color, TransitionStorage{value}};
  }
  return {};
}

std::vector<TypedAnimationPoint> animation_points_with_base(
    const CompiledAnimationTrack& track,
    const TransitionValue& base_value) {
  std::vector<TypedAnimationPoint> points = track.keyframes;
  if (points.empty() || !base_value.has_value()) {
    return points;
  }
  if (points.front().offset > 0.0f) {
    points.insert(points.begin(), {0.0f, base_value});
  }
  if (points.back().offset < 1.0f) {
    points.push_back({1.0f, base_value});
  }
  return points;
}

void register_element_animations(Box& box, Element* elem,
                                 StyleEngine& style_engine,
                                 float current_time_ms) {
  if (!elem || !elem->computed_style) {
    return;
  }

  const auto& style = *elem->computed_style;
  const auto element_id = reinterpret_cast<std::uintptr_t>(elem);
  box.animations().clear_element(element_id);

  const bool has_list_animations = !style.animations.empty();
  if (!has_list_animations &&
      (style.animation_name.empty() || style.animation_duration_ms <= 0.0f)) {
    return;
  }

  std::vector<AnimationStyleEntry> entries = style.animations;
  if (entries.empty()) {
    AnimationStyleEntry entry;
    entry.name = style.animation_name;
    entry.duration_ms = style.animation_duration_ms;
    entry.delay_ms = style.animation_delay_ms;
    entry.timing = style.animation_timing;
    entry.iteration_count = style.animation_iteration_count;
    entry.infinite = style.animation_infinite;
    entry.fill_mode = style.animation_fill_mode;
    entry.direction = style.animation_direction;
    entry.play_state = style.animation_play_state;
    entries.push_back(entry);
  }

  for (const auto& entry : entries) {
    if (entry.name.empty() || entry.duration_ms <= 0.0f) {
      continue;
    }

    const auto* program = style_engine.keyframes(entry.name);
    if (!program || program->tracks.empty()) {
      continue;
    }

    AnimationDef def;
    def.duration_ms = entry.duration_ms;
    def.delay_ms = entry.delay_ms;
    def.easing = entry.timing;
    def.iteration_count = entry.iteration_count;
    def.infinite = entry.infinite;
    def.fill_mode = entry.fill_mode;
    def.direction = entry.direction;
    def.play_state = entry.play_state;

    for (const auto& track : program->tracks) {
      if (!track.property || track.keyframes.empty()) {
        continue;
      }
      const TransitionValue base =
          animation_base_value(*elem, style, *track.property);
      const auto points = animation_points_with_base(track, base);
      if (!points.empty()) {
        box.animations().start_typed(element_id, *track.property, points, def,
                                     current_time_ms);
      }
    }
  }
}

} // namespace

Box::Box(stun::graphics::Renderer* renderer, BoxOptions options)
    : clipboard_(options.clipboard), theme_mode_(options.theme),
      bindings_([this]() {
        notify_dirty_style();
        notify_dirty_layout();
        notify_dirty_paint();
      }) {
  if (renderer) {
    renderer_ = std::make_unique<Renderer>(renderer);
    render_mgr_ = std::make_unique<RenderManager>(renderer_.get());
  }
  pipeline_ = std::make_unique<ViewPipeline>();
  style_engine_.append_css(R"(
    [role=checkbox] > box,
    [role=checkbox] > indicator,
    [role=checkbox] > label,
    [role=switch] > track,
    [role=switch] > thumb,
    [role=switch] > label {
      position: absolute;
      pointer-events: none;
    }
    [role=checkbox] > box {
      width: var(--checkbox-size, 20px);
      height: var(--checkbox-size, 20px);
      background-color: var(--checkbox-bg, var(--host-control-background, #ffffff));
      border-width: var(--host-control-border-width, 2px);
      border-style: solid;
      border-color: var(--checkbox-border, var(--host-control-border-color, #c8c8c8));
      border-radius: var(--checkbox-radius, var(--host-control-border-radius, 3px));
    }
    [role=checkbox]:checked > box {
      background-color: var(--checkbox-bg-checked, var(--host-control-background, var(--accent-color, #3b82f6)));
    }
    [role=checkbox] > indicator {
      color: var(--checkbox-checkmark, #ffffff);
      font-weight: 700;
      text-align: center;
    }
    [role=checkbox] > label,
    [role=switch] > label {
      background-color: transparent;
      color: var(--text-color, currentColor);
      text-align: left;
    }
    [role=switch] > track {
      width: var(--switch-width, 50px);
      height: var(--switch-height, 28px);
      background-color: var(--switch-bg-off, var(--host-control-background, #c8c8c8));
      border-width: var(--host-control-border-width, 0px);
      border-style: solid;
      border-color: var(--host-control-border-color, transparent);
      border-radius: var(--host-control-border-radius, 999px);
    }
    [role=switch]:checked > track {
      background-color: var(--switch-bg-on, var(--host-control-background, var(--accent-color, #22c55e)));
    }
    [role=switch] > thumb {
      width: var(--switch-thumb-size, auto);
      height: var(--switch-thumb-size, auto);
      background-color: var(--switch-thumb, #ffffff);
      border-radius: 999px;
    }
    [role=button] > ripple-layer,
    [role=button] > label,
    [role=button] > spinner {
      position: absolute;
      inset: 0;
      pointer-events: none;
      background-color: transparent;
    }
    [role=button] > label {
      color: var(--button-text, var(--text, var(--text-color, #f8fafc)));
      text-align: center;
    }
    [role=button][data-variant=secondary] > label,
    [role=button][data-variant=outline] > label,
    [role=button][data-variant=ghost] > label {
      color: var(--button-text, var(--text, var(--text-color, #0f172a)));
    }
    [role=button][aria-disabled=true] > label { opacity: 0.65; }
    [role=button] > spinner {
      color: var(--loading-spinner-color, var(--button-text, var(--text-color, currentColor)));
    }
    input > viewport,
    [role=textbox][aria-multiline=true] > viewport,
    input > selection-layer,
    [role=textbox][aria-multiline=true] > selection-layer,
    input > text,
    [role=textbox][aria-multiline=true] > text,
    input > placeholder,
    [role=textbox][aria-multiline=true] > placeholder,
    input > caret,
    [role=textbox][aria-multiline=true] > caret {
      position: absolute;
      inset: 0;
      pointer-events: none;
      background-color: transparent;
    }
    input > viewport,
    [role=textbox][aria-multiline=true] > viewport {
      overflow: hidden;
    }
    input > selection-layer {
      background-color: var(--selection-bg, var(--input-selection-bg, rgba(100,149,237,0.5)));
    }
    [role=textbox][aria-multiline=true] > selection-layer {
      background-color: var(--selection-bg, var(--textarea-selection-bg, rgba(100,149,237,0.5)));
    }
    input > text { color: var(--input-text, currentColor); }
    [role=textbox][aria-multiline=true] > text { color: var(--textarea-text, currentColor); }
    input > placeholder { color: var(--input-placeholder, #a0a0a0); }
    [role=textbox][aria-multiline=true] > placeholder { color: var(--textarea-placeholder, #a0a0a0); }
    input > caret {
      background-color: var(--input-cursor, var(--caret-color, currentColor));
    }
    [role=textbox][aria-multiline=true] > caret {
      background-color: var(--textarea-cursor, var(--caret-color, currentColor));
    }
    [role=slider] > track {
      position: absolute;
      pointer-events: none;
      height: var(--track-height, 4px);
      background-color: var(--track-bg, #e5e7eb);
      border-radius: 999px;
    }
    [role=slider] > fill {
      position: absolute;
      pointer-events: none;
      height: var(--track-height, 4px);
      background-color: var(--track-fill, #3b82f6);
      border-radius: 999px;
    }
    [role=slider] > thumb {
      position: absolute;
      pointer-events: none;
      width: var(--thumb-size, 20px);
      height: var(--thumb-size, 20px);
      background-color: var(--thumb-bg, #ffffff);
      border: 2px solid var(--thumb-border, #c8c8c8);
      border-radius: 999px;
    }
    [role=slider] > value {
      position: absolute;
      pointer-events: none;
      background-color: transparent;
      text-align: center;
    }
    [role=progressbar] > track {
      position: absolute;
      pointer-events: none;
      height: var(--progress-height, 8px);
      background-color: var(--progress-bg, #e5e7eb);
      border-radius: var(--progress-border-radius, 4px);
    }
    [role=progressbar] > fill {
      position: absolute;
      pointer-events: none;
      height: var(--progress-height, 8px);
      background-color: var(--progress-fill, #3b82f6);
      border-radius: var(--progress-border-radius, 4px);
    }
  )");

  const auto theme_result = style_engine_.load_stylesheet(
      std::string(detail::default_theme_css()), default_theme_load_options());
  if (!theme_result.applied) {
    throw std::runtime_error("failed to load gUIkits default theme");
  }
  if (options.utility_jit == UtilityJitMode::BuiltIn) {
    enable_utility_jit(detail::builtin_utility_catalog(),
                       options.utility_limits);
  }
}

Box::~Box() {
  for (auto& elem_ptr : elements_) {
    elem_ptr->widget = nullptr;
  }
}

bool Box::has_view_root() const {
  return root_ != nullptr;
}

bool Box::needs_style_stage() const {
  return dirty_style_;
}

bool Box::needs_layout_stage() const {
  return dirty_layout_;
}

bool Box::needs_render_stage() const {
  return render_mgr_ && dirty_paint_;
}

void Box::run_style_stage() {
  const auto submitted_revision = style_request_revision_;
  sync_utility_stylesheet();
  compute_styles(root_);
  if (style_request_revision_ == submitted_revision) {
    dirty_style_ = false;
  }
}

void Box::run_layout_stage() {
  const auto submitted_revision = layout_request_revision_;
  root_->set_x(0);
  root_->set_y(0);
  LayoutManager::sync_to_flex(root_, viewport_width_, viewport_height_);
  LayoutManager::perform_layout(root_);
  snapshot_sticky_layout(root_);
  if (layout_request_revision_ == submitted_revision) {
    dirty_layout_ = false;
  }
}

void Box::run_layout_semantics_stage() {
  sync_layout_dependent_widget_semantics(root_);
}

bool Box::run_container_query_stage() {
  return reconcile_container_queries(root_, container_widths_);
}

void Box::run_positioning_stage() {
  adjust_positioned_layout(root_, viewport_width_, viewport_height_);
}

RenderFrame Box::make_render_frame() const {
  RenderFrame frame;
  frame.root = root_;
  frame.viewport = {viewport_width_, viewport_height_, 1.0f};
  return frame;
}

void Box::run_render_stage() {
  // Recording and backend callbacks can request another frame while this one submits.
  const auto submitted_revision = paint_request_revision_;
  render_mgr_->render_frame(make_render_frame());
  if (paint_request_revision_ == submitted_revision) {
    dirty_paint_ = false;
  }
}

void Box::load_css(const std::string& css) {
  style_engine_.append_css(css);
  if (root_) root_->mark_style_dirty();
}

CssLoadResult Box::load_stylesheet(const std::string& css,
                                   const CssLoadOptions& options) {
  auto result = style_engine_.load_stylesheet(css, options);
  if (result.applied && root_) {
    root_->mark_style_dirty();
  }
  return result;
}

CssLoadResult Box::replace_stylesheet(StylesheetId stylesheet_id,
                                      const std::string& css,
                                      const CssLoadOptions& options) {
  auto result = style_engine_.replace_stylesheet(stylesheet_id, css, options);
  if (result.applied && root_) {
    root_->mark_style_dirty();
  }
  return result;
}

bool Box::remove_stylesheet(StylesheetId stylesheet_id) {
  const bool removed = style_engine_.remove_stylesheet(stylesheet_id);
  if (removed && root_) {
    root_->mark_style_dirty();
  }
  return removed;
}

void Box::enable_utility_jit(nlohmann::json utility_whitelist,
                             tailwind::UtilityJitOptions options) {
  enable_utility_jit(std::make_shared<const tailwind::UtilityCatalog>(
                         std::move(utility_whitelist)),
                     options);
}

void Box::enable_utility_jit(
    std::shared_ptr<const tailwind::UtilityCatalog> utility_catalog,
    tailwind::UtilityJitOptions options) {
  auto next_jit = std::make_unique<tailwind::UtilityJit>(
      std::move(utility_catalog), options);

  std::vector<Element*> pending;
  if (root_) {
    pending.push_back(root_);
  }
  while (!pending.empty()) {
    Element* element = pending.back();
    pending.pop_back();
    for (const auto& token : element->utility_names()) {
      if (!next_jit->contains(token)) {
        throw std::invalid_argument(
            "active explicit utility is absent from the new catalog: " +
            token);
      }
    }
    for (auto* child : element->children()) {
      if (child) {
        pending.push_back(static_cast<Element*>(child));
      }
    }
  }

  const auto load_options = tailwind_jit_load_options();
  const CssLoadResult slot = utility_stylesheet_id_ == 0
      ? style_engine_.load_stylesheet("", load_options)
      : style_engine_.replace_stylesheet(utility_stylesheet_id_, "",
                                         load_options);
  if (!slot.applied) {
    throw std::runtime_error("failed to reserve Tailwind JIT stylesheet");
  }

  utility_jit_ = std::move(next_jit);
  utility_stylesheet_id_ = slot.stylesheet_id;
  utility_applied_revision_ = 0;
  utility_tree_dirty_ = true;
  missing_utility_tokens_.clear();
  if (root_) {
    root_->mark_style_dirty();
  }
}

void Box::disable_utility_jit() {
  if (utility_stylesheet_id_ != 0) {
    style_engine_.remove_stylesheet(utility_stylesheet_id_);
  }
  utility_jit_.reset();
  utility_stylesheet_id_ = 0;
  utility_applied_revision_ = 0;
  utility_tree_dirty_ = false;
  missing_utility_tokens_.clear();
  if (root_) {
    root_->mark_style_dirty();
  }
}

void Box::notify_utility_tree_changed() {
  if (utility_jit_) {
    utility_tree_dirty_ = true;
  }
}

void Box::validate_utility_token(std::string_view token) const {
  if (!utility_jit_) {
    throw std::logic_error("explicit utilities require an enabled utility JIT");
  }
  if (!utility_jit_->contains(token)) {
    throw std::invalid_argument("unknown explicit utility token: " +
                                std::string(token));
  }
}

bool Box::owns_element(const Element* element) const {
  return element && element->owner_box_ == this;
}

void Box::sync_utility_stylesheet() {
  if (!utility_jit_ || !utility_tree_dirty_) {
    return;
  }

  std::unordered_set<std::string> active_tokens;
  std::vector<std::string> missing_required;
  std::vector<Element*> pending;
  if (root_) {
    pending.push_back(root_);
  }
  while (!pending.empty()) {
    Element* elem = pending.back();
    pending.pop_back();
    for (const auto& token : elem->class_names()) {
      if (utility_jit_->contains(token)) {
        active_tokens.insert(token);
      }
    }
    for (const auto& token : elem->utility_names()) {
      if (!utility_jit_->contains(token)) {
        missing_required.push_back(token);
      }
    }
    for (auto* child : elem->children()) {
      if (child) {
        pending.push_back(static_cast<Element*>(child));
      }
    }
  }

  std::sort(missing_required.begin(), missing_required.end());
  missing_required.erase(
      std::unique(missing_required.begin(), missing_required.end()),
      missing_required.end());
  missing_utility_tokens_ = missing_required;
  if (!missing_required.empty()) {
    throw std::runtime_error("explicit utility is absent from the active catalog: " +
                             missing_required.front());
  }

  std::vector<std::string> tokens(active_tokens.begin(), active_tokens.end());
  std::sort(tokens.begin(), tokens.end());
  const auto compiled = utility_jit_->replace_tokens(tokens);
  missing_utility_tokens_ = compiled.missing_tokens;
  utility_tree_dirty_ = false;
  if (compiled.revision == utility_applied_revision_) {
    return;
  }

  if (utility_stylesheet_id_ == 0) {
    utility_tree_dirty_ = true;
    throw std::logic_error("Tailwind JIT stylesheet slot is missing");
  }

  const auto load_options = tailwind_jit_load_options();
  const CssLoadResult load_result = style_engine_.replace_stylesheet(
      utility_stylesheet_id_, compiled.stylesheet, load_options);
  if (!load_result.applied) {
    utility_tree_dirty_ = true;
    throw std::runtime_error("failed to apply Tailwind JIT stylesheet");
  }
  utility_applied_revision_ = compiled.revision;
}

void Box::deactivate_subtree(Element* root) {
  if (!root) {
    return;
  }
  events_.detach_subtree(root);
  std::vector<Element*> pending{root};
  while (!pending.empty()) {
    Element* element = pending.back();
    pending.pop_back();
    element->set_hover(false);
    element->set_active(false);
    element->set_focus(false);
    element->set_focus_visible(false);
    element->set_state("focus-within", false);
    const auto element_id = reinterpret_cast<std::uintptr_t>(element);
    transitions_.clear_element(element_id);
    animations_.clear_element(element_id);
    for (auto* child : element->children()) {
      pending.push_back(static_cast<Element*>(child));
    }
  }
}

bool Box::register_font(const std::string& family, const std::string& path) {
  text_measure_cache_.clear();
  return renderer_ && renderer_->register_font(family, path);
}

void Box::unregister_font(const std::string& family) {
  text_measure_cache_.clear();
  if (renderer_) {
    renderer_->unregister_font(family);
  }
}

bool Box::measure_text(const std::string &text, const std::string &family,
                       float size, bool bold, stun::graphics::TextMetrics &metrics) const {
  return renderer_ && renderer_->measure_text(text, family, size, bold, metrics);
}

bool Box::cached_measure_text_cb(void* user, const std::string& text,
                                 const std::string& family, float font_size,
                                 bool bold, float& out_width) {
  const auto* box = static_cast<const Box*>(user);
  if (!box || !box->renderer_) {
    return false;
  }
  // Cache short UI strings (labels, buttons, tokens) by (family|size|bold|text).
  if (text.size() <= 160U) {
    const int size_tenths = static_cast<int>(std::lround(font_size * 10.0f));
    std::string key;
    key.reserve(family.size() + text.size() + 20U);
    key.append(family);
    key.push_back('|');
    key.append(std::to_string(size_tenths));
    key.push_back(bold ? 'B' : 'R');
    key.push_back('|');
    key.append(text);
    const auto found = box->text_measure_cache_.find(key);
    if (found != box->text_measure_cache_.end()) {
      out_width = found->second;
      return true;
    }
    stun::graphics::TextMetrics metrics{};
    if (!box->renderer_->measure_text(text, family, font_size, bold, metrics)) {
      return false;
    }
    if (box->text_measure_cache_.size() >= 4096U) {
      box->text_measure_cache_.clear();
    }
    box->text_measure_cache_.emplace(std::move(key), metrics.width);
    out_width = metrics.width;
    return true;
  }
  stun::graphics::TextMetrics metrics{};
  if (!box->renderer_->measure_text(text, family, font_size, bold, metrics)) {
    return false;
  }
  out_width = metrics.width;
  return true;
}

void Box::set_variable(const std::string& name, const std::string& value) {
  if (root_) {
    root_->set_custom_property(name, value);
  }
}

void Box::adopt_detached_elements(std::vector<std::unique_ptr<Element>>&& staged) {
  // Every staged element must be an id-less application element whose parent,
  // if any, belongs to this batch. All validation/allocation occurs before
  // moving a single owning pointer into the Box.
  std::unordered_set<Element*> batch;
  batch.reserve(staged.size());
  for (const auto& element : staged) {
    if (!element || element->owner_box_ || element->is_widget_owned() ||
        element->widget || !element->id().empty() ||
        !batch.insert(element.get()).second) {
      throw std::invalid_argument("invalid detached Element admission");
    }
  }
  for (const auto& element : staged) {
    Element* parent = element->parent_elem();
    if (parent && !batch.count(parent)) {
      throw std::invalid_argument("detached Element has foreign parent");
    }
  }
  if (staged.size() > elements_.max_size() - elements_.size()) {
    throw std::length_error("detached Element batch exceeds Box capacity");
  }
  elements_.reserve(elements_.size() + staged.size());
  for (auto& element : staged) {
    element->owner_box_ = this;
    elements_.push_back(std::move(element));
  }
}

bool Box::retire_detached_elements(const std::vector<Element*>& candidates) noexcept {
  if (candidates.empty()) return true;
  try {
    // Check Box ownership before dereferencing any candidate: repeated or
    // foreign/stale pointers must never trigger a partial reclamation.
    std::unordered_set<Element*> batch;
    batch.reserve(candidates.size());
    for (Element* element : candidates) {
      if (!element || !batch.insert(element).second) return false;
    }
    std::size_t found = 0;
    for (const auto& owned : elements_) {
      if (batch.count(owned.get())) ++found;
    }
    if (found != batch.size()) return false;

    std::vector<Element*> roots;
    roots.reserve(batch.size());
    for (Element* element : candidates) {
      if (element->owner_box_ != this || element->is_widget_owned() ||
          element->widget || !element->id().empty()) return false;
      Element* parent = element->parent_elem();
      if (!parent) roots.push_back(element);
      else if (!batch.count(parent)) return false;
      for (auto* child : element->children()) {
        auto* contained = dynamic_cast<Element*>(child);
        if (!contained || !batch.count(contained)) return false;
      }
    }
    if (roots.empty()) return false;

    // Focus-out callbacks may run application code. Deactivate while every
    // Element remains owned, then verify the subtree again before deletion.
    for (Element* root : roots) deactivate_subtree(root);
    for (Element* element : candidates) {
      if (element->owner_box_ != this || element->is_widget_owned() ||
          element->widget || !element->id().empty()) return false;
      Element* parent = element->parent_elem();
      if (parent && !batch.count(parent)) return false;
      for (auto* child : element->children()) {
        auto* contained = dynamic_cast<Element*>(child);
        if (!contained || !batch.count(contained)) return false;
      }
    }
    for (Element* element : candidates) {
      styled_elements_.erase(reinterpret_cast<std::uintptr_t>(element));
      container_widths_.erase(element);
      style_engine_.forget_element(element);
    }
    elements_.erase(
        std::remove_if(elements_.begin(), elements_.end(),
                       [&batch](const std::unique_ptr<Element>& element) {
                         return batch.count(element.get()) != 0;
                       }),
        elements_.end());
    notify_utility_tree_changed();
    return true;
  } catch (...) {
    // On allocation / event-detachment failure, retain ownership in Box.
    return false;
  }
}

bool Box::stage_owned_nodes(OwnedNodeMap &nodes) const {
  nodes.reserve(elements_.size());
  for (const auto &element : elements_) {
    if (!element || !nodes.emplace(element.get(), element.get()).second) {
      return false;
    }
  }
  return true;
}

BoxSubtreeBorrowSnapshot
Box::inspect_subtree_borrowers(const Element *subtree_root) const noexcept {
  BoxSubtreeBorrowSnapshot result;
  if (std::this_thread::get_id() != owning_thread_) {
    result.error = BoxSubtreeBorrowErrorCode::WrongThread;
    return result;
  }
  if (!subtree_root || subtree_root == root_) {
    result.error = BoxSubtreeBorrowErrorCode::InvalidRoot;
    return result;
  }

  try {
    OwnedNodeMap owned_nodes;
    if (!stage_owned_nodes(owned_nodes)) {
      result.error = BoxSubtreeBorrowErrorCode::InconsistentTree;
      return result;
    }
    // Check borrowed addresses against the Box's current owner store before
    // reading ancestry. Staged nodes must reach the mounted root.
    auto ancestor = owned_nodes.find(subtree_root);
    std::size_t hops = 0;
    while (ancestor != owned_nodes.end() && ancestor->second != root_ &&
           hops++ < owned_nodes.size()) {
      ancestor = owned_nodes.find(ancestor->second->parent());
    }
    if (ancestor == owned_nodes.end() || ancestor->second != root_) {
      result.error = BoxSubtreeBorrowErrorCode::InvalidRoot;
      return result;
    }
    result.native_event_dispatching = events_.is_dispatching();
    result.layout_or_widget_traversal_active = borrowed_tree_depth_ != 0;

    // Bounded temporary set of ACTUALLY live descendants. This includes
    // Widget-owned internal parts as well as Box-owned compiled Elements,
    // so event focus/capture pointing into a Widget part is never missed.
    // The set is never persisted as a second runtime ownership index.
    constexpr std::size_t kMaximumPartsPerWidget = 1024;
    constexpr std::size_t kExtraStructuralBudget = 256;
    const auto max_size = std::numeric_limits<std::size_t>::max();
    if (elements_.size() > max_size - kExtraStructuralBudget ||
        widgets_.size() >
            (max_size - kExtraStructuralBudget - elements_.size()) /
                kMaximumPartsPerWidget) {
      result.error = BoxSubtreeBorrowErrorCode::InconsistentTree;
      return result;
    }
    const std::size_t budget = elements_.size() +
        widgets_.size() * kMaximumPartsPerWidget + kExtraStructuralBudget;
    std::vector<const Element *> pending{subtree_root};
    std::unordered_set<const Element *> visited;
    while (!pending.empty()) {
      if (pending.size() > budget || visited.size() >= budget) {
        result.error = BoxSubtreeBorrowErrorCode::InconsistentTree;
        return result;
      }
      const Element *element = pending.back();
      pending.pop_back();
      if (!element || !visited.insert(element).second) {
        result.error = BoxSubtreeBorrowErrorCode::InconsistentTree;
        return result;
      }
      ++result.mounted_elements;
      if (element->is_widget_owned()) ++result.widget_owned_parts;
      const auto address = reinterpret_cast<std::uintptr_t>(element);
      if (transitions_.retains_element(address)) ++result.retained_transition_elements;
      if (animations_.retains_element(address)) ++result.retained_animation_elements;
      result.styled_element_cache_entries += styled_elements_.count(address);
      result.container_width_cache_entries += container_widths_.count(element);
      if (element->widget) ++result.widget_hosts;
      if (bindings_.has_binding_target(element)) ++result.binding_targets;
      if (element->click_callback()) ++result.native_click_callbacks;
      if (element->is_focus() || element->is_hover() || element->is_active())
        result.local_interaction_state = true;

      for (const auto *child : element->children()) {
        const auto owner = owned_nodes.find(child);
        if (owner == owned_nodes.end() || owner->second->parent() != element) {
          result.error = BoxSubtreeBorrowErrorCode::InconsistentTree;
          return result;
        }
        pending.push_back(owner->second);
      }
    }
    std::size_t owned_widget_hosts = 0;
    for (const auto& widget : widgets_) {
      const auto* host = widget->host_element_;
      if (visited.count(host) == 0) {
        if (const auto* tabs = dynamic_cast<const TabsWidget*>(widget.get())) {
          for (const auto& tab : tabs->tabs()) {
            result.outside_tab_page_borrows += visited.count(tab.page);
          }
          if (tabs->on_change_) ++result.outside_tab_change_callbacks;
        }
        continue;
      }
      if (host->widget != widget.get()) {
        result.error = BoxSubtreeBorrowErrorCode::InconsistentTree;
        return result;
      }
      ++owned_widget_hosts;
      // External editable widgets and subclasses can own observer storage
      // outside these two built-in implementations.
      const auto& widget_type = typeid(*host->widget);
      if (widget_type == typeid(InputWidget)) {
        const auto& input = static_cast<const InputWidget&>(*widget);
        result.widget_edit_observers += input.edit_observers_.size();
        result.widget_edit_notification_active |= input.edit_notification_depth_ != 0;
      } else if (widget_type == typeid(TextAreaWidget)) {
        const auto& text = static_cast<const TextAreaWidget&>(*widget);
        result.widget_edit_observers += text.edit_observers_.size();
        result.widget_edit_notification_active |= text.edit_notification_depth_ != 0;
      } else if (dynamic_cast<const TextValueWidget*>(widget.get())) {
        result.widget_edit_observers_unknown = true;
      }
    }
    if (owned_widget_hosts != result.widget_hosts) {
      result.error = BoxSubtreeBorrowErrorCode::InconsistentTree;
      return result;
    }

    result.focused_descendant =
        visited.count(events_.focused_element()) != 0;
    result.hovered_descendant =
        visited.count(events_.hovered_element()) != 0;
    result.active_pointer_descendant =
        visited.count(events_.active_element()) != 0;
    result.captured_descendant =
        visited.count(events_.capturing_element()) != 0;
    for (const Element *host : active_widgets_) {
      if (visited.count(host) != 0) ++result.active_widget_hosts;
    }
    for (const Element *host : keyed_repeater_hosts_) {
      if (visited.count(host) != 0) ++result.keyed_repeater_hosts;
    }
    for (const auto& owner : elements_) {
      if (owner->click_callback() && visited.count(owner.get()) == 0) {
        ++result.outside_native_click_callbacks;
      }
    }
    result.box_event_callbacks = events_.global_callback_count();
    return result;
  } catch (...) {
    result.error = BoxSubtreeBorrowErrorCode::AllocationFailed;
    return result;
  }
}

bool Box::retire_unbound_structural_subtree(
    const std::string &root_id) noexcept {
  return retire_structural_subtree_impl(root_id, false);
}

bool Box::retire_bound_structural_subtree(
    const std::string &root_id) noexcept {
  return retire_structural_subtree_impl(root_id, true);
}

bool Box::retire_structural_subtree_impl(
    const std::string &root_id, bool discard_owned_bindings) noexcept {
  if (std::this_thread::get_id() != owning_thread_ || root_id.empty() ||
      compiled_program_installed_ || events_.is_dispatching() ||
      borrowed_tree_depth_ != 0) return false;
  try {
    const auto indexed = elements_by_id_.find(root_id);
    if (indexed == elements_by_id_.end()) return false;
    Element *root = indexed->second.element;
    if (!root || root == root_ || !owns_element(root)) return false;
    Element *parent = root->parent_elem();
    if (!parent || !owns_element(parent) || parent->is_widget_owned() ||
        parent->widget) return false;
    // An indexed, Box-owned Element is not necessarily mounted: callers may
    // have staged detached nodes using Box::create(). Retire only a subtree
    // with an ancestry chain that actually reaches this Box's live root.
    Element *ancestor = parent;
    std::size_t steps = 0;
    while (ancestor != root_) {
      if (!ancestor || ++steps > elements_.size()) return false;
      ancestor = ancestor->parent_elem();
    }
    // The preceding bounded chain validation proves root reaches root_.
    // Never inspect ancestors above the UI root, even in malformed graphs.
    for (Element *current = root;; current = current->parent_elem()) {
      if (keyed_repeater_hosts_.count(current) != 0) return false;
      if (current == root_) break;
    }

    // Prepare a complete ownership ledger before changing the live tree.
    // Detect foreign/shared nodes and cycles instead of deleting a prefix.
    std::unordered_set<Element *> batch;
    std::vector<Element *> ordered{root};
    batch.reserve(elements_.size());
    for (std::size_t i = 0; i < ordered.size(); ++i) {
      Element *element = ordered[i];
      if (!element || !batch.insert(element).second ||
          batch.size() > elements_.size()) return false;
      if (element->owner_box_ != this || element->is_widget_owned() ||
          element->widget || element->click_callback() ||
          (!discard_owned_bindings && bindings_.has_binding_target(element)) ||
          keyed_repeater_hosts_.count(element) != 0 ||
          std::find(active_widgets_.begin(), active_widgets_.end(), element) !=
              active_widgets_.end())
        return false;
      // The immutable application-wide controller handler table cannot be
      // edited in place. Refuse ANY compiled event-bearing node instead of
      // leaving a handler which can address a retired Element ID.
      static constexpr const char *handlers[] = {
          "data-guikits-on-click", "data-guikits-on-mouse_move",
          "data-guikits-on-mouse_down", "data-guikits-on-mouse_up",
          "data-guikits-on-mouse_wheel", "data-guikits-on-key_down",
          "data-guikits-on-key_up", "data-guikits-on-text_input",
          "data-guikits-on-focus_in", "data-guikits-on-focus_out",
          "data-guikits-on-composition_start",
          "data-guikits-on-composition_update",
          "data-guikits-on-composition_end"};
      for (const char *handler : handlers)
        if (element->has_attribute(handler)) return false;
      if (element->is_focus() || element->is_active() ||
          element->is_hover()) return false;
      if (!element->id().empty()) {
        const auto entry = elements_by_id_.find(element->id());
        if (entry == elements_by_id_.end() ||
            entry->second.element != element) return false;
      }
      if (i != 0 && !batch.count(element->parent_elem())) return false;
      for (auto *node : element->children()) {
        auto *child = dynamic_cast<Element *>(node);
        if (!child || child->parent_elem() != element) return false;
        ordered.push_back(child);
      }
    }

    const auto live_event_pointer = [&batch](Element *element) {
      return element != nullptr && batch.count(element) != 0;
    };
    if (live_event_pointer(events_.focused_element()) ||
        live_event_pointer(events_.hovered_element()) ||
        live_event_pointer(events_.active_element()) ||
        live_event_pointer(events_.capturing_element()))
      return false;

    std::size_t owned = 0;
    for (const auto &element : elements_)
      if (batch.count(element.get())) ++owned;
    if (owned != batch.size() || !bindings_.can_retire_target_set(batch))
      return false;

    // Commit: no callbacks, no new container allocations. Binding record
    // cleanup intentionally does not restore properties into soon-to-be-
    // destroyed Element targets. Its no-throw erase retires the ownership
    // keys before old Element pointers can become invalid.
    if (discard_owned_bindings)
      bindings_.discard_retired_target_set(batch);

    // Detach all parent
    // pointers first to avoid destruction order depending on vector layout.
    parent->remove_child(root);
    for (auto it = ordered.rbegin(); it != ordered.rend(); ++it) {
      Element *element = *it;
      while (element->child_count() != 0)
        element->remove_child_at(element->child_count() - 1);
    }
    for (Element *element : ordered) {
      if (!element->id().empty())
        elements_by_id_.erase(element->id());
      const auto address = reinterpret_cast<std::uintptr_t>(element);
      transitions_.clear_element(address);
      animations_.clear_element(address);
      styled_elements_.erase(address);
      container_widths_.erase(element);
      style_engine_.forget_element(element);
    }
    elements_.erase(std::remove_if(elements_.begin(), elements_.end(),
                     [&batch](const std::unique_ptr<Element> &element) {
                       return batch.count(element.get()) != 0;
                     }), elements_.end());
    notify_utility_tree_changed();
    return true;
  } catch (...) {
    // All operations that may allocate are confined to the read-only
    // preflight. Do not publish a partially admitted retirement.
    return false;
  }
}

// M2e: the linked Widget owns only semantic LEAF identities; the Box owns
// their Element storage and the single live topology. This does not relax
// compiled XML subtree/Widget teardown guards (#298/#375).
BoxWidgetPartError Box::reconcile_widget_parts(
    Widget &widget,
    const std::vector<WidgetSemanticPart> &desired) noexcept {
  if (std::this_thread::get_id() != owning_thread_)
    return BoxWidgetPartError::WrongThread;
  if (events_.is_dispatching() || borrowed_tree_depth_ != 0)
    return BoxWidgetPartError::Busy;
  constexpr std::size_t kMaximumParts = 1024;
  if (desired.size() > kMaximumParts)
    return BoxWidgetPartError::CapacityExceeded;

  try {
    Element *host = widget.host_element_;
    if (!host || !owns_element(host) || host->widget != &widget ||
        !host->parent_elem() ||
        std::find_if(widgets_.begin(), widgets_.end(),
                     [&](const std::unique_ptr<Widget> &ptr) {
                       return ptr.get() == &widget;
                     }) == widgets_.end() ||
        std::find(active_widgets_.begin(), active_widgets_.end(), host) ==
            active_widgets_.end() ||
        host->is_widget_owned() ||
        host->child_count() != widget.parts_.size())
      return BoxWidgetPartError::InvalidHost;

    // The host must actually be mounted. A staged (or retired) host must
    // never admit a new Widget part by pointer identity alone.
    Element *ancestor = host;
    std::size_t hops = 0;
    while (ancestor != root_) {
      if (!ancestor || ++hops > elements_.size())
        return BoxWidgetPartError::InvalidHost;
      ancestor = ancestor->parent_elem();
    }

    std::unordered_set<Element *> original;
    original.reserve(widget.parts_.size());
    for (const auto &[key, part] : widget.parts_) {
      if (!part || !original.insert(part).second ||
          part->owner_box_ != this || part->parent_elem() != host ||
          !part->is_widget_owned() || part->widget ||
          !part->id().empty() || part->child_count() != 0 ||
          !part->attribute("part") ||
          Symbol(*part->attribute("part")) != key)
        return BoxWidgetPartError::InvalidHost;
    }
    for (auto *item : host->children())
      if (!original.count(static_cast<Element *>(item)))
        return BoxWidgetPartError::InvalidHost;

    const auto safe_name = [](const std::string &name, std::size_t maximum) {
      if (name.empty() || name.size() > maximum) return false;
      for (const unsigned char ch : name)
        if (ch < 0x20 || ch == 0x7f) return false;
      return true;
    };
    const auto safe_tag = [](const std::string &tag) {
      if (tag.empty() || tag.size() > 48) return false;
      for (const char ch : tag)
        if (!((ch >= 'a' && ch <= 'z') ||
              (ch >= '0' && ch <= '9') || ch == '-')) return false;
      return true;
    };
    std::unordered_map<Symbol, Element *, SymbolHash> next;
    next.reserve(desired.size());
    std::vector<std::unique_ptr<Element>> staged;
    staged.reserve(desired.size());
    std::vector<stun::tree::Node::RawPtr> children;
    children.reserve(desired.size());
    std::unordered_set<Element *> retained;
    retained.reserve(desired.size());
    for (const auto &spec : desired) {
      if (!safe_name(spec.name, 192) || !safe_tag(spec.tag) ||
          spec.attributes.size() > 16)
        return BoxWidgetPartError::InvalidSpec;
      std::unordered_set<std::string> attribute_names;
      attribute_names.reserve(spec.attributes.size());
      for (const auto &[name, value] : spec.attributes) {
        if (!safe_name(name, 64) || value.size() > 512 ||
            !(name == "role" || name.rfind("data-", 0) == 0 ||
              name.rfind("aria-", 0) == 0) ||
            name.rfind("data-guikits-on-", 0) == 0 ||
            !attribute_names.insert(name).second)
          return BoxWidgetPartError::InvalidSpec;
      }
      const Symbol key(spec.name);
      Element *part = nullptr;
      if (const auto found = widget.parts_.find(key);
          found != widget.parts_.end()) {
        part = found->second;
        // Stable name cannot silently change widget semantic role/tag.
        if (!part || part->tag() != spec.tag ||
            !part->attribute("part") ||
            *part->attribute("part") != spec.name)
          return BoxWidgetPartError::InvalidSpec;
        retained.insert(part);
      } else {
        auto fresh = std::make_unique<Element>();
        fresh->set_tag(spec.tag);
        fresh->ownership_ = ElementOwnership::Widget;
        fresh->set_attribute("part", spec.name);
        fresh->set_attribute("aria-hidden", "true");
        for (const auto &[name, value] : spec.attributes)
          fresh->set_attribute(name, value);
        part = fresh.get();
        staged.push_back(std::move(fresh));
      }
      if (!next.emplace(key, part).second)
        return BoxWidgetPartError::InvalidSpec;
      children.push_back(part);
    }

    // The event dispatcher, compiled Binding evaluator and layout/render
    // may borrow a leaf even when the Widget itself has no pointer capture.
    // Fail CLOSED; never fake safe unmount by hiding the part.
    std::unordered_set<Element *> retiring;
    retiring.reserve(widget.parts_.size());
    for (const auto &[name, part] : widget.parts_) {
      if (retained.count(part)) continue;
      // GraphCanvas captures the HOST while its node/port gesture is active.
      // The borrowed semantic target may be logically hidden after a
      // document replacement, but removing it before MouseUp/FocusOut
      // would race the active Widget interaction owner.
      if (events_.capturing_element() == host ||
          events_.active_element() == host ||
          widget.wants_mouse_capture())
        return BoxWidgetPartError::BorrowedPart;
      if (part->is_focus() || part->is_hover() || part->is_active() ||
          part->click_callback() || bindings_.has_binding_target(part) ||
          keyed_repeater_hosts_.count(part) != 0 ||
          part == events_.focused_element() ||
          part == events_.hovered_element() ||
          part == events_.active_element() ||
          part == events_.capturing_element())
        return BoxWidgetPartError::BorrowedPart;
      static constexpr const char *handlers[] = {
          "data-guikits-on-click", "data-guikits-on-mouse_move",
          "data-guikits-on-mouse_down", "data-guikits-on-mouse_up",
          "data-guikits-on-mouse_wheel", "data-guikits-on-key_down",
          "data-guikits-on-key_up", "data-guikits-on-text_input",
          "data-guikits-on-focus_in", "data-guikits-on-focus_out",
          "data-guikits-on-composition_start",
          "data-guikits-on-composition_update",
          "data-guikits-on-composition_end"};
      for (const char *handler : handlers)
        if (part->has_attribute(handler))
          return BoxWidgetPartError::BorrowedPart;
      retiring.insert(part);
    }
    // Geometry-only changes retain the entire part tree, identity and style
    // caches instead of producing an unnecessary tree-layout revision.
    bool same_order = staged.empty() && retiring.empty() &&
                      children.size() == host->child_count();
    if (same_order)
      for (std::size_t i = 0; i < children.size(); ++i)
        if (host->children()[i] != children[i]) { same_order = false; break; }
    if (same_order) return BoxWidgetPartError::None;

    // Rebuild full ownership maps before touching the active tree. Failure
    // here retains the entire old topology and Widget::parts_ map.
    if (elements_.size() > elements_.max_size() - staged.size())
      return BoxWidgetPartError::CapacityExceeded;
    elements_.reserve(elements_.size() + staged.size());

    // The underlying Group replacement preallocates its child vector and
    // swaps ONLY after the allocation succeeded, preserving old topology
    // across bad_alloc. New nodes are still local unique_ptrs until success.
    for (auto &item : staged) item->owner_box_ = this;
    host->stun::tree::Group::replace_children_prevalidated(children);
    for (auto &item : staged) elements_.push_back(std::move(item));
    widget.parts_.swap(next);
    // No external application callback, CMake/DLL runtime or new
    // allocation is invoked while retiring the old, unborrowed leaves.
    for (Element *part : retiring) {
      const auto address = reinterpret_cast<std::uintptr_t>(part);
      transitions_.clear_element(address);
      animations_.clear_element(address);
      styled_elements_.erase(address);
      container_widths_.erase(part);
      style_engine_.forget_element(part);
    }
    elements_.erase(
        std::remove_if(elements_.begin(), elements_.end(),
                       [&](const std::unique_ptr<Element> &element) {
                         return retiring.count(element.get()) != 0;
                       }), elements_.end());
    host->mark_tree_structure_dirty();
    host->mark_paint_dirty();
    return BoxWidgetPartError::None;
  } catch (...) {
    return BoxWidgetPartError::AllocationFailed;
  }
}

void Box::refresh_dynamic_widget_parts() noexcept {
  if (std::this_thread::get_id() != owning_thread_ ||
      borrowed_tree_depth_ != 0 || events_.is_dispatching() ||
      refreshing_widget_parts_ || !root_) return;
  refreshing_widget_parts_ = true;
  // callbacks are trusted LINKED widgets; their descriptors are copied
  // before the owner commits anything. Never call them from the mutation
  // itself, so no incomplete Widget parts can become externally visible.
  for (Element *host : active_widgets_) {
    if (!host || !host->widget) continue;
    Widget &widget = *host->widget;
    try {
      const auto epoch = widget.dynamic_parts_revision();
      if (!epoch || epoch == widget.last_semantic_part_revision_) continue;
      const auto desired = widget.desired_dynamic_parts();
      if (widget.dynamic_parts_revision() != epoch) continue;
      const auto status = reconcile_widget_parts(widget, desired);
      widget_part_error_ = status;
      if (status == BoxWidgetPartError::None)
        widget.last_semantic_part_revision_ = epoch;
    } catch (...) {
      widget_part_error_ = BoxWidgetPartError::AllocationFailed;
    }
  }
  refreshing_widget_parts_ = false;
}

Element* Box::create(const std::string& tag, const std::string& id) {
  auto elem = std::make_unique<Element>();
  elem->set_tag(tag);
  elem->owner_box_ = this;
  Element* ptr = elem.get();
  elements_.push_back(std::move(elem));
  ptr->set_element_id(id);
  return ptr;
}

Element* Box::create_with_widget(const std::string& tag,
                                 std::unique_ptr<Widget> widget,
                                 const std::string& id) {
  Element* elem = create(tag, id);
  Widget* widget_ptr = widget.get();
  elem->widget = widget_ptr;
  elem->focusable = true;
  if (widget_ptr) {
    widget_ptr->bind_host_element(elem);
    widgets_.push_back(std::move(widget));
  }
  active_widgets_.push_back(elem);
  return elem;
}

Element* Box::create_widget_part(Element& host, const std::string& tag,
                                 const std::string& part_name) {
  Element* elem = create(tag);
  elem->ownership_ = ElementOwnership::Widget;
  elem->set_attribute("part", part_name);
  elem->set_attribute("aria-hidden", "true");
  return host.append_widget_part(elem);
}

Element* Box::create_with_widget(const std::string& tag, Widget* widget, const std::string& id) {
  return create_with_widget(tag, std::unique_ptr<Widget>(widget), id);
}

Element* Box::get_by_id(const std::string& id) {
  auto it = elements_by_id_.find(id);
  return it != elements_by_id_.end() ? it->second.element : nullptr;
}

UiHandle Box::handle_for(const Element& element) const {
  if (element.id().empty()) {
    return {};
  }
  const auto indexed = elements_by_id_.find(element.id());
  if (indexed == elements_by_id_.end() ||
      indexed->second.element != &element) {
    return {};
  }
  return {indexed->first, indexed->second.generation};
}

Element* Box::resolve_handle(const UiHandle& handle) noexcept {
  return const_cast<Element*>(
      static_cast<const Box&>(*this).resolve_handle(handle));
}

const Element* Box::resolve_handle(const UiHandle& handle) const noexcept {
  if (!handle) {
    return nullptr;
  }
  const auto indexed = elements_by_id_.find(handle.id);
  if (indexed == elements_by_id_.end() ||
      indexed->second.generation != handle.generation) {
    return nullptr;
  }
  return indexed->second.element;
}

Element* Box::query_selector(const std::string& selector) {
  if (!root_) {
    return nullptr;
  }
  std::vector<Element*> pending{root_};
  while (!pending.empty()) {
    Element* elem = pending.back();
    pending.pop_back();
    if (style_engine_.matches(elem, selector)) {
      return elem;
    }
    const auto& children = elem->children();
    for (auto it = children.rbegin(); it != children.rend(); ++it) {
      pending.push_back(static_cast<Element*>(*it));
    }
  }
  return nullptr;
}

std::vector<Element*> Box::query_selector_all(const std::string& selector) {
  std::vector<Element*> matches;
  if (!root_) {
    return matches;
  }
  std::vector<Element*> pending{root_};
  while (!pending.empty()) {
    Element* elem = pending.back();
    pending.pop_back();
    if (style_engine_.matches(elem, selector)) {
      matches.push_back(elem);
    }
    const auto& children = elem->children();
    for (auto it = children.rbegin(); it != children.rend(); ++it) {
      pending.push_back(static_cast<Element*>(*it));
    }
  }
  return matches;
}

void Box::reindex_element_id(Element* elem, const std::string& old_id,
                             const std::string& new_id) {
  auto old_entry = elements_by_id_.end();
  Element* restored = nullptr;
  if (!old_id.empty()) {
    old_entry = elements_by_id_.find(old_id);
    if (old_entry != elements_by_id_.end() &&
        old_entry->second.element == elem) {
      for (const auto& candidate : elements_) {
        if (candidate.get() != elem && candidate->id() == old_id) {
          restored = candidate.get();
          break;
        }
      }
    }
  }

  const std::uint64_t required_generations =
      (new_id.empty() ? 0u : 1u) + (restored ? 1u : 0u);
  constexpr auto max_generation =
      std::numeric_limits<std::uint64_t>::max();
  if (required_generations > 0 &&
      (next_element_generation_ == 0 ||
       required_generations - 1 >
           max_generation - next_element_generation_)) {
    throw std::overflow_error("gUIkits element handle generation exhausted");
  }

  auto new_entry = elements_by_id_.end();
  if (!new_id.empty()) {
    new_entry = elements_by_id_.try_emplace(new_id, IndexedElement{}).first;
  }

  const auto next_generation = [this]() noexcept {
    return next_element_generation_++;
  };
  if (old_entry != elements_by_id_.end() &&
      old_entry->second.element == elem) {
    if (restored) {
      old_entry->second = {restored, next_generation()};
    } else {
      elements_by_id_.erase(old_entry);
    }
  }
  if (new_entry != elements_by_id_.end()) {
    new_entry->second = {elem, next_generation()};
  }
}

void Box::set_root(Element* elem) {
  if (root_ && root_ != elem) {
    root_->remove_attribute("data-guikits-theme-root");
    if (theme_mode_ != ThemeMode::System) {
      root_->remove_attribute("data-theme");
    }
  }
  root_ = elem;
  if (root_) {
    root_->set_attribute("data-guikits-theme-root");
  }
  // System mode leaves an explicitly authored theme on the new root intact.
  if (theme_mode_ != ThemeMode::System) {
    apply_theme_to_root();
  }
  notify_utility_tree_changed();
  if (root_) root_->mark_style_dirty();
}

void Box::set_theme_mode(ThemeMode mode) {
  if (theme_mode_ == mode) {
    return;
  }
  theme_mode_ = mode;
  apply_theme_to_root();
}

void Box::apply_theme_to_root() {
  if (!root_) {
    return;
  }
  switch (theme_mode_) {
    case ThemeMode::System:
      root_->remove_attribute("data-theme");
      break;
    case ThemeMode::Light:
      root_->set_attribute("data-theme", "light");
      break;
    case ThemeMode::Dark:
      root_->set_attribute("data-theme", "dark");
      break;
  }
}

void Box::set_viewport(float width, float height) {
  if (viewport_width_ == width && viewport_height_ == height) return;
  viewport_width_ = width;
  viewport_height_ = height;
  if (root_) root_->mark_style_dirty();
}

void Box::set_media_environment(const MediaEnvironment& env) {
  if (media_environment_.prefers_reduced_motion == env.prefers_reduced_motion &&
      media_environment_.prefers_dark_scheme == env.prefers_dark_scheme &&
      media_environment_.hover_available == env.hover_available &&
      media_environment_.any_hover_available == env.any_hover_available &&
      media_environment_.forced_colors_active == env.forced_colors_active &&
      media_environment_.pointer_precision == env.pointer_precision &&
      media_environment_.any_pointer_precision == env.any_pointer_precision &&
      media_environment_.contrast_preference == env.contrast_preference) {
    return;
  }

  media_environment_ = env;
  if (root_) root_->mark_style_dirty();
}

stun::graphics::RendererCapabilities Box::renderer_capabilities() const {
  if (!renderer_) return {};
  return renderer_->capabilities();
}

bool Box::style_state_affects_selectors(Symbol state) const {
  return style_engine_.uses_pseudo_class(state);
}

void Box::update() {
  ScopedTextMeasurer text_measurer(&Box::cached_measure_text_cb, this);
  refresh_dynamic_widget_parts();
  {
    struct TreeBorrowScope {
      std::size_t &depth;
      explicit TreeBorrowScope(std::size_t &value) noexcept : depth(value) { ++depth; }
      ~TreeBorrowScope() { --depth; }
    } guard(borrowed_tree_depth_);
    bindings_.update();
    pipeline_->update(*this);
  }
  refresh_dynamic_widget_parts();
}

ViewLifecycleState Box::lifecycle_state() const {
  return pipeline_->state();
}

void Box::invalidate() {
  if (root_) root_->mark_paint_dirty();
}

void Box::dispatch_event(Event& event) {
  ScopedTextMeasurer text_measurer(&Box::cached_measure_text_cb, this);
  events_.dispatch(event, root_);
  refresh_dynamic_widget_parts();
}

void Box::emit_semantic_event(Element& target, Event event) {
  if (!owns_element(&target)) {
    return;
  }
  events_.emit_semantic_event(&target, event);
}

void Box::update_time(float delta_ms) {
  // The reconciliation may retire Widget-owned leaves only AFTER the frame
  // loop releases every borrowed host/part pointer.
  {
    struct TreeBorrowScope {
      std::size_t &depth;
      explicit TreeBorrowScope(std::size_t &value) noexcept : depth(value) { ++depth; }
      ~TreeBorrowScope() { --depth; }
    } guard(borrowed_tree_depth_);
    const float previous_time_ms = time_ms_;
    time_ms_ += delta_ms;
    for (size_t i = 0; i < active_widgets_.size(); ++i) {
      auto* elem = active_widgets_[i];
      if (elem && !is_visible_in_tree(elem)) {
        continue;
      }
      if (elem && elem->widget && elem->widget->needs_frame_update(*elem)) {
        elem->widget->update(delta_ms, *elem);
      }
    }
    // Request the last frame using activity at the beginning of this tick,
    // before pruning. Otherwise crossing a track's end can leave the previous
    // intermediate pixels on screen forever, even though the model is final.
    // Delayed or newly started tracks are active at the prior sample as well.
    if (transitions_.has_any_active() || animations_.has_any_active(previous_time_ms)) {
      mark_visible_active_effects_dirty(root_, transitions_, animations_, previous_time_ms);
    }
    transitions_.update(time_ms_);
    animations_.update(time_ms_);
  }
  refresh_dynamic_widget_parts();
}

void Box::register_active_widget(Element* elem) {
  if (std::find(active_widgets_.begin(), active_widgets_.end(), elem) == active_widgets_.end()) {
    active_widgets_.push_back(elem);
  }
}

void Box::unregister_active_widget(Element* elem) {
  auto it = std::find(active_widgets_.begin(), active_widgets_.end(), elem);
  if (it != active_widgets_.end()) active_widgets_.erase(it);
}

void Box::compute_styles(Element* elem, bool parent_recomputed) {
  const bool recompute = elem->dirty_style() || parent_recomputed;
  if (!recompute) {
    for (auto* node : elem->children()) {
      if (auto* child = static_cast<Element*>(node)) compute_styles(child, false);
    }
    return;
  }
  if (!elem->computed_style) elem->computed_style = &elem->style_;
  const auto previous_style = *elem->computed_style;
  const auto element_id = reinterpret_cast<std::uintptr_t>(elem);
  const bool had_style_baseline =
      styled_elements_.find(element_id) != styled_elements_.end();
  style_engine_.apply_styles(elem);
  styled_elements_.insert(element_id);
  if (had_style_baseline &&
      !elem->computed_style->transition.empty()) {
    const auto defs = parse_transition_list(elem->computed_style->transition);
    bool started_any = false;
    const Color previous_bg =
        resolved_element_background(*elem, previous_style);
    const Color target_bg =
        resolved_element_background(*elem, *elem->computed_style);

    std::vector<const TransitionDef*> selected_defs(
        detail::style_property_count(), nullptr);
    for (const auto& def : defs) {
      for (std::size_t index = 0; index < selected_defs.size(); ++index) {
        const auto* property = detail::style_property_at(index);
        if (property && transition_def_matches_property(def, *property)) {
          selected_defs[index] = &def;
        }
      }
    }

    for (std::size_t index = 0; index < selected_defs.size(); ++index) {
      const auto* property = detail::style_property_at(index);
      const auto* def = selected_defs[index];
      if (property && def &&
          start_reflected_transition(
              transitions_, element_id, *property, previous_style,
              *elem->computed_style, previous_bg, target_bg, *def, time_ms_)) {
        started_any = true;
      }
    }

    if (started_any) {
      notify_dirty_paint();
    }
  }
  if (!had_style_baseline ||
      animation_spec_changed(previous_style, *elem->computed_style)) {
    register_element_animations(*this, elem, style_engine_, time_ms_);
    notify_dirty_paint();
  } else if (had_style_baseline &&
             animation_play_state_changed(previous_style, *elem->computed_style)) {
    animations_.set_play_state(element_id, elem->computed_style->animation_play_state,
                               time_ms_);
    notify_dirty_paint();
  }
  elem->clear_dirty(stun::layout::DirtyFlags::Content);
  for (auto* node : elem->children()) {
    if (auto* child = static_cast<Element*>(node)) compute_styles(child, true);
  }
}

} // namespace gUIkits
