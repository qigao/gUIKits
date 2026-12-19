#include <gUIkits/mobile/android_hdr_surface.h>
#include "hdr_renderer.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <android/native_window.h>
#include <string_view>

namespace gUIkits::mobile {
namespace {
bool extension(EGLDisplay d, std::string_view name) {
  const char *list = eglQueryString(d, EGL_EXTENSIONS);
  if (!list) return false;
  std::string_view rest(list);
  while (!rest.empty()) {
    const auto end = rest.find(' ');
    if (rest.substr(0, end) == name) return true;
    if (end == rest.npos) break;
    rest.remove_prefix(end + 1);
  }
  return false;
}
} // namespace

struct AndroidHdrSurface::Impl {
  EGLDisplay display = EGL_NO_DISPLAY;
  EGLSurface surface = EGL_NO_SURFACE;
  EGLContext context = EGL_NO_CONTEXT;
  bool pq = false, raw = false;
  Output output = Output::Sdr;
  std::unique_ptr<detail::HdrRenderer> renderer;

  void release() {
    if (display == EGL_NO_DISPLAY) return;
    if (renderer && eglGetCurrentContext() != context)
      eglMakeCurrent(display, surface, surface, context);
    if (context != EGL_NO_CONTEXT && eglGetCurrentContext() == context) {
      // A revoked SurfaceView must not receive a final clear/swap.
      renderer.reset();
      eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    }
    if (surface != EGL_NO_SURFACE) eglDestroySurface(display, surface);
    if (context != EGL_NO_CONTEXT) eglDestroyContext(display, context);
    context = EGL_NO_CONTEXT;
    surface = EGL_NO_SURFACE;
  }

  ~Impl() {
    release();
    if (display != EGL_NO_DISPLAY) eglTerminate(display);
  }

  bool attach(ANativeWindow *window, bool hdr) {
    if (hdr && !extension(display, pq ? "EGL_EXT_gl_colorspace_bt2020_pq"
                                     : "EGL_EXT_gl_colorspace_bt2020_hlg")) return false;
    const EGLint bits = hdr ? 10 : 8;
    const EGLint attrs[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE,
        EGL_OPENGL_ES3_BIT_KHR, EGL_RED_SIZE, bits, EGL_GREEN_SIZE, bits,
        EGL_BLUE_SIZE, bits, EGL_ALPHA_SIZE, hdr ? 2 : 8, EGL_NONE};
    EGLConfig config{};
    EGLint count = 0;
    if (!eglChooseConfig(display, attrs, &config, 1, &count) || !count) return false;
    EGLint red = 0;
    if (!eglGetConfigAttrib(display, config, EGL_RED_SIZE, &red) || red != bits) return false;
    const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
    if (context == EGL_NO_CONTEXT) return false;
    const EGLint space = pq ? EGL_GL_COLORSPACE_BT2020_PQ_EXT : EGL_GL_COLORSPACE_BT2020_HLG_EXT;
    const EGLint colors[] = {EGL_GL_COLORSPACE_KHR, space, EGL_NONE};
    surface = eglCreateWindowSurface(display, config, window, hdr ? colors : nullptr);
    if (surface == EGL_NO_SURFACE || !eglMakeCurrent(display, surface, surface, context))
      return false;
    if (hdr) {
      EGLint actual = 0;
      if (!eglQuerySurface(display, surface, EGL_GL_COLORSPACE_KHR, &actual) ||
          actual != space) return false;
    }
    output = !hdr ? Output::Sdr : pq ? Output::Pq : Output::Hlg;
    return true;
  }
};

AndroidHdrSurface::AndroidHdrSurface() : impl_(std::make_unique<Impl>()) {}
AndroidHdrSurface::~AndroidHdrSurface() = default;
AndroidHdrSurface::Output AndroidHdrSurface::output() const { return impl_->output; }

std::unique_ptr<AndroidHdrSurface> AndroidHdrSurface::create(ANativeWindow *window,
    CameraEncoding input, bool allow_hdr) {
  if (input != CameraEncoding::P010Pq && input != CameraEncoding::P010Hlg) return {};
  return open(window, input == CameraEncoding::P010Pq, allow_hdr, nullptr);
}

std::unique_ptr<AndroidHdrSurface> AndroidHdrSurface::create_raw(ANativeWindow *window,
    const RawPreview &source, bool allow_hlg) {
  if (!source.valid()) return {};
  return open(window, false, allow_hlg, &source);
}

std::unique_ptr<AndroidHdrSurface> AndroidHdrSurface::open(ANativeWindow *window,
    bool pq, bool allow_hdr, const RawPreview *raw) {
  if (!window || eglGetCurrentContext() != EGL_NO_CONTEXT) return {};
  auto result = std::unique_ptr<AndroidHdrSurface>(new AndroidHdrSurface());
  auto &p = *result->impl_;
  p.pq = pq;
  p.raw = raw != nullptr;
  p.display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  if (p.display == EGL_NO_DISPLAY || !eglInitialize(p.display, nullptr, nullptr)) return {};
  if (!allow_hdr || !p.attach(window, true)) {
    p.release();
    if (!p.attach(window, false)) return {};
  }
  p.renderer = std::make_unique<detail::HdrRenderer>();
  if (!p.renderer->init(p.raw) || (raw && !p.renderer->upload(*raw))) return {};
  return result;
}

bool AndroidHdrSurface::present(const CameraOutput &frame, int clockwise, bool mirror) {
  auto &p = *impl_;
  EGLint w = 0, h = 0;
  return !p.raw && frame.encoding == (p.pq ? CameraEncoding::P010Pq : CameraEncoding::P010Hlg) &&
         eglGetCurrentContext() == p.context &&
         eglQuerySurface(p.display, p.surface, EGL_WIDTH, &w) &&
         eglQuerySurface(p.display, p.surface, EGL_HEIGHT, &h) &&
         p.renderer->draw(frame, w, h, clockwise, mirror, p.output == Output::Sdr) &&
         eglSwapBuffers(p.display, p.surface);
}

bool AndroidHdrSurface::present_raw(const RawAdjustments &edits, int clockwise, bool mirror) {
  auto &p = *impl_;
  EGLint w = 0, h = 0;
  return p.raw && eglGetCurrentContext() == p.context &&
         eglQuerySurface(p.display, p.surface, EGL_WIDTH, &w) &&
         eglQuerySurface(p.display, p.surface, EGL_HEIGHT, &h) &&
         p.renderer->draw_raw(edits, w, h, clockwise, mirror, p.output == Output::Sdr) &&
         eglSwapBuffers(p.display, p.surface);
}
} // namespace gUIkits::mobile
