#pragma once

#include <graphics/types.h>
#include <variant>

namespace gUIkits::tree {

// ============================================================================
// Cull Result - Result of culling check
// ============================================================================

enum class CullResult : uint8_t {
    Visible,        // Node is visible
    Hidden,         // Node is not visible (visibility=false)
    Transparent,    // Node is fully transparent (opacity=0)
    OutOfView,      // Node is outside viewport
    Culled,         // Node should be skipped (combined)
};

// ============================================================================
// Animation Property IDs - for fast property dispatch
// ============================================================================

enum class PropertyID : uint16_t {
    Unknown = 0,
    // Transform
    X, Y, Rotation, Scale, ScaleX, ScaleY,
    // Size
    Width, Height, Radius,
    // Visual
    Opacity, Visible,
    // Shape
    Fill, FillOpacity, Stroke, StrokeWidth,
    // Text
    Text, Content, FontSize, TextColor,
    // Color (generic)
    Color,
    // Appended to preserve the numeric values of existing property IDs.
    Position,
};

using AnimValue = std::variant<float, std::string, graphics::Color, graphics::Vec2>;

} // namespace gUIkits::tree
