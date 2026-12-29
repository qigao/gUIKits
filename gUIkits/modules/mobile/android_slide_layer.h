#pragma once

#include "android_composite_state.h"
#include <gUIkits/render_command.h>
#include <android/log.h>
#include <cmath>
#include <cstdint>

namespace gUIkits::mobile {

// Cache one opaque page on a GLES3 window. Composite cached pages from
// front to back under live content drawn over transparent black. The caller
// releases the objects before suspension of the owning EGL context.
class AndroidSlideLayer : private AndroidCompositeTarget {
public:
  AndroidSlideLayer() = default;
  AndroidSlideLayer(const AndroidSlideLayer&) = delete;
  AndroidSlideLayer& operator=(const AndroidSlideLayer&) = delete;

  // Record only on a cache miss. An intermediate pass does not swap.
  template<class Paint>
  bool request(int width, int height, float progress, bool background,
               const RenderCommandList &commands, bool fresh, Paint paint) {
    if (width <= 0 || height <= 0 || std::int64_t(width) * height > 4 * 1024 * 1024 ||
        !(progress >= 0 && progress <= 1)) return false;
    // Only re-hash a new recording or a page that changed size or role.
    const bool resized = width != width_ || height != height_;
    if (fresh || resized || background != background_) {
      const auto key = commands.signature();
      if (resized || background != background_ || key != signature_) reset();
      signature_ = key;
      width_ = width;
      height_ = height;
    }
    background_ = background;
    requested_ = true;
    if (unavailable_) return false;
    if (!frame_) {
      {
        State saved;
        if (!allocate()) {
          unavailable_ = true;
          return false;
        }
      }
      paint();
      State saved;
      resolve();
    }
    x_ = background ? 0 : static_cast<int>(std::lround(progress * width));
    shade_ = background ? .16f * (1 - progress) : 0;
    return true;
  }

  bool resident() const { return frame_ && !unavailable_; }
  bool requested() const { return requested_; }

  // Both snapshots are opaque. Use the exact pixel offset used by the
  // foreground shader, including on reversals and fractional-density screens.
  void finish_over(AndroidSlideLayer &backdrop, bool retain = false) {
    if (!requested_ || !resident() || background_ || !backdrop.requested_ ||
        !backdrop.resident() || !backdrop.background_ ||
        width_ != backdrop.width_ || height_ != backdrop.height_) {
      finish(retain);
      backdrop.finish(retain);
      return;
    }
    requested_ = backdrop.requested_ = false;
    State saved;
    begin_composite();
    draw_until(width_);
    backdrop.draw_until(x_);
  }

  void finish(bool retain = false) {
    if (!requested_) {
      if (!retain || unavailable_) reset();
      return;
    }
    requested_ = false;
    if (unavailable_ || x_ >= width_) return;
    State saved;
    begin_composite();
    draw_until(width_);
  }

  void reset() {
    release_frame();
    if (copies_)
      __android_log_print(ANDROID_LOG_DEBUG, "gUIkitsFrames",
                          "%s copies=%d hits=%d bytes=%d", background_ ? "backdrop" : "slide",
                          copies_, hits_, width_ * height_ * 4);
    width_ = hits_ = copies_ = 0;
    unavailable_ = requested_ = background_ = false;
    shade_ = 0;
  }

  void shutdown() {
    reset();
    release_program();
  }

private:
  static void begin_composite() {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE_MINUS_DST_ALPHA, GL_ONE);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_SCISSOR_TEST);
  }

  void draw_until(int right) {
    if (right <= x_) return;
    glScissor(x_, 0, right - x_, height_);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glBindVertexArray(vao_);
    glUseProgram(program_);
    glUniform1i(shift_, x_);
    glUniform1f(tint_, shade_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++hits_;
  }

  void resolve() {
    resolve_window();
    ++copies_;
  }

  using State = AndroidCompositeState;

  bool allocate() {
    constexpr auto fragment = R"(#version 300 es
precision highp float;
uniform highp sampler2D image;
uniform highp int shift;
uniform float shade;
out vec4 color;
void main() {
  color = texelFetch(image, ivec2(gl_FragCoord.xy) - ivec2(shift, 0), 0);
  color.rgb = mix(color.rgb, vec3(15.0, 23.0, 43.0) / 255.0, shade);
})";
    if (!program_) {
      if (!create_triangle(fragment)) return false;
      shift_ = glGetUniformLocation(program_, "shift");
      tint_ = glGetUniformLocation(program_, "shade");
    }
    return vao_ && allocate_frame(GL_NEAREST);
  }

  GLint shift_ = -1, tint_ = -1;
  std::uint64_t signature_ = 0;
  bool background_ = false;
  float shade_ = 0;
  int x_ = 0;
  int hits_ = 0, copies_ = 0;
  bool requested_ = false, unavailable_ = false;
};

} // namespace gUIkits::mobile
