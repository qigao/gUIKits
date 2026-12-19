#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <mutex>

namespace gUIkits::mobile {

// One per exclusive endpoint. No platform operation or consumer callback
// runs under the lock. Deadlines use one monotonic clock, never sensor PTS.
class MediaSession {
public:
  using Clock = std::chrono::steady_clock;
  using Time = Clock::time_point;
  using Id = std::uint64_t;
  enum class State { Idle, Opening, Starting, Active, Retiring };
  enum class Fault { None, FirstFrameTimeout, InputStalled, PresentationStalled };
  enum class Mode { Still, Preview };
  struct Snapshot {
    Id id;
    State state;
    Fault fault;
  };

  Id begin(Mode mode, Time now = Clock::now()) {
    std::lock_guard<std::mutex> guard(lock_);
    if (state_.state != State::Idle || sequence_ == UINT64_MAX) return 0;
    state_ = {++sequence_, State::Opening, Fault::None};
    mode_ = mode;
    input_ = presented_ = now;
    interval_ = std::chrono::seconds(2);
    return state_.id;
  }

  bool configure_rate(Id id, int fps) {
    if (fps <= 0) return false;
    std::lock_guard<std::mutex> guard(lock_);
    if (!current(id)) return false;
    interval_ = std::max(std::chrono::milliseconds(2000),
                         std::chrono::milliseconds((4999LL + fps) / fps));
    return true;
  }

  bool input(Id id, Time now = Clock::now()) {
    std::lock_guard<std::mutex> guard(lock_);
    if (!current(id) || now < input_) return false;
    input_ = now;
    if (state_.state == State::Opening) {
      state_.state = mode_ == Mode::Still ? State::Active : State::Starting;
      presented_ = now;
    }
    return true;
  }

  bool submitted(Id id, Time now = Clock::now()) {
    std::lock_guard<std::mutex> guard(lock_);
    if (!current(id) || mode_ != Mode::Preview || state_.state == State::Opening ||
        now < presented_) return false;
    presented_ = now;
    state_.state = State::Active;
    return true;
  }

  // Returns each fault once. The retiring device remains unavailable
  // until its owner positively acknowledges physical shutdown.
  Fault expire(Id id, Time now = Clock::now()) {
    std::lock_guard<std::mutex> guard(lock_);
    if (!current(id)) return Fault::None;
    Fault fault = Fault::None;
    if (state_.state == State::Opening) {
      if (now - input_ >= std::chrono::seconds(8)) fault = Fault::FirstFrameTimeout;
    } else if (mode_ == Mode::Preview) {
      if (now - input_ >= interval_) fault = Fault::InputStalled;
      else if (now - presented_ >= interval_) fault = Fault::PresentationStalled;
    }
    if (fault != Fault::None) state_ = {id, State::Retiring, fault};
    return fault;
  }

  bool retire(Id id) {
    std::lock_guard<std::mutex> guard(lock_);
    if (!id || state_.id != id) return false;
    state_.state = State::Retiring;
    return true;
  }

  bool released(Id id) {
    std::lock_guard<std::mutex> guard(lock_);
    if (!id || state_.id != id || state_.state != State::Retiring) return false;
    state_ = {};
    return true;
  }

  Snapshot snapshot() const {
    std::lock_guard<std::mutex> guard(lock_);
    return state_;
  }

private:
  bool current(Id id) const {
    return id != 0 && state_.id == id && state_.state != State::Retiring;
  }

  mutable std::mutex lock_;
  Id sequence_ = 0;
  Snapshot state_{};
  Mode mode_{};
  Time input_{}, presented_{};
  std::chrono::milliseconds interval_{2000};
};
} // namespace gUIkits::mobile
