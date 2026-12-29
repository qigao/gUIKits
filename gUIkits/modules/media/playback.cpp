#include <gUIkits/media/playback.h>
#include <turbomedia/playback.h>

#include <atomic>
#include <limits>

namespace gUIkits::media {

int AudioSession::request(Mode mode) {
  if (token_) return 0;
  // A late permission callback must not authorize a replacement UI owner.
  static std::atomic<unsigned> sequence{0};
  auto value = sequence.load();
  do {
    if (value >= std::numeric_limits<int>::max()) return 0;
  } while (!sequence.compare_exchange_weak(value, value + 1));
  mode_ = mode;
  token_ = static_cast<int>(value + 1);
  if (mode == Mode::Playback) token_ = -token_;
  return token_;
}

bool AudioSession::authorize(int token, bool granted) {
  if (!waiting() || token != token_) return false;
  if (!granted) release();
  else granted_ = true;
  return granted_;
}

bool AudioOutput::start(const AudioSession &session, int rate, int channels, int buffer_ms,
                        const Device *selected) {
  if (device_ || !session.can_play() || !valid_pcm(rate, channels) ||
      buffer_ms < 10 || buffer_ms > 2000) return false;
  if (selected && (selected->endpoint != Endpoint::Speaker || !selected->output)) return false;
  auto lease = manager_.try_acquire(Endpoint::Speaker);
  if (!lease) return false;
  const playback_config_t config{static_cast<uint32_t>(rate), static_cast<uint32_t>(channels),
                                 SALTS_PLAYBACK_FORMAT_S16, static_cast<uint32_t>(buffer_ms)};
  if (playback_create(selected ? selected->output.get() : nullptr, &config, &device_) !=
      SALTS_PLAYBACK_OK) return false;
  lease_ = std::move(lease);
  stride_ = channels * sizeof(std::int16_t);
  if (playback_start(device_) == SALTS_PLAYBACK_OK) return true;
  stop();
  return false;
}

bool AudioOutput::write(const int16_t *pcm, size_t frames, size_t &accepted) {
  accepted = 0;
  if (!device_ || !pcm || !frames || frames > std::numeric_limits<size_t>::max() / stride_)
    return false;
  size_t bytes = 0;
  if (playback_write(device_, pcm, frames * stride_, &bytes) != SALTS_PLAYBACK_OK ||
      bytes > frames * stride_ || bytes % stride_) return false;
  accepted = bytes / stride_;
  return true;
}

size_t AudioOutput::buffered() const {
  return device_ ? playback_get_buffered(device_) / stride_ : 0;
}

bool AudioOutput::pause() { return device_ && playback_pause(device_) == SALTS_PLAYBACK_OK; }
bool AudioOutput::resume() { return device_ && playback_resume(device_) == SALTS_PLAYBACK_OK; }
void AudioOutput::stop() {
  if (device_) playback_destroy(device_);
  device_ = nullptr;
  lease_.reset();
}
} // namespace gUIkits::media
