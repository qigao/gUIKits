#include <gUIkits/detail/style_property_registry.h>

#include <graphics/cmeta_types.h>

#include <array>
#include <cmath>
#include <limits>
#include <string_view>

namespace gUIkits::detail {
namespace {

template <typename T, T ComputedStyle::*Member>
bool read_member(const ComputedStyle& style, void* out) {
    if (!out) return false;
    *static_cast<T*>(out) = style.*Member;
    return true;
}

template <typename T, T ComputedStyle::*Member>
bool write_member(ComputedStyle& style, const void* value) {
    if (!value) return false;
    style.*Member = *static_cast<const T*>(value);
    return true;
}

bool write_uniform_border_color(ComputedStyle& style, const void* value) {
    if (!value) return false;
    const auto& color = *static_cast<const Color*>(value);
    style.border_color = color;
    for (Color& side_color : style.border_colors) {
        side_color = color;
    }
    style.has_border_side_colors = true;
    return true;
}

bool read_shadow_offset_x(const ComputedStyle& style, void* out) {
    if (!out) return false;
    *static_cast<float*>(out) = style.shadow.offset_x;
    return true;
}
bool write_shadow_offset_x(ComputedStyle& style, const void* value) {
    if (!value) return false;
    style.shadow.offset_x = *static_cast<const float*>(value);
    return true;
}
bool read_shadow_offset_y(const ComputedStyle& style, void* out) {
    if (!out) return false;
    *static_cast<float*>(out) = style.shadow.offset_y;
    return true;
}
bool write_shadow_offset_y(ComputedStyle& style, const void* value) {
    if (!value) return false;
    style.shadow.offset_y = *static_cast<const float*>(value);
    return true;
}
bool read_shadow_blur(const ComputedStyle& style, void* out) {
    if (!out) return false;
    *static_cast<float*>(out) = style.shadow.blur_radius;
    return true;
}
bool write_shadow_blur(ComputedStyle& style, const void* value) {
    if (!value) return false;
    style.shadow.blur_radius = *static_cast<const float*>(value);
    return true;
}
bool read_shadow_spread(const ComputedStyle& style, void* out) {
    if (!out) return false;
    *static_cast<float*>(out) = style.shadow.spread_radius;
    return true;
}
bool write_shadow_spread(ComputedStyle& style, const void* value) {
    if (!value) return false;
    style.shadow.spread_radius = *static_cast<const float*>(value);
    return true;
}
bool read_shadow_color(const ComputedStyle& style, void* out) {
    if (!out) return false;
    *static_cast<Color*>(out) = style.shadow.color;
    return true;
}
bool write_shadow_color(ComputedStyle& style, const void* value) {
    if (!value) return false;
    style.shadow.color = *static_cast<const Color*>(value);
    return true;
}

constexpr std::uint32_t kAnim =
    STYLE_PROPERTY_ANIMATABLE | STYLE_PROPERTY_TRANSITIONABLE;
constexpr std::uint32_t kPaint = STYLE_IMPACT_PAINT;
constexpr std::uint32_t kTransformImpact =
    STYLE_IMPACT_PAINT | STYLE_IMPACT_HIT_TEST;
constexpr std::uint32_t kOpacityImpact =
    STYLE_IMPACT_PAINT | STYLE_IMPACT_COMPOSITE;
constexpr std::uint32_t kVisibilityImpact =
    STYLE_IMPACT_PAINT | STYLE_IMPACT_HIT_TEST;

const cmeta_type_identity kVisibilityIdentity =
    CMETA_TYPE_ID_ATOM_INIT("gUIkits.Visibility");
const cmeta_type_desc kVisibilityType = {
    "gUIkits::Visibility", sizeof(Visibility), alignof(Visibility),
    CMETA_T_INTEGER, nullptr, nullptr, &kVisibilityIdentity};
constexpr std::uint32_t kFontImpact =
    STYLE_IMPACT_TEXT_LAYOUT | STYLE_IMPACT_LAYOUT | STYLE_IMPACT_PAINT;

const std::array<StylePropertyDesc, 30> kProperties = {{
    {StylePropertyId::Opacity, "opacity", &cmeta_type_float, kAnim,
     kOpacityImpact, nullptr,
     read_member<float, &ComputedStyle::opacity>,
     write_member<float, &ComputedStyle::opacity>},
    {StylePropertyId::Visibility, "visibility", &kVisibilityType,
     STYLE_PROPERTY_INHERITED | STYLE_PROPERTY_DISCRETE,
     kVisibilityImpact, nullptr,
     read_member<Visibility, &ComputedStyle::visibility>,
     write_member<Visibility, &ComputedStyle::visibility>},
    {StylePropertyId::BackgroundColor, "background-color", &gUIkits::graphics::cmeta_type_color,
     kAnim, kPaint, nullptr,
     read_member<Color, &ComputedStyle::background_color>,
     write_member<Color, &ComputedStyle::background_color>},
    {StylePropertyId::TextColor, "color", &gUIkits::graphics::cmeta_type_color,
     kAnim | STYLE_PROPERTY_INHERITED, kPaint, nullptr,
     read_member<Color, &ComputedStyle::text_color>,
     write_member<Color, &ComputedStyle::text_color>},
    {StylePropertyId::BorderColor, "border-color", &gUIkits::graphics::cmeta_type_color,
     kAnim, kPaint, nullptr,
     read_member<Color, &ComputedStyle::border_color>,
     write_uniform_border_color},
    {StylePropertyId::FontSize, "font-size", &cmeta_type_float,
     kAnim | STYLE_PROPERTY_INHERITED, kFontImpact, nullptr,
     read_member<float, &ComputedStyle::font_size>,
     write_member<float, &ComputedStyle::font_size>},
    {StylePropertyId::TransformX, "transform-x", &cmeta_type_float, kAnim,
     kTransformImpact, "transform",
     read_member<float, &ComputedStyle::transform_x>,
     write_member<float, &ComputedStyle::transform_x>},
    {StylePropertyId::TransformY, "transform-y", &cmeta_type_float, kAnim,
     kTransformImpact, "transform",
     read_member<float, &ComputedStyle::transform_y>,
     write_member<float, &ComputedStyle::transform_y>},
    {StylePropertyId::TransformScale, "transform-scale", &cmeta_type_float, kAnim,
     kTransformImpact, "transform",
     read_member<float, &ComputedStyle::transform_scale>,
     write_member<float, &ComputedStyle::transform_scale>},
    {StylePropertyId::TransformScaleX, "transform-scale-x", &cmeta_type_float, kAnim,
     kTransformImpact, "transform",
     read_member<float, &ComputedStyle::transform_scale_x>,
     write_member<float, &ComputedStyle::transform_scale_x>},
    {StylePropertyId::TransformScaleY, "transform-scale-y", &cmeta_type_float, kAnim,
     kTransformImpact, "transform",
     read_member<float, &ComputedStyle::transform_scale_y>,
     write_member<float, &ComputedStyle::transform_scale_y>},
    {StylePropertyId::TransformRotate, "transform-rotate", &cmeta_type_float, kAnim,
     kTransformImpact, "transform",
     read_member<float, &ComputedStyle::transform_rotate>,
     write_member<float, &ComputedStyle::transform_rotate>},
    {StylePropertyId::OutlineWidth, "outline-width", &cmeta_type_float, kAnim,
     kPaint, nullptr,
     read_member<float, &ComputedStyle::outline_width>,
     write_member<float, &ComputedStyle::outline_width>},
    {StylePropertyId::OutlineOffset, "outline-offset", &cmeta_type_float, kAnim,
     kPaint, nullptr,
     read_member<float, &ComputedStyle::outline_offset>,
     write_member<float, &ComputedStyle::outline_offset>},
    {StylePropertyId::OutlineColor, "outline-color", &gUIkits::graphics::cmeta_type_color, kAnim,
     kPaint, nullptr,
     read_member<Color, &ComputedStyle::outline_color>,
     write_member<Color, &ComputedStyle::outline_color>},
    {StylePropertyId::RingWidth, "ring-width", &cmeta_type_float, kAnim,
     kPaint, nullptr,
     read_member<float, &ComputedStyle::ring_width>,
     write_member<float, &ComputedStyle::ring_width>},
    {StylePropertyId::RingOffset, "ring-offset", &cmeta_type_float, kAnim,
     kPaint, nullptr,
     read_member<float, &ComputedStyle::ring_offset>,
     write_member<float, &ComputedStyle::ring_offset>},
    {StylePropertyId::RingColor, "ring-color", &gUIkits::graphics::cmeta_type_color, kAnim,
     kPaint, nullptr,
     read_member<Color, &ComputedStyle::ring_color>,
     write_member<Color, &ComputedStyle::ring_color>},
    {StylePropertyId::RingOffsetColor, "ring-offset-color", &gUIkits::graphics::cmeta_type_color,
     kAnim, kPaint, nullptr,
     read_member<Color, &ComputedStyle::ring_offset_color>,
     write_member<Color, &ComputedStyle::ring_offset_color>},
    {StylePropertyId::BoxShadowOffsetX, "box-shadow-offset-x", &cmeta_type_float,
     kAnim, kPaint, "box-shadow", read_shadow_offset_x, write_shadow_offset_x},
    {StylePropertyId::BoxShadowOffsetY, "box-shadow-offset-y", &cmeta_type_float,
     kAnim, kPaint, "box-shadow", read_shadow_offset_y, write_shadow_offset_y},
    {StylePropertyId::BoxShadowBlur, "box-shadow-blur", &cmeta_type_float,
     kAnim, kPaint, "box-shadow", read_shadow_blur, write_shadow_blur},
    {StylePropertyId::BoxShadowSpread, "box-shadow-spread", &cmeta_type_float,
     kAnim, kPaint, "box-shadow", read_shadow_spread, write_shadow_spread},
    {StylePropertyId::BoxShadowColor, "box-shadow-color", &gUIkits::graphics::cmeta_type_color,
     kAnim, kPaint, "box-shadow", read_shadow_color, write_shadow_color},
    {StylePropertyId::ImageTintStrength, "image-tint-strength", &cmeta_type_float,
     kAnim, kPaint, "image-tint",
     read_member<float, &ComputedStyle::image_tint_strength>,
     write_member<float, &ComputedStyle::image_tint_strength>,
     StylePropertyDomain::UnitInterval},
    {StylePropertyId::ImageTintColor, "image-tint-color", &gUIkits::graphics::cmeta_type_color,
     kAnim, kPaint, "image-tint",
     read_member<Color, &ComputedStyle::image_tint_color>,
     write_member<Color, &ComputedStyle::image_tint_color>,
     StylePropertyDomain::UnitInterval},
    {StylePropertyId::GroupOpacity, "group-opacity", &cmeta_type_float,
     kAnim, kOpacityImpact, "isolated-layer",
     read_member<float, &ComputedStyle::group_opacity>,
     write_member<float, &ComputedStyle::group_opacity>,
     StylePropertyDomain::UnitInterval},
    {StylePropertyId::GroupGaussian5, "group-gaussian5", &cmeta_type_float,
     STYLE_PROPERTY_DISCRETE, kOpacityImpact, "isolated-layer",
     read_member<float, &ComputedStyle::group_gaussian5>,
     write_member<float, &ComputedStyle::group_gaussian5>,
     StylePropertyDomain::BinarySwitch},
    {StylePropertyId::GroupBlur, "group-blur", &cmeta_type_float,
     kAnim, kOpacityImpact, "isolated-layer",
     read_member<float, &ComputedStyle::group_blur>,
     write_member<float, &ComputedStyle::group_blur>,
     StylePropertyDomain::GroupBlurRadius},
    {StylePropertyId::MotionProgress, "motion-progress", &cmeta_type_float,
     kAnim, kPaint, nullptr,
     read_member<float, &ComputedStyle::motion_progress>,
     write_member<float, &ComputedStyle::motion_progress>,
     StylePropertyDomain::UnitInterval},
}};

struct PropertyName {
    std::string_view name;
    StylePropertyId id;
};

constexpr std::array<PropertyName, 34> kNames = {{
    {"background-color", StylePropertyId::BackgroundColor},
    {"border-color", StylePropertyId::BorderColor},
    {"box-shadow-blur", StylePropertyId::BoxShadowBlur},
    {"box-shadow-color", StylePropertyId::BoxShadowColor},
    {"box-shadow-offset-x", StylePropertyId::BoxShadowOffsetX},
    {"box-shadow-offset-y", StylePropertyId::BoxShadowOffsetY},
    {"box-shadow-spread", StylePropertyId::BoxShadowSpread},
    {"color", StylePropertyId::TextColor},
    {"font-size", StylePropertyId::FontSize},
    {"fontSize", StylePropertyId::FontSize},
    {"group-opacity", StylePropertyId::GroupOpacity},
    {"group-gaussian5", StylePropertyId::GroupGaussian5},
    {"group-blur", StylePropertyId::GroupBlur},
    {"image-tint-strength", StylePropertyId::ImageTintStrength},
    {"image-tint-color", StylePropertyId::ImageTintColor},
    {"motion-progress", StylePropertyId::MotionProgress},
    {"opacity", StylePropertyId::Opacity},
    {"outline-color", StylePropertyId::OutlineColor},
    {"outline-offset", StylePropertyId::OutlineOffset},
    {"outline-width", StylePropertyId::OutlineWidth},
    {"ring-color", StylePropertyId::RingColor},
    {"ring-offset", StylePropertyId::RingOffset},
    {"ring-offset-color", StylePropertyId::RingOffsetColor},
    {"ring-width", StylePropertyId::RingWidth},
    {"text-color", StylePropertyId::TextColor},
    {"transform-rotate", StylePropertyId::TransformRotate},
    {"transform-scale", StylePropertyId::TransformScale},
    {"transform-scale-x", StylePropertyId::TransformScaleX},
    {"transform-scale-y", StylePropertyId::TransformScaleY},
    {"transform-x", StylePropertyId::TransformX},
    {"transform-y", StylePropertyId::TransformY},
    {"transformX", StylePropertyId::TransformX},
    {"transformY", StylePropertyId::TransformY},
    {"visibility", StylePropertyId::Visibility},
}};

} // namespace

std::size_t style_property_count() noexcept {
    return kProperties.size();
}

const StylePropertyDesc* style_property_at(std::size_t index) noexcept {
    return index < kProperties.size() ? &kProperties[index] : nullptr;
}

const StylePropertyDesc* style_property_descriptor(StylePropertyId id) noexcept {
    if (id == StylePropertyId::Unknown) return nullptr;
    for (const auto& property : kProperties) {
        if (property.id == id) return &property;
    }
    return nullptr;
}

const StylePropertyDesc* style_property_find(std::string_view name) noexcept {
    for (const auto& entry : kNames) {
        if (entry.name == name) return style_property_descriptor(entry.id);
    }
    return nullptr;
}

bool style_value_type_matches(const cmeta_type_desc* expected,
                              const cmeta_type_desc* supplied) noexcept {
    return expected && supplied &&
           cmeta_type_equal(expected, supplied) &&
           expected->kind == supplied->kind &&
           expected->size == supplied->size &&
           expected->align == supplied->align;
}

bool style_property_accepts_type(const StylePropertyDesc& property,
                                 const cmeta_type_desc* type) noexcept {
    return style_value_type_matches(property.type, type);
}

bool style_property_accepts_value(const StylePropertyDesc& property,
                                  const cmeta_type_desc* type,
                                  const void* value) noexcept {
    if (!value || !style_property_accepts_type(property, type)) return false;
    switch (property.domain) {
    case StylePropertyDomain::Unrestricted:
        return true;
    case StylePropertyDomain::GroupBlurRadius:
        if (style_value_type_matches(property.type, &cmeta_type_float)) {
            const auto v = *static_cast<const float*>(value);
            return v >= 0.0f && v <= 8.0f;
        }
        return false;
    case StylePropertyDomain::BinarySwitch:
        if (style_value_type_matches(property.type, &cmeta_type_float)) {
            const auto v = *static_cast<const float*>(value);
            return v == 0.0f || v == 1.0f;
        }
        return false;
    case StylePropertyDomain::UnitInterval: {
        const auto unit = [](float v) { return v >= 0.0f && v <= 1.0f; };
        if (style_value_type_matches(property.type, &cmeta_type_float)) {
            return unit(*static_cast<const float*>(value));
        }
        if (style_value_type_matches(property.type, &gUIkits::graphics::cmeta_type_color)) {
            const auto& color = *static_cast<const Color*>(value);
            return unit(color.r) && unit(color.g) && unit(color.b) && unit(color.a);
        }
        return false;
    }
    }
    return false;
}

namespace {
bool source_float_representable(double value) noexcept {
    const double bound = static_cast<double>((std::numeric_limits<float>::max)());
    return std::isfinite(value) && value >= -bound && value <= bound;
}

bool source_in_unit_interval(double value) noexcept {
    return value >= 0.0 && value <= 1.0;
}
} // namespace

bool style_property_number_from_double(const StylePropertyDesc& property,
                                       double source, float& out) noexcept {
    if (!source_float_representable(source) ||
        (property.domain == StylePropertyDomain::UnitInterval &&
         !source_in_unit_interval(source)) ||
        (property.domain == StylePropertyDomain::BinarySwitch &&
         source != 0.0 && source != 1.0) ||
        (property.domain == StylePropertyDomain::GroupBlurRadius &&
         (source < 0.0 || source > 8.0))) {
        return false;
    }
    const float candidate = static_cast<float>(source);
    if (property.domain == StylePropertyDomain::GroupBlurRadius &&
        source != 0.0 && candidate == 0.0f) return false;
    if (!style_property_accepts_value(property, &cmeta_type_float, &candidate))
        return false;
    out = candidate;
    return true;
}

bool style_property_color_from_doubles(const StylePropertyDesc& property,
                                       double r, double g, double b, double a,
                                       Color& out) noexcept {
    // This first authored-color profile is normalized RGBA only.
    if (property.domain != StylePropertyDomain::UnitInterval ||
        !source_in_unit_interval(r) || !source_in_unit_interval(g) ||
        !source_in_unit_interval(b) || !source_in_unit_interval(a)) {
        return false;
    }
    const Color candidate{static_cast<float>(r), static_cast<float>(g),
                          static_cast<float>(b), static_cast<float>(a)};
    if (!style_property_accepts_value(property, &gUIkits::graphics::cmeta_type_color, &candidate))
        return false;
    out = candidate;
    return true;
}

bool style_property_read(const StylePropertyDesc& property,
                         const ComputedStyle& style,
                         const cmeta_type_desc* expected_type,
                         void* out_value) noexcept {
    return property.read && out_value &&
           style_property_accepts_type(property, expected_type) &&
           property.read(style, out_value);
}

bool style_property_write(const StylePropertyDesc& property,
                          ComputedStyle& style,
                          const cmeta_type_desc* supplied_type,
                          const void* value) noexcept {
    return property.write &&
           style_property_accepts_value(property, supplied_type, value) &&
           property.write(style, value);
}


} // namespace gUIkits::detail
