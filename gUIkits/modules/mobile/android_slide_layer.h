#pragma once

#include <GLES3/gl3.h>
#include <gUIkits/render_command.h>
#include <android/log.h>
#include <cmath>
#include <cstdint>

namespace gUIkits::mobile {

// Cache one opaque page on a GLES3 window. Composite cached pages from
// front to back under live content drawn over transparent black. The caller
// releases the objects before suspension of the owning EGL context.
class AndroidSlideLayer {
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
    if (frame_) glDeleteFramebuffers(1, &frame_);
    if (texture_) glDeleteTextures(1, &texture_);
    if (copies_)
      __android_log_print(ANDROID_LOG_DEBUG, "gUIkitsFrames",
                          "%s copies=%d hits=%d bytes=%d", background_ ? "backdrop" : "slide",
                          copies_, hits_, width_ * height_ * 4);
    frame_ = texture_ = 0;
    width_ = hits_ = copies_ = 0;
    unavailable_ = requested_ = background_ = false;
    shade_ = 0;
  }

  void shutdown() {
    reset();
    if (program_) glDeleteProgram(program_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    program_ = vao_ = 0;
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
    // GLES3 requires identical coordinates when resolving a multisample window.
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, frame_);
    glBlitFramebuffer(0, 0, width_, height_, 0, 0, width_, height_,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);
    ++copies_;
  }

  struct State {
    GLint read, draw, active, texture, program, vao, clip[4];
    GLint src_rgb, dst_rgb, src_alpha, dst_alpha;
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean blend = glIsEnabled(GL_BLEND);
    GLboolean stencil = glIsEnabled(GL_STENCIL_TEST);
    GLboolean depth = glIsEnabled(GL_DEPTH_TEST);
    GLboolean cull = glIsEnabled(GL_CULL_FACE);

    State() {
      glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
      glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
      glGetIntegerv(GL_CURRENT_PROGRAM, &program);
      glGetIntegerv(GL_BLEND_SRC_RGB, &src_rgb);
      glGetIntegerv(GL_BLEND_DST_RGB, &dst_rgb);
      glGetIntegerv(GL_BLEND_SRC_ALPHA, &src_alpha);
      glGetIntegerv(GL_BLEND_DST_ALPHA, &dst_alpha);
      glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
      glGetIntegerv(GL_SCISSOR_BOX, clip);
      glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
      glActiveTexture(GL_TEXTURE0);
      glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    }
    ~State() {
      glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
      glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
      glUseProgram(program);
      glBindVertexArray(vao);
      glBindTexture(GL_TEXTURE_2D, texture);
      glActiveTexture(active);
      glScissor(clip[0], clip[1], clip[2], clip[3]);
      if (scissor) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
      glBlendFuncSeparate(src_rgb, dst_rgb, src_alpha, dst_alpha);
      if (blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
      if (stencil) glEnable(GL_STENCIL_TEST);
      if (depth) glEnable(GL_DEPTH_TEST);
      if (cull) glEnable(GL_CULL_FACE);
    }
  };

  bool create_program() {
    constexpr auto vertex = R"(#version 300 es
void main() {
  vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
})";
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
    program_ = glCreateProgram();
    if (!program_) return false;
    auto attach = [&](GLenum type, const char* source) {
      const GLuint shader = glCreateShader(type);
      if (!shader) return;
      glShaderSource(shader, 1, &source, nullptr);
      glCompileShader(shader);
      glAttachShader(program_, shader);
      glDeleteShader(shader);
    };
    attach(GL_VERTEX_SHADER, vertex);
    attach(GL_FRAGMENT_SHADER, fragment);
    glLinkProgram(program_);
    GLint linked = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &linked);
    if (!linked) {
      glDeleteProgram(program_);
      program_ = 0;
      return false;
    }
    shift_ = glGetUniformLocation(program_, "shift");
    tint_ = glGetUniformLocation(program_, "shade");
    glGenVertexArrays(1, &vao_);
    return vao_ != 0;
  }

  bool allocate() {
    GLint limit = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
    if (width_ > limit || height_ > limit) return false;
    if (!program_ && !create_program()) return false;
    if (!vao_) return false;
    glGenTextures(1, &texture_);
    glGenFramebuffers(1, &frame_);
    if (!texture_ || !frame_) return false;
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, width_, height_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, frame_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture_, 0);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  }

  GLuint frame_ = 0, texture_ = 0, program_ = 0, vao_ = 0;
  GLint shift_ = -1, tint_ = -1;
  std::uint64_t signature_ = 0;
  bool background_ = false;
  float shade_ = 0;
  int width_ = 0, height_ = 0, x_ = 0;
  int hits_ = 0, copies_ = 0;
  bool requested_ = false, unavailable_ = false;
};

} // namespace gUIkits::mobile
