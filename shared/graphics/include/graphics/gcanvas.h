/* Internal gCanvas engine shared by OpenGL and Vulkan validation hosts. */
#pragma once

#include <graphics/renderer.h>

#include <gcanvas/backends/opengl.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>

namespace gcanvas {
class Context;
}

namespace stun::graphics::gcanvas {

/**
 * Adapts a borrowed gCanvas context to the immediate renderer contract.
 * The context, its presentation host, and all resources it owns must outlive the renderer.
 * end_frame() submits drawing; the host remains responsible for present_frame().
 * Outer and inset shadows cover primitives, arbitrary paths, text, images, and SVG, including
 * signed spread and affine path routing. Sampled work is bounded by the gCanvas resource limits.
 */
std::unique_ptr<Renderer> create_renderer(::gcanvas::Context& context);

// Update a named RGBA image outside a frame on the renderer's owner thread.
// The dimensions and name are fixed after its first upload. Pixels are copied.
void update_rgba_image(Renderer& renderer, const std::string& name, int width, int height,
                       const std::uint8_t* pixels, std::size_t bytes);

/**
 * Owns a gCanvas context that draws into the caller's current OpenGL framebuffer.
 * The caller owns context activation and buffer swapping. proc_loader_user_data must
 * remain valid until the renderer is destroyed.
 */
std::unique_ptr<Renderer> create_external_opengl_renderer(
    ::gcanvas::opengl::ProcLoader proc_loader, void* proc_loader_user_data = nullptr);

} // namespace stun::graphics::gcanvas
