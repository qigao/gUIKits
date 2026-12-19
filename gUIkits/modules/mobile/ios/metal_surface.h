#pragma once

#if defined(GUIKITS_NATIVE_METAL)
#include <gcanvas/backends/metal.hpp>
#else
#include <gcanvas/backends/vulkan.hpp>
#endif

namespace gUIkits::mobile {

// The UIKit view owns the CAMetalLayer for at least as long as the gCanvas context.
#if !defined(GUIKITS_NATIVE_METAL)
gcanvas::vulkan::Host metal_surface_host(void *metal_layer);
#endif

inline std::unique_ptr<gcanvas::Context> create_ios_context(void *layer,
                                                            gcanvas::CanvasMetrics metrics) {
#if defined(GUIKITS_NATIVE_METAL)
  return gcanvas::metal::create_context({metrics, {}, layer, true});
#else
  gcanvas::vulkan::CreateInfo config;
  config.host = metal_surface_host(layer);
  config.metrics = metrics;
  return gcanvas::vulkan::create_context(config);
#endif
}

} // namespace gUIkits::mobile
