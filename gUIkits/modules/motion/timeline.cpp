#include <gUIkits/motion/timeline.h>

#include <cmath>

namespace gUIkits::motion {

bool Timeline::control(float now, bool pause, float speed, std::optional<float> seek_ms) {
  if (driven || !std::isfinite(now) || !std::isfinite(speed) || speed <= 0 ||
      (seek_ms && !std::isfinite(*seek_ms))) return false;
  if (!seek_ms && paused == pause && rate == speed) return false;
  position_ms = seek_ms ? *seek_ms : sample(now);
  origin_ms = now;
  paused = pause;
  rate = speed;
  return true;
}

bool Timeline::drive(std::optional<float> progress, float span_ms) {
  if (!driven) return false;
  const bool valid = progress && std::isfinite(*progress) && span_ms > 0 && std::isfinite(span_ms);
  const float ms = valid ? std::clamp(*progress, 0.f, 1.f) * span_ms : 0;
  if (available == valid && position_ms == ms) return false;
  available = valid;
  position_ms = ms;
  return true;
}

bool Timeline::finish(bool finite_tracks_active) {
  if (!pending || finite_tracks_active) return false;
  pending = false;
  return true;
}

float Transition::progress(float now) const {
  const float elapsed = now - start_time_ms - delay_ms;
  if (elapsed < 0) return 0;
  if (duration_ms <= 0 || elapsed >= duration_ms) return 1;
  const float t = elapsed / duration_ms;
  if (easing_type == EasingType::Ease || easing_type == EasingType::CubicBezier)
    return easing::evaluate_cubic_bezier(bezier[0], bezier[1], bezier[2], bezier[3], t);
  return easing::get(easing_type)(t);
}

std::optional<float> Animation::progress(float now) const {
  if (timeline && !timeline->available) return std::nullopt;
  if (!(duration_ms > 0)) return 1;
  if (timeline) now = timeline->sample(now);
  // A seek on a remaining infinite sibling must not revive a completed track.
  const bool finished = timeline && !timeline->pending && !timeline->driven && !infinite;
  const float local = (paused ? paused_at_ms : now) - start_time_ms - delay_ms - total_paused_ms;
  float cycle = 0, fraction = 0;
  if (!finished && local < 0) {
    if (fill_mode != AnimationFillMode::Backwards && fill_mode != AnimationFillMode::Both)
      return std::nullopt;
  } else if (finished || (!infinite && local >= duration_ms * iteration_count)) {
    if (!retains_fill_value()) return std::nullopt;
    fraction = std::modf(std::max(iteration_count, 0.f), &cycle);
    if (fraction <= .0001f) {
      cycle = std::max(cycle - 1, 0.f);
      fraction = 1;
    }
  } else {
    cycle = std::floor(local / duration_ms);
    fraction = std::fmod(local, duration_ms) / duration_ms;
  }
  const bool odd = std::fmod(cycle, 2.f) == 1;
  const bool reversed = direction == AnimationDirection::Reverse ||
      (direction == AnimationDirection::Alternate && odd) ||
      (direction == AnimationDirection::AlternateReverse && !odd);
  const float value = easing_fn(std::clamp(fraction, 0.f, 1.f));
  return reversed ? 1 - value : value;
}

bool Animation::is_active(float now) const {
  if (timeline && !timeline->pending && !timeline->driven && !infinite) return false;
  if (held() || infinite) return true;
  if (timeline) now = timeline->sample(now);
  return now - start_time_ms - delay_ms - total_paused_ms < duration_ms * iteration_count;
}

bool Animation::retains_fill_value() const {
  return fill_mode == AnimationFillMode::Forwards || fill_mode == AnimationFillMode::Both;
}

void Animation::set_paused(bool pause, float now) {
  if (paused == pause) return;
  if (timeline) now = timeline->sample(now);
  if (pause) paused_at_ms = now;
  else {
    total_paused_ms += now - paused_at_ms;
    paused_at_ms = 0;
  }
  paused = pause;
  play_state = pause ? AnimationPlayState::Paused : AnimationPlayState::Running;
}

bool Animation::reduce(float now) {
  if (timeline && timeline->driven) {
    timeline->available = false;
    return true;
  }
  if (infinite || !retains_fill_value()) return false;
  timeline.reset();
  paused = false;
  total_paused_ms = 0;
  start_time_ms = now;
  delay_ms = -duration_ms * iteration_count;
  return true;
}

void StepSchedule::add(const Animation& track) {
  if (track.infinite) return;
  auto& duration = durations_[track.step];
  duration = std::max(duration, track.delay_ms + track.duration_ms * track.iteration_count);
  last_ = std::max<unsigned>(last_, track.step);
}

float StepSchedule::compose() {
  float span = 0;
  for (unsigned i = 0; i <= last_; ++i) {
    starts_[i] = span;
    span += durations_[i];
  }
  return span;
}

} // namespace gUIkits::motion
