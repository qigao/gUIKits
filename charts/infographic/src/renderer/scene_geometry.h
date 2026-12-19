#pragma once

#include <infographic/ir/scene_ir.h>
#include <algorithm>
#include <cmath>
#include <sstream>

namespace flex::modules::infographic::geometry {

inline std::string serialize_path_d(const Path2D& path, MarkerKind marker) {
    std::ostringstream d;
    float prev_x = 0.0f, prev_y = 0.0f, last_x = 0.0f, last_y = 0.0f;
    bool has_seg = false;

    for (const PathCmd& cmd : path.cmds) {
        switch (cmd.verb) {
            case PathVerb::MoveTo:
                d << "M " << cmd.pts[0] << ' ' << cmd.pts[1] << ' ';
                prev_x = last_x = cmd.pts[0];
                prev_y = last_y = cmd.pts[1];
                break;
            case PathVerb::LineTo:
                d << "L " << cmd.pts[0] << ' ' << cmd.pts[1] << ' ';
                prev_x = last_x; prev_y = last_y;
                last_x = cmd.pts[0]; last_y = cmd.pts[1];
                has_seg = true;
                break;
            case PathVerb::QuadTo:
                d << "Q " << cmd.pts[0] << ' ' << cmd.pts[1] << ' '
                  << cmd.pts[2] << ' ' << cmd.pts[3] << ' ';
                prev_x = cmd.pts[0]; prev_y = cmd.pts[1];
                last_x = cmd.pts[2]; last_y = cmd.pts[3];
                has_seg = true;
                break;
            case PathVerb::CubicTo:
                d << "C " << cmd.pts[0] << ' ' << cmd.pts[1] << ' '
                  << cmd.pts[2] << ' ' << cmd.pts[3] << ' '
                  << cmd.pts[4] << ' ' << cmd.pts[5] << ' ';
                prev_x = cmd.pts[2]; prev_y = cmd.pts[3];
                last_x = cmd.pts[4]; last_y = cmd.pts[5];
                has_seg = true;
                break;
            case PathVerb::Close:
                d << "Z ";
                break;
        }
    }
    if (marker == MarkerKind::ArrowHead && has_seg) {
        const float dx = last_x - prev_x, dy = last_y - prev_y;
        const float len = std::hypot(dx, dy);
        if (len > 1e-3f) {
            const float ux = dx / len, uy = dy / len;
            const float bx = last_x - ux * 8.0f, by = last_y - uy * 8.0f;
            d << "M " << (bx - uy * 4.2f) << ' ' << (by + ux * 4.2f)
              << " L " << last_x << ' ' << last_y
              << " L " << (bx + uy * 4.2f) << ' ' << (by - ux * 4.2f) << ' ';
        }
    }
    return d.str();
}

// Cubic quarter-arc approximation of a rectangle with independent corner radii.
inline std::string rounded_rect_d(float w, float h, std::array<float, 4> radii) {
    const float limit = (std::min)(w, h) * 0.5f;
    for (float& r : radii) r = (std::max)(0.0f, (std::min)(r, limit));
    const float k = 0.5522847498307933f; // 4/3 * (sqrt(2) - 1)
    const float r0 = radii[0], r1 = radii[1], r2 = radii[2], r3 = radii[3];

    std::ostringstream d;
    d << "M " << r0 << " 0 ";
    d << "L " << (w - r1) << " 0 ";
    if (r1 > 0.0f) {
        d << "C " << (w - r1 + r1 * k) << " 0 " << w << ' ' << (r1 - r1 * k)
          << ' ' << w << ' ' << r1 << ' ';
    }
    d << "L " << w << ' ' << (h - r2) << ' ';
    if (r2 > 0.0f) {
        d << "C " << w << ' ' << (h - r2 + r2 * k) << ' ' << (w - r2 + r2 * k) << ' ' << h
          << ' ' << (w - r2) << ' ' << h << ' ';
    }
    d << "L " << r3 << ' ' << h << ' ';
    if (r3 > 0.0f) {
        d << "C " << (r3 - r3 * k) << ' ' << h << " 0 " << (h - r3 + r3 * k) << " 0 "
          << (h - r3) << ' ';
    }
    d << "L 0 " << r0 << ' ';
    if (r0 > 0.0f) {
        d << "C 0 " << (r0 - r0 * k) << ' ' << (r0 - r0 * k) << " 0 " << r0 << " 0 ";
    }
    d << "Z";
    return d.str();
}

} // namespace flex::modules::infographic::geometry
