#pragma once

#include "android_backdrop.h"
#include "android_presentation.h"

namespace gUIkits::mobile {

// Install on a Box attached to an externally presented Android window.
// Release GL objects before suspending the surface. The next styled frame
// lazily rebuilds them after a resize or resume.
class AndroidStyleBackdrop final : public BackdropCompositor {
public:
  explicit AndroidStyleBackdrop(AndroidPresentation &presentation) : presentation_(presentation) {}

  bool compose_frame(const BackdropPlan &plan, const RenderCommandList &scene,
                     const RenderCommandList &foreground) override {
    if (!layer_.prepare(presentation_.framebuffer_width(), presentation_.framebuffer_height(),
                        plan))
      return false;
    presentation_.draw_scene(scene);
    if (layer_.compose([&] { presentation_.draw_overlay(foreground.commands()); }))
      return true;
    presentation_.finish_pass();
    return false;
  }

  void release_scene() override { layer_.release_scene(); }
  void shutdown() { layer_.shutdown(); }

private:
  AndroidPresentation &presentation_;
  AndroidBackdrop layer_;
};

} // namespace gUIkits::mobile
