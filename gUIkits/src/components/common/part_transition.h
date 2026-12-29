#pragma once

#include "part_style.h"
#include <gUIkits/core/box.h>
#include <gUIkits/detail/style_motion.h>

namespace gUIkits::detail {

// Virtual rows share a style but have independent start times and distances.
// Resolve CSS only when retargeting. The Box clock also drives native CSS.
inline motion::Transition part_transition(const Element* part) {
  motion::Transition timing;
  if (!part || !part->owner_box_ || part->owner_box_->media_environment().prefers_reduced_motion)
    return timing;
  timing.start_time_ms = part->owner_box_->time();
  for (const auto& def : parse_transition_list(part->computed_style().transition)) {
    if (def.property != "motion-progress" && def.property != "all") continue;
    timing.duration_ms = def.duration_ms;
    timing.delay_ms = def.delay_ms;
    timing.easing_type = def.easing;
    std::copy_n(def.bezier, 4, timing.bezier);
  }
  return timing;
}

inline float part_progress(const Element& host, const motion::Transition& timing) {
  auto* box = host.owner_box_;
  if (!box || box->media_environment().prefers_reduced_motion) return 1;
  return std::clamp(timing.progress(box->time()), 0.f, 1.f);
}

} // namespace gUIkits::detail
