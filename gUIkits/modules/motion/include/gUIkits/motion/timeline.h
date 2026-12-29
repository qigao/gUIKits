#pragma once

#include <gUIkits/motion/easing.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace gUIkits::motion {

// A group shares a clock. Time is always in milliseconds. An externally
// driven clock holds its sample until another progress value arrives.
struct Timeline {
  float origin_ms = 0;
  float position_ms = 0;
  float rate = 1;
  bool paused = false;
  bool driven = false;
  bool available = true;
  bool pending = true;

  explicit Timeline(float now = 0, bool external = false, bool playing = true)
      : origin_ms(now), driven(external), pending(!external && playing) {}

  float sample(float now) const {
    return paused || driven ? position_ms : position_ms + (now - origin_ms) * rate;
  }
  bool control(float now, bool pause, float speed, std::optional<float> seek_ms = {});
  bool drive(std::optional<float> progress, float span_ms);
  bool finish(bool finite_tracks_active);
};

struct Transition {
  float start_time_ms = 0;
  float duration_ms = 0;
  float delay_ms = 0;
  EasingType easing_type = EasingType::Ease;
  float bezier[4] = {0.25f, 0.1f, 0.25f, 1.0f};

  float progress(float now) const;
  bool is_complete(float now) const {
    return now - start_time_ms - delay_ms >= duration_ms;
  }
};

struct Animation {
  float start_time_ms = 0;
  float duration_ms = 0;
  float delay_ms = 0;
  float iteration_count = 1;
  bool infinite = false;
  AnimationFillMode fill_mode = AnimationFillMode::None;
  AnimationDirection direction = AnimationDirection::Normal;
  AnimationPlayState play_state = AnimationPlayState::Running;
  bool paused = false;
  float paused_at_ms = 0;
  float total_paused_ms = 0;
  easing::EasingFunction easing_fn = easing::ease_in_out;
  std::shared_ptr<Timeline> timeline;
  std::uint8_t step = 0;

  bool held() const { return paused || (timeline && (timeline->paused || timeline->driven)); }
  bool is_active(float now) const;
  bool retains_fill_value() const;
  void set_paused(bool pause, float now);
  // Empty means the caller's underlying value applies.
  std::optional<float> progress(float now) const;
  // Returns whether the caller should keep this track after reducing motion.
  bool reduce(float now);
};

// Parallel tracks share a start. A later step waits for the longest finite
// sibling of each preceding step. No scene or traversal order is required.
class StepSchedule {
public:
  void add(const Animation& track);
  float compose();
  float start(std::uint8_t step) const { return starts_[step]; }

private:
  std::array<float, 256> durations_{};
  std::array<float, 256> starts_{};
  unsigned last_ = 0;
};

template <class Value> struct Keyframe {
  float offset = 0;
  Value value{};
};

// The caller supplies value semantics, e.g. scalar, color or a custom vector.
template <class Value, class Mix>
Value sample_keyframes(const std::vector<Keyframe<Value>>& frames, float progress, Mix mix) {
  if (frames.empty()) return {};
  if (progress <= frames.front().offset) return frames.front().value;
  if (progress >= frames.back().offset) return frames.back().value;
  for (std::size_t i = 1; i < frames.size(); ++i) {
    const auto& next = frames[i];
    if (progress > next.offset) continue;
    const auto& prev = frames[i - 1];
    const float span = next.offset - prev.offset;
    if (span <= .0001f) return next.value;
    return mix(prev.value, next.value, (progress - prev.offset) / span);
  }
  return frames.back().value;
}

} // namespace gUIkits::motion
