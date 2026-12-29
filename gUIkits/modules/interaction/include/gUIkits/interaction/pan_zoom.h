#pragma once

#include <algorithm>
#include <cmath>

namespace gUIkits::interaction {

// Coordinates are local to the viewport. Content is centered at scale 1.
// The caller owns gesture selection, pointer capture and frame scheduling.
struct PanZoom {
  struct Bounds {
    float x, y, w, h;
    float project_x(float u) const { return x + u * w; }
    float project_y(float v) const { return y + v * h; }
  };

  float zoom = 1, panX = 0, panY = 0;

  // Supply the unzoomed content size. A larger image covers the viewport,
  // a smaller one stays centered until the user zooms in.
  struct Layout {
    float width, height, content_width, content_height;
    static Layout cover(float w, float h, float image_w, float image_h) {
      if (!(image_w > 0 && image_h > 0))
        return {w, h, 0, 0};
      const float s = std::max(w / image_w, h / image_h);
      return {w, h, image_w * s, image_h * s};
    }
  };
  Bounds bounds(Layout l) const {
    const float w = l.content_width * zoom, h = l.content_height * zoom;
    return {(l.width - w) / 2 + panX, (l.height - h) / 2 + panY, w, h};
  }
  void clamp(Layout l) {
    const float dx = std::max(0.f, (l.content_width * zoom - l.width) / 2);
    const float dy = std::max(0.f, (l.content_height * zoom - l.height) / 2);
    panX = std::clamp(panX, -dx, dx);
    panY = std::clamp(panY, -dy, dy);
  }
  // Anchor at the previous centroid, then apply the centroid's translation.
  void magnify(Layout l, float max_zoom, float x, float y, float factor, float dx = 0,
               float dy = 0) {
    if (!(factor > 0) || !std::isfinite(factor))
      return;
    const float z = std::clamp(zoom * factor, 1.f, std::max(1.f, max_zoom));
    const float cx = x - l.width / 2, cy = y - l.height / 2;
    panX = cx - (cx - panX) * z / zoom + dx;
    panY = cy - (cy - panY) * z / zoom + dy;
    zoom = z;
    clamp(l);
  }
  // Move just enough to show a normalized content point within a safe area.
  void reveal(Layout l, float u, float v, Bounds safe) {
    const auto b = bounds(l);
    const float x = b.project_x(u), y = b.project_y(v);
    panX += std::clamp(x, safe.x, safe.x + std::max(0.f, safe.w)) - x;
    panY += std::clamp(y, safe.y, safe.y + std::max(0.f, safe.h)) - y;
    clamp(l);
  }
};

} // namespace gUIkits::interaction
