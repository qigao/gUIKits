#pragma once

#include <gUIkits/motion/spring.h>
#include <algorithm>
#include <cmath>

namespace gUIkits::interaction {

// Reveal trailing actions without executing them. The caller chooses the
// gesture axis and keeps one instance for the currently active row.
class SwipeReveal {
public:
  explicit SwipeReveal(float width) : width_(std::isfinite(width) ? std::max(0.0f, width) : 0) {}

  float offset() const { return static_cast<float>(spring_.position); }
  bool open() const { return open_; }
  bool settling() const { return settling_; }

  void begin() {
    origin_ = offset();
    settling_ = false;
    spring_.velocity = 0;
  }

  void drag(float translation_x) {
    if (std::isfinite(translation_x))
      spring_.position = std::clamp(origin_ - translation_x, 0.0f, width_);
  }

  // Cancel settles back to the state before this drag. Report only a
  // newly opened row so hosts can issue one selection haptic.
  bool release(bool cancelled) {
    const bool was_open = open_;
    if (!cancelled) open_ = width_ > 0 && offset() >= width_ * .5f;
    settling_ = offset() != target();
    return !was_open && open_;
  }

  void close() {
    open_ = false;
    settling_ = offset() > 0;
  }

  bool advance(float ms, bool reduced) {
    if (!settling_) return false;
    spring_.advance(ms / 1000.0, target(), 32, 1);
    if (reduced || std::abs(offset() - target()) < .25f) {
      spring_ = {target(), 0};
      settling_ = false;
    }
    return true;
  }

private:
  float target() const { return open_ ? width_ : 0; }
  motion::Spring spring_;
  float width_, origin_ = 0;
  bool open_ = false, settling_ = false;
};

} // namespace gUIkits::interaction
