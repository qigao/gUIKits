#pragma once

#include <graphics/types.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gChart::zr {

using Color = gUIkits::graphics::Color;
using ColorStop = gUIkits::graphics::ColorStop;
using LinearGradient = gUIkits::graphics::LinearGradient;
using RadialGradient = gUIkits::graphics::RadialGradient;
using Paint = gUIkits::graphics::Paint;
using Vec2 = gUIkits::graphics::Vec2;

struct BoundingRect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    BoundingRect() = default;
    BoundingRect(float x_, float y_, float w_, float h_)
        : x(x_), y(y_), width(w_), height(h_) {}

    bool empty() const { return width <= 0.0f || height <= 0.0f; }
    float right() const { return x + width; }
    float bottom() const { return y + height; }
    float cx() const { return x + width * 0.5f; }
    float cy() const { return y + height * 0.5f; }

    bool contain(float px, float py) const {
        return px >= x && px <= x + width && py >= y && py <= y + height;
    }

    void unionWith(const BoundingRect& other) {
        if (other.empty()) return;
        if (empty()) {
            *this = other;
            return;
        }
        const float minX = (std::min)(x, other.x);
        const float minY = (std::min)(y, other.y);
        const float maxX = (std::max)(right(), other.right());
        const float maxY = (std::max)(bottom(), other.bottom());
        x = minX;
        y = minY;
        width = maxX - minX;
        height = maxY - minY;
    }

    bool intersect(const BoundingRect& other) const {
        return !(x > other.right() || right() < other.x ||
                 y > other.bottom() || bottom() < other.y);
    }
};

// 2D affine matrix: [a, b, c, d, e, f]
// x' = a*x + c*y + e
// y' = b*x + d*y + f
struct Matrix2D {
    float a = 1.0f, b = 0.0f;
    float c = 0.0f, d = 1.0f;
    float e = 0.0f, f = 0.0f;

    static Matrix2D identity() { return Matrix2D{}; }

    bool isIdentity() const {
        return std::abs(a - 1.0f) < 1e-6f && std::abs(b) < 1e-6f &&
               std::abs(c) < 1e-6f && std::abs(d - 1.0f) < 1e-6f &&
               std::abs(e) < 1e-6f && std::abs(f) < 1e-6f;
    }

    bool isTranslationOnly() const {
        return std::abs(a - 1.0f) < 1e-6f && std::abs(b) < 1e-6f &&
               std::abs(c) < 1e-6f && std::abs(d - 1.0f) < 1e-6f;
    }

    Vec2 apply(float px, float py) const {
        return {a * px + c * py + e, b * px + d * py + f};
    }

    Vec2 apply(Vec2 p) const { return apply(p.x, p.y); }

    Matrix2D operator*(const Matrix2D& rhs) const {
        Matrix2D out;
        out.a = a * rhs.a + c * rhs.b;
        out.b = b * rhs.a + d * rhs.b;
        out.c = a * rhs.c + c * rhs.d;
        out.d = b * rhs.c + d * rhs.d;
        out.e = a * rhs.e + c * rhs.f + e;
        out.f = b * rhs.e + d * rhs.f + f;
        return out;
    }

    Matrix2D inverted() const {
        const float det = a * d - b * c;
        if (std::abs(det) < 1e-10f) return identity();
        const float inv = 1.0f / det;
        Matrix2D out;
        out.a = d * inv;
        out.b = -b * inv;
        out.c = -c * inv;
        out.d = a * inv;
        out.e = (c * f - d * e) * inv;
        out.f = (b * e - a * f) * inv;
        return out;
    }

    BoundingRect transformRect(const BoundingRect& r) const {
        const Vec2 p0 = apply(r.x, r.y);
        const Vec2 p1 = apply(r.right(), r.y);
        const Vec2 p2 = apply(r.x, r.bottom());
        const Vec2 p3 = apply(r.right(), r.bottom());
        const float minX = (std::min)({p0.x, p1.x, p2.x, p3.x});
        const float maxX = (std::max)({p0.x, p1.x, p2.x, p3.x});
        const float minY = (std::min)({p0.y, p1.y, p2.y, p3.y});
        const float maxY = (std::max)({p0.y, p1.y, p2.y, p3.y});
        return {minX, minY, maxX - minX, maxY - minY};
    }

    gUIkits::graphics::Transform toStunTransform() const {
        gUIkits::graphics::Transform t;
        t.data[0] = a; t.data[1] = c; t.data[2] = e;
        t.data[3] = b; t.data[4] = d; t.data[5] = f;
        t.data[6] = 0.0f; t.data[7] = 0.0f; t.data[8] = 1.0f;
        return t;
    }
};

enum class TextAlign { Left, Center, Right };
enum class TextVerticalAlign { Top, Middle, Bottom };

struct Style {
    Paint fill = Paint::none();
    Paint stroke = Paint::none();
    float lineWidth = 0.0f;
    std::vector<float> lineDash;
    float opacity = 1.0f;

    float shadowBlur = 0.0f;
    float shadowOffsetX = 0.0f;
    float shadowOffsetY = 0.0f;
    Color shadowColor{0.0f, 0.0f, 0.0f, 0.0f};

    // Text style fields
    std::string fontFamily = "sans-serif";
    float fontSize = 12.0f;
    bool fontBold = false;
    TextAlign textAlign = TextAlign::Left;
    TextVerticalAlign textVerticalAlign = TextVerticalAlign::Top;
    Color textFill{0.2f, 0.2f, 0.2f, 1.0f};
    bool hasTextFill = false;

    bool hasFill() const {
        if (fill.type == Paint::Type::None) return false;
        if (fill.type == Paint::Type::Solid && fill.color.a <= 0.0f) return false;
        return true;
    }
    bool hasStroke() const {
        if (stroke.type == Paint::Type::None || lineWidth <= 0.0f) return false;
        if (stroke.type == Paint::Type::Solid && stroke.color.a <= 0.0f) return false;
        return true;
    }
};

// State override (mirrors ZRender ElementState)
struct StyleOverride {
    std::optional<Paint> fill;
    std::optional<Paint> stroke;
    std::optional<float> lineWidth;
    std::optional<float> opacity;
    std::optional<float> scaleX;
    std::optional<float> scaleY;
    std::optional<float> shadowBlur;
    std::optional<Color> shadowColor;
};

// Attached ECharts semantic metadata (mirrors echarts/src/util/innerStore.ts)
struct ECData {
    int seriesIndex = -1;
    int dataIndex = -1;
    std::string dataId;
    std::string dataName;
    std::string seriesName;
    double value = 0.0;
    bool hasDatum = false;

    std::string componentMainType;
    int componentIndex = -1;
    std::string legendName;
    bool isLegendItem = false;
    bool isLegendScrollBtn = false;
    int legendScrollDelta = 0; // -1 prev, +1 next
    bool isDataZoomHandle = false;
    bool isDataZoomVertical = false;
    int dataZoomHandleKind = 0; // 0=none, 1=start, 2=end, 3=window
    bool isVisualMapPiece = false;
    bool isVisualMapHandle = false;
    bool isVisualMapVertical = false;
    int visualMapHandleKind = 0; // 0=none, 1=min, 2=max
    bool isTreemapBreadcrumb = false;
    bool isTreemapDrillable = false;
    bool isSunburstDrillable = false;
    bool isSunburstBack = false;
    bool isTreeCollapsible = false;
    bool treeNodeCollapsed = false;
    bool isPieSlice = false;
    bool isTimelineControl = false;
    std::string timelineAction; // "play", "prev", "next", "goto"
    int timelineIndex = -1;
    bool isToolboxButton = false;
    std::string toolboxFeature; // "restore", "saveAsImage", "dataView", "magicType:line", "magicType:bar", "magicType:stack", "dataZoom"
    bool isSeriesLabel = false;
};

} // namespace gChart::zr
