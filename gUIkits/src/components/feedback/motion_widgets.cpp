#include <gUIkits/components/motion_widgets.h>
#include <gUIkits/core/presentation.h>
#include <gUIkits/motion/stack.h>
#include <gUIkits/render_command.h>
#include "components/common/part_style.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

namespace gUIkits {

PulseWidget::PulseWidget(int rings) : rings_(rings) {
  if (rings < 1 || rings > 6) throw std::invalid_argument("pulse rings must be in [1, 6]");
}

void PulseWidget::emit_render_commands(const Element& el, RenderCommandList& out) {
  const float cx = el.width() / 2, cy = el.height() / 2;
  const float radius = std::min(cx, cy);
  const float t = motion::progress(el);
  if (radius < 1 || t <= 0 || t >= 1 || motion::prefers_reduced_motion(el)) return;
  const float stroke = std::clamp(radius * .08f, 1.f, 3.f);
  for (int i = 0; i < rings_; ++i) {
    const float phase = t * (1 + .32f * (rings_ - 1)) - .32f * i;
    if (phase <= 0 || phase >= 1) continue;
    auto ink = detail::control_ink(el.computed_style(), {.15f, .75f, .54f, 1});
    ink.a *= std::min(phase * 8, 1.f) * (1 - phase);
    out.draw_circle(cx, cy, (radius - stroke / 2) * (.46f + .54f * phase),
                    Paint::none(), Paint::solid(ink), stroke);
  }
}

LevelMeterWidget::LevelMeterWidget(int bars) : bars_(bars) {
  if (bars < 1 || bars > 64) throw std::invalid_argument("level-meter bars must be in [1, 64]");
}

void LevelMeterWidget::emit_render_commands(const Element& el, RenderCommandList& out) {
  const float pitch = el.width() / bars_, height = el.height();
  if (pitch <= 0 || height <= 0) return;
  float value = motion::progress(el);
  if (const auto* input = el.attribute("data-level")) {
    char* end = nullptr;
    value = std::strtof(input->c_str(), &end);
    if (end != input->data() + input->size() || !std::isfinite(value)) value = 0;
  }
  const float level = std::clamp(value, 0.f, 1.f) * bars_;
  const float w = pitch * .68f;
  for (int i = 0; i < bars_; ++i) {
    auto ink = detail::control_ink(el.computed_style(), {.15f, .75f, .54f, 1});
    ink.a *= .18f + .82f * std::clamp(level - i, 0.f, 1.f);
    const float h = height * (.2f + .8f * (i + 1) / bars_);
    out.draw_rect(i * pitch + (pitch - w) / 2, height - h, w, h, std::min(w, h) / 2,
                  Paint::solid(ink), Paint::none(), 0);
  }
}

AnimatedStackWidget::AnimatedStackWidget(float step, bool notifications)
    : step_(step), notifications_(notifications) {
  if (step < 0 || !std::isfinite(step)) throw std::invalid_argument("stack step must be nonnegative");
}

void AnimatedStackWidget::sync_host_semantics() {
  if (!notifications_) return;
  if (!host_element()->has_attribute("role")) set_host_attribute("role", "log");
  if (!host_element()->has_attribute("aria-live")) set_host_attribute("aria-live", "polite");
}

bool AnimatedStackWidget::needs_frame_update(const Element& el) const {
  return sampled_ != motion::progress(el);
}

void AnimatedStackWidget::update(float, Element& el) {
  sync_host_semantics_for_layout(el);
}

void AnimatedStackWidget::sync_host_semantics_for_layout(Element& el) {
  sampled_ = motion::progress(el);
  int depth = 0;
  float origin = 0;
  for (size_t i = 0; i < el.child_count(); ++i) {
    const auto* child = el.child_at(i);
    if (child->is_visible()) { origin = child->y(); break; }
  }
  for (size_t i = el.child_count(); i > 0; --i) {
    auto* child = el.child_at(i - 1);
    if (!child->is_visible()) continue;
    const float top = child->y() - origin;
    const auto card = motion::stack_placement(depth++, top, sampled_, 0, step_);
    child->set_presentation_offset(0, card.top - top);
  }
}

void AnimatedListWidget::sync_host_semantics_for_layout(Element& el) {
  el.for_each_child([](Element* item) {
    if (!item->has_attribute("data-motion-layout"))
      item->set_layout_motion(Element::LayoutMotion::Position);
  });
}

} // namespace gUIkits
