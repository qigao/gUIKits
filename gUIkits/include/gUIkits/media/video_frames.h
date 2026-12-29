#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace gUIkits::media {

enum class VideoFormat { I420, NV12, BGRA, RGBA };
enum class VideoColor { Bt601Limited, Bt601Full, Bt709Limited, Bt709Full };

struct VideoPlane {
  const std::uint8_t *data = nullptr;
  std::size_t bytes = 0;
  int stride = 0;
};

// Fixed extent. One camera or decoder producer, one render consumer.
// Producer input is borrowed only for publish(). No GPU work on this path.
class VideoFrames {
public:
  struct Frame {
    std::vector<std::uint8_t> rgba;
    std::uint64_t timestamp_us = 0;
  };

  VideoFrames(int width, int height);
  VideoFrames(const VideoFrames &) = delete;
  VideoFrames &operator=(const VideoFrames &) = delete;
  static bool supported(int width, int height);
  int width() const { return width_; }
  int height() const { return height_; }

  bool publish(VideoFormat format, VideoColor color, std::uint64_t timestamp_us,
               VideoPlane y, VideoPlane u_or_uv, VideoPlane v = {});
  bool publish_packed(VideoFormat format, VideoColor color, std::uint64_t timestamp_us,
                      const std::uint8_t *data, std::size_t bytes);

  // The returned slot remains exclusively readable until the next take().
  const Frame *take();
  bool pending() const { return (middle_.load(std::memory_order_acquire) & dirty) != 0; }
  std::uint32_t dropped() const { return dropped_.load(std::memory_order_relaxed); }

private:
  bool commit(std::uint64_t timestamp);
  static constexpr unsigned dirty = 4;
  const int width_, height_;
  std::array<Frame, 3> frames_;
  unsigned writing_ = 0, reading_ = 1;
  std::atomic<unsigned> middle_{2};
  std::atomic<std::uint32_t> dropped_{0};
};
} // namespace gUIkits::media
