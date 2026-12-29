#pragma once

#include <gUIkits/detail/style_motion.h>

namespace gUIkits::detail {

// CPU semantic lowering for the initial color-matrix effect. No GPU packing,
// asset loading or backend selection occurs here. Caller owns the element
// scope and supplies the same transition/animation managers as ordinary style.
// Output is unchanged if any base or sampled value is outside its domain.
inline bool resolve_image_tint(const ComputedStyle& style,
                               const TransitionManager* transitions,
                               const AnimationManager* animations,
                               std::uintptr_t element_id,
                               float time_ms,
                               Color& multiplier) {
    if (!std::isfinite(time_ms)) return false;
    const auto& strength_property =
        *style_property_descriptor(StylePropertyId::ImageTintStrength);
    const auto& color_property =
        *style_property_descriptor(StylePropertyId::ImageTintColor);
    float strength = 0.0f;
    Color color{};
    if (!style_property_read(strength_property, style, strength_property.type,
                             &strength) ||
        !style_property_read(color_property, style, color_property.type, &color) ||
        !style_property_accepts_value(strength_property, strength_property.type,
                                      &strength) ||
        !style_property_accepts_value(color_property, color_property.type, &color)) {
        return false;
    }
    if (transitions) {
        strength = transitions->get_float(element_id, strength_property, strength, time_ms);
        color = transitions->get_color(element_id, color_property, color, time_ms);
    }
    if (animations) {
        strength = animations->get_float(element_id, strength_property, strength, time_ms);
        color = animations->get_color(element_id, color_property, color, time_ms);
    }
    if (!style_property_accepts_value(strength_property, strength_property.type,
                                      &strength) ||
        !style_property_accepts_value(color_property, color_property.type, &color)) {
        return false;
    }
    // Semantic matrix diagonal: mix identity with an RGBA multiplier. The
    // backend must write this into the generated ColorMatrixParams record
    // and use the existing Material packing plan (never upload this Color).
    const auto mix = [strength](float channel) {
        return (1.0f - strength) + strength * channel;
    };
    multiplier = {mix(color.r), mix(color.g), mix(color.b), mix(color.a)};
    return true;
}

inline bool resolve_image_tint(const ComputedStyle& style,
                               const TransitionManager& transitions,
                               const AnimationManager& animations,
                               std::uintptr_t element_id, float time_ms,
                               Color& multiplier) {
    return resolve_image_tint(style, &transitions, &animations, element_id,
                              time_ms, multiplier);
}

} // namespace gUIkits::detail
