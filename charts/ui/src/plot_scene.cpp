#include <charts/ui/plot_scene.h>

#include <algorithm>
#include <cmath>

namespace charts::ui {

float PlotScene::evaluate_easing(PlotEasing easing, float t) noexcept {
  if (!std::isfinite(t)) return 1.0f;
  const float x = std::clamp(t, 0.0f, 1.0f);
  switch (easing) {
    case PlotEasing::Linear:
      return x;
    case PlotEasing::EaseOutCubic: {
      const float inv = 1.0f - x;
      return 1.0f - inv * inv * inv;
    }
    case PlotEasing::EaseInOutCubic:
      if (x < 0.5f) {
        return 4.0f * x * x * x;
      } else {
        const float f = -2.0f * x + 2.0f;
        return 1.0f - (f * f * f) * 0.5f;
      }
    case PlotEasing::EaseOutBack: {
      constexpr float c1 = 1.70158f;
      constexpr float c3 = c1 + 1.0f;
      const float f = x - 1.0f;
      return 1.0f + c3 * f * f * f + c1 * f * f;
    }
  }
  return x;
}

void PlotScene::animate(gUIkits::tree::Node& node, gUIkits::tree::PropertyID property,
                        float start_seconds, float end_seconds, float from, float to,
                        PlotEasing easing) {
  if (!std::isfinite(start_seconds) || !std::isfinite(end_seconds) ||
      !std::isfinite(from) || !std::isfinite(to)) {
    return;
  }
  const float start = (std::max)(0.0f, start_seconds);
  const float end = (std::max)(start, end_seconds);
  transitions_.push_back({&node, property, time_ + start, time_ + end, from, to, easing});
}

void PlotScene::advance(float dt) {
  if (!std::isfinite(dt) || dt < 0.0f) return;
  time_ += dt;
  for (const auto& transition : transitions_) {
    float raw_progress = 1.0f;
    if (time_ < transition.start) {
      raw_progress = 0.0f;
    } else if (time_ < transition.end && transition.end > transition.start) {
      raw_progress = (time_ - transition.start) / (transition.end - transition.start);
    }
    const float eased = (raw_progress <= 0.0f) ? 0.0f
                      : (raw_progress >= 1.0f) ? 1.0f
                      : evaluate_easing(transition.easing, raw_progress);
    transition.node->set_animated_property(
        transition.property,
        transition.from + (transition.to - transition.from) * eased);
  }
  transitions_.erase(std::remove_if(transitions_.begin(), transitions_.end(),
      [this](const Transition& transition) { return time_ >= transition.end; }), transitions_.end());
}

} // namespace charts::ui
