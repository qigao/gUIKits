#include <gUIkits/mobile/audio.h>
#include <turbomedia/capture.h>
#include <turbo_audio_codec.h>

namespace gUIkits::mobile {
bool AudioRecorder::start(const AudioSession &session, Input input, void *context,
                          int rate, int channels) {
  if (device_ || !input || !session.can_record() || !valid_pcm(rate, channels)) return false;
  const audio_capture_config_t config{rate, channels, 16, 20};
  device_ = audio_capture_create(nullptr, &config);
  if (!device_) return false;
  input_ = input;
  context_ = context;
  stride_ = sizeof(std::int16_t) * channels;
  audio_capture_set_callback(device_, [](capture_t *, const uint8_t *data, size_t bytes,
                                         uint64_t timestamp, void *context) {
    auto &self = *static_cast<AudioRecorder *>(context);
    if (data && bytes && bytes % self.stride_ == 0)
      self.input_(data, bytes / self.stride_, timestamp, self.context_);
  }, this);
  if (capture_start(device_) == SALTS_CAPTURE_OK) return true;
  capture_destroy(device_);
  device_ = nullptr;
  return false;
}

bool AudioRecorder::failed() const {
  return !device_ || capture_get_state(device_) == SALTS_CAPTURE_STATE_ERROR;
}

void AudioRecorder::stop() {
  if (!device_) return;
  capture_stop(device_);
  capture_destroy(device_);
  device_ = nullptr;
}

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
