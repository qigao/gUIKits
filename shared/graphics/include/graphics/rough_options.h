#pragma once

#include <cstdint>

namespace gUIkits::graphics {

// ============================================================================
// Rough (Hand-drawn) Style Options
// ============================================================================

enum class RoughFillStyle : uint8_t {
    Solid,      // Standard solid fill
    Hachure,    // Sketchy diagonal lines
    ZigZag,     // Shaky zig-zag fill
    CrossHatch  // Crossed sketchy lines
};

struct RoughOptions {
    float roughness = 0;      // 0-10, amount of randomness (0 = disabled)
    float bowing = 1.0f;      // 0-10, curvature of lines
    int stroke_count = 2;     // 1-5, number of strokes per shape
    unsigned int seed = 0;    // Random seed for reproducibility

    // Fill options
    RoughFillStyle fill_style = RoughFillStyle::Solid;
    float fill_weight = 1.0f;      // Width of fill strokes
    float hachure_angle = -45.0f;  // Angle of fill lines
    float hachure_gap = 4.0f;      // Gap between fill lines
    float stroke_width_randomness = 0.0f; // 0-1, adds "salt" to line thicknesses

    // Quick constructors
    static RoughOptions disabled() { return {0, 0, 1, 0}; }
    static RoughOptions sketch() { return {1.5f, 1.0f, 2, 0, RoughFillStyle::Hachure, 1.0f, -45.0f, 4.0f, 0.2f}; }
    static RoughOptions rough() { return {3.0f, 1.5f, 2, 0, RoughFillStyle::Hachure, 1.2f, -45.0f, 5.0f, 0.4f}; }
    static RoughOptions very_rough() { return {5.0f, 2.0f, 3, 0, RoughFillStyle::CrossHatch, 1.5f, -45.0f, 6.0f, 0.6f}; }
};

} // namespace gUIkits::graphics
