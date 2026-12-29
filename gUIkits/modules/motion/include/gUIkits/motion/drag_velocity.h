#pragma once

#include <algorithm>
#include <cmath>

namespace gUIkits::motion {

// Sample vertical motion in logical pixels using gesture-relative input
// timestamps. A pause or a change of direction discards stale momentum.
class DragVelocity {
public:
  void reset(float y, float ms) {
    y_ = y;
    time_ = ms;
    speed_ = 0;
  }

  void move(float y, float ms) {
    const float elapsed = ms - time_;
    if (!(elapsed >= 0 && elapsed <= 80) || !std::isfinite(y)) {
      reset(y, ms);
      return;
    }
    if (elapsed == 0) return;
    const float sample = (y - y_) * 1000 / elapsed;
    const float weight = std::min(1.0f, elapsed / 32);
    speed_ = speed_ * sample > 0 ? speed_ + weight * (sample - speed_) : sample;
    time_ = ms;
    y_ = y;
  }

  float release(float ms) const {
    const float age = ms - time_;
    return age >= 0 && age <= 60 ? speed_ : 0;
  }

private:
  float y_ = 0, time_ = 0, speed_ = 0;
};

} // namespace gUIkits::motion
