#pragma once

#include "gChart/zrender/element.h"

#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace gChart::zr {

// Rounded / crisp rectangle (supports uniform or per-corner radii [tl, tr, br, bl])
class Rect : public Displayable {
public:
    float rx = 0.0f;
    float ry = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    std::array<float, 4> r{0.0f, 0.0f, 0.0f, 0.0f};

    ElementType type() const override { return ElementType::Rect; }

    void setRadius(float uniform) { r = {uniform, uniform, uniform, uniform}; }
    bool hasPerCornerRadius() const {
        return !(std::abs(r[0] - r[1]) < 1e-4f &&
                 std::abs(r[0] - r[2]) < 1e-4f &&
                 std::abs(r[0] - r[3]) < 1e-4f);
    }

    std::string buildSvgPath() const;

    BoundingRect getBoundingRect() const override {
        const float x0 = width >= 0.0f ? rx : rx + width;
        const float y0 = height >= 0.0f ? ry : ry + height;
        return {x0, y0, std::abs(width), std::abs(height)};
    }

    bool containLocal(float lx, float ly) const override {
        return getBoundingRect().contain(lx, ly);
    }
};

class Circle : public Displayable {
public:
    float cx = 0.0f;
    float cy = 0.0f;
    float r = 0.0f;

    ElementType type() const override { return ElementType::Circle; }

    BoundingRect getBoundingRect() const override {
        return {cx - r, cy - r, r * 2.0f, r * 2.0f};
    }

    bool containLocal(float lx, float ly) const override {
        const float dx = lx - cx;
        const float dy = ly - cy;
        const float hitR = (std::max)(r, 4.0f);
        return dx * dx + dy * dy <= hitR * hitR;
    }
};

class Ellipse : public Displayable {
public:
    float cx = 0.0f;
    float cy = 0.0f;
    float rx = 0.0f;
    float ry = 0.0f;

    ElementType type() const override { return ElementType::Ellipse; }

    BoundingRect getBoundingRect() const override {
        return {cx - rx, cy - ry, rx * 2.0f, ry * 2.0f};
    }

    bool containLocal(float lx, float ly) const override {
        if (rx <= 0.0f || ry <= 0.0f) return false;
        const float nx = (lx - cx) / rx;
        const float ny = (ly - cy) / ry;
        return nx * nx + ny * ny <= 1.0f;
    }
};

// Pie / Donut / Sunburst / Gauge sector (angles in radians, standard screen coords: 0 = right, +pi/2 = down)
class Sector : public Displayable {
public:
    float cx = 0.0f;
    float cy = 0.0f;
    float r0 = 0.0f;
    float r = 0.0f;
    float startAngle = 0.0f;
    float endAngle = 0.0f;
    bool clockwise = true;
    float cornerRadius = 0.0f;

    ElementType type() const override { return ElementType::Sector; }

    std::string buildSvgPath() const;

    BoundingRect getBoundingRect() const override {
        return {cx - r, cy - r, r * 2.0f, r * 2.0f};
    }

    bool containLocal(float lx, float ly) const override;
};

class Ring : public Displayable {
public:
    float cx = 0.0f;
    float cy = 0.0f;
    float r0 = 0.0f;
    float r = 0.0f;

    ElementType type() const override { return ElementType::Ring; }

    std::string buildSvgPath() const;

    BoundingRect getBoundingRect() const override {
        return {cx - r, cy - r, r * 2.0f, r * 2.0f};
    }

    bool containLocal(float lx, float ly) const override {
        const float d = std::hypot(lx - cx, ly - cy);
        return d >= r0 && d <= r;
    }
};

class Arc : public Displayable {
public:
    float cx = 0.0f;
    float cy = 0.0f;
    float r = 0.0f;
    float startAngle = 0.0f;
    float endAngle = 0.0f;
    bool clockwise = true;

    ElementType type() const override { return ElementType::Arc; }

    std::string buildSvgPath() const;

    BoundingRect getBoundingRect() const override {
        return {cx - r, cy - r, r * 2.0f, r * 2.0f};
    }

    bool containLocal(float lx, float ly) const override;
};

class Line : public Displayable {
public:
    float x1 = 0.0f;
    float y1 = 0.0f;
    float x2 = 0.0f;
    float y2 = 0.0f;

    ElementType type() const override { return ElementType::Line; }

    BoundingRect getBoundingRect() const override {
        const float minX = (std::min)(x1, x2);
        const float minY = (std::min)(y1, y2);
        return {minX, minY, std::abs(x2 - x1), std::abs(y2 - y1)};
    }

    bool containLocal(float lx, float ly) const override;
};

class Polyline : public Displayable {
public:
    std::vector<Vec2> points;
    float smooth = 0.0f; // 0 = straight segments, >0 = cubic bezier smoothness (0..1)

    ElementType type() const override { return ElementType::Polyline; }

    std::string buildSvgPath() const;

    BoundingRect getBoundingRect() const override;
    bool containLocal(float lx, float ly) const override;
};

class Polygon : public Displayable {
public:
    std::vector<Vec2> points;
    float smooth = 0.0f;

    ElementType type() const override { return ElementType::Polygon; }

    std::string buildSvgPath() const;

    BoundingRect getBoundingRect() const override;
    bool containLocal(float lx, float ly) const override;
};

class BezierCurve : public Displayable {
public:
    float x1 = 0.0f, y1 = 0.0f;
    float cpx1 = 0.0f, cpy1 = 0.0f;
    float cpx2 = 0.0f, cpy2 = 0.0f;
    float x2 = 0.0f, y2 = 0.0f;

    ElementType type() const override { return ElementType::BezierCurve; }

    std::string buildSvgPath() const;

    BoundingRect getBoundingRect() const override {
        const float minX = (std::min)({x1, cpx1, cpx2, x2});
        const float maxX = (std::max)({x1, cpx1, cpx2, x2});
        const float minY = (std::min)({y1, cpy1, cpy2, y2});
        const float maxY = (std::max)({y1, cpy1, cpy2, y2});
        return {minX, minY, maxX - minX, maxY - minY};
    }

    bool containLocal(float lx, float ly) const override;
};

class Path : public Displayable {
public:
    std::string d;
    BoundingRect bounds;
    std::vector<std::vector<Vec2>> hitPolygons; // optional exact hit polygons (e.g. GeoJSON)

    ElementType type() const override { return ElementType::Path; }

    BoundingRect getBoundingRect() const override { return bounds; }
    bool containLocal(float lx, float ly) const override;
};

class Text : public Displayable {
public:
    std::string text;
    float tx = 0.0f;
    float ty = 0.0f;
    // Optional screen bounds of a symbol whose label can move around it.
    std::optional<BoundingRect> labelAnchor;

    ElementType type() const override { return ElementType::Text; }

    float estimatedWidth() const;

    float estimatedHeight() const {
        return style.fontSize * 1.2f;
    }

    Vec2 resolvedTopLeft() const {
        const float w = estimatedWidth();
        const float h = style.fontSize;
        float px = tx;
        float py = ty;
        if (style.textAlign == TextAlign::Center) px -= w * 0.5f;
        else if (style.textAlign == TextAlign::Right) px -= w;
        if (style.textVerticalAlign == TextVerticalAlign::Middle) py -= h * 0.5f;
        else if (style.textVerticalAlign == TextVerticalAlign::Bottom) py -= h;
        return {px, py};
    }

    BoundingRect getBoundingRect() const override {
        const Vec2 tl = resolvedTopLeft();
        return {tl.x, tl.y, estimatedWidth(), estimatedHeight()};
    }

    bool containLocal(float lx, float ly) const override {
        return getBoundingRect().contain(lx, ly);
    }
};

class Image : public Displayable {
public:
    std::string src;
    float ix = 0.0f;
    float iy = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    ElementType type() const override { return ElementType::Image; }

    BoundingRect getBoundingRect() const override {
        return {ix, iy, width, height};
    }

    bool containLocal(float lx, float ly) const override {
        return getBoundingRect().contain(lx, ly);
    }
};

// CPU Z-buffered RGBA8 surface blitted directly to gCanvas for true per-pixel 3D depth occlusion
class RasterSurface : public Displayable {
public:
    float rx = 0.0f;
    float ry = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    int pixelWidth = 0;
    int pixelHeight = 0;
    std::vector<std::uint8_t> rgba;

    ElementType type() const override { return ElementType::RasterSurface; }

    BoundingRect getBoundingRect() const override {
        return {rx, ry, width, height};
    }

    bool containLocal(float lx, float ly) const override {
        return getBoundingRect().contain(lx, ly);
    }
};

// Shared geometric helper: point-in-polygon (ray casting)
bool pointInPolygon(const std::vector<Vec2>& pts, float px, float py);

} // namespace gChart::zr
