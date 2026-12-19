#pragma once

#include <gUIkits/mobile/camera_output.h>
#include <memory>
#include <gUIkits/mobile/bayer16.h>

struct ANativeWindow;

namespace gUIkits::mobile {

// Dedicated SurfaceView, one EGL owner thread. Select a new surface when
// the display, input profile or user HDR preference changes.
class AndroidHdrSurface {
public:
  enum class Output { Sdr, Hlg, Pq };
  // Allow HDR only if the current display advertises this specific profile.
  // Failed 10-bit EGL negotiation automatically selects the SDR shader.
  static std::unique_ptr<AndroidHdrSurface> create(ANativeWindow *window,
      CameraEncoding input, bool allow_hdr);
  // Upload once per surface. The input may be released after creation.
  static std::unique_ptr<AndroidHdrSurface> create_raw(ANativeWindow *window,
      const RawPreview &source, bool allow_hlg);
  bool present_raw(const RawAdjustments &edits, int clockwise = 0, bool mirror = false);
  ~AndroidHdrSurface();
  Output output() const;
  bool present(const CameraOutput &frame, int clockwise = 0, bool mirror = false);

private:
  static std::unique_ptr<AndroidHdrSurface> open(ANativeWindow *window, bool pq, bool allow_hdr,
                                                  const RawPreview *raw);
  AndroidHdrSurface();
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace gUIkits::mobile
