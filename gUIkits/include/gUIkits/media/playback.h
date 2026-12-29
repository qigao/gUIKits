#pragma once

#include <gUIkits/media/device_manager.h>

#include <cstddef>
#include <cstdint>

struct playback;

namespace gUIkits::media {

constexpr bool valid_pcm(int rate, int channels) {
  return (channels == 1 || channels == 2) &&
         (rate == 8000 || rate == 16000 || rate == 24000 || rate == 48000);
}

// The control thread owns requests. Resolve the matching token before starting
// a worker, then stop and join the worker before releasing or reusing a session.
class AudioSession {
public:
  enum class Mode { Playback, Record, Call };
  AudioSession() = default;
  AudioSession(const AudioSession &) = delete;
  AudioSession &operator=(const AudioSession &) = delete;
  int request(Mode mode);
  bool authorize(int token, bool granted);
  void release() { token_ = 0; granted_ = false; }
  int token() const { return token_; }
  bool waiting() const { return token_ && !granted_; }
  bool can_record() const { return granted_ && mode_ != Mode::Playback; }
  bool can_play() const { return granted_ && mode_ != Mode::Record; }

private:
  Mode mode_ = Mode::Playback;
  int token_ = 0;
  bool granted_ = false;
};

// One owner, one producer. Frames contain interleaved signed 16-bit samples.
class AudioOutput {
public:
  AudioOutput() = default;
  explicit AudioOutput(const DeviceManager &manager) : manager_(manager) {}
  ~AudioOutput() { stop(); }
  AudioOutput(const AudioOutput &) = delete;
  AudioOutput &operator=(const AudioOutput &) = delete;
  bool start(const AudioSession &, int rate = 48000, int channels = 1, int buffer_ms = 120,
             const Device *selected = nullptr);
  // A successful short write leaves the suffix with the caller.
  bool write(const std::int16_t *pcm, std::size_t frames, std::size_t &accepted);
  std::size_t buffered() const;
  bool pause();
  bool resume();
  void stop();

private:
  DeviceManager manager_ = DeviceManager::shared();
  DeviceManager::Lease lease_;
  playback *device_ = nullptr;
  std::size_t stride_ = 0;
};

} // namespace gUIkits::media
