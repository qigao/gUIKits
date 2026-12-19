/*
 * Image Node Implementation
 */

#include <gUIkits/tree/image.h>
#include <graphics/renderer.h>

namespace gUIkits::tree {

Bounds Image::compute_bounds() const {
    return Bounds{0, 0, width_, height_};
}

void Image::render(Renderer& renderer) {
    if (!visible() || src_.empty()) return;

    renderer.save();

    apply_render_transform(renderer);
    
    renderer.set_global_alpha(opacity());

    if (has_shadow()) renderer.set_shadow(shadow());
    if (has_blur()) renderer.set_blur(blur());

    renderer.draw_image(src_, 0, 0, width_, height_);

    if (has_shadow()) renderer.clear_shadow();
    if (has_blur()) renderer.clear_blur();

    renderer.restore();
}

} // namespace gUIkits::tree
