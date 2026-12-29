#pragma once

#include "android_composite_state.h"
#include <algorithm>
#include <cstdint>
#include <gUIkits/backdrop.h>

namespace gUIkits::mobile {

// Capture the opaque scene once per submitted frame, then place the filtered
// result behind a transparent foreground. No readback or intermediate swap.
// Call shutdown() before the owning EGL surface is suspended.
class AndroidBackdrop : private AndroidCompositeTarget {
public:
  bool prepare(int width, int height, const BackdropPlan &plan) {
    if (width <= 0 || height <= 0 || std::int64_t(width) * height > 4 * 1024 * 1024 ||
        !plan.valid()) {
      release_frame();
      return false;
    }
    if (width_ != width || height_ != height) {
      release_frame();
      width_ = width;
      height_ = height;
      unavailable_ = false;
    }
    if (unavailable_)
      return false;
    if (!frame_) {
      AndroidCompositeState saved;
      if (!allocate()) {
        __android_log_print(ANDROID_LOG_WARN, "gUIkitsBackdrop", "Fallback at %dx%d", width,
                            height);
        release_frame();
        release_program();
        unavailable_ = true;
        return false;
      }
      __android_log_print(ANDROID_LOG_DEBUG, "gUIkitsBackdrop", "Scene %dx%d, %zu regions", width,
                          height, plan.count);
    }
    plan_ = plan;
    return true;
  }

  template <class Paint> bool compose(Paint foreground) {
    if (!frame_)
      return false;
    {
      AndroidCompositeState saved;
      resolve_window();
      // Match the area averaged by each tap to its spacing. Sampling the
      // full-resolution scene directly repeats fine strokes and road edges.
      glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
      glBindTexture(GL_TEXTURE_2D, texture_);
      glGenerateMipmap(GL_TEXTURE_2D);
      const auto error = glGetError();
      if (error != GL_NO_ERROR) {
        __android_log_print(ANDROID_LOG_WARN, "gUIkitsBackdrop", "Resolve failed: %x", error);
        unavailable_ = true;
        release_frame();
        return false;
      }
    }
    foreground();
    AndroidCompositeState saved;
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE_MINUS_DST_ALPHA, GL_ONE);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glBindVertexArray(vao_);
    glUseProgram(program_);
    glUniform2f(scale_, width_ / plan_.width, height_ / plan_.height);
    glUniform1i(count_, static_cast<GLint>(plan_.count));
    glUniform1i(finish_, plan_.glass_finish);
    for (std::size_t i = 0; i < plan_.count; ++i) {
      const auto &r = plan_.regions[i];
      glUniform4f(rects_[i], r.x, r.y, r.width, r.height);
      glUniform3f(effects_[i], r.radius, r.blur, r.tint);
      const auto &s = r.shadow;
      glUniform4f(shadows_[i], s.x, s.y, s.blur, s.spread);
      glUniform4f(colors_[i], s.red, s.green, s.blue, s.alpha);
    }
    glDrawArrays(GL_TRIANGLES, 0, 3);
    return true;
  }

  void release_scene() { release_frame(); }

  void shutdown() {
    release_frame();
    release_program();
    unavailable_ = false;
  }

private:
  bool allocate() {
    static_assert(BackdropPlan::capacity == 2);
    constexpr auto fragment = R"(#version 300 es
precision highp float;
precision highp int;
uniform highp sampler2D scene;
uniform vec2 scale;
uniform vec4 rects[2];
uniform vec3 effects[2];
uniform vec4 shadows[2], colors[2];
uniform int count;
uniform bool glassFinish;
out vec4 color;

float rounded(vec2 p, vec2 halfSize, float radius) {
  vec2 q = abs(p) - halfSize + radius;
  return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
}

// Only pixels inside a control need the blur. Each tap reads a filtered
// footprint from the mip chain. A 5x5 Gaussian masks high-contrast text.
vec3 blurred(vec2 pixel, vec2 size, float extent) {
  vec2 spacing = scale * extent * 0.42;
  float level = max(0.0, log2(max(spacing.x, spacing.y)));
  const float weights[5] = float[5](0.0625, 0.25, 0.375, 0.25, 0.0625);
  vec3 sum = vec3(0.0);
  for (int y = 0; y < 5; ++y) {
    for (int x = 0; x < 5; ++x) {
      vec2 tap = vec2(x - 2, y - 2) * spacing;
      sum += weights[x] * weights[y] * textureLod(scene, (pixel + tap) / size, level).rgb;
    }
  }
  return sum;
}

void main() {
  vec2 size = vec2(textureSize(scene, 0));
  vec2 pixel = gl_FragCoord.xy;
  vec2 pos = vec2(pixel.x, size.y - pixel.y) / scale;
  vec3 base = texelFetch(scene, ivec2(pixel), 0).rgb;
  float aa = 0.6 / min(scale.x, scale.y);
  for (int i = 0; i < count; ++i) {
    vec4 rect = rects[i];
    vec2 halfSize = rect.zw * 0.5;
    vec2 p = pos - rect.xy - halfSize;
    vec4 sh = shadows[i];
    vec2 pad = glassFinish ? vec2(22.0) : abs(sh.xy) + max(sh.w, 0.0) + 2.0 * sh.z + aa;
    if (any(greaterThan(abs(p), halfSize + pad))) continue;
    vec3 effect = effects[i];
    float d = rounded(p, halfSize, effect.x);
    if (!glassFinish) {
      if (colors[i].a > 0.0 && d > -aa) {
        float edge = rounded(p - sh.xy, halfSize, effect.x) - sh.w;
        float sigma = max(aa, 0.5 * sh.z);
        float coverage = sh.z > 0.0 ? 1.0 / (1.0 + exp(1.7 * edge / sigma))
                                    : 1.0 - smoothstep(-aa, aa, edge);
        base = mix(base, colors[i].rgb, coverage * colors[i].a);
      }
      if (d < aa)
        base = mix(blurred(pixel, size, effect.y), base, smoothstep(-aa, aa, d));
      continue;
    }
    float shadow = max(0.0, rounded(p - vec2(0.0, 4.0), halfSize, effect.x));
    base = mix(base, vec3(0.08, 0.14, 0.22), 0.16 * exp(-shadow * shadow / 78.0));
    if (d >= aa) continue;
    float t = clamp(p.y / rect.w + 0.5, 0.0, 1.0);
    vec3 tint = mix(vec3(1.0), vec3(0.96, 0.976, 1.0), t);
    vec3 glass = mix(blurred(pixel, size, effect.y), tint, min(1.0, effect.z + 0.13 * (1.0 - t)));
    glass = mix(glass, vec3(1.0), (0.86 - 0.40 * t) * smoothstep(-1.0-aa, -1.0+aa, d));
    base = mix(glass, base, smoothstep(-aa, aa, d));
  }
  color = vec4(base, 1.0);
})";
    if (!program_) {
      if (!create_triangle(fragment))
        return false;
      scale_ = glGetUniformLocation(program_, "scale");
      count_ = glGetUniformLocation(program_, "count");
      finish_ = glGetUniformLocation(program_, "glassFinish");
      rects_[0] = glGetUniformLocation(program_, "rects[0]");
      rects_[1] = glGetUniformLocation(program_, "rects[1]");
      effects_[0] = glGetUniformLocation(program_, "effects[0]");
      effects_[1] = glGetUniformLocation(program_, "effects[1]");
      shadows_[0] = glGetUniformLocation(program_, "shadows[0]");
      shadows_[1] = glGetUniformLocation(program_, "shadows[1]");
      colors_[0] = glGetUniformLocation(program_, "colors[0]");
      colors_[1] = glGetUniformLocation(program_, "colors[1]");
    }
    // The base level is also the lossless source outside both masks.
    int levels = 1;
    for (int size = std::max(width_, height_); levels < 5 && size > 1; size /= 2)
      ++levels;
    return allocate_frame(GL_LINEAR, levels);
  }

  BackdropPlan plan_;
  GLint scale_, count_, finish_, rects_[2], effects_[2], shadows_[2], colors_[2];
  bool unavailable_ = false;
};

} // namespace gUIkits::mobile
