#pragma once

#include <gUIkits/mobile/playback.h>

#include <array>
#include <cstddef>
#include <cstdint>

struct capture_s;
struct turbo_audio_codec_s;

namespace gUIkits::mobile {

// One owner per endpoint. All counts are PCM frames, interleaved signed
// 16-bit samples. An input callback may run before start() returns.
class AudioRecorder {
public:
  using Input = void (*)(const std::uint8_t *pcm, std::size_t frames,
                         std::uint64_t timestamp, void *context);
  AudioRecorder() = default;
  ~AudioRecorder() { stop(); }
  AudioRecorder(const AudioRecorder &) = delete;
  AudioRecorder &operator=(const AudioRecorder &) = delete;
  bool start(const AudioSession &, Input, void *context, int rate = 48000, int channels = 1);
  bool failed() const;
  void stop();

private:
  capture_s *device_ = nullptr;
  Input input_ = nullptr;
  void *context_ = nullptr;
  std::size_t stride_ = 0;
};

// One stream per conversation. Encode and decode on a transport worker.
// Each operation consumes one 20 ms frame of mono 48 kHz PCM.
class OpusStream {
public:
  using Frame = std::array<std::int16_t, 960>;
  using Packet = std::array<std::uint8_t, 4000>;
  explicit OpusStream(AudioSession::Mode);
  ~OpusStream();
  OpusStream(const OpusStream &) = delete;
  OpusStream &operator=(const OpusStream &) = delete;
  explicit operator bool() const { return ready_; }
  std::size_t encode(const Frame &, Packet &);
  bool decode(const std::uint8_t *packet, std::size_t bytes, Frame &);
  bool conceal_loss(Frame &);

private:
  turbo_audio_codec_s *encoder_ = nullptr, *decoder_ = nullptr;
  bool ready_ = false;
};
} // namespace gUIkits::mobile
