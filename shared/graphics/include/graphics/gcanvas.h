#pragma once

#include <graphics/renderer.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace gcanvas {
class Context;
}

namespace gUIkits::graphics::gcanvas {

/**
 * Adapts a borrowed gCanvas context to the immediate renderer contract.
 * The context, its presentation host, and all resources it owns must outlive the renderer.
 * end_frame() submits drawing; the host remains responsible for present_frame().
 * Outer and inset shadows cover primitives, arbitrary paths, text, images, and SVG, including
 * signed spread and affine path routing. Sampled work is bounded by the gCanvas resource limits.
 */
std::unique_ptr<Renderer> create_renderer(::gcanvas::Context& context);

// Register a bundled font outside a frame. The context copies the bytes before returning.
bool register_font_data(Renderer& renderer, const std::string& family,
                        const unsigned char* data, std::size_t size);

// Sample nine regions of a cached RGBA image, row major, on its owner thread
// outside a frame. File sources are decoded on first use. Reads retained CPU
// pixels only, never the window surface. Colors are weighted by source alpha.
std::array<Color, 9> image_palette(Renderer& renderer, const std::string& source);

// Update a named RGBA image outside a frame on the renderer's owner thread.
// The dimensions and name are fixed after its first upload. Pixels are copied.
void update_rgba_image(Renderer& renderer, const std::string& name, int width, int height,
                       const std::uint8_t* pixels, std::size_t bytes);

} // namespace gUIkits::graphics::gcanvas
