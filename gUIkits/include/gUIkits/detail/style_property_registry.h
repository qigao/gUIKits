#pragma once

#include <gUIkits/export.h>

#include <gUIkits/computed_style.h>
#include <gUIkits/style_property_id.h>

#include <cmeta/cmeta.h>

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace gUIkits {
class GUIKITS_API Element;
}

namespace gUIkits::detail {

enum StylePropertyFlags : std::uint32_t {
    STYLE_PROPERTY_NONE = 0u,
    STYLE_PROPERTY_INHERITED = 1u << 0,
    STYLE_PROPERTY_ANIMATABLE = 1u << 1,
    STYLE_PROPERTY_TRANSITIONABLE = 1u << 2,
    STYLE_PROPERTY_DISCRETE = 1u << 3,
};

enum StylePropertyImpact : std::uint32_t {
    STYLE_IMPACT_NONE = 0u,
    STYLE_IMPACT_LAYOUT = 1u << 0,
    STYLE_IMPACT_TEXT_LAYOUT = 1u << 1,
    STYLE_IMPACT_PAINT = 1u << 2,
    STYLE_IMPACT_HIT_TEST = 1u << 3,
    STYLE_IMPACT_COMPOSITE = 1u << 4,
};

// A value domain constrains an existing CMeta semantic type, not a new type.
// UnitInterval applies component-wise to a normalized Color and to a float.
enum class StylePropertyDomain : std::uint8_t {
    Unrestricted,
    UnitInterval,
    BinarySwitch, // numeric source must be exactly 0 or 1 before narrowing
    GroupBlurRadius, // finite logical pixels in [0,8]
};

using StylePropertyReadFn = bool (*)(const ComputedStyle&, void*);
using StylePropertyWriteFn = bool (*)(ComputedStyle&, const void*);

struct StylePropertyDesc {
    StylePropertyId id = StylePropertyId::Unknown;
    const char* css_name = nullptr;
    const cmeta_type_desc* type = nullptr;
    std::uint32_t flags = STYLE_PROPERTY_NONE;
    std::uint32_t impact = STYLE_IMPACT_NONE;
    const char* transition_group = nullptr;
    StylePropertyReadFn read = nullptr;
    StylePropertyWriteFn write = nullptr;
    StylePropertyDomain domain = StylePropertyDomain::Unrestricted;
};

GUIKITS_API std::size_t style_property_count() noexcept;
GUIKITS_API const StylePropertyDesc* style_property_at(std::size_t index) noexcept;
GUIKITS_API const StylePropertyDesc* style_property_descriptor(StylePropertyId id) noexcept;
GUIKITS_API const StylePropertyDesc* style_property_find(std::string_view name) noexcept;

// Native style values require matching storage as well as semantic identity.
GUIKITS_API bool style_value_type_matches(const cmeta_type_desc* expected,
                              const cmeta_type_desc* supplied) noexcept;

GUIKITS_API bool style_property_accepts_type(const StylePropertyDesc& property,
                                 const cmeta_type_desc* type) noexcept;

// Validate the same typed domain for native writes and animation admission.
GUIKITS_API bool style_property_accepts_value(const StylePropertyDesc& property,
                                  const cmeta_type_desc* type,
                                  const void* value) noexcept;

// Convert source numbers before narrowing to native storage. Bounded
// domains are checked in source precision so rounding cannot admit an
// out-of-range script or binding value. Output is unchanged on failure.
GUIKITS_API bool style_property_number_from_double(const StylePropertyDesc& property,
                                       double source, float& out) noexcept;
GUIKITS_API bool style_property_color_from_doubles(const StylePropertyDesc& property,
                                       double r, double g, double b, double a,
                                       Color& out) noexcept;

GUIKITS_API bool style_property_read(const StylePropertyDesc& property,
                         const ComputedStyle& style,
                         const cmeta_type_desc* expected_type,
                         void* out_value) noexcept;

GUIKITS_API bool style_property_write(const StylePropertyDesc& property,
                          ComputedStyle& style,
                          const cmeta_type_desc* supplied_type,
                          const void* value) noexcept;

/**
 * Apply gUIkits-owned invalidation semantics for a union of StylePropertyImpact
 * flags. CMeta remains the semantic type source; dirty behavior stays in
 * gUIkits.
 */
GUIKITS_API void mark_style_impact(Element& element, std::uint32_t impact) noexcept;

inline void mark_style_property_dirty(
    Element& element, const StylePropertyDesc& property) noexcept {
    mark_style_impact(element, property.impact);
}

} // namespace gUIkits::detail
