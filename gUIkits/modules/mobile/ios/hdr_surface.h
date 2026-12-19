#pragma once

#import <QuartzCore/CAMetalLayer.h>
#include <gUIkits/mobile/camera_output.h>
#include <memory>
#include <gUIkits/mobile/bayer16.h>

namespace gUIkits::mobile::ios {

// Configure a dedicated layer on main. Present on one serial queue with
// a current screen headroom snapshot from the host.
class MetalHdrSurface {
public:
  static std::unique_ptr<MetalHdrSurface> create(CAMetalLayer *layer, bool allow_edr);
  ~MetalHdrSurface();
  bool edr_enabled() const;
  // Serial render owner. Upload makes its own copy of the RGB16 view.
  // Release the retained thumbnail when leaving the private photo screen.
  bool upload_raw(const RawPreview &source);
  bool present_raw(const RawAdjustments &edits, float headroom,
                   int clockwise = 0, bool mirror = false);
  void clear_raw();
  bool present(const CameraOutput &frame, float headroom,
               int clockwise = 0, bool mirror = false);

private:
  bool submit(const CameraOutput *frame, const RawAdjustments &edits, float headroom,
              int clockwise, bool mirror);
  MetalHdrSurface();
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace gUIkits::mobile::ios
