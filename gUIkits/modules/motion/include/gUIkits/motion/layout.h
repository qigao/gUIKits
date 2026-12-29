#pragma once

#include <algorithm>
#include <cmath>

namespace gUIkits::motion {

// Measure both endpoints in viewport coordinates. Paint the shared content
// once above the two pages. Bounds is a rectangle with x, y, w and h.
template <class Bounds>
struct SharedElement {
  Bounds from;
  Bounds to;

  Bounds sample(float progress) const {
    const float t = std::isfinite(progress) ? std::clamp(progress, 0.0f, 1.0f) : 0;
    if (t == 0) return from;
    if (t == 1) return to;
    auto mix = [t](float a, float b) { return a + (b - a) * t; };
    return {mix(from.x, to.x), mix(from.y, to.y), mix(from.w, to.w), mix(from.h, to.h)};
  }
};

} // namespace gUIkits::motion
