#pragma once

#include <algorithm>
#include <cmath>

namespace gUIkits::motion {

class Fling {
public:
  void start(float velocity) {
    speed_ = std::isfinite(velocity) && std::abs(velocity) >= 50
                 ? std::clamp(velocity, -8000.0f, 8000.0f) : 0;
  }
  void stop() { speed_ = 0; }
  bool running() const { return speed_ != 0; }

  // A custom canvas applies the signed distance and returns whether there
  // is room for another step in the same direction.
  template <class Scroll>
  void advance(float delta_ms, Scroll scroll) {
    if (!running() || !(delta_ms > 0) || !std::isfinite(delta_ms)) return;
    constexpr float friction = 5.5f;
    const float fraction = -std::expm1(-friction * delta_ms / 1000);
    const float distance = speed_ * fraction / friction;
    speed_ *= 1 - fraction;
    if (!scroll(distance) || std::abs(speed_) < 8) stop();
  }

private:
  float speed_ = 0;
};

} // namespace gUIkits::motion
