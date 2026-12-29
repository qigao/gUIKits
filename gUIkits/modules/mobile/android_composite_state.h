#pragma once
#include <GLES3/gl3.h>
#include <android/log.h>

namespace gUIkits::mobile {

// Scope the GLES bindings touched by the mobile compositors. Unit zero
// is active within the scope regardless of the renderer's last texture.
struct AndroidCompositeState {
  GLint read, draw, active, texture, program, vao, clip[4];
  GLint src_rgb, dst_rgb, src_alpha, dst_alpha;
  GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
  GLboolean blend = glIsEnabled(GL_BLEND);
  GLboolean stencil = glIsEnabled(GL_STENCIL_TEST);
  GLboolean depth = glIsEnabled(GL_DEPTH_TEST);
  GLboolean cull = glIsEnabled(GL_CULL_FACE);

  AndroidCompositeState() {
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
  ~AndroidCompositeState() {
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

// Both layers resolve the same RGBA8 window and use a full-screen triangle.
// The owner releases the texture on size changes, the program on detach.
struct AndroidCompositeTarget {
  GLuint frame_ = 0, texture_ = 0, program_ = 0, vao_ = 0;
  int width_ = 0, height_ = 0;

  AndroidCompositeTarget() = default;
  AndroidCompositeTarget(const AndroidCompositeTarget &) = delete;
  AndroidCompositeTarget &operator=(const AndroidCompositeTarget &) = delete;

  void release_frame() {
    if (frame_) glDeleteFramebuffers(1, &frame_);
    if (texture_) glDeleteTextures(1, &texture_);
    frame_ = texture_ = 0;
  }

  void release_program() {
    if (program_) glDeleteProgram(program_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    program_ = vao_ = 0;
  }

  void resolve_window() {
    // GLES3 requires identical coordinates when resolving a multisample window.
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, frame_);
    glBlitFramebuffer(0, 0, width_, height_, 0, 0, width_, height_,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);
  }

  bool create_triangle(const char *fragment) {
    constexpr auto vertex = R"(#version 300 es
void main() {
  vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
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
      char message[512]{};
      glGetProgramInfoLog(program_, sizeof(message), nullptr, message);
      __android_log_print(ANDROID_LOG_WARN, "gUIkitsFrames", "Composite link failed: %s", message);
      glDeleteProgram(program_);
      program_ = 0;
      return false;
    }
    glGenVertexArrays(1, &vao_);
    return vao_ != 0;
  }

  bool allocate_frame(GLint filter, GLsizei levels = 1) {
    GLint limit = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
    if (width_ > limit || height_ > limit) return false;
    glGenTextures(1, &texture_);
    glGenFramebuffers(1, &frame_);
    if (!texture_ || !frame_) return false;
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexStorage2D(GL_TEXTURE_2D, levels, GL_RGBA8, width_, height_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, levels - 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, frame_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture_, 0);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  }
};

} // namespace gUIkits::mobile
