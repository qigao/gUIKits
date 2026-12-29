#pragma once

#include <gUIkits/motion/spring.h>
#include <gUIkits/motion/drag_velocity.h>
#include <gUIkits/motion/fling.h>
#include <algorithm>
#include <cmath>

namespace gUIkits::interaction {

// One vertical viewport in logical pixels. The caller chooses the gesture
// axis, owns loading and supplies monotonically increasing milliseconds.
class RefreshScroll {
public:
  void resize(float content, float viewport, float collapse) {
    collapse_ = std::max(0.f, collapse);
    limit_ = std::max(collapse_, content - viewport);
    jump(offset_);
  }

  float offset() const { return offset_; }
  float collapse() const { return collapse_ > 0 ? std::min(1.f, offset_ / collapse_) : 0; }
  float pull() const { return float(pull_.position); }
  float progress() const { return std::clamp(pull() / threshold, 0.f, 1.f); }
  bool armed() const { return dragging_ && pull() >= threshold; }
  bool moving() const { return fling_.running() || (!dragging_ && pull() > 0); }

  void jump(float y) {
    dragging_ = false;
    fling_.stop();
    pull_ = {};
    if (std::isfinite(y))
      offset_ = std::clamp(y, 0.f, limit_);
  }

  void begin(float y, float ms) {
    if (!std::isfinite(y)) return;
    jump(offset_);
    start_ = offset_;
    press_ = last_ = y;
    velocity_.reset(y, ms);
    dragging_ = true;
  }

  void move(float y, float ms) {
    if (!dragging_ || !std::isfinite(y)) return;
    // Pointer-up frequently repeats the last move. Let release() expire a
    // stale sample instead of feeding an artificial zero into motion::DragVelocity.
    if (y != last_) {
      velocity_.move(y, ms);
      last_ = y;
    }
    const float delta = y - press_;
    offset_ = std::clamp(start_ - delta, 0.f, limit_);
    // A new drag at the top is required after scrolling back from below.
    const float excess = start_ == 0 ? std::max(0.f, delta) : 0;
    pull_ = {2 * threshold * (excess / (excess + 2 * threshold)), 0};
  }

  // True exactly once for a committed refresh. The host may use the same
  // loading action for this result and an explicit refresh button.
  bool release(float ms, bool cancelled = false) {
    if (!dragging_) return false;
    const bool refresh = !cancelled && armed();
    dragging_ = false;
    if (cancelled)
      offset_ = start_;
    else if (pull() == 0 && offset_ > 0 && offset_ < limit_)
      fling_.start(-velocity_.release(ms));
    return refresh;
  }

  bool advance(float ms, bool reduced) {
    if (!moving()) return false;
    if (reduced) {
      jump(offset_);
      return true;
    }
    if (pull() > 0) {
      pull_.advance(ms / 1000., 0, 32, 1);
      if (pull() < .1f) pull_ = {};
    }
    fling_.advance(ms, [&](float delta) {
      offset_ = std::clamp(offset_ + delta, 0.f, limit_);
      return offset_ > 0 && offset_ < limit_;
    });
    return true;
  }

private:
  static constexpr float threshold = 48;
  float offset_ = 0, limit_ = 0, collapse_ = 0, start_ = 0, press_ = 0, last_ = 0;
  bool dragging_ = false;
  motion::Spring pull_;
  motion::DragVelocity velocity_;
  motion::Fling fling_;
};

} // namespace gUIkits::interaction
