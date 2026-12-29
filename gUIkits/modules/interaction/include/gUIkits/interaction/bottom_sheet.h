#pragma once

#include <gUIkits/motion/spring.h>
#include <gUIkits/motion/drag_velocity.h>
#include <algorithm>
#include <cmath>

namespace gUIkits::interaction {

// A bottom-anchored presentation. The host owns the content, hit testing
// and usable viewport. Progress is independent of density and keyboard size.
class BottomSheet {
public:
  bool visible() const { return phase_ != Phase::Hidden; }
  bool dragging() const { return phase_ == Phase::Dragging; }
  bool dismissing() const { return phase_ == Phase::Closing; }
  bool needs_frame() const { return phase_ == Phase::Opening || dismissing(); }
  float progress() const { return static_cast<float>(spring_.position); }

  void present() {
    if (!visible() || dismissing()) settle(true);
  }

  void dismiss() {
    if (visible() && !dismissing()) settle(false);
  }

  // Drag positions and extent are logical pixels. Input time is in ms.
  bool begin_drag(float y, float extent, float ms) {
    if (phase_ != Phase::Open || !(extent > 0) || !std::isfinite(extent) ||
        !std::isfinite(y) || !std::isfinite(ms)) return false;
    phase_ = Phase::Dragging;
    start_y_ = y;
    extent_ = extent;
    velocity_.reset(y, ms);
    return true;
  }

  void drag(float y, float ms) {
    if (!dragging() || !std::isfinite(y) || !std::isfinite(ms)) return;
    velocity_.move(y, ms);
    spring_.position = std::clamp(1.0f - (y - start_y_) / extent_, 0.0f, 1.0f);
  }

  void release(float ms, bool cancelled = false) {
    if (!dragging()) return;
    const float speed = std::clamp(velocity_.release(ms), -4000.0f, 4000.0f);
    const float distance = (1 - progress()) * extent_;
    const bool close = !cancelled && distance >= 8 && distance + .12f * speed >= .42f * extent_;
    settle(!close);
  }

  // Keep painting through the final tick, then stop requesting callbacks.
  // Direct manipulation remains available when motion is reduced.
  bool advance(float delta_ms, bool reduced) {
    if (!needs_frame()) return false;
    const bool opening = phase_ == Phase::Opening;
    const double goal = opening ? 1 : 0;
    spring_.advance(delta_ms / 1000.0, goal, 30, 1);
    if (reduced || std::abs(spring_.position - goal) < .001) {
      spring_ = {goal, 0};
      phase_ = opening ? Phase::Open : Phase::Hidden;
    }
    return true;
  }

private:
  enum class Phase { Hidden, Opening, Open, Dragging, Closing };
  Phase phase_ = Phase::Hidden;
  motion::Spring spring_;
  motion::DragVelocity velocity_;
  float start_y_ = 0, extent_ = 0;

  void settle(bool open) {
    spring_.velocity = 0;
    phase_ = open ? Phase::Opening : Phase::Closing;
  }
};

} // namespace gUIkits::interaction
