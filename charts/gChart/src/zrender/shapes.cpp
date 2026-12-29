#include "gChart/zrender/shapes.h"

#include <graphics/detail/grapheme.h>
#include <graphics/svg_path_format.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gChart::zr {

float Text::estimatedWidth() const {
    // Layout runs before a painter is selected. Estimate one advance per
    // displayed cluster so CJK text, flags and joined emoji stay centered.
    std::size_t narrow = 0, wide = 0;
    std::size_t cursor = 0;
    while (cursor < text.size()) {
        vstr cluster{};
        if (gUIkits::graphics::unicode_text::next_cluster(text, &cursor, &cluster) != SALTS_UNICODE_OK)
            return static_cast<float>(text.size()) * style.fontSize * 0.56f;
        if (cluster.len == 1) {
            ++narrow;
            continue;
        }
        std::size_t offset = 0;
        unicode_scalar first{};
        if (unicode_utf8_next(cluster, &offset, &first) != SALTS_UNICODE_OK) continue;
        const bool full = first.value >= 0x2e80 ||
            (first.properties & (SALTS_UNICODE_PROPERTY_EMOJI_PRESENTATION |
                                 SALTS_UNICODE_PROPERTY_EXTENDED_PICTOGRAPHIC)) != 0;
        if (full) ++wide;
        else ++narrow;
    }
    return static_cast<float>(narrow) * style.fontSize * 0.56f + static_cast<float>(wide) * style.fontSize;
}

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;

float normalizeAngle(float a) {
    a = std::fmod(a, kTwoPi);
    if (a < 0.0f) a += kTwoPi;
    return a;
}

bool angleInRange(float angle, float start, float end, bool clockwise) {
    float span = clockwise ? (end - start) : (start - end);
    if (span >= kTwoPi - 1e-4f) return true;
    if (span <= 1e-6f) return false;
    const float a = normalizeAngle(angle);
    const float s = normalizeAngle(start);
    const float e = normalizeAngle(end);
    if (clockwise) {
        if (s <= e) return a >= s && a <= e;
        return a >= s || a <= e;
    } else {
        if (e <= s) return a >= e && a <= s;
        return a >= e || a <= s;
    }
}

float pointToSegmentDistSq(float px, float py, float x1, float y1, float x2, float y2) {
    const float dx = x2 - x1;
    const float dy = y2 - y1;
    const float lenSq = dx * dx + dy * dy;
    if (lenSq <= 1e-8f) {
        const float ex = px - x1;
        const float ey = py - y1;
        return ex * ex + ey * ey;
    }
    const float t = std::clamp(((px - x1) * dx + (py - y1) * dy) / lenSq, 0.0f, 1.0f);
    const float projX = x1 + t * dx;
    const float projY = y1 + t * dy;
    const float ex = px - projX;
    const float ey = py - projY;
    return ex * ex + ey * ey;
}

void appendSmoothPolylinePath(std::string& out, const std::vector<Vec2>& pts, float smooth, bool close) {
    if (pts.empty()) return;
    char buf[160];
    gUIkits::graphics::format_svg_path(buf, sizeof(buf), "M %.3f %.3f", pts[0].x, pts[0].y);
    out += buf;
    if (pts.size() == 1) {
        if (close) out += " Z";
        return;
    }
    if (smooth <= 0.0f || pts.size() < 3) {
        for (std::size_t i = 1; i < pts.size(); ++i) {
            gUIkits::graphics::format_svg_path(buf, sizeof(buf), " L %.3f %.3f", pts[i].x, pts[i].y);
            out += buf;
        }
        if (close) out += " Z";
        return;
    }
    const float tension = std::clamp(smooth, 0.0f, 1.0f) * 0.5f;
    const std::size_t n = pts.size();
    const std::size_t segCount = close ? n : (n - 1);
    for (std::size_t i = 0; i < segCount; ++i) {
        const Vec2 p0 = pts[(i == 0) ? (close ? n - 1 : 0) : (i - 1)];
        const Vec2 p1 = pts[i];
        const Vec2 p2 = pts[(i + 1) % n];
        const Vec2 p3 = pts[(i + 2 < n) ? (i + 2) : (close ? (i + 2) % n : n - 1)];
        const float cp1x = p1.x + (p2.x - p0.x) * tension / 1.5f;
        const float cp1y = p1.y + (p2.y - p0.y) * tension / 1.5f;
        const float cp2x = p2.x - (p3.x - p1.x) * tension / 1.5f;
        const float cp2y = p2.y - (p3.y - p1.y) * tension / 1.5f;
        gUIkits::graphics::format_svg_path(buf, sizeof(buf),
            " C %.3f %.3f %.3f %.3f %.3f %.3f",
            cp1x, cp1y, cp2x, cp2y, p2.x, p2.y);
        out += buf;
    }
    if (close) out += " Z";
}

} // namespace

bool pointInPolygon(const std::vector<Vec2>& pts, float px, float py) {
    if (pts.size() < 3) return false;
    bool inside = false;
    for (std::size_t i = 0, j = pts.size() - 1; i < pts.size(); j = i++) {
        const float xi = pts[i].x, yi = pts[i].y;
        const float xj = pts[j].x, yj = pts[j].y;
        const bool intersect = ((yi > py) != (yj > py)) &&
            (px < (xj - xi) * (py - yi) / ((yj - yi) != 0.0f ? (yj - yi) : 1e-9f) + xi);
        if (intersect) inside = !inside;
    }
    return inside;
}

std::string Rect::buildSvgPath() const {
    const float x0 = width >= 0.0f ? rx : rx + width;
    const float y0 = height >= 0.0f ? ry : ry + height;
    const float w = std::abs(width);
    const float h = std::abs(height);
    if (w <= 0.0f || h <= 0.0f) return {};

    const float maxR = (std::min)(w, h) * 0.5f;
    const float rTL = std::clamp(r[0], 0.0f, maxR);
    const float rTR = std::clamp(r[1], 0.0f, maxR);
    const float rBR = std::clamp(r[2], 0.0f, maxR);
    const float rBL = std::clamp(r[3], 0.0f, maxR);

    char buf[512];
    gUIkits::graphics::format_svg_path(buf, sizeof(buf),
        "M %.3f %.3f H %.3f Q %.3f %.3f %.3f %.3f V %.3f Q %.3f %.3f %.3f %.3f H %.3f Q %.3f %.3f %.3f %.3f V %.3f Q %.3f %.3f %.3f %.3f Z",
        x0 + rTL, y0,
        x0 + w - rTR,
        x0 + w, y0, x0 + w, y0 + rTR,
        y0 + h - rBR,
        x0 + w, y0 + h, x0 + w - rBR, y0 + h,
        x0 + rBL,
        x0, y0 + h, x0, y0 + h - rBL,
        y0 + rTL,
        x0, y0, x0 + rTL, y0);
    return buf;
}

std::string Sector::buildSvgPath() const {
    if (r <= 0.0f) return {};
    float span = clockwise ? (endAngle - startAngle) : (startAngle - endAngle);
    if (span <= 1e-6f) return {};
    const bool fullCircle = span >= kTwoPi - 1e-4f;
    const int sweepOut = clockwise ? 1 : 0;
    const int sweepIn = clockwise ? 0 : 1;

    char buf[512];
    std::string out;

    if (fullCircle) {
        const float mid = startAngle + (clockwise ? kPi : -kPi);
        const float ox0 = cx + r * std::cos(startAngle);
        const float oy0 = cy + r * std::sin(startAngle);
        const float ox1 = cx + r * std::cos(mid);
        const float oy1 = cy + r * std::sin(mid);
        gUIkits::graphics::format_svg_path(buf, sizeof(buf),
            "M %.3f %.3f A %.3f %.3f 0 1 %d %.3f %.3f A %.3f %.3f 0 1 %d %.3f %.3f Z",
            ox0, oy0, r, r, sweepOut, ox1, oy1, r, r, sweepOut, ox0, oy0);
        out = buf;
        if (r0 > 0.0f) {
            const float ix0 = cx + r0 * std::cos(startAngle);
            const float iy0 = cy + r0 * std::sin(startAngle);
            const float ix1 = cx + r0 * std::cos(mid);
            const float iy1 = cy + r0 * std::sin(mid);
            gUIkits::graphics::format_svg_path(buf, sizeof(buf),
                " M %.3f %.3f A %.3f %.3f 0 1 %d %.3f %.3f A %.3f %.3f 0 1 %d %.3f %.3f Z",
                ix0, iy0, r0, r0, sweepIn, ix1, iy1, r0, r0, sweepIn, ix0, iy0);
            out += buf;
        }
        return out;
    }

    // Rounded sector corners (mirrors ZRender roundSector.ts when cornerRadius > 0)
    const float cr = std::clamp(cornerRadius, 0.0f, (std::min)((r - r0) * 0.45f, r * span * 0.35f));
    if (cr > 0.25f && r0 > 1e-4f) {
        const float dir = clockwise ? 1.0f : -1.0f;
        const float dAOut = cr / (std::max)(1.0f, r);
        const float dAIn = cr / (std::max)(1.0f, r0);
        if (dAOut * 2.1f < span && dAIn * 2.1f < span) {
            const float oa0 = startAngle + dir * dAOut;
            const float oa1 = endAngle - dir * dAOut;
            const float oam = (oa0 + oa1) * 0.5f;
            const float ia0 = startAngle + dir * dAIn;
            const float ia1 = endAngle - dir * dAIn;
            const float iam = (ia0 + ia1) * 0.5f;

            // Corner tangents
            const float oStartX = cx + r * std::cos(oa0), oStartY = cy + r * std::sin(oa0);
            const float oMidX   = cx + r * std::cos(oam), oMidY   = cy + r * std::sin(oam);
            const float oEndX   = cx + r * std::cos(oa1), oEndY   = cy + r * std::sin(oa1);

            const float oCtrl1X = cx + r * std::cos(endAngle), oCtrl1Y = cy + r * std::sin(endAngle);
            const float rEndOutX = cx + (r - cr) * std::cos(endAngle), rEndOutY = cy + (r - cr) * std::sin(endAngle);
            const float rEndInX  = cx + (r0 + cr) * std::cos(endAngle), rEndInY = cy + (r0 + cr) * std::sin(endAngle);
            const float iCtrl1X  = cx + r0 * std::cos(endAngle), iCtrl1Y = cy + r0 * std::sin(endAngle);

            const float iEndX   = cx + r0 * std::cos(ia1), iEndY   = cy + r0 * std::sin(ia1);
            const float iMidX   = cx + r0 * std::cos(iam), iMidY   = cy + r0 * std::sin(iam);
            const float iStartX = cx + r0 * std::cos(ia0), iStartY = cy + r0 * std::sin(ia0);

            const float iCtrl0X  = cx + r0 * std::cos(startAngle), iCtrl0Y = cy + r0 * std::sin(startAngle);
            const float rStartInX  = cx + (r0 + cr) * std::cos(startAngle), rStartInY = cy + (r0 + cr) * std::sin(startAngle);
            const float rStartOutX = cx + (r - cr) * std::cos(startAngle), rStartOutY = cy + (r - cr) * std::sin(startAngle);
            const float oCtrl0X = cx + r * std::cos(startAngle), oCtrl0Y = cy + r * std::sin(startAngle);

            char rbuf[768];
            gUIkits::graphics::format_svg_path(rbuf, sizeof(rbuf),
                "M %.3f %.3f A %.3f %.3f 0 0 %d %.3f %.3f A %.3f %.3f 0 0 %d %.3f %.3f "
                "Q %.3f %.3f %.3f %.3f L %.3f %.3f Q %.3f %.3f %.3f %.3f "
                "A %.3f %.3f 0 0 %d %.3f %.3f A %.3f %.3f 0 0 %d %.3f %.3f "
                "Q %.3f %.3f %.3f %.3f L %.3f %.3f Q %.3f %.3f %.3f %.3f Z",
                oStartX, oStartY, r, r, sweepOut, oMidX, oMidY, r, r, sweepOut, oEndX, oEndY,
                oCtrl1X, oCtrl1Y, rEndOutX, rEndOutY, rEndInX, rEndInY, iCtrl1X, iCtrl1Y, iEndX, iEndY,
                r0, r0, sweepIn, iMidX, iMidY, r0, r0, sweepIn, iStartX, iStartY,
                iCtrl0X, iCtrl0Y, rStartInX, rStartInY, rStartOutX, rStartOutY, oCtrl0X, oCtrl0Y, oStartX, oStartY);
            return rbuf;
        }
    }

    // Split outer and inner arcs cleanly into 2 halves so every arc <= pi (matches SVG & gCanvas arc precision).
    const float midAngle = startAngle + (clockwise ? span * 0.5f : -span * 0.5f);
    const float ox0 = cx + r * std::cos(startAngle);
    const float oy0 = cy + r * std::sin(startAngle);
    const float oxm = cx + r * std::cos(midAngle);
    const float oym = cy + r * std::sin(midAngle);
    const float ox1 = cx + r * std::cos(endAngle);
    const float oy1 = cy + r * std::sin(endAngle);

    if (r0 <= 1e-4f) {
        gUIkits::graphics::format_svg_path(buf, sizeof(buf),
            "M %.3f %.3f L %.3f %.3f A %.3f %.3f 0 0 %d %.3f %.3f A %.3f %.3f 0 0 %d %.3f %.3f Z",
            cx, cy, ox0, oy0,
            r, r, sweepOut, oxm, oym,
            r, r, sweepOut, ox1, oy1);
        return buf;
    }

    const float ix1 = cx + r0 * std::cos(endAngle);
    const float iy1 = cy + r0 * std::sin(endAngle);
    const float ixm = cx + r0 * std::cos(midAngle);
    const float iym = cy + r0 * std::sin(midAngle);
    const float ix0 = cx + r0 * std::cos(startAngle);
    const float iy0 = cy + r0 * std::sin(startAngle);

    gUIkits::graphics::format_svg_path(buf, sizeof(buf),
        "M %.3f %.3f A %.3f %.3f 0 0 %d %.3f %.3f A %.3f %.3f 0 0 %d %.3f %.3f L %.3f %.3f A %.3f %.3f 0 0 %d %.3f %.3f A %.3f %.3f 0 0 %d %.3f %.3f Z",
        ox0, oy0,
        r, r, sweepOut, oxm, oym,
        r, r, sweepOut, ox1, oy1,
        ix1, iy1,
        r0, r0, sweepIn, ixm, iym,
        r0, r0, sweepIn, ix0, iy0);
    return buf;
}

bool Sector::containLocal(float lx, float ly) const {
    const float dx = lx - cx;
    const float dy = ly - cy;
    const float dist = std::hypot(dx, dy);
    if (dist < r0 || dist > r) return false;
    const float angle = std::atan2(dy, dx);
    return angleInRange(angle, startAngle, endAngle, clockwise);
}

std::string Ring::buildSvgPath() const {
    Sector s;
    s.cx = cx; s.cy = cy; s.r0 = r0; s.r = r;
    s.startAngle = 0.0f; s.endAngle = kTwoPi; s.clockwise = true;
    return s.buildSvgPath();
}

std::string Arc::buildSvgPath() const {
    if (r <= 0.0f) return {};
    float span = clockwise ? (endAngle - startAngle) : (startAngle - endAngle);
    if (span <= 1e-6f) return {};
    const int sweep = clockwise ? 1 : 0;
    const float mid = startAngle + (clockwise ? span * 0.5f : -span * 0.5f);
    const float x0 = cx + r * std::cos(startAngle);
    const float y0 = cy + r * std::sin(startAngle);
    const float xm = cx + r * std::cos(mid);
    const float ym = cy + r * std::sin(mid);
    const float x1 = cx + r * std::cos(endAngle);
    const float y1 = cy + r * std::sin(endAngle);
    char buf[256];
    gUIkits::graphics::format_svg_path(buf, sizeof(buf),
        "M %.3f %.3f A %.3f %.3f 0 0 %d %.3f %.3f A %.3f %.3f 0 0 %d %.3f %.3f",
        x0, y0, r, r, sweep, xm, ym, r, r, sweep, x1, y1);
    return buf;
}

bool Arc::containLocal(float lx, float ly) const {
    const float dx = lx - cx;
    const float dy = ly - cy;
    const float dist = std::hypot(dx, dy);
    const float tol = (std::max)(style.lineWidth * 0.5f, 4.0f);
    if (std::abs(dist - r) > tol) return false;
    return angleInRange(std::atan2(dy, dx), startAngle, endAngle, clockwise);
}

bool Line::containLocal(float lx, float ly) const {
    const float tol = (std::max)(style.lineWidth * 0.5f, 4.0f);
    return pointToSegmentDistSq(lx, ly, x1, y1, x2, y2) <= tol * tol;
}

std::string Polyline::buildSvgPath() const {
    std::string out;
    appendSmoothPolylinePath(out, points, smooth, false);
    return out;
}

BoundingRect Polyline::getBoundingRect() const {
    if (points.empty()) return {};
    float minX = points[0].x, maxX = points[0].x;
    float minY = points[0].y, maxY = points[0].y;
    for (const auto& p : points) {
        minX = (std::min)(minX, p.x);
        maxX = (std::max)(maxX, p.x);
        minY = (std::min)(minY, p.y);
        maxY = (std::max)(maxY, p.y);
    }
    return {minX, minY, maxX - minX, maxY - minY};
}

bool Polyline::containLocal(float lx, float ly) const {
    if (points.size() < 2) return false;
    const float tol = (std::max)(style.lineWidth * 0.5f, 5.0f);
    const float tolSq = tol * tol;
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        if (pointToSegmentDistSq(lx, ly, points[i].x, points[i].y,
                                 points[i + 1].x, points[i + 1].y) <= tolSq) {
            return true;
        }
    }
    return false;
}

std::string Polygon::buildSvgPath() const {
    std::string out;
    appendSmoothPolylinePath(out, points, smooth, true);
    return out;
}

BoundingRect Polygon::getBoundingRect() const {
    if (points.empty()) return {};
    float minX = points[0].x, maxX = points[0].x;
    float minY = points[0].y, maxY = points[0].y;
    for (const auto& p : points) {
        minX = (std::min)(minX, p.x);
        maxX = (std::max)(maxX, p.x);
        minY = (std::min)(minY, p.y);
        maxY = (std::max)(maxY, p.y);
    }
    return {minX, minY, maxX - minX, maxY - minY};
}

bool Polygon::containLocal(float lx, float ly) const {
    return pointInPolygon(points, lx, ly);
}

std::string BezierCurve::buildSvgPath() const {
    char buf[192];
    gUIkits::graphics::format_svg_path(buf, sizeof(buf),
        "M %.3f %.3f C %.3f %.3f %.3f %.3f %.3f %.3f",
        x1, y1, cpx1, cpy1, cpx2, cpy2, x2, y2);
    return buf;
}

bool BezierCurve::containLocal(float lx, float ly) const {
    const float tol = (std::max)(style.lineWidth * 0.5f, 5.0f);
    const float tolSq = tol * tol;
    constexpr int kSteps = 16;
    Vec2 prev{x1, y1};
    for (int i = 1; i <= kSteps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSteps);
        const float u = 1.0f - t;
        const float px = u*u*u*x1 + 3*u*u*t*cpx1 + 3*u*t*t*cpx2 + t*t*t*x2;
        const float py = u*u*u*y1 + 3*u*u*t*cpy1 + 3*u*t*t*cpy2 + t*t*t*y2;
        if (pointToSegmentDistSq(lx, ly, prev.x, prev.y, px, py) <= tolSq) return true;
        prev = {px, py};
    }
    return false;
}

bool Path::containLocal(float lx, float ly) const {
    if (!bounds.empty() && !bounds.contain(lx, ly)) return false;
    if (!hitPolygons.empty()) {
        for (const auto& poly : hitPolygons) {
            if (pointInPolygon(poly, lx, ly)) return true;
        }
        return false;
    }
    return !bounds.empty() && bounds.contain(lx, ly);
}

} // namespace gChart::zr
