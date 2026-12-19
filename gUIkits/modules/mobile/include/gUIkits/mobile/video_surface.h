#pragma once

#include <gUIkits/mobile/video_frames.h>

namespace gcanvas {
class Context;
class Image;
}

namespace gUIkits::mobile {

// Render-thread only. The context owns the image and must outlive this object.
// Reuse the surface for the lifetime of a fixed-size stream.
class VideoSurface {
public:
  explicit VideoSurface(gcanvas::Context &context) : context_(context) {}
  VideoSurface(const VideoSurface &) = delete;
  VideoSurface &operator=(const VideoSurface &) = delete;

  // Upload at most once before drawing in a frame, after the previous present.
  bool upload(VideoFrames &frames);
  // Fit inside the destination, rotate clockwise and optionally mirror in display space.
  bool draw(float x, float y, float width, float height, int degrees = 0, bool mirror = false);
  std::uint64_t timestamp_us() const { return timestamp_; }

private:
  gcanvas::Context &context_;
  gcanvas::Image *image_ = nullptr;
  std::uint64_t timestamp_ = 0;
};
} // namespace gUIkits::mobile
