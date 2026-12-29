// Device-side GLES3 pixel test. Runs in an independent EGL pbuffer.
#include "../android_backdrop.h"
#include <EGL/egl.h>
#include <array>
#include <cstdio>
#include <cstdlib>

namespace {
using Pixel = std::array<GLubyte, 4>;

void check(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL %s (gl=%x, egl=%x)\n", message, glGetError(), eglGetError());
    std::exit(1);
  }
}

void exercise(EGLDisplay display, EGLConfig config, EGLContext context, int scale,
              gUIkits::mobile::AndroidBackdrop &layer) {
  const int width = 160 * scale, height = 144 * scale;
  const EGLint attrs[] = {EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE};
  EGLSurface surface = eglCreatePbufferSurface(display, config, attrs);
  check(surface && eglMakeCurrent(display, surface, surface, context), "create RGBA8 surface");
  glViewport(0, 0, width, height);
  glActiveTexture(GL_TEXTURE2);
  gUIkits::BackdropPlan plan{160, 144};
  plan.regions[plan.count++] = {12, 12, 44, 44, 22, 11, .54f};
  plan.regions[plan.count++] = {88, 12, 60, 44, 22, 11, .54f};
  check(!layer.prepare(4096, 4096, plan), "reject over-budget surface");

  auto pixel = [&](int x, int y) {
    Pixel p;
    glReadPixels(x * scale, height - 1 - y * scale, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p.data());
    return p;
  };
  for (int frame = 0; frame < 3; ++frame) {
    check(layer.prepare(width, height, plan), "allocate scene");
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor((frame == 0 ? 34 : 72) * scale, 0, width, height);
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    check(layer.compose([&] {
      glDisable(GL_SCISSOR_TEST);
      glClearColor(0, 0, 0, 0);
      glClear(GL_COLOR_BUFFER_BIT);
      glEnable(GL_SCISSOR_TEST);
      glScissor(30 * scale, height - 26 * scale, 8 * scale, 4 * scale);
      glClearColor(0, 1, 0, 1);
      glClear(GL_COLOR_BUFFER_BIT);
    }),
          "compose scene");
    GLint active = 0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    check(active == GL_TEXTURE2 && glIsEnabled(GL_SCISSOR_TEST) && !glIsEnabled(GL_BLEND),
          "restore caller state");
    check(pixel(34, 24) == Pixel{0, 255, 0, 255}, "preserve sharp foreground");
    check(pixel(9, 120) == Pixel{0, 0, 0, 255} && pixel(118, 120) == Pixel{255, 0, 0, 255},
          "preserve unmasked pixels and orientation");
    check(pixel(12, 12)[1] < 25, "round off mask corners");
    auto left = pixel(32, 34), right = pixel(118, 34);
    check(left[1] > 120 && left[1] < 190, "apply tint");
    check(frame == 0 ? left[0] > left[1] + 15 : left[0] <= left[1] + 1, "resample moving scene");
    check(right[0] > 240 && (frame == 2 ? right[1] == 0 : right[1] > 120), "update mask count");
    check(glGetError() == GL_NO_ERROR, "clean GLES state");
    if (frame == 1)
      plan.count = 1;
  }
  // Thin strokes used to alias into diagonal bands at high density.
  glDisable(GL_SCISSOR_TEST);
  glClearColor(0, 0, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  glEnable(GL_SCISSOR_TEST);
  glClearColor(1, 1, 1, 1);
  for (int x = 0; x < width; x += 2) {
    glScissor(x, 0, 1, height);
    glClear(GL_COLOR_BUFFER_BIT);
  }
  check(layer.prepare(width, height, plan) && layer.compose([] {
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
  }),
        "filter alternating strokes");
  for (int x = 22; x < 46; ++x) {
    const auto value = pixel(x, 34)[0];
    check(value >= 198 && value <= 209, "smooth high-frequency edges");
  }
  // Styled glass uses the CSS background in the foreground. Its outer
  // shadow must not darken the inside of the sampled rectangle.
  plan.glass_finish = false;
  plan.regions[0].shadow = {0, 4, 8, 0, 0, 0, 0, .8f};
  glClearColor(1, 1, 1, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  check(layer.prepare(width, height, plan) && layer.compose([] {
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
  }),
        "draw CSS outer shadow");
  check(pixel(34, 34)[0] == 255 && pixel(34, 57)[0] < 180, "keep shadow outside glass");
  check(!layer.prepare(width, height, {}), "release inactive scene");
  layer.shutdown();
  eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  eglDestroySurface(display, surface);
}
} // namespace

int main() {
  auto display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  check(eglInitialize(display, nullptr, nullptr), "initialize EGL");
  const EGLint attrs[] = {EGL_SURFACE_TYPE,
                          EGL_PBUFFER_BIT,
                          EGL_RENDERABLE_TYPE,
                          EGL_OPENGL_ES3_BIT,
                          EGL_RED_SIZE,
                          8,
                          EGL_GREEN_SIZE,
                          8,
                          EGL_BLUE_SIZE,
                          8,
                          EGL_ALPHA_SIZE,
                          8,
                          EGL_NONE};
  EGLConfig config;
  EGLint count = 0;
  check(eglChooseConfig(display, attrs, &config, 1, &count) && count, "find GLES3 config");
  const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  auto context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
  check(context != EGL_NO_CONTEXT, "create GLES3 context");
  gUIkits::mobile::AndroidBackdrop layer;
  for (int scale : {1, 2, 3})
    exercise(display, config, context, scale, layer);
  eglDestroyContext(display, context);
  eglTerminate(display);
  std::puts("PASS AndroidBackdrop GPU pixels (1x, 2x, 3x)");
}
