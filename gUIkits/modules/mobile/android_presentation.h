#pragma once

#include "android_swap_trace.h"
#include <graphics/gcanvas.h>
#include <gUIkits/core/box.h>
#include <gUIkits/render_command.h>
#include <gUIkits/renderer.h>
#include <gUIkits/frame_timing.h>
#include <android/log.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <cstring>
#include <gcanvas/platform/android_egl.hpp>
#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace gUIkits::mobile {

// Confined to the SurfaceView owner thread. Declare before the application
// so the renderer and context outlive all widgets, including during teardown.
class AndroidPresentation {
public:
  bool has_context() const { return canvas_ != nullptr; }
  bool attached() const { return surface_ && surface_->has_surface(); }
  int framebuffer_width() const { return attached() ? surface_->framebuffer_width() : 0; }
  int framebuffer_height() const { return attached() ? surface_->framebuffer_height() : 0; }

  graphics::Renderer &attach(ANativeWindow *window, float density, bool profile, bool external = false) {
    if (!surface_) {
      auto surface = gcanvas::android::AndroidEglHost::create(window);
      gcanvas::opengles::CreateInfo config;
      config.host = surface->host_callbacks();
      external_ = external;
      if (external) config.presentation = gcanvas::opengles::PresentationMode::External;
      config.metrics = metrics(*surface, density);
      auto canvas = gcanvas::opengles::create_context(config);
      auto renderer = graphics::gcanvas::create_renderer(*canvas);
      surface_ = std::move(surface);
      canvas_ = std::move(canvas);
      renderer_ = std::move(renderer);
      profiling_ = profile;
      if (profiling_) gpu_.init();
    } else {
      surface_->resume(*canvas_, window);
    }
    if (external_ && profiling_) swaps_.attach();
    return *renderer_;
  }

  void detach() {
    if (!attached()) return;
    if (profiling_) {
      if (external_) swaps_.detach();
      const auto s = timing_.stats();
      __android_log_print(ANDROID_LOG_DEBUG, "gUIkitsFrames",
          "frames=%zu overBudget=%zu intervals=%zu missed=%zu workP95=%.3f workP99=%.3f presentP95=%.3f gpuSamples=%zu gpuP95=%.3f gpuP99=%.3f ms",
          s.samples, s.over_budget, s.intervals, s.missed_intervals, s.work_p95_ms, s.work_p99_ms, s.present_p95_ms,
          s.gpu_samples, s.gpu_p95_ms, s.gpu_p99_ms);
    }
    surface_->suspend(*canvas_);
  }

  // A normal detach keeps the context warm. Under memory pressure drop
  // the entire suspended context, including its owned textures and atlases.
  void release_suspended(Box &box) {
    if (attached()) throw std::logic_error("Release requires a suspended surface");
    box.set_renderer(nullptr);
    renderer_.reset();
    canvas_.reset();
    surface_.reset();
    gpu_ = {};
    timing_ = {};
  }

  void change(Box &box, ANativeWindow *window, float density, int width, int height) {
    if (!attached() || width <= 0 || height <= 0) return;
    if (width != surface_->framebuffer_width() || height != surface_->framebuffer_height()) {
      detach();
      surface_->resume(*canvas_, window);
      if (external_ && profiling_) swaps_.attach();
    }
    resize(box, density);
  }

  void resize(Box &box, float density) {
    const auto size = metrics(*surface_, density);
    canvas_->resize_context(surface_->framebuffer_width(), surface_->framebuffer_height());
    canvas_->set_metrics(size);
    box.set_viewport(static_cast<float>(size.width), static_cast<float>(size.height));
    box.invalidate();
  }

  // The caller consumes these pixels before the window frame is drawn.
  // External presentation lets both passes share fonts and the EGL context
  // without publishing an intermediate swap to the display.
  void draw_snapshot(const std::vector<RenderCommand> &commands) {
    if (!external_ || !attached()) throw std::logic_error("Snapshot requires external presentation");
    draw_transparent(commands);
    canvas_->present_frame();
  }

  // Submit a complete opaque frame to the current window without swapping.
  void draw_scene(const RenderCommandList &scene) {
    if (!external_ || !attached()) throw std::logic_error("Scene requires external presentation");
    Renderer target(renderer_.get());
    scene.replay(target);
  }

  // The scene has already been captured. Finish its submission and leave
  // this second pass open for compositing before render() swaps once.
  void draw_overlay(const std::vector<RenderCommand> &commands) {
    finish_pass();
    draw_transparent(commands);
  }

  void finish_pass() {
    if (!external_ || !attached()) throw std::logic_error("Pass requires external presentation");
    canvas_->present_frame();
  }

  template<class Draw>
  void render(float hz, double elapsed, Draw draw) {
    if (!attached()) return;
    timing_.record_cadence(elapsed, FrameTiming::interval(hz));
    const auto start = FrameTiming::Clock::now();
    const bool measuring = gpu_.begin(timing_);
    bool submitted = false;
    try {
      submitted = draw();
    } catch (...) {
      if (measuring) gpu_.end(false);
      throw;
    }
    if (measuring) gpu_.end(submitted);
    if (submitted)
      timing_.present(start, FrameTiming::interval(hz), [&] {
        if (!external_) {
          canvas_->present_frame();
          return;
        }
        const auto host = surface_->host_callbacks();
        if (profiling_) {
          swaps_.present(*canvas_, host, static_cast<long long>(FrameTiming::interval(hz) * 1e9));
        } else {
          canvas_->present_frame();
          host.swap_buffers(host.user_data);
        }
      });
  }

  FrameStats frame_stats() const { return timing_.stats(); }

private:
  void draw_transparent(const std::vector<RenderCommand> &commands) {
    const auto size = canvas_->metrics();
    Renderer target(renderer_.get());
    RenderCommandList frame(renderer_->capabilities());
    frame.begin_frame({float(size.width), float(size.height), 1});
    frame.clear({0, 0, 0, 0});
    frame.append(commands);
    frame.end_frame();
    frame.replay(target);
  }

  static gcanvas::CanvasMetrics metrics(const gcanvas::android::AndroidEglHost &surface, float density) {
    const int width = std::max(1, static_cast<int>(std::lround(surface.framebuffer_width() / density)));
    const int height = std::max(1, static_cast<int>(std::lround(surface.framebuffer_height() / density)));
    return {width, height, 1.0f, 1.0f, 0, 0, density};
  }

  // Queries belong to this EGL context and are freed with it. Never block for a result.
  struct GpuTimer {
    PFNGLGETQUERYOBJECTUI64VEXTPROC result = nullptr;
    GLuint ids[4]{};
    bool pending[4]{};
    unsigned index = 0;

    void init() {
      GLint count = 0;
      glGetIntegerv(GL_NUM_EXTENSIONS, &count);
      for (GLint i = 0; i < count; ++i) {
        auto extension = reinterpret_cast<const char *>(glGetStringi(GL_EXTENSIONS, i));
        if (!extension || std::strcmp(extension, "GL_EXT_disjoint_timer_query")) continue;
        result = reinterpret_cast<PFNGLGETQUERYOBJECTUI64VEXTPROC>(
            eglGetProcAddress("glGetQueryObjectui64vEXT"));
        if (result) glGenQueries(4, ids);
        break;
      }
    }

    bool begin(FrameTiming &timing) {
      if (!result) return false;
      GLint disjoint = 0;
      glGetIntegerv(GL_GPU_DISJOINT_EXT, &disjoint);
      if (disjoint) for (auto &flag : pending) flag = false;
      if (pending[index]) {
        GLuint ready = 0;
        glGetQueryObjectuiv(ids[index], GL_QUERY_RESULT_AVAILABLE, &ready);
        if (!ready) return false;
        GLuint64 ns = 0;
        result(ids[index], GL_QUERY_RESULT, &ns);
        timing.record_gpu(double(ns) / 1e6);
      }
      glBeginQuery(GL_TIME_ELAPSED_EXT, ids[index]);
      return true;
    }

    void end(bool submitted) {
      glEndQuery(GL_TIME_ELAPSED_EXT);
      pending[index] = submitted;
      index = (index + 1) % 4;
    }
  };

  AndroidSwapTrace swaps_;
  GpuTimer gpu_;
  FrameTiming timing_;
  bool profiling_ = false, external_ = false;
  std::unique_ptr<gcanvas::android::AndroidEglHost> surface_;
  std::unique_ptr<gcanvas::Context> canvas_;
  std::unique_ptr<graphics::Renderer> renderer_;
};

} // namespace gUIkits::mobile
