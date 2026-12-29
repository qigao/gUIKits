#pragma once

#include <gUIkits/detail/motion_access.h>
#include <gUIkits/core/box.h>
#include <gUIkits/motion/spring.h>
#include <cmath>
#include <utility>
#include <vector>

namespace gUIkits::motion {

// Short-lived presentation effects share the typed animation store, including
// cleanup when a widget is removed. An interrupted track starts at its current
// sample. The last keyframe returns to the underlying style.
inline bool play(Element& element, detail::StylePropertyId key, float duration_ms,
                 std::vector<AnimationValuePoint> points, EasingType easing = EasingType::EaseOut) {
  auto* box = element.owner_box_;
  const auto* property = detail::style_property_descriptor(key);
  if (!box || !property || box->media_environment().prefers_reduced_motion ||
      !(duration_ms > 0) || !std::isfinite(duration_ms) || points.empty()) return false;
  auto& animations = gUIkits::detail::MotionAccess::animations(*box);
  const auto id = reinterpret_cast<std::uintptr_t>(&element);
  points.front().value = animations.get_float(id, *property, points.front().value, box->time());
  AnimationDef def;
  def.duration_ms = duration_ms;
  def.easing = easing;
  if (!animations.start_float(id, *property, points, def, box->time())) return false;
  element.mark_paint_dirty();
  return true;
}

// Animate the displacement from the old layout to the already committed
// position. No layout mutation is needed while the element moves.
inline void slide(Element& element, float dx, float dy, float duration_ms = 200) {
  const auto& style = element.computed_style();
  if (dx != 0) play(element, detail::StylePropertyId::TransformX, duration_ms,
                    {{0, style.transform_x + dx}, {1, style.transform_x}});
  if (dy != 0) play(element, detail::StylePropertyId::TransformY, duration_ms,
                    {{0, style.transform_y + dy}, {1, style.transform_y}});
}

inline void enter(Element& element, float rise = 6, float duration_ms = 180) {
  const auto& style = element.computed_style();
  slide(element, 0, rise, duration_ms);
  play(element, detail::StylePropertyId::Opacity, duration_ms,
       {{0, 0}, {1, style.opacity}});
}

inline void pulse(Element& element) {
  // Compress for 60 ms and bake a 300 ms spring return into the same track.
  const float scale = element.computed_style().transform_scale;
  Spring spring{scale * 0.93, 0};
  std::vector<AnimationValuePoint> points{{0, scale}, {1.0f / 6, static_cast<float>(spring.position)}};
  for (int i = 1; i < 36; ++i) {
    spring.advance(1.0 / 120, scale, 29, 0.67);
    points.push_back({(60 + 300.0f * i / 36) / 360, static_cast<float>(spring.position)});
  }
  points.push_back({1, scale});
  play(element, detail::StylePropertyId::TransformScale, 360, std::move(points), EasingType::Linear);
}

inline void trigger(Element& element, Symbol attribute) {
  const auto* preset = element.attribute(attribute);
  if (!preset || !element.owner_box_ || element.owner_box_->media_environment().prefers_reduced_motion) return;
  if (*preset == "pulse") pulse(element);
  else if (*preset == "rise") enter(element);
  else if (*preset == "fade") enter(element, 0);
}

} // namespace gUIkits::motion
