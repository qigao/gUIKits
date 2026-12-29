#pragma once

#include "gChart/zrender/types.h"

#include <cstdint>
#include <vector>

namespace gChart::chart::detail3d {

/// Per-pixel software Z-buffer + RGBA8 framebuffer + hit-ID buffer for 3D chart rendering.
/// Depth convention matches Camera3D::project: larger depth = closer to camera.
class ZBuffer3D {
public:
    ZBuffer3D(int width, int height);

    int width() const noexcept { return width_; }
    int height() const noexcept { return height_; }
    const std::vector<std::uint8_t>& rgba() const noexcept { return rgba_; }

    void rasterizePolygon(const std::vector<zr::Vec2>& pts,
                          const std::vector<float>& vertDepths,
                          zr::Color fill,
                          bool hasFill,
                          zr::Color stroke,
                          float strokeW,
                          std::int32_t itemId);

    void rasterizeSphere(zr::Vec2 center,
                         float radius,
                         float centerDepth,
                         float depthScale,
                         zr::Color fill,
                         zr::Color stroke,
                         float strokeW,
                         std::int32_t itemId);

    void rasterizeLine(zr::Vec2 p0, float z0,
                       zr::Vec2 p1, float z1,
                       zr::Color stroke,
                       float strokeW,
                       std::int32_t itemId);

    std::int32_t pick(float x, float y) const noexcept;
    bool hasVisiblePixels(std::int32_t itemId) const noexcept;

private:
    void writePixel(int x, int y, float z, zr::Color color, std::int32_t itemId);
    void rasterizeTriangle(zr::Vec2 a, float za,
                           zr::Vec2 b, float zb,
                           zr::Vec2 c, float zc,
                           zr::Color color,
                           std::int32_t itemId);

    int width_ = 0;
    int height_ = 0;
    std::vector<float> depth_;
    std::vector<std::uint8_t> rgba_;
    std::vector<std::int32_t> hitId_;
};

} // namespace gChart::chart::detail3d
