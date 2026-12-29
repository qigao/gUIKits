#include <gUIkits/media/screen_capture.h>
#include <turbomedia/capture.h>
#ifdef __ANDROID__
#include <turbomedia/capture_android.h>
#endif

namespace gUIkits::media {

MediaStatus ScreenCapture::start(MediaPermission permission, Sink sink, void *context,
                                 ScreenOptions options) {
  if (permission != MediaPermission::Granted) {
    stop();
    return state_ = permission == MediaPermission::Denied ? MediaStatus::Denied
                                                         : MediaStatus::NeedsPermission;
  }
  if (capture_) return MediaStatus::Busy;
  if (!sink || options.fps < 1 || options.fps > 240 || options.monitor < 0)
    return state_ = MediaStatus::Unavailable;
  auto lease = manager_.try_acquire(Endpoint::Screen);
  if (!lease) return state_ = MediaStatus::Busy;
#ifdef __ANDROID__
  if (options.monitor || options.width < 2 || options.height < 2 ||
      options.width > 8192 || options.height > 8192 || ((options.width | options.height) & 1))
    return state_ = MediaStatus::Unavailable;
  const android_screen_capture_config_t config{options.width, options.height, options.fps};
  if (android_screen_capture_create(&config, &capture_) != SALTS_CAPTURE_OK)
    return state_ = MediaStatus::Unavailable;
#else
  const screen_capture_config_t config{options.monitor, options.fps, 1, 0};
  capture_ = screen_capture_create(&config);
  if (!capture_) return state_ = MediaStatus::Unavailable;
#endif
  sink_ = sink;
  context_ = context;
  screen_capture_set_callback(capture_, [](capture_t *, const uint8_t *data, size_t bytes,
                                           int w, int h, uint64_t timestamp, void *user) {
#ifdef __ANDROID__
    constexpr auto format = VideoFormat::I420;
#elif defined(__APPLE__)
    constexpr auto format = VideoFormat::NV12;
#else
    constexpr auto format = VideoFormat::BGRA;
#endif
    if (!data || w <= 0 || h <= 0 || static_cast<size_t>(w) > SIZE_MAX / 4 / h) return;
    const size_t pixels = static_cast<size_t>(w) * h;
    if (format != VideoFormat::BGRA && ((w | h) & 1)) return;
    const size_t expected = format == VideoFormat::BGRA ? pixels * 4 : pixels * 3 / 2;
    if (bytes != expected) return;
    auto &self = *static_cast<ScreenCapture *>(user);
    self.sink_({w, h, format, data, bytes, timestamp}, self.context_);
    self.received_.store(true, std::memory_order_release);
  }, this);
  const int error = capture_start(capture_);
  if (error != SALTS_CAPTURE_OK) {
    stop();
    return state_ = error == SALTS_CAPTURE_ERR_BUSY ? MediaStatus::Busy : MediaStatus::Unavailable;
  }
  lease_ = std::move(lease);
  state_ = MediaStatus::Connecting;
  return status();
}

#ifdef __ANDROID__
jobject ScreenCapture::android_surface(JNIEnv *env) const {
  jobject surface = nullptr;
  if (!env || !capture_ ||
      android_screen_capture_get_surface(env, capture_, &surface) != SALTS_CAPTURE_OK)
    return nullptr;
  return surface;
}
#endif

MediaStatus ScreenCapture::status() const {
  if (!capture_) return state_;
  const auto state = capture_get_state(capture_);
  if (state == SALTS_CAPTURE_STATE_ERROR || state == SALTS_CAPTURE_STATE_STOPPED)
    return MediaStatus::Disconnected;
  return received_.load(std::memory_order_acquire) ? MediaStatus::Active : state_;
}

void ScreenCapture::stop() {
  if (capture_) {
    capture_stop(capture_);
    capture_destroy(capture_);
    capture_ = nullptr;
  }
  lease_.reset();
  sink_ = nullptr;
  context_ = nullptr;
  received_ = false;
  state_ = MediaStatus::Idle;
}

} // namespace gUIkits::media
