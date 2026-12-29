#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <graphics/types.h>

namespace gUIkits {

// A 3 x 3 grid in row-major order. The middle row and column bend through
// (center_x, center_y) while the eight boundary points remain fixed.
// Each patch eases to matching colors and zero slopes at shared edges.
struct MeshGradient {
  using Palette = std::array<graphics::Color, 9>;
  Palette colors{};
  float center_x = .5f, center_y = .5f;

  graphics::Color sample(float u, float v) const {
    u = unit(u);
    v = unit(v);
    const float cx = .5f + (std::clamp(unit(center_x), .2f, .8f) - .5f) * envelope(v, center_y);
    const float cy = .5f + (std::clamp(unit(center_y), .2f, .8f) - .5f) * envelope(u, center_x);
    const int i = (u >= cx ? 1 : 0) + (v >= cy ? 3 : 0);
    const float x = ease(u < cx ? u / cx : (u - cx) / (1 - cx));
    const float y = ease(v < cy ? v / cy : (v - cy) / (1 - cy));
    return mix(mix(colors[i], colors[i + 1], x), mix(colors[i + 3], colors[i + 4], x), y);
  }

  // Reuse this fixed-size texture with the host's named RGBA image upload.
  static constexpr int width = 72, height = 96;
  using Pixels = std::array<std::uint8_t, width * height * 4>;
  void rasterize(Pixels &out) const {
    auto *p = out.data();
    for (int y = 0; y < height; ++y)
      for (int x = 0; x < width; ++x) {
        auto c = sample(float(x) / (width - 1), float(y) / (height - 1));
        for (float channel : {c.r, c.g, c.b, c.a})
          *p++ = static_cast<std::uint8_t>(unit(channel) * 255 + .5f);
      }
  }

  static graphics::Color mix(graphics::Color a, graphics::Color b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t,
            a.a + (b.a - a.a) * t};
  }

private:
  static float unit(float v) { return std::isfinite(v) ? std::clamp(v, 0.f, 1.f) : 0.f; }
  static float ease(float v) { return v * v * (3 - 2 * v); }
  static float envelope(float v, float center) {
    center = std::clamp(unit(center), .2f, .8f);
    return ease(v < center ? v / center : (1 - v) / (1 - center));
  }
};
} // namespace gUIkits
