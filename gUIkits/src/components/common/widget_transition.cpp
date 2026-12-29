#include <gUIkits/detail/widget_transition.h>
#include <gUIkits/render_command.h>
#include "part_transition.h"

namespace gUIkits::detail {

void WidgetTransition::start(const Element* host, float from, float to, const Element* part) {
  from_ = from;
  to_ = to;
  timing_ = part_transition(part ? part : host);
  if (!host || !host->owner_box_ || !host->is_effectively_visible() || from == to ||
      timing_.duration_ms <= 0 || timing_.is_complete(host->owner_box_->time())) {
    finish();
    return;
  }
  active_ = true;
  value_ = from + (to - from) * part_progress(*host, timing_);
  host->owner_box_->request_animation_frame();
}

bool WidgetTransition::advance(const Element& host) {
  if (!active_) return false;
  const float before = value_;
  auto* box = host.owner_box_;
  if (!box || box->media_environment().prefers_reduced_motion || timing_.is_complete(box->time())) {
    finish();
  } else {
    value_ = from_ + (to_ - from_) * part_progress(host, timing_);
    box->request_animation_frame();
  }
  return before != value_;
}

OverlayFade::OverlayFade(RenderCommandList& commands, const WidgetTransition& transition) {
  if (!transition.active()) return;
  commands_ = &commands;
  commands.save();
  commands.set_global_alpha(transition.value());
}

OverlayFade::~OverlayFade() {
  if (commands_) commands_->restore();
}

} // namespace gUIkits::detail
