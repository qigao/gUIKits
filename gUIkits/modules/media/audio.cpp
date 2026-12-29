#include <gUIkits/media/audio.h>
#include <turbomedia/capture.h>

namespace gUIkits::media {
bool AudioInput::start(const AudioSession &session, Input input, void *context,
                       int rate, int channels, const char *device_id) {
  if (device_ || !input || !session.can_record() || !valid_pcm(rate, channels)) return false;
  auto lease = manager_.try_acquire(Endpoint::Microphone);
  if (!lease) return false;
  const audio_capture_config_t config{rate, channels, 16, 20};
  device_ = audio_capture_create(device_id, &config);
  if (!device_) return false;
  input_ = input;
  context_ = context;
  stride_ = sizeof(std::int16_t) * channels;
  audio_capture_set_callback(device_, [](capture_t *, const uint8_t *data, size_t bytes,
                                         uint64_t timestamp, void *context) {
    auto &self = *static_cast<AudioInput *>(context);
    if (data && bytes && bytes % self.stride_ == 0)
      self.input_(data, bytes / self.stride_, timestamp, self.context_);
  }, this);
  if (capture_start(device_) == SALTS_CAPTURE_OK) {
    lease_ = std::move(lease);
    return true;
  }
  capture_destroy(device_);
  device_ = nullptr;
  return false;
}

bool AudioInput::failed() const {
  return !device_ || capture_get_state(device_) == SALTS_CAPTURE_STATE_ERROR;
}

void AudioInput::stop() {
  if (!device_) return;
  capture_stop(device_);
  capture_destroy(device_);
  device_ = nullptr;
  lease_.reset();
}
} // namespace gUIkits::media
