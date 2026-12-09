#pragma once

#include <gcanvas/backends/vulkan.hpp>

namespace telemoji {

// The UIKit view owns the CAMetalLayer for at least as long as the gCanvas context.
gcanvas::vulkan::Host metal_surface_host(void *metal_layer);

} // namespace telemoji
