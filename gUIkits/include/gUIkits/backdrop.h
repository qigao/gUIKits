#pragma once

#include <gUIkits/export.h>
#include <array>
#include <cmath>
#include <cstddef>

namespace gUIkits {

// A single opaque scene below sharp foreground controls. All measurements
// are in viewport units, with a top-left origin. Tint is white opacity.
struct BackdropRegion {
  float x, y, width, height, radius, blur, tint;
  // A single CSS outer shadow must be composited outside the glass mask.
  struct Shadow {
    float x = 0, y = 0, blur = 0, spread = 0;
    float red = 0, green = 0, blue = 0, alpha = 0;
  } shadow{};
};

struct GUIKITS_API BackdropPlan {
  static constexpr std::size_t capacity = 2;
  float width = 0, height = 0;
  std::array<BackdropRegion, capacity> regions{};
  std::size_t count = 0;
  // CSS paints its own background and rim in the foreground pass.
  bool glass_finish = true;

  bool valid() const {
    if (!count || count > capacity || !std::isfinite(width) || !std::isfinite(height))
      return false;
    for (std::size_t i = 0; i < count; ++i) {
      const auto &r = regions[i];
      if (!(r.x >= 0 && r.y >= 0 && r.width > 0 && r.height > 0 && r.x + r.width <= width &&
            r.y + r.height <= height && r.radius >= 0 && r.radius * 2 <= r.width &&
            r.radius * 2 <= r.height && r.blur > 0 && r.blur <= 16 && r.tint >= 0 && r.tint <= 1))
        return false;
      const auto &shadow = r.shadow;
      if (!(std::isfinite(shadow.x) && std::isfinite(shadow.y) && std::isfinite(shadow.spread) &&
            shadow.blur >= 0 && std::isfinite(shadow.blur) && shadow.alpha >= 0 &&
            shadow.alpha <= 1 && shadow.red >= 0 && shadow.red <= 1 && shadow.green >= 0 &&
            shadow.green <= 1 && shadow.blue >= 0 && shadow.blue <= 1))
        return false;
      for (std::size_t j = 0; j < i; ++j) {
        const auto &s = regions[j];
        if (s.x < r.x + r.width && r.x < s.x + s.width && s.y < r.y + r.height &&
            r.y < s.y + s.height)
          return false;
      }
    }
    return true;
  }
};

class GUIKITS_API RenderCommandList;

// An immediate-mode host may submit a complete opaque scene followed by a
// transparent command fragment. Returning false asks the render manager to
// replay the original frame. Never swap or retain borrowed commands here.
class BackdropCompositor {
public:
  virtual ~BackdropCompositor() = default;
  virtual bool compose_frame(const BackdropPlan &plan, const RenderCommandList &scene,
                             const RenderCommandList &foreground) = 0;
  virtual void release_scene() = 0;
};

} // namespace gUIkits
