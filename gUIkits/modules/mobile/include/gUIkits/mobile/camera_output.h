#pragma once

#include <gUIkits/mobile/video_frames.h>
#include <cstring>

namespace gUIkits::mobile {

// A borrowed still or video sample. Never send HDR through the RGBA8 preview.
enum class CameraEncoding { Jpeg, P010Hlg, P010Pq, Dng };

struct CameraOutput {
  CameraEncoding encoding;
  int width, height;
  std::uint64_t timestamp_us;
  // JPEG and DNG use first only. P010 uses Y and interleaved UV, little-endian,
  // high ten bits per sample. HDR presenters expect BT.2020 video range.
  // Split Android Cb/Cr views have pixel stride 4.
  VideoPlane first, uv{}, cr{};

  bool is_hdr_video() const {
    return encoding == CameraEncoding::P010Hlg || encoding == CameraEncoding::P010Pq;
  }

  // Envelope checks only. Decode untrusted input with a bounded decoder.
  std::size_t packed_size() const {
    if (width <= 0 || height <= 0 || width > 16384 || height > 16384 || !first.data) return 0;
    if (encoding == CameraEncoding::Jpeg) {
      const auto n = first.bytes;
      return n >= 4 && n <= 128 * 1024 * 1024 && first.data[0] == 0xff &&
             first.data[1] == 0xd8 && first.data[n - 2] == 0xff && first.data[n - 1] == 0xd9
          ? n : 0;
    }
    if (encoding == CameraEncoding::Dng) return dng_size(first);
    if (!is_hdr_video() ||
        ((width | height) & 1) || width * height > 4096 * 2160) return 0;
    const auto fits = [](VideoPlane p, int rows, int bytes) {
      return p.data && p.stride >= bytes && !(p.stride & 1) &&
             p.bytes >= static_cast<std::size_t>(bytes) &&
             static_cast<std::size_t>(rows - 1) <= (p.bytes - bytes) / p.stride;
    };
    if (!fits(first, height, width * 2) ||
        !fits(uv, height / 2, width * 2 - (cr.data ? 2 : 0)) ||
        (cr.data && !fits(cr, height / 2, width * 2 - 2))) return 0;
    return static_cast<std::size_t>(width) * height * 3;
  }

  // Caller owns the destination. Never read row padding or round to 8 bits.
  bool copy_to(std::uint8_t *dst, std::size_t capacity) const {
    const auto size = packed_size();
    if (!dst || !size || size > capacity) return false;
    if (encoding == CameraEncoding::Jpeg || encoding == CameraEncoding::Dng) {
      std::memcpy(dst, first.data, size);
      return true;
    }
    for (std::size_t row = 0; row < static_cast<std::size_t>(height); ++row) {
      std::memcpy(dst, first.data + row * first.stride, width * 2);
      dst += width * 2;
    }
    for (std::size_t row = 0; row < static_cast<std::size_t>(height / 2); ++row) {
      const auto *u = uv.data + row * uv.stride;
      if (cr.data) {
        const auto *v = cr.data + row * cr.stride;
        for (int x = 0; x < width * 2; x += 4) {
          std::memcpy(dst + x, u + x, 2);
          std::memcpy(dst + x + 2, v + x, 2);
        }
      } else {
        std::memcpy(dst, u, width * 2);
      }
      dst += width * 2;
    }
    return true;
  }

private:
  // Classic TIFF with the mandatory DNGVersion tag in IFD0. Do not follow
  // subdirectories or image offsets. Sensor dimensions come from the host.
  static std::size_t dng_size(VideoPlane file) {
    const auto n = file.bytes;
    const auto *p = file.data;
    if (n < 26 || n > 128 * 1024 * 1024 || p[0] != p[1] ||
        (p[0] != 'I' && p[0] != 'M')) return 0;
    const bool le = p[0] == 'I';
    const auto word = [le](const std::uint8_t *v) -> std::uint32_t {
      return le ? v[0] | (v[1] << 8) : v[1] | (v[0] << 8);
    };
    const auto number = [&](const std::uint8_t *v) {
      return le ? word(v) | (word(v + 2) << 16) : word(v + 2) | (word(v) << 16);
    };
    const auto offset = number(p + 4);
    if (word(p + 2) != 42 || offset < 8 || offset > n - 6) return 0;
    const auto count = word(p + offset);
    if (count > (n - offset - 6) / 12) return 0;
    const auto *entry = p + offset + 2;
    for (std::uint32_t i = 0; i < count; ++i, entry += 12) {
      if (word(entry) == 0xc612)
        return word(entry + 2) == 1 && number(entry + 4) == 4 && entry[8] == 1 ? n : 0;
    }
    return 0;
  }
};
} // namespace gUIkits::mobile
