#include <gUIkits/media/camera.h>
#include <turbomedia/capture.h>

#include <algorithm>
#include <vector>

namespace gUIkits::media {
namespace {
MediaStatus failure(int error) {
  return error == SALTS_CAPTURE_ERR_BUSY ? MediaStatus::Busy : MediaStatus::Unavailable;
}

// Prefer resolution within budget, then the fastest matching native rate.
// Preserve the original mode identity including fractional frame rates.
const video_native_mode_t *choose(const std::vector<video_native_mode_t> &modes,
                                  int width, int height, int fps, bool jpeg) {
  const video_native_mode_t *best = nullptr;
  for (const auto &mode : modes) {
    if (mode.width <= 0 || mode.height <= 0 || mode.width > width || mode.height > height ||
        mode.width > 16384 || mode.height > 16384 ||
        video_mode_fps(&mode) < 1 || video_mode_fps(&mode) > fps) continue;
    if (jpeg) {
      if (mode.format != SALTS_VIDEO_CAPTURE_FORMAT_MJPEG) continue;
    } else if ((mode.format != SALTS_VIDEO_CAPTURE_FORMAT_I420 &&
                mode.format != SALTS_VIDEO_CAPTURE_FORMAT_NV12 &&
                mode.format != SALTS_VIDEO_CAPTURE_FORMAT_BGRA) ||
               !VideoFrames::supported(mode.width, mode.height)) continue;
    const auto pixels = mode.width * mode.height;
    if (!best || pixels > best->width * best->height ||
        (pixels == best->width * best->height && video_mode_fps(&mode) > video_mode_fps(best)))
      best = &mode;
  }
  return best;
}
} // namespace

MediaStatus Camera::start(MediaPermission permission, const char *device_id,
                          int width, int height, int fps) {
  return open(permission, device_id, width, height, fps, nullptr, nullptr);
}

MediaStatus Camera::start_preview(MediaPermission permission, const char *device_id,
                                  MediaSession &session, MediaSession::Id id,
                                  int width, int height, int fps) {
  const auto snapshot = session.snapshot();
  if (!id || snapshot.id != id || snapshot.state != MediaSession::State::Opening)
    return MediaStatus::Unavailable;
  return open(permission, device_id, width, height, fps, nullptr, nullptr, &session, id);
}

MediaStatus Camera::start_mjpeg(MediaPermission permission, const char *device_id,
                                JpegSink sink, void *user, int width, int height, int fps) {
  if (!sink) return MediaStatus::Unavailable;
  return open(permission, device_id, width, height, fps, sink, user);
}

MediaStatus Camera::open(MediaPermission permission, const char *device_id,
                         int width, int height, int fps, JpegSink sink, void *user,
                         MediaSession *session, MediaSession::Id id) {
  if (permission != MediaPermission::Granted) {
    stop();
    return state_ = permission == MediaPermission::Denied ? MediaStatus::Denied
                                                         : MediaStatus::NeedsPermission;
  }
  if (capture_) return MediaStatus::Busy;
  if (width < 2 || height < 2 || fps <= 0) return state_ = MediaStatus::Unavailable;
  auto lease = manager_.try_acquire(Endpoint::Camera);
  if (!lease) return state_ = MediaStatus::Busy;
  video_device_t *raw = nullptr;
  int error = video_device_open(device_id, &raw);
  if (error != SALTS_CAPTURE_OK) return state_ = failure(error);
  std::unique_ptr<video_device_t, decltype(&video_device_close)> device(raw, video_device_close);
  std::vector<video_native_mode_t> modes(SALTS_CAPTURE_MAX_VIDEO_MODES);
  for (;;) {
    size_t count = 0;
    error = video_device_list_modes_all(raw, modes.data(), modes.size(), &count);
    if (error != SALTS_CAPTURE_OK) return state_ = failure(error);
    if (count < modes.size() || modes.size() >= 8192) {
      modes.resize(std::min(count, modes.size()));
      break;
    }
    modes.resize(modes.size() * 2);
  }
  const auto *mode = choose(modes, width, height, fps, sink != nullptr);
  if (!mode) return state_ = MediaStatus::Unavailable;
  if (session && !session->configure_rate(id, video_mode_fps(mode)))
    return state_ = MediaStatus::Unavailable;
  std::shared_ptr<VideoFrames> frames;
  if (!sink) frames = std::make_shared<VideoFrames>(mode->width, mode->height);
  capture_t *stream = nullptr;
  error = video_device_create_capture(raw, mode, &stream);
  if (error != SALTS_CAPTURE_OK) return state_ = failure(error);
  session_ = session;
  id_ = id;
  sink_ = sink;
  user_ = user;
  frames_ = std::move(frames);
  capture_ = stream;
  fps_ = video_mode_fps(mode);
  format_ = VideoFormat::I420;
  if (mode->format == SALTS_VIDEO_CAPTURE_FORMAT_NV12) format_ = VideoFormat::NV12;
  if (mode->format == SALTS_VIDEO_CAPTURE_FORMAT_BGRA) format_ = VideoFormat::BGRA;
  video_capture_set_callback(stream, [](capture_t *, const uint8_t *data, size_t bytes,
                                       int w, int h, uint64_t timestamp, void *context) {
    auto &self = *static_cast<Camera *>(context);
    if (self.sink_) {
      CameraOutput photo{CameraEncoding::Jpeg, w, h, timestamp, {data, bytes, 0}};
      if (!photo.packed_size()) return;
      self.sink_(photo, self.user_);
      self.received_.store(true, std::memory_order_release);
      return;
    }
    auto &frames = *self.frames_;
    if (frames.width() != w || frames.height() != h) return;
    auto color = VideoColor::Bt601Limited;
#ifdef __APPLE__
    // The iOS adapter requests full-range NV12.
    if (self.format_ == VideoFormat::NV12) color = VideoColor::Bt601Full;
#endif
    if (frames.publish_packed(self.format_, color, timestamp, data, bytes)) {
      if (self.session_) self.session_->input(self.id_);
      self.received_.store(true, std::memory_order_release);
    }
  }, this);
  error = capture_start(stream);
  if (error != SALTS_CAPTURE_OK) {
    stop();
    return state_ = failure(error);
  }
  lease_ = std::move(lease);
  state_ = MediaStatus::Connecting;
  return status();
}

MediaStatus Camera::status() const {
  if (!capture_) return state_;
  const auto state = capture_get_state(capture_);
  if (state == SALTS_CAPTURE_STATE_ERROR || state == SALTS_CAPTURE_STATE_STOPPED)
    return MediaStatus::Disconnected;
  return received_.load(std::memory_order_acquire) ? MediaStatus::Active : state_;
}

void Camera::stop() {
  if (capture_) {
    capture_stop(capture_);
    capture_destroy(capture_);
    capture_ = nullptr;
  }
  lease_.reset();
  session_ = nullptr;
  id_ = 0;
  sink_ = nullptr;
  user_ = nullptr;
  frames_.reset();
  fps_ = 0;
  received_ = false;
  state_ = MediaStatus::Idle;
}
} // namespace gUIkits::media
