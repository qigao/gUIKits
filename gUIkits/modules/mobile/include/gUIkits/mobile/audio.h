#pragma once
#include <gUIkits/media/audio.h>

#include <gUIkits/mobile/playback.h>

#include <array>
#include <cstddef>
#include <cstdint>

struct turbo_audio_codec_s;

namespace gUIkits::mobile {

using AudioRecorder = media::AudioInput;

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
