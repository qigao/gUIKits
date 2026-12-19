#pragma once

#include <gUIkits/mobile/camera_output.h>
#include <GLES3/gl3.h>
#include <gUIkits/mobile/bayer16.h>

namespace gUIkits::mobile::detail {
// Internal GLES renderer. Requires a dedicated current context for its lifetime.
class HdrRenderer {
public:
  HdrRenderer() = default;
  HdrRenderer(const HdrRenderer &) = delete;
  HdrRenderer &operator=(const HdrRenderer &) = delete;
  ~HdrRenderer();
  bool init(bool raw = false);
  bool upload(const RawPreview &source);
  bool draw_raw(const RawAdjustments &edits, int width, int height,
                int clockwise, bool mirror, bool sdr);
  bool draw(const CameraOutput &frame, int width, int height,
            int clockwise, bool mirror, bool sdr);
private:
  bool finish(int width, int height, int turn, bool mirror, bool sdr);
  bool raw_ = false;
  GLint adjustments_ = -1;
  GLuint program_ = 0, textures_[2]{};
  GLint turn_ = -1, mirror_ = -1, pq_ = -1, map_ = -1;
  int width_ = 0, height_ = 0;
  std::vector<std::uint8_t> staging_;
};
} // namespace gUIkits::mobile::detail
