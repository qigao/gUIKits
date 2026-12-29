#include <gUIkits/mobile/audio.h>
#include <turbo_audio_codec.h>

namespace gUIkits::mobile {
OpusStream::OpusStream(AudioSession::Mode mode) {
  constexpr turbo_audio_codec_config_t format{48000, 1, 24000, 20, 0, 0, 5};
  if (mode != AudioSession::Mode::Playback)
    encoder_ = turbo_audio_codec_create_encoder("opus", &format);
  if (mode != AudioSession::Mode::Record)
    decoder_ = turbo_audio_codec_create_decoder("opus", &format);
  ready_ = (mode == AudioSession::Mode::Playback || encoder_) &&
           (mode == AudioSession::Mode::Record || decoder_);
}

OpusStream::~OpusStream() {
  turbo_audio_codec_destroy(encoder_);
  turbo_audio_codec_destroy(decoder_);
}

size_t OpusStream::encode(const Frame &frame, Packet &packet) {
  size_t size = packet.size();
  if (!encoder_ || turbo_audio_codec_encode(encoder_, reinterpret_cast<const uint8_t *>(frame.data()),
      sizeof(Frame), packet.data(), &size, nullptr) != TURBO_CODEC_OK || size > packet.size())
    return 0;
  return size;
}

bool OpusStream::decode(const uint8_t *packet, size_t bytes, Frame &frame) {
  size_t size = sizeof(Frame);
  return decoder_ && packet && bytes && bytes <= std::tuple_size<Packet>::value &&
         turbo_audio_codec_decode(decoder_, packet, bytes, reinterpret_cast<uint8_t *>(frame.data()),
                                  &size) == TURBO_CODEC_OK && size == sizeof(Frame);
}

bool OpusStream::conceal_loss(Frame &frame) {
  size_t size = sizeof(Frame);
  return decoder_ && turbo_audio_codec_plc(decoder_, reinterpret_cast<uint8_t *>(frame.data()),
                                         &size) == TURBO_CODEC_OK && size == sizeof(Frame);
}
} // namespace gUIkits::mobile
