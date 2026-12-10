#pragma once

#include <cstdint>

namespace stun::layout {

// ============================================================================
// Layout Types - Flexbox-style layout
// ============================================================================

enum class LayoutMode : uint8_t {
    None,   // Manual positioning (default)
    Flex,   // Flexbox layout
};

// CSS Position property
enum class PositionMode : uint8_t {
    Static,     // Normal flow (default)
    Relative,   // Offset from normal position
    Absolute,   // Removed from flow, relative to positioned ancestor
    Fixed,      // Removed from flow, relative to viewport
};

// CSS box-sizing property
enum class BoxSizing : uint8_t {
    ContentBox,  // width/height = content only (default)
    BorderBox,   // width/height = content + padding + border
};

enum class FlexDirection : uint8_t {
    Row,            // Left to right (default)
    RowReverse,     // Right to left
    Column,         // Top to bottom
    ColumnReverse,  // Bottom to top
};

enum class JustifyContent : uint8_t {
    Start,          // Pack items at start (default)
    End,            // Pack items at end
    Center,         // Pack items at center
    SpaceBetween,   // Even spacing, first/last at edges
    SpaceAround,    // Even spacing with half-size at edges
    SpaceEvenly,    // Even spacing including edges
};

enum class AlignItems : uint8_t {
    Start,      // Align at cross-axis start (default)
    End,        // Align at cross-axis end
    Center,     // Align at cross-axis center
    Stretch,    // Stretch to fill cross-axis
};

enum class AlignSelf : uint8_t {
    Auto,       // Use parent's align_items (default)
    Start,
    End,
    Center,
    Stretch,
};

enum class FlexWrap : uint8_t {
    NoWrap,     // Single line (default)
    Wrap,       // Multiple lines
};

// Anchor point for positioning - determines which point of the element x,y refers to
enum class Anchor : uint8_t {
    TopLeft,     // Default: x,y is top-left corner
    Top,         // x is center-x, y is top
    TopRight,    // x,y is top-right corner
    Left,        // x is left, y is center-y
    Center,      // x,y is center point
    Right,       // x is right, y is center-y
    BottomLeft,  // x,y is bottom-left corner
    Bottom,      // x is center-x, y is bottom
    BottomRight, // x,y is bottom-right corner
};

// ============================================================================
// Dirty Flags - Track what needs to be updated
// ============================================================================

enum class DirtyFlags : uint32_t {
    None        = 0,
    Transform   = 1 << 0,   // Position, rotation, scale changed
    Visual      = 1 << 1,   // Opacity, visibility, effects changed
    Content     = 1 << 2,   // Geometry, fill, stroke changed (subclass)
    Bounds      = 1 << 3,   // Bounds need recalculation
    Layout      = 1 << 4,   // Layout properties changed
    Children    = 1 << 5,   // Child list changed (Group only)
    WorldBounds = 1 << 6,   // World-space bounds need recalculation
    All         = 0x7F,     // All flags set
};

// Bitwise operators for DirtyFlags
inline DirtyFlags operator|(DirtyFlags a, DirtyFlags b) {
    return static_cast<DirtyFlags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}
inline DirtyFlags operator&(DirtyFlags a, DirtyFlags b) {
    return static_cast<DirtyFlags>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
}
inline DirtyFlags operator~(DirtyFlags a) {
    return static_cast<DirtyFlags>(~static_cast<uint32_t>(a));
}
inline DirtyFlags& operator|=(DirtyFlags& a, DirtyFlags b) {
    a = a | b;
    return a;
}
inline DirtyFlags& operator&=(DirtyFlags& a, DirtyFlags b) {
    a = a & b;
    return a;
}
inline bool has_flag(DirtyFlags flags, DirtyFlags flag) {
    return (static_cast<uint32_t>(flags) & static_cast<uint32_t>(flag)) != 0;
}

} // namespace stun::layout
