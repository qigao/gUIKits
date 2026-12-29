#pragma once

#include <gUIkits/media/device_manager.h>
#include <gUIkits/media/playback.h>

#include <cstddef>
#include <cstdint>

struct capture_s;

namespace gUIkits::media {

// One owner per endpoint. All counts are PCM frames, interleaved signed
// 16-bit samples. An input callback may run before start() returns.
class AudioInput {
public:
  using Input = void (*)(const std::uint8_t *pcm, std::size_t frames,
                         std::uint64_t timestamp, void *context);
  AudioInput() = default;
  explicit AudioInput(const DeviceManager &manager) : manager_(manager) {}
  ~AudioInput() { stop(); }
  AudioInput(const AudioInput &) = delete;
  AudioInput &operator=(const AudioInput &) = delete;
  bool start(const AudioSession &, Input, void *context, int rate = 48000, int channels = 1,
             const char *device_id = nullptr);
  bool failed() const;
  void stop();

private:
  DeviceManager manager_ = DeviceManager::shared();
  DeviceManager::Lease lease_;
  capture_s *device_ = nullptr;
  Input input_ = nullptr;
  void *context_ = nullptr;
  std::size_t stride_ = 0;
};
} // namespace gUIkits::media
