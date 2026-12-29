#include "chart/3d/charts_3d_zbuffer.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace gChart::chart::detail3d {

namespace {

inline std::uint8_t toU8(float c) noexcept {
    return static_cast<std::uint8_t>(std::lround(std::clamp(c, 0.0f, 1.0f) * 255.0f));
}

inline float edgeFn(zr::Vec2 a, zr::Vec2 b, float px, float py) noexcept {
    return (px - a.x) * (b.y - a.y) - (py - a.y) * (b.x - a.x);
}

} // namespace

ZBuffer3D::ZBuffer3D(int width, int height)
    : width_(width),
      height_(height),
      depth_(static_cast<std::size_t>(width) * static_cast<std::size_t>(height),
             -std::numeric_limits<float>::infinity()),
      rgba_(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4U, 0),
      hitId_(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), -1) {}

void ZBuffer3D::writePixel(int x, int y, float z, zr::Color color, std::int32_t itemId) {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return;
    const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
                            static_cast<std::size_t>(x);
    if (z < depth_[idx]) return;

    const float srcA = std::clamp(color.a, 0.0f, 1.0f);
    if (srcA <= 0.001f) return;

    const std::size_t p = idx * 4U;
    if (srcA >= 0.995f || rgba_[p + 3] == 0) {
        depth_[idx] = z;
        rgba_[p + 0] = toU8(color.r);
        rgba_[p + 1] = toU8(color.g);
        rgba_[p + 2] = toU8(color.b);
        rgba_[p + 3] = toU8(srcA);
        if (itemId >= 0) hitId_[idx] = itemId;
        return;
    }

    // Standard Porter-Duff source-over alpha blend against existing depth-behind pixel
    const float dstR = static_cast<float>(rgba_[p + 0]) / 255.0f;
    const float dstG = static_cast<float>(rgba_[p + 1]) / 255.0f;
    const float dstB = static_cast<float>(rgba_[p + 2]) / 255.0f;
    const float dstA = static_cast<float>(rgba_[p + 3]) / 255.0f;
    const float outA = srcA + dstA * (1.0f - srcA);
    if (outA <= 1e-5f) return;
    const float invOutA = 1.0f / outA;
    rgba_[p + 0] = toU8((color.r * srcA + dstR * dstA * (1.0f - srcA)) * invOutA);
    rgba_[p + 1] = toU8((color.g * srcA + dstG * dstA * (1.0f - srcA)) * invOutA);
    rgba_[p + 2] = toU8((color.b * srcA + dstB * dstA * (1.0f - srcA)) * invOutA);
    rgba_[p + 3] = toU8(outA);
    depth_[idx] = z;
    if (itemId >= 0) hitId_[idx] = itemId;
}

void ZBuffer3D::rasterizeTriangle(zr::Vec2 a, float za,
                                  zr::Vec2 b, float zb,
                                  zr::Vec2 c, float zc,
                                  zr::Color color,
                                  std::int32_t itemId) {
    float area = edgeFn(a, b, c.x, c.y);
    if (std::abs(area) < 1e-4f) return;
    if (area < 0.0f) {
        std::swap(b, c);
        std::swap(zb, zc);
        area = -area;
    }
    const float invArea = 1.0f / area;

    const int minX = (std::max)(0, static_cast<int>(std::floor((std::min)({a.x, b.x, c.x}))));
    const int maxX = (std::min)(width_ - 1, static_cast<int>(std::ceil((std::max)({a.x, b.x, c.x}))));
    const int minY = (std::max)(0, static_cast<int>(std::floor((std::min)({a.y, b.y, c.y}))));
    const int maxY = (std::min)(height_ - 1, static_cast<int>(std::ceil((std::max)({a.y, b.y, c.y}))));

    for (int y = minY; y <= maxY; ++y) {
        const float py = static_cast<float>(y) + 0.5f;
        for (int x = minX; x <= maxX; ++x) {
            const float px = static_cast<float>(x) + 0.5f;
            const float w0 = edgeFn(b, c, px, py);
            const float w1 = edgeFn(c, a, px, py);
            const float w2 = edgeFn(a, b, px, py);
            if (w0 >= -1e-4f && w1 >= -1e-4f && w2 >= -1e-4f) {
                const float z = (w0 * za + w1 * zb + w2 * zc) * invArea;
                writePixel(x, y, z, color, itemId);
            }
        }
    }
}

void ZBuffer3D::rasterizePolygon(const std::vector<zr::Vec2>& pts,
                                 const std::vector<float>& vertDepths,
                                 zr::Color fill,
                                 bool hasFill,
                                 zr::Color stroke,
                                 float strokeW,
                                 std::int32_t itemId) {
    if (pts.size() < 3 || vertDepths.size() != pts.size()) return;
    if (hasFill && fill.a > 0.001f) {
        for (std::size_t i = 1; i + 1 < pts.size(); ++i) {
            rasterizeTriangle(pts[0], vertDepths[0],
                              pts[i], vertDepths[i],
                              pts[i + 1], vertDepths[i + 1],
                              fill, itemId);
        }
    }
    if (strokeW > 0.0f && stroke.a > 0.001f) {
        constexpr float kEdgeBias = 0.0015f;
        for (std::size_t i = 0; i < pts.size(); ++i) {
            const std::size_t next = (i + 1) % pts.size();
            rasterizeLine(pts[i], vertDepths[i] + kEdgeBias,
                          pts[next], vertDepths[next] + kEdgeBias,
                          stroke, strokeW, itemId);
        }
    }
}

void ZBuffer3D::rasterizeSphere(zr::Vec2 center,
                                float radius,
                                float centerDepth,
                                float depthScale,
                                zr::Color fill,
                                zr::Color stroke,
                                float strokeW,
                                std::int32_t itemId) {
    if (radius <= 0.1f) return;
    const float outerR = radius + strokeW * 0.5f;
    const int minX = (std::max)(0, static_cast<int>(std::floor(center.x - outerR - 1.0f)));
    const int maxX = (std::min)(width_ - 1, static_cast<int>(std::ceil(center.x + outerR + 1.0f)));
    const int minY = (std::max)(0, static_cast<int>(std::floor(center.y - outerR - 1.0f)));
    const int maxY = (std::min)(height_ - 1, static_cast<int>(std::ceil(center.y + outerR + 1.0f)));

    // Normalized light direction (upper-left-front)
    constexpr float lx = -0.45f, ly = -0.55f, lz = 0.703f;
    const float invR = 1.0f / radius;

    for (int y = minY; y <= maxY; ++y) {
        const float dy = (static_cast<float>(y) + 0.5f) - center.y;
        for (int x = minX; x <= maxX; ++x) {
            const float dx = (static_cast<float>(x) + 0.5f) - center.x;
            const float dist2 = dx * dx + dy * dy;
            if (dist2 > outerR * outerR) continue;
            const float dist = std::sqrt(dist2);
            if (dist > radius) {
                if (strokeW > 0.0f && stroke.a > 0.001f) {
                    writePixel(x, y, centerDepth, stroke, itemId);
                }
                continue;
            }
            const float nx = dx * invR;
            const float ny = dy * invR;
            const float nz = std::sqrt((std::max)(0.0f, 1.0f - nx * nx - ny * ny));
            const float pixZ = centerDepth + nz * depthScale;

            const float ndl = (std::max)(0.0f, nx * lx + ny * ly + nz * lz);
            // Blinn-Phong half vector with view (0, 0, 1)
            const float hx = lx, hy = ly, hz = lz + 1.0f;
            const float hLen = std::sqrt(hx * hx + hy * hy + hz * hz);
            const float ndh = (std::max)(0.0f, (nx * hx + ny * hy + nz * hz) / hLen);
            const float spec = std::pow(ndh, 24.0f) * 0.42f;
            const float diff = 0.44f + 0.56f * ndl;

            zr::Color shaded{
                std::clamp(fill.r * diff + spec, 0.0f, 1.0f),
                std::clamp(fill.g * diff + spec, 0.0f, 1.0f),
                std::clamp(fill.b * diff + spec, 0.0f, 1.0f),
                fill.a
            };
            writePixel(x, y, pixZ, shaded, itemId);
        }
    }
}

void ZBuffer3D::rasterizeLine(zr::Vec2 p0, float z0,
                              zr::Vec2 p1, float z1,
                              zr::Color stroke,
                              float strokeW,
                              std::int32_t itemId) {
    if (strokeW <= 0.0f || stroke.a <= 0.001f) return;
    const float dx = p1.x - p0.x;
    const float dy = p1.y - p0.y;
    const float len = std::hypot(dx, dy);
    const int steps = (std::max)(1, static_cast<int>(std::ceil(len)));
    const int halfW = static_cast<int>(std::floor(strokeW * 0.5f));
    for (int s = 0; s <= steps; ++s) {
        const float t = static_cast<float>(s) / static_cast<float>(steps);
        const int cx = static_cast<int>(std::lround(p0.x + dx * t));
        const int cy = static_cast<int>(std::lround(p0.y + dy * t));
        const float z = z0 + (z1 - z0) * t;
        for (int oy = -halfW; oy <= halfW; ++oy) {
            for (int ox = -halfW; ox <= halfW; ++ox) {
                writePixel(cx + ox, cy + oy, z, stroke, itemId);
            }
        }
    }
}

std::int32_t ZBuffer3D::pick(float x, float y) const noexcept {
    const int px = static_cast<int>(std::floor(x));
    const int py = static_cast<int>(std::floor(y));
    if (px < 0 || py < 0 || px >= width_ || py >= height_) return -1;
    return hitId_[static_cast<std::size_t>(py) * static_cast<std::size_t>(width_) +
                  static_cast<std::size_t>(px)];
}

bool ZBuffer3D::hasVisiblePixels(std::int32_t itemId) const noexcept {
    if (itemId < 0) return false;
    for (const auto id : hitId_) {
        if (id == itemId) return true;
    }
    return false;
}

} // namespace gChart::chart::detail3d
