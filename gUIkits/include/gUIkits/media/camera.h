#pragma once

#include <gUIkits/media/device_manager.h>
#include <gUIkits/media/media.h>
#include <gUIkits/media/media_session.h>
#include <gUIkits/media/camera_output.h>

#include <memory>

struct capture_s;

namespace gUIkits::media {

// A single control owner opens and stops the device off the UI thread.
// A borrowed frames() pointer expires on stop(). A separate render owner
// must take a shared reference on the control thread before attaching.
class Camera {
public:
  Camera() = default;
  explicit Camera(const DeviceManager &manager) : manager_(manager) {}
  ~Camera() { stop(); }
  Camera(const Camera &) = delete;
  Camera &operator=(const Camera &) = delete;

  MediaStatus start(MediaPermission permission, const char *device_id = nullptr,
                    int max_width = 1280, int max_height = 720, int max_fps = 30);
  // The session must outlive stop(). Progress uses the host clock, not sensor PTS.
  MediaStatus start_preview(MediaPermission permission, const char *device_id,
                            MediaSession &session, MediaSession::Id id,
                            int max_width = 1280, int max_height = 720, int max_fps = 30);
  // Only for devices advertising MJPEG. The borrowed JPEG expires on return.
  using JpegSink = void (*)(const CameraOutput &photo, void *user) noexcept;
  MediaStatus start_mjpeg(MediaPermission permission, const char *device_id,
                          JpegSink sink, void *user, int max_width = 1920,
                          int max_height = 1080, int max_fps = 30);
  void stop();
  MediaStatus status() const;
  VideoFrames *frames() const { return frames_.get(); }
  std::shared_ptr<VideoFrames> share_frames() const { return frames_; }
  int fps() const { return fps_; }

private:
  DeviceManager manager_ = DeviceManager::shared();
  DeviceManager::Lease lease_;
  MediaStatus open(MediaPermission permission, const char *device_id, int width, int height,
                   int fps, JpegSink sink, void *user,
                   MediaSession *session = nullptr, MediaSession::Id id = 0);
  MediaSession *session_ = nullptr;
  MediaSession::Id id_ = 0;
  JpegSink sink_ = nullptr;
  void *user_ = nullptr;
  capture_s *capture_ = nullptr;
  std::shared_ptr<VideoFrames> frames_;
  std::atomic<bool> received_{false};
  MediaStatus state_ = MediaStatus::Idle;
  VideoFormat format_ = VideoFormat::I420;
  int fps_ = 0;
};
} // namespace gUIkits::media
