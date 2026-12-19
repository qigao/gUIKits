#pragma once

#include <cstdint>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>
#include <array>
#include <string_view>

namespace gUIkits::graphics {

// ============================================================================
// Linear Algebra Types
// ============================================================================

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    Vec2() = default;
    Vec2(float x_, float y_) : x(x_), y(y_) {}
};

struct Transform {
    float data[9];

    Transform() : data{1.0f, 0.0f, 0.0f,
                       0.0f, 1.0f, 0.0f,
                       0.0f, 0.0f, 1.0f} {}
};

constexpr float deg_to_rad(float deg) { return deg * (3.14159265f / 180.0f); }

// Vec2 operators
inline Vec2 operator+(const Vec2& a, const Vec2& b) { return {a.x + b.x, a.y + b.y}; }
inline Vec2 operator-(const Vec2& a, const Vec2& b) { return {a.x - b.x, a.y - b.y}; }
inline Vec2 operator*(const Vec2& v, float s) { return {v.x * s, v.y * s}; }
inline Vec2 operator*(float s, const Vec2& v) { return {v.x * s, v.y * s}; }
inline Vec2& operator+=(Vec2& a, const Vec2& b) { a.x += b.x; a.y += b.y; return a; }
inline Vec2& operator-=(Vec2& a, const Vec2& b) { a.x -= b.x; a.y -= b.y; return a; }
inline float dot(const Vec2& a, const Vec2& b) { return a.x * b.x + a.y * b.y; }
inline float length(const Vec2& v) { return std::sqrt(v.x * v.x + v.y * v.y); }
inline float length_squared(const Vec2& v) { return v.x * v.x + v.y * v.y; }
inline Vec2 normalized(const Vec2& v) { float l = length(v); return l > 0 ? Vec2{v.x/l, v.y/l} : Vec2{}; }
inline Vec2 perp(const Vec2& v) { return {-v.y, v.x}; }

// Transform operators — delegate to linalg helpers
inline Vec2 operator*(const Transform& t, const Vec2& v) {
    return {
        t.data[0] * v.x + t.data[1] * v.y + t.data[2],
        t.data[3] * v.x + t.data[4] * v.y + t.data[5],
    };
}

inline Transform operator*(const Transform& a, const Transform& b) {
    Transform r;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            r.data[i * 3 + j] = a.data[i * 3 + 0] * b.data[0 * 3 + j]
                              + a.data[i * 3 + 1] * b.data[1 * 3 + j]
                              + a.data[i * 3 + 2] * b.data[2 * 3 + j];
        }
    }
    return r;
}

inline Transform inverse(const Transform& t) {
    const float c00 = t.data[4] * t.data[8] - t.data[5] * t.data[7];
    const float c01 = t.data[5] * t.data[6] - t.data[3] * t.data[8];
    const float c02 = t.data[3] * t.data[7] - t.data[4] * t.data[6];
    const float d = t.data[0] * c00 + t.data[1] * c01 + t.data[2] * c02;

    if (d == 0.0f) return Transform{};

    const float inv_d = 1.0f / d;
    Transform r;
    r.data[0] = c00 * inv_d;
    r.data[1] = (t.data[2] * t.data[7] - t.data[1] * t.data[8]) * inv_d;
    r.data[2] = (t.data[1] * t.data[5] - t.data[2] * t.data[4]) * inv_d;
    r.data[3] = c01 * inv_d;
    r.data[4] = (t.data[0] * t.data[8] - t.data[2] * t.data[6]) * inv_d;
    r.data[5] = (t.data[2] * t.data[3] - t.data[0] * t.data[5]) * inv_d;
    r.data[6] = c02 * inv_d;
    r.data[7] = (t.data[1] * t.data[6] - t.data[0] * t.data[7]) * inv_d;
    r.data[8] = (t.data[0] * t.data[4] - t.data[1] * t.data[3]) * inv_d;
    return r;
}

inline bool is_identity(const Transform& t) {
    return t.data[0] == 1.0f && t.data[1] == 0.0f && t.data[2] == 0.0f
        && t.data[3] == 0.0f && t.data[4] == 1.0f && t.data[5] == 0.0f
        && t.data[6] == 0.0f && t.data[7] == 0.0f && t.data[8] == 1.0f;
}

inline bool is_translation_only(const Transform& t) {
    return t.data[0] == 1.0f && t.data[1] == 0.0f
        && t.data[3] == 0.0f && t.data[4] == 1.0f;
}
inline bool has_rotation(const Transform& t) { return t.data[1] != 0.0f || t.data[3] != 0.0f; }
inline float tx(const Transform& t) { return t.data[2]; }
inline float ty(const Transform& t) { return t.data[5]; }

inline bool operator==(const Transform& a, const Transform& b) {
    for (int i = 0; i < 9; ++i) if (a.data[i] != b.data[i]) return false;
    return true;
}
inline bool operator!=(const Transform& a, const Transform& b) { return !(a == b); }

inline Transform create_transform(float x, float y, float rotation_deg, float scale_x, float scale_y) {
    Transform t;
    if (rotation_deg == 0.0f) {
        t.data[0] = scale_x; t.data[1] = 0.0f;    t.data[2] = x;
        t.data[3] = 0.0f;    t.data[4] = scale_y; t.data[5] = y;
    } else {
        const float rad = deg_to_rad(rotation_deg);
        const float c = std::cos(rad);
        const float s = std::sin(rad);
        t.data[0] = scale_x * c; t.data[1] = -scale_y * s; t.data[2] = x;
        t.data[3] = scale_x * s; t.data[4] =  scale_y * c; t.data[5] = y;
    }
    return t;
}

inline Transform make_identity() {
    return Transform(); // default constructor is identity
}

inline Transform make_translation(float x, float y) {
    return create_transform(x, y, 0.0f, 1.0f, 1.0f);
}

inline Transform make_scale(float sx, float sy) {
    return create_transform(0.0f, 0.0f, 0.0f, sx, sy);
}

// ============================================================================
// Hashing & Symbols
// ============================================================================

// FNV-1a 32-bit Hash
inline constexpr uint32_t hash_str(const char* s, size_t count) {
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < count; ++i) {
        hash ^= static_cast<uint8_t>(s[i]);
        hash *= 16777619u;
    }
    return hash;
}

inline uint32_t hash_str(const char* s) {
    return hash_str(s, std::strlen(s));
}

inline uint32_t hash_str(const std::string& s) {
    return hash_str(s.c_str(), s.size());
}

struct Symbol {
    uint32_t id;

    constexpr Symbol() : id(0) {}
    constexpr Symbol(uint32_t id) : id(id) {}
    Symbol(const char* s) : id(hash_str(s)) {}
    Symbol(const std::string& s) : id(hash_str(s)) {}
    Symbol(std::string_view s) : id(hash_str(s.data(), s.size())) {}

    bool operator==(const Symbol& other) const { return id == other.id; }
    bool operator!=(const Symbol& other) const { return id != other.id; }
};

struct SymbolHash {
    std::size_t operator()(const Symbol& s) const { return s.id; }
};

// ============================================================================
// Color Utilities
// ============================================================================

struct Color {
    float r = 0, g = 0, b = 0, a = 1;

    Color() = default;
    Color(float r_, float g_, float b_, float a_ = 1.0f)
        : r(r_), g(g_), b(b_), a(a_) {}

    // Predefined colors
    static const Color White;
    static const Color Black;
    static const Color Red;
    static const Color Green;
    static const Color Blue;
    static const Color Yellow;
    static const Color Transparent;

    // Parse from hex string (#RGB, #RRGGBB, #RRGGBBAA)
    static Color from_hex(const char* hex);

    // Convert to packed RGBA (0xRRGGBBAA)
    uint32_t to_rgba32() const;

    // Convert from packed RGBA
    static Color from_rgba32(uint32_t rgba);

    // Comparison operators
    bool operator==(const Color& other) const {
        return r == other.r && g == other.g && b == other.b && a == other.a;
    }
    bool operator!=(const Color& other) const {
        return !(*this == other);
    }
};

// Simple implementations for color utilities
inline Color Color::from_hex(const char* hex) {
    // Hex parser - supports #RGB, #RRGGBB, #RRGGBBAA formats
    if (!hex || hex[0] != '#') return Color::Black;

    uint32_t r = 0, g = 0, b = 0, a = 255;
    size_t len = strlen(hex) - 1;  // Exclude '#'

    if (len == 6) {  // #RRGGBB
        sscanf(hex + 1, "%02x%02x%02x", &r, &g, &b);
    } else if (len == 8) {  // #RRGGBBAA
        sscanf(hex + 1, "%02x%02x%02x%02x", &r, &g, &b, &a);
    } else if (len == 3) {  // #RGB -> expand to #RRGGBB
        unsigned int r4, g4, b4;
        sscanf(hex + 1, "%1x%1x%1x", &r4, &g4, &b4);
        r = r4 * 17;  // 0xF -> 0xFF
        g = g4 * 17;
        b = b4 * 17;
    } else if (len == 4) {  // #RGBA -> expand to #RRGGBBAA
        unsigned int r4, g4, b4, a4;
        sscanf(hex + 1, "%1x%1x%1x%1x", &r4, &g4, &b4, &a4);
        r = r4 * 17;
        g = g4 * 17;
        b = b4 * 17;
        a = a4 * 17;
    }

    return Color(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);
}

inline uint32_t Color::to_rgba32() const {
    uint32_t ri = static_cast<uint32_t>(r * 255);
    uint32_t gi = static_cast<uint32_t>(g * 255);
    uint32_t bi = static_cast<uint32_t>(b * 255);
    uint32_t ai = static_cast<uint32_t>(a * 255);
    return (ri << 24) | (gi << 16) | (bi << 8) | ai;
}

inline Color Color::from_rgba32(uint32_t rgba) {
    float r = ((rgba >> 24) & 0xFF) / 255.0f;
    float g = ((rgba >> 16) & 0xFF) / 255.0f;
    float b = ((rgba >> 8) & 0xFF) / 255.0f;
    float a = (rgba & 0xFF) / 255.0f;
    return Color(r, g, b, a);
}

// Predefined colors - defined inline
inline const Color Color::White(1.0f, 1.0f, 1.0f, 1.0f);
inline const Color Color::Black(0.0f, 0.0f, 0.0f, 1.0f);
inline const Color Color::Red(1.0f, 0.0f, 0.0f, 1.0f);
inline const Color Color::Green(0.0f, 1.0f, 0.0f, 1.0f);
inline const Color Color::Blue(0.0f, 0.0f, 1.0f, 1.0f);
inline const Color Color::Yellow(1.0f, 1.0f, 0.0f, 1.0f);
inline const Color Color::Transparent(0.0f, 0.0f, 0.0f, 0.0f);

// ============================================================================
// Gradient Types - Simplified
// ============================================================================

struct ColorStop {
    float offset = 0;  // Position along gradient [0, 1]
    Color color;

    ColorStop() = default;
    ColorStop(float off, const Color& c) : offset(off), color(c) {}
};

enum class GradientType {
    None,
    Linear,
    Radial,
};

struct LinearGradient {
    float x1 = 0, y1 = 0;  // Start point
    float x2 = 1, y2 = 0;  // End point (default horizontal)
    std::vector<ColorStop> stops;

    LinearGradient() = default;
    LinearGradient(float x1_, float y1_, float x2_, float y2_)
        : x1(x1_), y1(y1_), x2(x2_), y2(y2_) {}

    void add_stop(float offset, const Color& color) {
        stops.emplace_back(offset, color);
    }
};

struct RadialGradient {
    float cx = 0.5f, cy = 0.5f;  // Center point
    float radius = 0.5f;          // Radius
    float fx = 0.5f, fy = 0.5f;  // Focal point (optional, defaults to center)
    std::vector<ColorStop> stops;

    RadialGradient() = default;
    RadialGradient(float cx_, float cy_, float r_)
        : cx(cx_), cy(cy_), radius(r_), fx(cx_), fy(cy_) {}

    void add_stop(float offset, const Color& color) {
        stops.emplace_back(offset, color);
    }
};

// ============================================================================
// Paint - Unified fill/stroke representation
// ============================================================================

struct Paint {
    enum class Type : uint8_t { None, Solid, Linear, Radial };

    Type type = Type::None;
    Color color;
    LinearGradient linear;
    RadialGradient radial;

    Paint() = default;
    explicit Paint(const Color& c) : type(Type::Solid), color(c) {}
    explicit Paint(const LinearGradient& g) : type(Type::Linear), linear(g) {}
    explicit Paint(const RadialGradient& g) : type(Type::Radial), radial(g) {}

    static Paint none() { return Paint(); }
    static Paint solid(const Color& c) { return Paint(c); }
    static Paint solid(uint32_t rgba) { return Paint(Color::from_rgba32(rgba)); }
};

// ============================================================================
// Effect Types - Shadows and Filters
// ============================================================================

struct Shadow {
    float offset_x = 0;     // Horizontal offset
    float offset_y = 0;     // Vertical offset
    float blur = 0;         // Blur radius
    float spread = 0;       // Spread radius (expand/contract)
    Color color{0, 0, 0, 0.5f};  // Shadow color with alpha
    bool inset = false;     // Inner shadow (vs drop shadow)

    Shadow() = default;
    Shadow(float ox, float oy, float b, const Color& c)
        : offset_x(ox), offset_y(oy), blur(b), color(c) {}

    // Factory methods
    static Shadow drop(float ox, float oy, float blur, const Color& c) {
        return Shadow(ox, oy, blur, c);
    }

    static Shadow inner(float ox, float oy, float blur, const Color& c) {
        Shadow s(ox, oy, blur, c);
        s.inset = true;
        return s;
    }

    bool is_none() const { return blur == 0 && offset_x == 0 && offset_y == 0 && spread == 0; }
};

struct BlurFilter {
    float radius = 0;       // Gaussian blur radius

    BlurFilter() = default;
    explicit BlurFilter(float r) : radius(r) {}

    bool is_none() const { return radius <= 0; }
};

// ============================================================================
// Bounds - Simple bounding box
// ============================================================================

struct Bounds {
    float x = 0, y = 0;
    float width = 0, height = 0;

    Bounds() = default;
    Bounds(float x, float y, float w, float h)
        : x(x), y(y), width(w), height(h) {}

    bool contains(float px, float py) const {
        return px >= x && px <= x + width && py >= y && py <= y + height;
    }

    bool intersects(const Bounds& other) const {
        return !(x + width < other.x || other.x + other.width < x ||
                 y + height < other.y || other.y + other.height < y);
    }

    bool valid() const {
        return width > 0 && height > 0;
    }

    // Transform AABB by a 2D affine transform (results in a new AABB)
    Bounds transformed(const Transform& t) const {
        if (!valid()) return *this;

        // Transform 4 corners using direct array access
        float x0 = x, x1 = x + width;
        float y0 = y, y1 = y + height;

        // c0 = transform(x0, y0)
        float c0x = t.data[0] * x0 + t.data[1] * y0 + t.data[2];
        float c0y = t.data[3] * x0 + t.data[4] * y0 + t.data[5];

        // c1 = transform(x1, y0)
        float c1x = t.data[0] * x1 + t.data[1] * y0 + t.data[2];
        float c1y = t.data[3] * x1 + t.data[4] * y0 + t.data[5];

        // c2 = transform(x0, y1)
        float c2x = t.data[0] * x0 + t.data[1] * y1 + t.data[2];
        float c2y = t.data[3] * x0 + t.data[4] * y1 + t.data[5];

        // c3 = transform(x1, y1)
        float c3x = t.data[0] * x1 + t.data[1] * y1 + t.data[2];
        float c3y = t.data[3] * x1 + t.data[4] * y1 + t.data[5];

        // Find min/max
        float min_x = (std::min)({c0x, c1x, c2x, c3x});
        float max_x = (std::max)({c0x, c1x, c2x, c3x});
        float min_y = (std::min)({c0y, c1y, c2y, c3y});
        float max_y = (std::max)({c0y, c1y, c2y, c3y});

        return Bounds(min_x, min_y, max_x - min_x, max_y - min_y);
    }
};

} // namespace gUIkits::graphics
