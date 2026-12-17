#pragma once

#include <gcanvas/backends/vulkan.hpp>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <cstring>
#include <memory>

namespace guikits_examples {

inline std::unique_ptr<gcanvas::Context> create_vulkan_canvas(GLFWwindow* window) {
    gcanvas::vulkan::CreateInfo info{};
    glfwGetFramebufferSize(window, &info.metrics.width, &info.metrics.height);
    info.host.user_data = window;
    info.host.required_instance_extensions = [](void*, std::uint32_t* count) -> const char* const* {
        return glfwGetRequiredInstanceExtensions(count);
    };
    info.host.create_surface = [](void* data, std::uintptr_t instance, std::uint64_t* surface) {
        VkSurfaceKHR handle = VK_NULL_HANDLE;
        auto result = glfwCreateWindowSurface(reinterpret_cast<VkInstance>(instance),
                                              static_cast<GLFWwindow*>(data), nullptr, &handle);
        static_assert(sizeof(handle) <= sizeof(*surface));
        *surface = 0;
        std::memcpy(surface, &handle, sizeof(handle));
        return static_cast<int>(result);
    };
    return gcanvas::vulkan::create_context(info);
}

inline void resize_vulkan_canvas(gcanvas::Context& canvas, int width, int height) {
    if (width <= 0 || height <= 0) return;
    canvas.set_metrics({width, height});
    canvas.resize_context(width, height);
}

} // namespace guikits_examples
