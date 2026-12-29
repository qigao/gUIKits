#pragma once

#include <gUIkits/detail/motion_access.h>
#include <gUIkits/core/box.h>

#include <algorithm>
#include <vector>

namespace gUIkits::detail {

using gUIkits::graphics::operator*;

struct CssRenderBounds {
  float x = 0.0f;
  float y = 0.0f;
  float width = 0.0f;
  float height = 0.0f;
  gUIkits::graphics::Vec2 top_left{};
  gUIkits::graphics::Vec2 top_right{};
  gUIkits::graphics::Vec2 bottom_right{};
  gUIkits::graphics::Vec2 bottom_left{};
};

// Resolve both CSS and programmatic tracks once per element. Hit testing,
// world bounds and command recording must use the same point on the timeline.
struct PresentationTransform {
  float x, y, scale_x, scale_y, rotation, origin_x, origin_y;
  Element::LayoutTransform layout;

  explicit PresentationTransform(const Element& elem) {
    const auto& style = elem.computed_style();
    auto* box = elem.owner_box_;
    const auto id = reinterpret_cast<std::uintptr_t>(&elem);
    const bool transition = box && gUIkits::detail::MotionAccess::transitions(*box).retains_element(id);
    const bool animation = box && gUIkits::detail::MotionAccess::animations(*box).retains_element(id);
    auto sample = [&](StylePropertyId key, float value) {
      if (!transition && !animation) return value;
      const auto& property = *style_property_descriptor(key);
      if (transition) value = gUIkits::detail::MotionAccess::transitions(*box).get_float(id, property, value, box->time());
      if (animation) {
        const float reference = key == StylePropertyId::TransformX ? elem.width() :
                                key == StylePropertyId::TransformY ? elem.height() : 1.f;
        value = gUIkits::detail::MotionAccess::animations(*box).get_float(id, property, value, box->time(), reference);
      }
      return value;
    };
    layout = elem.layout_transform();
    x = sample(StylePropertyId::TransformX, style.transform_x) + elem.presentation_x() + layout.x;
    y = sample(StylePropertyId::TransformY, style.transform_y) + elem.presentation_y() + layout.y;
    scale_x = sample(StylePropertyId::TransformScaleX, style.transform_scale_x);
    scale_y = sample(StylePropertyId::TransformScaleY, style.transform_scale_y);
    if (scale_x == 1 && scale_y == 1) {
      scale_x = scale_y = sample(StylePropertyId::TransformScale, style.transform_scale);
    }
    rotation = sample(StylePropertyId::TransformRotate, style.transform_rotate);
    origin_x = style.transform_origin_x_percent ? elem.width() * style.transform_origin_x
                                                : style.transform_origin_x;
    origin_y = style.transform_origin_y_percent ? elem.height() * style.transform_origin_y
                                                : style.transform_origin_y;
  }

  graphics::Transform local(const Element& elem, bool scaling = true, bool rotating = true) const {
    auto transform = graphics::make_translation(elem.x() + x, elem.y() + y);
    if (scaling && (layout.scale_x != 1 || layout.scale_y != 1))
      transform = transform * graphics::make_scale(layout.scale_x, layout.scale_y);
    const auto around_origin = [&](const graphics::Transform& effect) {
      transform = transform * graphics::make_translation(origin_x, origin_y) *
                  effect * graphics::make_translation(-origin_x, -origin_y);
    };
    if (scaling && (scale_x != 1 || scale_y != 1))
      around_origin(graphics::make_scale(scale_x, scale_y));
    if (rotating && rotation != 0)
      around_origin(graphics::create_transform(0, 0, rotation, 1, 1));
    if (elem.computed_style().has_transform_matrix)
      around_origin(elem.computed_style().transform_matrix);
    return transform;
  }
};

// A collapsed CSS transform has no paintable or hittable area. In
// particular, a scroll-driven scale can legitimately reach exactly zero.
inline bool collapsed_css_transform(const graphics::Transform& transform) {
  const auto& m = transform.data;
  return m[0] * m[4] == m[1] * m[3];
}

inline graphics::Transform local_css_render_transform(const Element* elem) {
  if (!elem) return {};
  return PresentationTransform(*elem).local(*elem);
}

inline gUIkits::graphics::Transform css_render_world_transform(const Element* elem) {
  if (!elem) return gUIkits::graphics::Transform{};

  std::vector<const Element*> chain;
  for (const Element* current = elem; current; current = current->parent_elem()) {
    chain.push_back(current);
  }

  gUIkits::graphics::Transform transform;
  for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
    const Element* current = *it;
    transform = transform * local_css_render_transform(current);
    if (current != elem &&
        (current->scroll_x() != 0.0f || current->scroll_y() != 0.0f)) {
      transform = transform *
                  gUIkits::graphics::make_translation(-current->scroll_x(),
                                         -current->scroll_y());
    }
  }
  return transform;
}

inline gUIkits::graphics::Vec2 css_render_to_local(const Element* elem,
                                      const gUIkits::graphics::Vec2& world_pos) {
  return gUIkits::graphics::inverse(css_render_world_transform(elem)) * world_pos;
}

inline gUIkits::graphics::Transform css_render_content_world_transform(const Element* elem) {
  gUIkits::graphics::Transform transform = css_render_world_transform(elem);
  if (elem && (elem->scroll_x() != 0.0f || elem->scroll_y() != 0.0f)) {
    transform = transform *
                gUIkits::graphics::make_translation(-elem->scroll_x(), -elem->scroll_y());
  }
  return transform;
}

inline gUIkits::graphics::Vec2 css_render_to_parent_content(const Element* elem,
                                               const gUIkits::graphics::Vec2& world_pos) {
  const Element* parent = elem ? elem->parent_elem() : nullptr;
  if (!parent) {
    return world_pos;
  }
  return gUIkits::graphics::inverse(css_render_content_world_transform(parent)) * world_pos;
}

inline CssRenderBounds css_render_rect_bounds(const Element* elem, float x,
                                              float y, float width,
                                              float height) {
  const gUIkits::graphics::Transform transform = css_render_world_transform(elem);
  CssRenderBounds bounds;
  bounds.top_left = transform * gUIkits::graphics::Vec2(x, y);
  bounds.top_right = transform * gUIkits::graphics::Vec2(x + width, y);
  bounds.bottom_right = transform * gUIkits::graphics::Vec2(x + width, y + height);
  bounds.bottom_left = transform * gUIkits::graphics::Vec2(x, y + height);

  const float min_x = std::min(
      {bounds.top_left.x, bounds.top_right.x, bounds.bottom_right.x,
       bounds.bottom_left.x});
  const float max_x = std::max(
      {bounds.top_left.x, bounds.top_right.x, bounds.bottom_right.x,
       bounds.bottom_left.x});
  const float min_y = std::min(
      {bounds.top_left.y, bounds.top_right.y, bounds.bottom_right.y,
       bounds.bottom_left.y});
  const float max_y = std::max(
      {bounds.top_left.y, bounds.top_right.y, bounds.bottom_right.y,
       bounds.bottom_left.y});

  bounds.x = min_x;
  bounds.y = min_y;
  bounds.width = max_x - min_x;
  bounds.height = max_y - min_y;
  return bounds;
}

inline CssRenderBounds css_render_world_bounds(const Element* elem) {
  return css_render_rect_bounds(elem, 0.0f, 0.0f, elem->width(), elem->height());
}

}  // namespace gUIkits::detail
