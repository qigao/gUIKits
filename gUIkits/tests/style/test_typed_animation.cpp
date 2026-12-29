#include <gUIkits/detail/style_property_registry.h>
#include <gUIkits/detail/image_tint.h>
#include <limits>
#include <gUIkits/detail/style_motion.h>

#include <graphics/cmeta_types.h>
#include <tinytest.hpp>

#include "typed_value_test_support.h"

using namespace gUIkits;
using namespace gUIkits::detail;

namespace {

AnimationDef linear_animation(float duration_ms = 100.0f) {
    AnimationDef def;
    def.duration_ms = duration_ms;
    def.easing = EasingType::Linear;
    return def;
}

std::vector<AnimationValuePoint> opacity_points() {
    return {{0.0f, 0.0f}, {1.0f, 1.0f}};
}

} // namespace

suite("gUIkits typed AnimationManager core") {
    it("admits native image tint through one registry and samples both fields") {
        const auto* strength = style_property_find("image-tint-strength");
        const auto* color = style_property_find("image-tint-color");
        check_not_null(strength);
        check_not_null(color);
        check(strength == style_property_descriptor(StylePropertyId::ImageTintStrength));
        check(color == style_property_descriptor(StylePropertyId::ImageTintColor));
        check_true(cmeta_type_equal(strength->type, &cmeta_type_float));
        check_true(cmeta_type_equal(color->type, &gUIkits::graphics::cmeta_type_color));
        check(strength->domain == StylePropertyDomain::UnitInterval);
        check(color->domain == StylePropertyDomain::UnitInterval);
        check_true((strength->flags & STYLE_PROPERTY_ANIMATABLE) != 0u);
        check_false((color->flags & STYLE_PROPERTY_INHERITED) != 0u);
        check_equal(strength->impact, static_cast<std::uint32_t>(STYLE_IMPACT_PAINT));
        check_equal(color->impact, static_cast<std::uint32_t>(STYLE_IMPACT_PAINT));

        ComputedStyle style;
        TransitionManager transitions;
        AnimationManager animations;
        Color multiplier{};
        check_true(resolve_image_tint(style, transitions, animations, 1, 0.0f, multiplier));
        check_within(multiplier.r, 1.0f, 0.0001f);
        check_within(multiplier.a, 1.0f, 0.0001f);

        const float amount = 0.25f;
        const Color tint{0.2f, 0.4f, 0.6f, 0.8f};
        check_true(style_property_write(*strength, style, strength->type, &amount));
        check_true(style_property_write(*color, style, flex_test_peer_color_type(), &tint));
        check_true(resolve_image_tint(style, transitions, animations, 1, 0.0f, multiplier));
        check_within(multiplier.r, 0.8f, 0.0001f);
        check_within(multiplier.a, 0.95f, 0.0001f);

        check_true(animations.start_float(1, *strength, opacity_points(), linear_animation(), 0.0f));
        const std::vector<TypedAnimationPoint> colors = {
            {0.0f, {color->type, TransitionStorage{Color{1, 0, 0, 1}}}},
            {1.0f, {color->type, TransitionStorage{Color{0, 0, 1, 0}}}},
        };
        check_true(animations.start_typed(1, *color, colors, linear_animation(), 0.0f));
        check_true(resolve_image_tint(style, transitions, animations, 1, 50.0f, multiplier));
        check_within(multiplier.r, 0.75f, 0.0001f);
        check_within(multiplier.g, 0.5f, 0.0001f);
        check_within(multiplier.b, 0.75f, 0.0001f);
        check_within(multiplier.a, 0.75f, 0.0001f);
        check_equal(animations.active_impact(1, 50.0f),
                    static_cast<std::uint32_t>(STYLE_IMPACT_PAINT));

        // Invalid values must not replace an admitted track or style field.
        for (const float invalid : {-0.1f, 1.1f, std::numeric_limits<float>::infinity(),
                                    std::numeric_limits<float>::quiet_NaN()}) {
            check_false(style_property_write(*strength, style, strength->type, &invalid));
            check_false(animations.start_float(
                1, *strength, {{0.0f, 0.0f}, {1.0f, invalid}}, linear_animation(), 25.0f));
        }
        check_false(style_property_write(*color, style, strength->type, &amount));
        const Color bad{0.1f, 0.2f, 1.5f, 1.0f};
        check_false(style_property_write(*color, style, color->type, &bad));
        auto invalid_colors = colors;
        invalid_colors.back().value.value = TransitionStorage{bad};
        check_false(animations.start_typed(1, *color, invalid_colors, linear_animation(), 25.0f));
        check_within(style.image_tint_strength, amount, 0.0001f);
        check_within(style.image_tint_color.b, tint.b, 0.0001f);
        check_true(resolve_image_tint(style, transitions, animations, 1, 50.0f, multiplier));
        check_within(multiplier.r, 0.75f, 0.0001f);
        check_within(multiplier.b, 0.75f, 0.0001f);
        // Clearing an element removes both tracks; the authored base remains.
        animations.clear_element(1);
        check_true(resolve_image_tint(style, transitions, animations, 1, 50.0f, multiplier));
        check_within(multiplier.r, 0.8f, 0.0001f);

        style.image_tint_strength = 2.0f; // even direct native corruption is not lowered
        const Color previous = multiplier;
        check_false(resolve_image_tint(style, transitions, animations, 1, 50.0f, multiplier));
        check_within(multiplier.r, previous.r, 0.0001f);
    }


    it("samples typed group blur keyframes and rejects invalid replacements") {
        const auto* blur = style_property_find("group-blur");
        check_not_null(blur);
        if (!blur) return;
        AnimationManager manager;
        auto def = linear_animation(100.0f);
        def.iteration_count = 2.0f;
        def.direction = AnimationDirection::Alternate;
        def.fill_mode = AnimationFillMode::Both;
        const std::vector<AnimationValuePoint> points{
            {0.0f, 0.0f}, {0.5f, 4.0f}, {1.0f, 8.0f}};
        check_true(manager.start_float(1, *blur, points, def, 0.0f));
        check_within(manager.get_float(1, *blur, -1.0f, 25.0f), 2.0f, 0.0001f);
        check_within(manager.get_float(1, *blur, -1.0f, 75.0f), 6.0f, 0.0001f);
        check_within(manager.get_float(1, *blur, -1.0f, 125.0f), 6.0f, 0.0001f);
        check_within(manager.get_float(1, *blur, -1.0f, 175.0f), 2.0f, 0.0001f);
        check_equal(manager.active_impact(1, 75.0f), blur->impact);
        for (const float invalid : {-1.0f, 9.0f, std::numeric_limits<float>::quiet_NaN()})
            check_false(manager.start_float(1, *blur, {{0.0f, 0.0f}, {1.0f, invalid}}, def, 25.0f));
        check_within(manager.get_float(1, *blur, -1.0f, 75.0f), 6.0f, 0.0001f);
        manager.set_play_state(1, AnimationPlayState::Paused, 75.0f);
        check_within(manager.get_float(1, *blur, -1.0f, 90.0f), 6.0f, 0.0001f);
        manager.set_play_state(1, AnimationPlayState::Running, 90.0f);
        check_within(manager.get_float(1, *blur, -1.0f, 100.0f), 6.8f, 0.0001f);
    }

    it("interpolates peer Color keyframes through a canonical property query") {
        const auto* background = style_property_find("background-color");
        check_not_null(background);
        const auto* peer = flex_test_peer_color_type();
        check_not_equal(peer, background->type);
        auto property = *background;
        property.type = peer;
        AnimationManager manager;
        const std::vector<TypedAnimationPoint> points = {
            {0.0f, {peer, TransitionStorage{Color{1, 0, 0, 0.25f}}}},
            {1.0f, {peer, TransitionStorage{Color{0, 0, 1, 0.75f}}}},
        };
        check_true(manager.start_typed(1, property, points, linear_animation(), 0.0f));
        const auto sampled = manager.get_color(1, *background, Color{}, 50.0f);
        check_within(sampled.r, 0.5f, 0.0001f);
        check_within(sampled.b, 0.5f, 0.0001f);
        check_within(sampled.a, 0.5f, 0.0001f);
    }

    it("rejects malformed property layouts without replacing an active animation") {
        const auto* opacity = style_property_find("opacity");
        check_not_null(opacity);
        AnimationManager manager;
        check_true(manager.start_float(
            1, *opacity, opacity_points(), linear_animation(), 0.0f));
        for (const auto& type : incompatible_native_types(*opacity->type)) {
            auto property = *opacity;
            property.type = &type;
            check_false(manager.start_float(
                1, property, opacity_points(), linear_animation(), 25.0f));
            check_within(manager.get_float(1, property, -1.0f, 50.0f),
                         -1.0f, 0.0001f);
            check_within(manager.get_float(1, *opacity, -1.0f, 50.0f),
                         0.5f, 0.0001f);
        }
    }

    it("rejects malformed keyframe layouts without replacing an active animation") {
        const auto* opacity = style_property_find("opacity");
        check_not_null(opacity);
        AnimationManager manager;
        check_true(manager.start_float(
            1, *opacity, opacity_points(), linear_animation(), 0.0f));
        for (const auto& type : incompatible_native_types(*opacity->type)) {
            const std::vector<TypedAnimationPoint> points = {
                {0.0f, {opacity->type, TransitionStorage{0.0f}}},
                {1.0f, {&type, TransitionStorage{1.0f}}},
            };
            check_false(manager.start_typed(
                1, *opacity, points, linear_animation(), 25.0f));
            check_within(manager.get_float(1, *opacity, -1.0f, 50.0f),
                         0.5f, 0.0001f);
        }
    }

    it("interpolates opacity by descriptor identity") {
        AnimationManager manager;
        const auto* opacity = style_property_descriptor(StylePropertyId::Opacity);
        check_not_null(opacity);
        if (!opacity) return;

        check_true(manager.start_float(
            1, *opacity, opacity_points(), linear_animation(), 0.0f));
        check_true(manager.has_effect(1, 50.0f));
        check_within(manager.get_float(1, *opacity, -1.0f, 50.0f),
                       0.5f, 0.0001f);
        check_within(manager.get_float(2, *opacity, -1.0f, 50.0f),
                       -1.0f, 0.0001f);
    }

    it("preserves delay and fill modes") {
        AnimationManager manager;
        const auto* opacity = style_property_descriptor(StylePropertyId::Opacity);
        check_not_null(opacity);
        if (!opacity) return;

        AnimationDef def = linear_animation();
        def.delay_ms = 25.0f;
        def.fill_mode = AnimationFillMode::Both;
        check_true(manager.start_float(2, *opacity, opacity_points(), def, 0.0f));

        check_within(manager.get_float(2, *opacity, 0.25f, 10.0f),
                       0.0f, 0.0001f);
        check_within(manager.get_float(2, *opacity, 0.25f, 75.0f),
                       0.5f, 0.0001f);
        check_within(manager.get_float(2, *opacity, 0.25f, 150.0f),
                       1.0f, 0.0001f);
        manager.update(150.0f);
        check_true(manager.has_effect(2, 150.0f));
    }

    it("preserves alternate direction and pause resume") {
        AnimationManager manager;
        const auto* opacity = style_property_descriptor(StylePropertyId::Opacity);
        check_not_null(opacity);
        if (!opacity) return;

        AnimationDef def = linear_animation();
        def.iteration_count = 2.0f;
        def.direction = AnimationDirection::Alternate;
        check_true(manager.start_float(3, *opacity, opacity_points(), def, 0.0f));

        check_within(manager.get_float(3, *opacity, -1.0f, 50.0f),
                       0.5f, 0.0001f);
        check_within(manager.get_float(3, *opacity, -1.0f, 150.0f),
                       0.5f, 0.0001f);

        manager.set_play_state(3, AnimationPlayState::Paused, 60.0f);
        check_within(manager.get_float(3, *opacity, -1.0f, 90.0f),
                       0.6f, 0.0001f);
        manager.set_play_state(3, AnimationPlayState::Running, 90.0f);
        check_within(manager.get_float(3, *opacity, -1.0f, 100.0f),
                       0.7f, 0.0001f);
    }

    it("rejects mixed type and unsorted typed keyframes") {
        AnimationManager manager;
        const auto* opacity = style_property_descriptor(StylePropertyId::Opacity);
        check_not_null(opacity);
        if (!opacity) return;

        std::vector<TypedAnimationPoint> mixed = {
            {0.0f, {&cmeta_type_float, TransitionStorage{0.0f}}},
            {1.0f, {&gUIkits::graphics::cmeta_type_color,
                    TransitionStorage{Color{1.0f, 1.0f, 1.0f, 1.0f}}}},
        };
        check_false(manager.start_typed(
            4, *opacity, mixed, linear_animation(), 0.0f));

        std::vector<TypedAnimationPoint> unsorted = {
            {1.0f, {&cmeta_type_float, TransitionStorage{1.0f}}},
            {0.0f, {&cmeta_type_float, TransitionStorage{0.0f}}},
        };
        check_false(manager.start_typed(
            4, *opacity, unsorted, linear_animation(), 0.0f));
        check_false(manager.has_any_effects());
    }

    it("interpolates whole Color values including alpha") {
        AnimationManager manager;
        const auto* background =
            style_property_descriptor(StylePropertyId::BackgroundColor);
        check_not_null(background);
        if (!background) return;

        std::vector<TypedAnimationPoint> colors = {
            {0.0f, {&gUIkits::graphics::cmeta_type_color,
                    TransitionStorage{Color{1.0f, 0.0f, 0.0f, 0.25f}}}},
            {1.0f, {&gUIkits::graphics::cmeta_type_color,
                    TransitionStorage{Color{0.0f, 0.0f, 1.0f, 0.75f}}}},
        };
        check_true(manager.start_typed(
            5, *background, colors, linear_animation(), 0.0f));

        const Color midpoint = manager.get_color(
            5, *background, Color{}, 50.0f);
        check_within(midpoint.r, 0.5f, 0.0001f);
        check_within(midpoint.g, 0.0f, 0.0001f);
        check_within(midpoint.b, 0.5f, 0.0001f);
        check_within(midpoint.a, 0.5f, 0.0001f);

        check_within(
            manager.get_float(5, *background, 0.375f, 50.0f),
            0.375f, 0.0001f);
    }

    it("keeps reflected transform component tracks independent") {
        AnimationManager manager;
        const auto* tx =
            style_property_descriptor(StylePropertyId::TransformX);
        const auto* rotate =
            style_property_descriptor(StylePropertyId::TransformRotate);
        check_not_null(tx);
        check_not_null(rotate);
        if (!tx || !rotate) return;

        const std::vector<AnimationValuePoint> x_points = {
            {0.0f, 0.0f}, {1.0f, 20.0f}};
        const std::vector<AnimationValuePoint> rotate_points = {
            {0.0f, 0.0f}, {1.0f, 90.0f}};

        check_true(manager.start_float(
            51, *tx, x_points, linear_animation(), 0.0f));
        check_true(manager.start_float(
            51, *rotate, rotate_points, linear_animation(), 0.0f));

        check_within(
            manager.get_float(51, *tx, -1.0f, 50.0f),
            10.0f, 0.0001f);
        check_within(
            manager.get_float(51, *rotate, -1.0f, 50.0f),
            45.0f, 0.0001f);

        check_within(
            manager.get_float(52, *tx, -1.0f, 50.0f),
            -1.0f, 0.0001f);
    }

    it("keeps reflected effect scalar tracks independent") {
        AnimationManager manager;
        const auto* outline =
            style_property_descriptor(StylePropertyId::OutlineWidth);
        const auto* blur =
            style_property_descriptor(StylePropertyId::BoxShadowBlur);
        check_not_null(outline);
        check_not_null(blur);
        if (!outline || !blur) return;

        const std::vector<AnimationValuePoint> outline_points = {
            {0.0f, 1.0f}, {1.0f, 5.0f}};
        const std::vector<AnimationValuePoint> blur_points = {
            {0.0f, 2.0f}, {1.0f, 10.0f}};
        check_true(manager.start_float(
            8, *outline, outline_points, linear_animation(), 0.0f));
        check_true(manager.start_float(
            8, *blur, blur_points, linear_animation(), 0.0f));

        check_within(manager.get_float(8, *outline, -1.0f, 50.0f),
                       3.0f, 0.0001f);
        check_within(manager.get_float(8, *blur, -1.0f, 50.0f),
                       6.0f, 0.0001f);
    }

    it("clears every reflected track for one element without clearing its peers") {
        AnimationManager manager;
        const auto* opacity = style_property_descriptor(StylePropertyId::Opacity);
        check_not_null(opacity);
        if (!opacity) return;

        check_true(manager.start_float(
            6, *opacity, opacity_points(), linear_animation(), 0.0f));

        const auto* tx = style_property_descriptor(StylePropertyId::TransformX);
        check_not_null(tx);
        if (!tx) return;
        std::vector<AnimationValuePoint> transform = {
            {0.0f, 10.0f}, {1.0f, 20.0f}};
        check_true(manager.start_float(
            6, *tx, transform, linear_animation(), 0.0f));
        check_true(manager.start_float(
            61, *opacity, opacity_points(), linear_animation(), 0.0f));

        check_within(manager.get_float(6, *opacity, -1.0f, 50.0f),
                       0.5f, 0.0001f);
        check_within(manager.get_float(6, *tx, -1.0f, 50.0f),
                       15.0f, 0.0001f);

        manager.clear_element(6);
        check_false(manager.has_effect(6, 50.0f));
        check_false(manager.has_active(6, 50.0f));
        check_within(manager.get_float(6, *tx, -1.0f, 50.0f),
                     -1.0f, 0.0001f);
        check_true(manager.has_any_effects());
        check_true(manager.has_active(61, 50.0f));
        check_within(manager.get_float(61, *opacity, -1.0f, 50.0f),
                     0.5f, 0.0001f);
        manager.clear();
        check_false(manager.has_any_effects());
        check_false(manager.has_any_active(50.0f));
    }

    it("expires completed tracks while preserving forward fill until explicit clear") {
        const auto* opacity = style_property_descriptor(StylePropertyId::Opacity);
        const auto* tx = style_property_descriptor(StylePropertyId::TransformX);
        check_not_null(opacity);
        check_not_null(tx);
        if (!opacity || !tx) return;
        AnimationManager manager;
        AnimationDef filled = linear_animation();
        filled.fill_mode = AnimationFillMode::Forwards;
        check_true(manager.start_float(1, *opacity, opacity_points(), filled, 0.0f));
        check_true(manager.start_float(1, *tx, opacity_points(), linear_animation(), 0.0f));
        check_true(manager.start_float(12, *opacity, opacity_points(), linear_animation(), 0.0f));
        check_true(manager.has_any_active(50.0f));
        manager.update(150.0f);
        check_false(manager.has_any_active(150.0f));
        check_false(manager.has_active(1, 150.0f));
        check_true(manager.has_effect(1, 150.0f));
        check_false(manager.has_effect(12, 150.0f));
        check_within(manager.get_float(1, *opacity, -1.0f, 150.0f), 1.0f, 0.0001f);
        check_within(manager.get_float(1, *tx, -1.0f, 150.0f), -1.0f, 0.0001f);
        manager.clear_element(1);
        check_false(manager.has_any_effects());
    }
};
