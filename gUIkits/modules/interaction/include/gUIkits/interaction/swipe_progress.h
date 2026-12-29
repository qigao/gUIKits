#pragma once

#include <gUIkits/motion/spring.h>
#include <gUIkits/motion/drag_velocity.h>
#include <algorithm>
#include <cmath>

namespace gUIkits::interaction {

// One logical axis, increasing toward the destination. The host chooses
// the activation region, axis lock and route. Timestamps are milliseconds.
class SwipeProgress {
public:
  bool tracking() const { return phase_ == Phase::Tracking; }
  bool settling() const { return phase_ == Phase::Return || phase_ == Phase::Commit; }
  bool committing() const { return phase_ == Phase::Commit || phase_ == Phase::Done; }
  float progress() const { return std::clamp(float(spring_.position), 0.f, 1.f); }

  // Regrabbing a cancellation continues from the displayed position.
  bool begin(float coordinate, float extent, float now) {
    if (tracking() || committing() || !(extent > 0) || !std::isfinite(extent) ||
        !std::isfinite(coordinate) || !std::isfinite(now)) return false;
    extent_ = extent;
    origin_ = coordinate;
    start_ = progress();
    spring_ = {start_, 0};
    speed_.reset(coordinate, now);
    phase_ = Phase::Tracking;
    return true;
  }

  void move(float coordinate, float now) {
    if (!tracking() || !std::isfinite(coordinate) || !std::isfinite(now)) return;
    spring_.position = std::clamp(start_ + (coordinate - origin_) / extent_, 0.f, 1.f);
    speed_.move(coordinate, now);
  }

  void release(float now, bool cancel, motion::SpringConfig config, float threshold = .45f) {
    if (!tracking()) return;
    const float speed = cancel ? 0.f : std::clamp(speed_.release(now) / extent_, -6.f, 6.f);
    // Limit the projection so a small accidental nudge cannot pop.
    const float projected = progress() + std::clamp(speed * .12f, -.32f, .32f);
    const bool commit = !cancel && projected >= std::clamp(threshold, .05f, .95f);
    settle(commit, config);
    spring_.velocity = speed;
  }

  // An external gesture recognizer may already have decided the outcome.
  // Continue from the displayed sample without applying a second threshold.
  void settle(bool commit, motion::SpringConfig config) {
    if (!tracking()) return;
    config_ = config;
    phase_ = commit ? Phase::Commit : Phase::Return;
    spring_.velocity = 0;
  }

  // Report a completed commit exactly once. Hold the final sample until
  // the application removes the outgoing scene and resets the input.
  bool advance(float ms, bool reduced) {
    if (!settling()) return false;
    const bool commit = committing();
    const double target = commit ? 1.0 : 0.0;
    if (!reduced) {
      spring_.advance(ms / 1000., target, config_.frequency, config_.damping);
      if ((commit ? spring_.position < 1 : spring_.position > 0) &&
          (std::abs(spring_.position - target) > .001 || std::abs(spring_.velocity) > .02))
        return false;
    }
    spring_ = {target, 0};
    phase_ = commit ? Phase::Done : Phase::Idle;
    return commit;
  }

  void reset() { *this = SwipeProgress{}; }

private:
  enum class Phase { Idle, Tracking, Return, Commit, Done };
  Phase phase_ = Phase::Idle;
  float origin_ = 0, extent_ = 1, start_ = 0;
  motion::DragVelocity speed_;
  motion::SpringConfig config_;
  motion::Spring spring_;
};

} // namespace gUIkits::interaction
