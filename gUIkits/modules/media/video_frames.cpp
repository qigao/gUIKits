#include <gUIkits/media/video_frames.h>

#include <libyuv/convert_argb.h>
#include <cstring>
#include <stdexcept>

namespace gUIkits::media {
namespace {
bool fits(VideoPlane plane, int width, int rows) {
  return plane.data && plane.stride >= width && plane.bytes >= static_cast<size_t>(width) &&
         static_cast<size_t>(rows - 1) <= (plane.bytes - width) / plane.stride;
}

const libyuv::YuvConstants *matrix(VideoColor color) {
  switch (color) {
  case VideoColor::Bt601Limited: return &libyuv::kYvuI601Constants;
  case VideoColor::Bt601Full: return &libyuv::kYvuJPEGConstants;
  case VideoColor::Bt709Limited: return &libyuv::kYvuH709Constants;
  case VideoColor::Bt709Full: return &libyuv::kYvuF709Constants;
  }
  return nullptr;
}
} // namespace

bool VideoFrames::supported(int width, int height) {
  return width > 0 && height > 0 && width <= 3840 && height <= 3840 &&
         width * height <= 1920 * 1080 && !(width & 1) && !(height & 1);
}

VideoFrames::VideoFrames(int width, int height) : width_(width), height_(height) {
  if (!supported(width, height)) throw std::invalid_argument("Unsupported video extent");
  for (auto &frame : frames_) frame.rgba.resize(width * height * 4);
}

bool VideoFrames::publish_packed(VideoFormat format, VideoColor color, uint64_t timestamp,
                                 const uint8_t *data, size_t bytes) {
  const size_t pixels = width_ * height_;
  if (format == VideoFormat::RGBA || format == VideoFormat::BGRA)
    return bytes == pixels * 4 && publish(format, color, timestamp, {data, bytes, width_ * 4}, {});
  if (!data || bytes != pixels * 3 / 2) return false;
  const VideoPlane y{data, pixels, width_};
  const auto *uv = data + pixels;
  if (format == VideoFormat::NV12)
    return publish(format, color, timestamp, y, {uv, pixels / 2, width_});
  return publish(format, color, timestamp, y, {uv, pixels / 4, width_ / 2},
                 {uv + pixels / 4, pixels / 4, width_ / 2});
}

bool VideoFrames::publish(VideoFormat format, VideoColor color, uint64_t timestamp,
                          VideoPlane y, VideoPlane u, VideoPlane v) {
  if (format == VideoFormat::BGRA || format == VideoFormat::RGBA) {
    const int row = width_ * 4;
    if (!fits(y, row, height_)) return false;
    auto *dst = frames_[writing_].rgba.data();
    for (int i = 0; i < height_; ++i) {
      const auto *src = y.data + static_cast<size_t>(i) * y.stride;
      if (format == VideoFormat::RGBA) {
        std::memcpy(dst, src, row);
      } else {
        for (int j = 0; j < row; j += 4) {
          dst[j] = src[j + 2];
          dst[j + 1] = src[j + 1];
          dst[j + 2] = src[j];
          dst[j + 3] = src[j + 3];
        }
      }
      dst += row;
    }
    return commit(timestamp);
  }
  const auto *constants = matrix(color);
  if (!constants || !fits(y, width_, height_)) return false;
  auto &frame = frames_[writing_];
  // libyuv stores ARGB as BGRA bytes. Swap U/V and use the mirrored
  // coefficients to produce the RGBA byte order required by gCanvas.
  if (format == VideoFormat::I420) {
    if (!fits(u, width_ / 2, height_ / 2) || !fits(v, width_ / 2, height_ / 2)) return false;
    if (libyuv::I420ToARGBMatrix(y.data, y.stride, v.data, v.stride, u.data, u.stride,
          frame.rgba.data(), width_ * 4, constants, width_, height_)) return false;
  } else if (format == VideoFormat::NV12) {
    if (!fits(u, width_, height_ / 2)) return false;
    if (libyuv::NV21ToARGBMatrix(y.data, y.stride, u.data, u.stride, frame.rgba.data(),
          width_ * 4, constants, width_, height_)) return false;
  } else {
    return false;
  }
  return commit(timestamp);
}

bool VideoFrames::commit(uint64_t timestamp) {
  frames_[writing_].timestamp_us = timestamp;
  const unsigned old = middle_.exchange(writing_ | dirty, std::memory_order_acq_rel);
  if (old & dirty) dropped_.fetch_add(1, std::memory_order_relaxed);
  writing_ = old & ~dirty;
  return true;
}

const VideoFrames::Frame *VideoFrames::take() {
  if (!pending()) return nullptr;
  reading_ = middle_.exchange(reading_, std::memory_order_acq_rel) & ~dirty;
  return &frames_[reading_];
}
} // namespace gUIkits::media
