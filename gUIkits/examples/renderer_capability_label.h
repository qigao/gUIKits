#ifndef GUIKITS_EXAMPLES_RENDERER_CAPABILITY_LABEL_H
#define GUIKITS_EXAMPLES_RENDERER_CAPABILITY_LABEL_H

#include <graphics/renderer.h>
#include <string>

namespace guikits_examples {

inline const char* on_off(bool value) {
    return value ? "on" : "off";
}

inline std::string renderer_capability_label(const gUIkits::graphics::RendererCapabilities& caps) {
    const bool effects = caps.shadow || caps.blur;
    const bool transforms = caps.rotation || caps.scaling;
    return std::string("IMG:") + on_off(caps.raster_images) +
           " SVG:" + on_off(caps.svg_images) +
           " FX:" + on_off(effects) +
           " XFORM:" + on_off(transforms);
}

} // namespace guikits_examples

#endif // GUIKITS_EXAMPLES_RENDERER_CAPABILITY_LABEL_H
