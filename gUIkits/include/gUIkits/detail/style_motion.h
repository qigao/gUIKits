#pragma once

#include <gUIkits/export.h>

// Core adapter for registered style properties and typed values.
// All time and interpolation schedules are owned by gUIkits_motion.
#include <gUIkits/detail/style_property_registry.h>
#include <gUIkits/motion/timeline.h>
#include <gUIkits/types.h>
#include <graphics/types.h>
#include <map>
#include <utility>
#include <variant>

namespace gUIkits {

struct TransitionDef {
    std::string property = "all";
    float duration_ms = 300.0f;
    float delay_ms = 0.0f;
    EasingType easing = EasingType::Ease;
    float bezier[4] = {0.25f, 0.1f, 0.25f, 1.0f};
};

struct AnimationDef {
    float duration_ms = 0.0f;
    float delay_ms = 0.0f;
    EasingType easing = EasingType::Ease;
    float iteration_count = 1.0f;
    bool infinite = false;
    AnimationFillMode fill_mode = AnimationFillMode::None;
    AnimationDirection direction = AnimationDirection::Normal;
    AnimationPlayState play_state = AnimationPlayState::Running;
    std::uint64_t run_id = 0; // Optional owning XML animation group.
    std::shared_ptr<motion::Timeline> timeline;
    std::uint8_t step = 0;
    bool relative_translation = false;
};

struct AnimationValuePoint {
    float offset = 0.0f;
    float value = 0.0f;
};

/**
 * Parse CSS transition shorthand
 * Examples:
 *   "opacity 0.3s ease"
 *   "all 0.5s ease-in-out 0.1s"
 *   "transform 200ms linear"
 */
GUIKITS_API TransitionDef parse_transition(const std::string& value);

/**
 * Parse a comma-separated CSS transition list
 * Examples:
 *   "opacity 0.3s ease, transform 200ms linear"
 *   "all 0.5s ease-in-out 0.1s, opacity 100ms linear"
 */
GUIKITS_API std::vector<TransitionDef> parse_transition_list(const std::string& value);

// ============================================================================
// Active Transition State
// ============================================================================

using TransitionStorage = std::variant<float, std::string, Color, gUIkits::graphics::Vec2>;

struct TransitionValue {
    // Metadata is borrowed; copying a value only owns its AnimValue storage.
    const cmeta_type_desc* type = nullptr;
    TransitionStorage value{};

    bool has_value() const noexcept { return type != nullptr; }
};

struct TransitionValueOps {
    const cmeta_type_desc* type = nullptr;
    bool (*equal)(const void*, const void*) = nullptr;
    bool (*interpolate)(const void*, const void*, float, void*) = nullptr;
};

GUIKITS_API const TransitionValueOps* transition_type_ops(
    const cmeta_type_desc* type) noexcept;

struct ActiveTransition : motion::Transition {
    const detail::StylePropertyDesc* property = nullptr;
    TransitionValue start_value{};
    TransitionValue end_value{};
    const TransitionValueOps* ops = nullptr;
    TransitionValue current_value(float time_ms) const;
};

// ============================================================================
// Transition Manager
// ============================================================================

class GUIKITS_API TransitionManager {
public:
    /**
     * Start a transition for an element property
     */
    void start(std::uintptr_t element_id, const std::string& property,
               float from, float to, const TransitionDef& def, float current_time_ms);

    // Successful admission borrows property and type metadata until removal.
    bool start_typed(std::uintptr_t element_id,
                     const detail::StylePropertyDesc& property,
                     const TransitionValue& from,
                     const TransitionValue& to,
                     const TransitionDef& def,
                     float current_time_ms);

    bool start_float(std::uintptr_t element_id,
                     const detail::StylePropertyDesc& property,
                     float previous_value,
                     float target_value,
                     const TransitionDef& def,
                     float current_time_ms);

    bool start_color(std::uintptr_t element_id,
                     const detail::StylePropertyDesc& property,
                     const Color& previous_value,
                     const Color& target_value,
                     const TransitionDef& def,
                     float current_time_ms);

    /**
     * Get current value for a property (interpolated if transitioning)
     */
    float get(std::uintptr_t element_id, const std::string& property,
              float default_value, float current_time_ms);

    TransitionValue get_typed(std::uintptr_t element_id,
                              const detail::StylePropertyDesc& property,
                              const TransitionValue& default_value,
                              float current_time_ms) const;

    float get_float(std::uintptr_t element_id,
                    const detail::StylePropertyDesc& property,
                    float default_value,
                    float current_time_ms) const;

    Color get_color(std::uintptr_t element_id,
                    const detail::StylePropertyDesc& property,
                    const Color& default_value,
                    float current_time_ms) const;

    /**
     * Check if element has active transitions
     */
    bool has_active(std::uintptr_t element_id, float current_time_ms);
    /// Includes completed tracks awaiting collection. Does not sample or update them.
    bool retains_element(std::uintptr_t element_id) const noexcept;

    /**
     * Union StylePropertyImpact metadata for active typed transitions on one
     * element. The manager remains UI-object agnostic; Box/Element consume the
     * returned impact.
     */
    std::uint32_t active_impact(std::uintptr_t element_id,
                                float current_time_ms) const noexcept;

    /**
     * Update and remove completed transitions
     */
    void update(float current_time_ms);

    /**
     * Check if any transitions are active
     */
    bool has_any_active() const { return !transitions_.empty(); }
    void clear_element(std::uintptr_t element_id);

    /**
     * Clear all transitions
     */
    void clear() { transitions_.clear(); }

private:
    using TypedTransitionKey =
        std::pair<std::uintptr_t, detail::StylePropertyId>;

    std::map<TypedTransitionKey, ActiveTransition> transitions_;
};

using TypedAnimationPoint = motion::Keyframe<TransitionValue>;

struct CompiledAnimationTrack {
    const detail::StylePropertyDesc* property = nullptr;
    std::vector<TypedAnimationPoint> keyframes;
    bool relative_translation = false;
};

struct CompiledAnimationProgram {
    std::vector<CompiledAnimationTrack> tracks;

    const CompiledAnimationTrack* find(
        detail::StylePropertyId property_id) const noexcept {
        for (const auto& track : tracks) {
            if (track.property && track.property->id == property_id) {
                return &track;
            }
        }
        return nullptr;
    }
};

struct GUIKITS_API TypedActiveAnimation : motion::Animation {
    const detail::StylePropertyDesc* property = nullptr;
    std::vector<TypedAnimationPoint> keyframes;
    const TransitionValueOps* ops = nullptr;
    std::uint64_t run_id = 0;
    bool relative_translation = false;

    TransitionValue current_value(const TransitionValue& default_value,
                                  float time_ms) const;
};

class GUIKITS_API AnimationManager {
public:
    // Successful admission borrows property and keyframe types until removal.
    bool start_typed(std::uintptr_t element_id,
                     const detail::StylePropertyDesc& property,
                     const std::vector<TypedAnimationPoint>& keyframes,
                     const AnimationDef& def,
                     float current_time_ms);

    bool start_float(std::uintptr_t element_id,
                     const detail::StylePropertyDesc& property,
                     const std::vector<AnimationValuePoint>& keyframes,
                     const AnimationDef& def,
                     float current_time_ms);

    TransitionValue get_typed(std::uintptr_t element_id,
                              const detail::StylePropertyDesc& property,
                              const TransitionValue& default_value,
                              float current_time_ms) const;

    float get_float(std::uintptr_t element_id,
                    const detail::StylePropertyDesc& property,
                    float default_value,
                    float current_time_ms, float reference = 1.f) const;

    Color get_color(std::uintptr_t element_id,
                    const detail::StylePropertyDesc& property,
                    const Color& default_value,
                    float current_time_ms) const;

    bool has_active(std::uintptr_t element_id, float current_time_ms) const;
    /// Includes paused, filled, and completed tracks while they remain stored.
    bool retains_element(std::uintptr_t element_id) const noexcept;
    std::uint32_t active_impact(std::uintptr_t element_id,
                                float current_time_ms) const noexcept;
    bool has_effect(std::uintptr_t element_id, float current_time_ms) const;
    bool has_any_effects() const {
        return !typed_animations_.empty();
    }
    bool has_any_active(float current_time_ms) const;
    bool has_finite_track(std::uint64_t run_id, float time_ms) const;
    // Finite tracks in one step run in parallel. Each later step starts
    // at the preceding step's last scheduled end, independent of tree order.
    float compose_run(std::uint64_t run_id);
    float run_duration(std::uint64_t run_id) const;
    void reduce_motion(float time_ms);
    // Paused tracks still contribute pixels but do not require another tick.
    bool needs_frame(float time_ms) const {
        for (const auto& entry : typed_animations_) {
            if (!entry.second.held() && entry.second.is_active(time_ms)) return true;
        }
        return false;
    }
    void set_play_state(std::uintptr_t element_id, AnimationPlayState play_state,
                        float current_time_ms);
    void clear_element(std::uintptr_t element_id);
    void update(float current_time_ms);
    void clear() {
        typed_animations_.clear();
    }

private:
    using TypedAnimationKey =
        std::pair<std::uintptr_t, detail::StylePropertyId>;

    std::map<TypedAnimationKey, TypedActiveAnimation> typed_animations_;
};

} // namespace gUIkits
