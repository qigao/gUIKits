#pragma once

#include <gUIkits/detail/motion_access.h>
#include <gUIkits/core/box.h>
#include <gUIkits/motion/fling.h>
#include <gUIkits/motion/spring.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace gUIkits::detail {

// Sample a normalized track for custom paint, including virtual content that
// is not traversed by RenderManager. A missing track keeps the resting value.
inline float sample_unit_interval(const Element& element, StylePropertyId key, float rest) {
  auto* box = element.owner_box_;
  if (!box) return rest;
  const auto& property = *style_property_descriptor(key);
  const auto id = reinterpret_cast<std::uintptr_t>(&element);
  const auto base = MotionAccess::transitions(*box).get_float(id, property, rest, box->time());
  return std::clamp(MotionAccess::animations(*box).get_float(id, property, base, box->time()), 0.f, 1.f);
}

} // namespace gUIkits::detail

namespace gUIkits::motion {

// Read the presentation value at the same Box time as paint and transforms.
// The widget supplies geometry; its style owns the curve and the clock.
inline float progress(const Element& element) {
  return detail::sample_unit_interval(element, detail::StylePropertyId::MotionProgress,
                                      element.computed_style().motion_progress);
}

inline bool prefers_reduced_motion(const Element& element) noexcept {
  auto* box = element.owner_box_;
  return box && box->media_environment().prefers_reduced_motion;
}

// Sample the platform preference on a requested frame. Keep an inactive
// screen asleep when the user changes a system setting.
inline void set_reduced_motion(Box& box, bool reduced) {
  auto media = box.media_environment();
  if (media.prefers_reduced_motion == reduced) return;
  media.prefers_reduced_motion = reduced;
  box.set_media_environment(media);
  if (reduced) {
    gUIkits::detail::MotionAccess::transitions(box).clear();
    box.invalidate();
  }
}

// Parse style at retarget time. Physics consumes only the numeric parameters.
inline SpringConfig spring_config(const ComputedStyle& style) {
  auto number = [&](Symbol name, double min, double max, double fallback) {
    const auto raw = style.get_variable(name);
    if (raw.empty()) return fallback;
    char* end = nullptr;
    const double value = std::strtod(raw.c_str(), &end);
    return end == raw.data() + raw.size() && std::isfinite(value) &&
           value >= min && value <= max ? value : fallback;
  };
  static const Symbol frequency_name("--spring-frequency"), damping_name("--spring-damping");
  return {number(frequency_name, 4, 80, 26), number(damping_name, .2, 2, 1)};
}

inline void advance_scroll(Fling& fling, Element& viewport, float delta_ms) {
  fling.advance(delta_ms, [&](float distance) {
    return viewport.scroll_by(0, distance) &&
           (distance > 0 ? viewport.scroll_y() < viewport.max_scroll_y() : viewport.scroll_y() > 0);
  });
}

} // namespace gUIkits::motion
