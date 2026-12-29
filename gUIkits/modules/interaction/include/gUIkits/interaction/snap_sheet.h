#pragma once

#include <gUIkits/motion/spring.h>
#include <gUIkits/motion/drag_velocity.h>
#include <array>
#include <algorithm>
#include <cmath>

namespace gUIkits::interaction {

// A sheet with three rest positions. Travel is measured up from the bottom
// of the usable viewport. Excess travel at the highest stop scrolls content.
class SnapSheet {
public:
  void resize(float compact, float middle, float expanded, float content_height) {
    stops_ = {compact, std::max(compact, middle), std::max({compact, middle, expanded})};
    limit_ = std::max(content_height, stops_[2]);
    offset_ = 0;
    motion_ = {stops_[target_], 0};
    dragging_ = false;
  }
  float height() const { return std::clamp(float(motion_.position), stops_[0], stops_[2]); }
  float progress() const {
    const float range = stops_[2] - stops_[0];
    return range > 0 ? (height() - stops_[0]) / range : 0;
  }
  float scroll() const { return std::max(0.f, float(motion_.position) - stops_[2]); }
  int target() const { return target_; }
  void snap(int index) {
    target_ = std::clamp(index, 0, 2);
    dragging_ = false;
    offset_ = 0;
  }
  void begin(float y, float ms, bool handle) {
    start_ = float(motion_.position);
    motion_.velocity = 0;
    press_ = last_y_ = y;
    handle_ = handle;
    velocity_.reset(y, ms);
    dragging_ = true;
  }
  void move(float y, float ms) {
    if (!dragging_)
      return;
    // ACTION_UP often repeats the last coordinate one frame later.
    // Preserve its velocity until motion::DragVelocity's release window expires.
    if (y != last_y_) {
      velocity_.move(y, ms);
      last_y_ = y;
    }
    motion_ = {std::clamp((handle_ ? std::min(start_, stops_[2]) : start_) + press_ - y, stops_[0],
                          handle_ ? stops_[2] : limit_),
               0};
  }
  void end(float ms, bool cancelled = false, bool carry_velocity = false) {
    if (!dragging_)
      return;
    dragging_ = false;
    if (cancelled)
      return;
    const float speed = -std::clamp(velocity_.release(ms), -2200.f, 2200.f);
    const float projected = height() + .1f * speed;
    target_ = scroll() > 0 || projected > (stops_[1] + stops_[2]) * .5f ? 2
              : projected > (stops_[0] + stops_[1]) * .5f               ? 1
                                                                        : 0;
    offset_ = scroll();
    if (carry_velocity && offset_ == 0)
      motion_.velocity = speed;
  }
  bool advance(float ms, bool reduced, double frequency = 26, double damping = 1) {
    const float goal = stops_[target_] + offset_;
    if (dragging_ || (motion_.position == goal && motion_.velocity == 0))
      return false;
    motion_.advance(ms / 1000., goal, frequency, damping);
    // A spring may cross its goal at speed. Only settle at rest or on
    // contact with a hard stop, keeping re-grabs at the visible position.
    if (motion_.position < stops_[0]) motion_ = {stops_[0], 0};
    if (motion_.position > limit_) motion_ = {limit_, 0};
    if (reduced || (std::abs(motion_.position - goal) < .05 && std::abs(motion_.velocity) < 1))
      motion_ = {goal, 0};
    return true;
  }

private:
  motion::Spring motion_;
  motion::DragVelocity velocity_;
  std::array<float, 3> stops_{};
  int target_ = 1;
  float limit_ = 0, start_ = 0, press_ = 0, last_y_ = 0, offset_ = 0;
  bool handle_ = false, dragging_ = false;
};

} // namespace gUIkits::interaction
