#pragma once

#include <gUIkits/mobile/video_frames.h>
#include <algorithm>
#include <cmath>

namespace gUIkits::mobile {

struct RawAdjustments {
  float ev = 0, warmth = 0, highlights = 0, shadows = 0;

  bool valid() const {
    return std::abs(ev) <= 3 && std::abs(warmth) <= 1 &&
           std::abs(highlights) <= 1 && std::abs(shadows) <= 1;
  }
};

namespace detail {
// Identical SDR transfer and edit order for preview and full-resolution output.
struct RawTone {
  const float *gains, *matrix;
  RawAdjustments edits;
  float exposure = std::exp2(edits.ev), warmth = std::exp2(edits.warmth);

  void apply(float (&channels)[3]) const {
    float balanced[3], clipped[3], sum = 0, weight = 0;
    for (int c = 0; c < 3; ++c) {
      const float sensor = channels[c];
      balanced[c] = sensor * gains[c];
      clipped[c] = std::clamp((sensor - 0.98f) * 50.f, 0.f, 1.f);
      sum += balanced[c] * (1 - clipped[c]);
      weight += 1 - clipped[c];
    }
    if (weight > 0.001f && edits.highlights < 0) {
      for (int c = 0; c < 3; ++c)
        balanced[c] += -edits.highlights * clipped[c] * std::max(0.f, sum / weight - balanced[c]);
    }
    balanced[0] *= warmth;
    balanced[2] /= warmth;
    float linear[3];
    for (int c = 0; c < 3; ++c)
      linear[c] = exposure * std::max(0.f, matrix[c] * balanced[0] +
          matrix[c + 3] * balanced[1] + matrix[c + 6] * balanced[2]);
    const float y = 0.2126f * linear[0] + 0.7152f * linear[1] + 0.0722f * linear[2];
    const float gain = std::exp2(1.5f * (edits.shadows / (1 + 16 * y) +
                                      edits.highlights * y / (y + 0.5f)));
    for (int c = 0; c < 3; ++c) {
      float x = linear[c] * gain;
      if (x > 0.65f) x = 1.f - 0.1225f / (x - 0.30f);
      float srgb = x <= 0.0031308f ? 12.92f * x : 1.055f * std::pow(x, 1.f/2.4f) - 0.055f;
      channels[c] = std::clamp(srgb, 0.f, 1.f);
    }
  }
};
} // namespace detail

// A bounded RGB16 thumbnail with sensor-linear values before white
// balance. Repeat edits from this view, never from a clipped SDR result.
struct RawPreview {
  const std::uint8_t *rgb;
  std::size_t bytes;
  int width, height;
  float gains[3]; // as-shot RGB gains
  // Column-major, white-balanced sensor RGB to linear sRGB.
  float matrix[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};

  bool valid() const {
    if (!rgb || width < 1 || height < 1 || width > 1024 || height > 1024 ||
        bytes < static_cast<std::size_t>(width) * height * 6) return false;
    for (float gain : gains) if (!(gain > 0 && gain <= 64)) return false;
    for (float m : matrix) if (!(std::abs(m) <= 64)) return false;
    return true;
  }

  static std::uint8_t encode(float value) {
    return static_cast<std::uint8_t>(255 * std::sqrt(std::clamp(value, 0.f, 1.f)) + 0.5f);
  }

  bool render(std::uint8_t *rgba, std::size_t capacity, float ev, float warmth) const {
    return render(rgba, capacity, {ev, warmth});
  }

  // CPU fallback for SDR previews. A soft shoulder protects highlights.
  bool render(std::uint8_t *rgba, std::size_t capacity, RawAdjustments edits) const {
    if (!valid() || !rgba || !edits.valid()) return false;
    const auto pixels = static_cast<std::size_t>(width) * height;
    if (capacity < pixels * 4) return false;
    const detail::RawTone tone{gains, matrix, edits};
    const auto *src = rgb;
    for (std::size_t i = 0; i < pixels; ++i) {
      float rgb01[3];
      for (auto &v : rgb01) {
        v = (src[0] | (src[1] << 8)) / 65535.f;
        src += 2;
      }
      tone.apply(rgb01);
      for (float v : rgb01) *rgba++ = static_cast<std::uint8_t>(255 * v + 0.5f);
      *rgba++ = 255;
    }
    return true;
  }
};

// Borrowed little-endian RAW_SENSOR samples. Each 2x2 tile has red at
// red_site, blue diagonally opposite, and two green sites. Black levels
// follow tile order. The sensor white level is independent of word size.
struct Bayer16 {
  VideoPlane plane;
  int width, height;
  int red_site;
  int white;
  int black[4];
  float gains[3];

  bool valid() const {
    if (!plane.data || width < 2 || height < 2 || width > 16384 || height > 16384 ||
        ((width | height | plane.stride) & 1) || plane.stride < width * 2 ||
        plane.bytes < static_cast<std::size_t>(width * 2) ||
        static_cast<std::size_t>(height - 1) > (plane.bytes - width * 2) / plane.stride ||
        red_site < 0 || red_site > 3 || white < 1 || white > 65535) return false;
    for (int level : black) if (level < 0 || level >= white) return false;
    for (float gain : gains) if (!(gain > 0 && gain <= 64)) return false;
    return true;
  }

  // Bilinear demosaicing in sensor space. Rows are addressed in the rotated
  // output, with each 16-bit sRGB channel in network byte order for PNG.
  // The caller can stream arbitrary row batches without allocating a frame.
  bool develop_rows(std::uint8_t *dst, std::size_t capacity, int first, int rows,
                    int clockwise, const float (&matrix)[9], RawAdjustments edits) const {
    if (!valid() || !dst || !edits.valid() || clockwise % 90) return false;
    for (float m : matrix) if (!(std::abs(m) <= 64)) return false;
    const int turn = (clockwise / 90 % 4 + 4) % 4;
    const int w = turn & 1 ? height : width, h = turn & 1 ? width : height;
    if (first < 0 || rows < 1 || first > h - rows ||
        capacity < static_cast<std::size_t>(w) * rows * 6) return false;
    const detail::RawTone tone{gains, matrix, edits};
    float scale[4];
    for (int i = 0; i < 4; ++i) scale[i] = 1.f / (white - black[i]);
    const auto read = [&](int x, int y) {
      // Reflect across the edge to preserve Bayer parity even on a 2x2 input.
      if (x < 0) x = 1;
      if (y < 0) y = 1;
      if (x >= width) x = width - 2;
      if (y >= height) y = height - 2;
      const int site = (y & 1) * 2 + (x & 1);
      const auto *p = plane.data + static_cast<std::size_t>(y) * plane.stride + x * 2;
      return std::clamp(((p[0] | (p[1] << 8)) - black[site]) * scale[site], 0.f, 1.f);
    };
    for (int row = first; row < first + rows; ++row) {
      for (int col = 0; col < w; ++col) {
        int x = col, y = row;
        if (turn == 1) { x = row; y = height - 1 - col; }
        if (turn == 2) { x = width - 1 - col; y = height - 1 - row; }
        if (turn == 3) { x = width - 1 - row; y = col; }
        const int site = ((y & 1) * 2 + (x & 1)) ^ red_site;
        const float horizontal = (read(x-1, y) + read(x+1, y)) * 0.5f;
        const float vertical = (read(x, y-1) + read(x, y+1)) * 0.5f;
        float rgb[3];
        if (site == 0 || site == 3) {
          int own = site == 0 ? 0 : 2;
          rgb[own] = read(x, y);
          rgb[1] = (horizontal + vertical) * 0.5f;
          rgb[2 - own] = (read(x-1, y-1) + read(x+1, y-1) +
                          read(x-1, y+1) + read(x+1, y+1)) * 0.25f;
        } else {
          rgb[0] = site == 1 ? horizontal : vertical;
          rgb[1] = read(x, y);
          rgb[2] = site == 1 ? vertical : horizontal;
        }
        tone.apply(rgb);
        for (float channel : rgb) {
          const auto value = static_cast<std::uint16_t>(65535 * channel + 0.5f);
          *dst++ = static_cast<std::uint8_t>(value >> 8);
          *dst++ = static_cast<std::uint8_t>(value);
        }
      }
    }
    return true;
  }

  // Quick SDR contact preview only. Average each region in sensor space.
  // No changes to the original mosaic, no camera-specific color grading.
  bool preview(std::uint8_t *rgba, std::size_t capacity, int step) const {
    if (!rgba) return false;
    return sample(capacity / 4, step, [&](float r, float g, float b) {
      *rgba++ = RawPreview::encode(r * gains[0]);
      *rgba++ = RawPreview::encode(g * gains[1]);
      *rgba++ = RawPreview::encode(b * gains[2]);
      *rgba++ = 255;
    });
  }

  // Little-endian RGB16, no exposure or white balance baked in.
  bool linear_preview(std::uint8_t *rgb, std::size_t capacity, int step) const {
    if (!rgb || step <= 0 || width / step > 1024 || height / step > 1024) return false;
    return sample(capacity / 6, step, [&](float r, float g, float b) {
      for (float channel : {r, g, b}) {
        const auto value = static_cast<std::uint16_t>(65535 * std::clamp(channel, 0.f, 1.f) + 0.5f);
        *rgb++ = static_cast<std::uint8_t>(value);
        *rgb++ = static_cast<std::uint8_t>(value >> 8);
      }
    });
  }

private:
  template <typename Sink>
  bool sample(std::size_t pixels, int step, Sink emit) const {
    if (!valid() || step < 2 || (step & 1) || step > std::min(width, height) ||
        pixels < static_cast<std::size_t>(width / step) * (height / step)) return false;
    const float cells = static_cast<float>((step / 2) * (step / 2));
    for (int y = 0; y <= height - step; y += step) {
      for (int x = 0; x <= width - step; x += step) {
        std::uint64_t sum[4]{};
        for (int j = 0; j < step; ++j) {
          const auto *row = plane.data + static_cast<std::size_t>(y + j) * plane.stride + x * 2;
          for (int i = 0; i < step; ++i, row += 2)
            sum[(j & 1) * 2 + (i & 1)] += row[0] | (row[1] << 8);
        }
        const auto level = [&](int site) {
          return (sum[site] / cells - black[site]) / (white - black[site]);
        };
        emit(level(red_site), (level(red_site ^ 1) + level(red_site ^ 2)) * 0.5f,
             level(red_site ^ 3));
      }
    }
    return true;
  }
};
} // namespace gUIkits::mobile
