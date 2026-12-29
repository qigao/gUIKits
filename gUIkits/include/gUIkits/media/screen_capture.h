#pragma once

#include <gUIkits/media/device_manager.h>
#include <gUIkits/media/media.h>
#include <gUIkits/media/video_frames.h>

#ifdef __ANDROID__
#include <jni.h>
#endif

struct capture_s;

namespace gUIkits::media {

struct ScreenOptions {
  int monitor = 0;
  int fps = 30;
  // Android VirtualDisplay size. Other hosts provide the native dimensions.
  int width = 1280, height = 720;
};

struct ScreenFrame {
  int width, height;
  VideoFormat format;
  const std::uint8_t *data;
  std::size_t bytes;
  std::uint64_t timestamp_us;

  bool publish(VideoFrames &frames, VideoColor color = VideoColor::Bt601Limited) const {
    return frames.width() == width && frames.height() == height &&
           frames.publish_packed(format, color, timestamp_us, data, bytes);
  }
};

class ScreenCapture {
public:
  // Frame data expires when this callback returns. No lifecycle calls here.
  using Sink = void (*)(const ScreenFrame &, void *) noexcept;
  ScreenCapture() = default;
  explicit ScreenCapture(const DeviceManager &manager) : manager_(manager) {}
  ~ScreenCapture() { stop(); }
  ScreenCapture(const ScreenCapture &) = delete;
  ScreenCapture &operator=(const ScreenCapture &) = delete;

  MediaStatus start(MediaPermission permission, Sink sink, void *context,
                    ScreenOptions options = {});
#ifdef __ANDROID__
  // JNI local reference for the host's MediaProjection VirtualDisplay.
  // Detach the display before stop(). Stop on attachment failure or revocation.
  jobject android_surface(JNIEnv *env) const;
#endif
  MediaStatus status() const;
  void stop();

private:
  DeviceManager manager_ = DeviceManager::shared();
  DeviceManager::Lease lease_;
  capture_s *capture_ = nullptr;
  Sink sink_ = nullptr;
  void *context_ = nullptr;
  std::atomic<bool> received_{false};
  MediaStatus state_ = MediaStatus::Idle;
};

} // namespace gUIkits::media
