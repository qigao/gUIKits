#define VK_USE_PLATFORM_METAL_EXT
#include "metal_surface.h"

#include <cstring>

namespace gUIkits::mobile {
namespace {

const char *const *surface_extensions(void *, std::uint32_t *count) {
  static constexpr const char *names[] = {VK_KHR_SURFACE_EXTENSION_NAME,
                                          VK_EXT_METAL_SURFACE_EXTENSION_NAME};
  *count = sizeof(names) / sizeof(names[0]);
  return names;
}

int create_surface(void *layer, std::uintptr_t instance_handle, std::uint64_t *surface_handle) {
  *surface_handle = 0;
  const auto instance = reinterpret_cast<VkInstance>(instance_handle);
  const auto create = reinterpret_cast<PFN_vkCreateMetalSurfaceEXT>(
      vkGetInstanceProcAddr(instance, "vkCreateMetalSurfaceEXT"));
  if (!create) return VK_ERROR_EXTENSION_NOT_PRESENT;

  VkMetalSurfaceCreateInfoEXT info{};
  info.sType = VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT;
  info.pLayer = static_cast<const CAMetalLayer *>(layer);
  VkSurfaceKHR surface = VK_NULL_HANDLE;
  const VkResult result = create(instance, &info, nullptr, &surface);
  if (result == VK_SUCCESS) {
    static_assert(sizeof(surface) <= sizeof(*surface_handle));
    std::memcpy(surface_handle, &surface, sizeof(surface));
  }
  return result;
}

} // namespace

gcanvas::vulkan::Host metal_surface_host(void *metal_layer) {
  return {metal_layer, surface_extensions, create_surface};
}

} // namespace gUIkits::mobile
