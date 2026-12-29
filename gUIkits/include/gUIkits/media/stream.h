#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>

namespace gUIkits::media {

// A render-thread view. The owner keeps the bytes stable through present().
struct RgbaView {
  int width, height;
  const std::uint8_t *data;
  std::size_t bytes;

  bool valid() const {
    return data && width > 0 && height > 0 &&
           static_cast<std::size_t>(width) <= SIZE_MAX / 4 / height &&
           bytes == static_cast<std::size_t>(width) * height * 4;
  }
};

class VideoSink {
public:
  using Upload = std::function<void(const std::string &, int, int, const std::uint8_t *, std::size_t)>;
  explicit VideoSink(Upload upload) : upload_(std::move(upload)) {}

  // The upload consumes the borrowed bytes synchronously. It may throw.
  bool present(const std::string &source, RgbaView frame) const {
    if (!upload_ || source.empty() || !frame.valid()) return false;
    upload_(source, frame.width, frame.height, frame.data, frame.bytes);
    return true;
  }

private:
  Upload upload_;
};

} // namespace gUIkits::media
