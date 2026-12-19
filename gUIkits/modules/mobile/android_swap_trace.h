#pragma once

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <android/log.h>
#include <array>
#include <chrono>
#include <string_view>
#include <time.h>

namespace gUIkits::mobile {

// Optional diagnostics for external presentation. Never wait for a fence or
// issue another swap. Resolve selected frame IDs after several later swaps.
class AndroidSwapTrace {
public:
  void attach() {
    display_ = eglGetCurrentDisplay();
    surface_ = eglGetCurrentSurface(EGL_DRAW);
    if (display_ == EGL_NO_DISPLAY || surface_ == EGL_NO_SURFACE) return;
    const auto *extensions = eglQueryString(display_, EGL_EXTENSIONS);
    if (!extensions) return;
    std::string_view list(extensions);
    constexpr std::string_view extension = "EGL_ANDROID_get_frame_timestamps";
    const auto offset = list.find(extension);
    if (offset == list.npos || (offset && list[offset - 1] != ' ') ||
        (offset + extension.size() < list.size() && list[offset + extension.size()] != ' ')) return;
    auto supported = reinterpret_cast<PFNEGLGETFRAMETIMESTAMPSUPPORTEDANDROIDPROC>(
        eglGetProcAddress("eglGetFrameTimestampSupportedANDROID"));
    auto next = reinterpret_cast<PFNEGLGETNEXTFRAMEIDANDROIDPROC>(
        eglGetProcAddress("eglGetNextFrameIdANDROID"));
    auto read = reinterpret_cast<PFNEGLGETFRAMETIMESTAMPSANDROIDPROC>(
        eglGetProcAddress("eglGetFrameTimestampsANDROID"));
    if (!supported || !next || !read) return;
    if (!eglSurfaceAttrib(display_, surface_, EGL_TIMESTAMPS_ANDROID, EGL_TRUE)) {
      eglGetError();
      return;
    }
    for (std::size_t i = 0; i < names.size(); ++i) {
      if (supported(display_, surface_, names[i])) {
        fields_[count_] = names[i];
        indices_[count_++] = i;
      }
    }
    if (count_) {
      next_ = next;
      read_ = read;
    }
  }

  void detach() {
    for (const auto &sample : pending_) report(sample);
    *this = {};
  }

  template<class Canvas, class Host>
  void present(Canvas &canvas, const Host &host, long long budget_ns) {
    Sample sample;
    sample.begin = now();
    canvas.present_frame();
    sample.presented = now();
    if (next_ && !next_(display_, surface_, &sample.id)) {
      eglGetError();
      sample.id = 0;
    }
    const auto cpu = thread_time();
    sample.swap = now();
    host.swap_buffers(host.user_data);
    sample.end = now();
    const auto done = thread_time();
    sample.cpu = cpu && done ? done - cpu : -1;
    auto &slot = pending_[serial_ % pending_.size()];
    report(slot);
    // Coprime with the test's 120-frame drag cycle to cover every offset.
    sample.periodic = serial_ % 17 == 0;
    slot = sample.end - sample.begin >= budget_ns / 2 || sample.periodic ? sample : Sample{};
    ++serial_;
  }

private:
  using Time = long long;
  struct Sample {
    EGLuint64KHR id = 0;
    bool periodic = false;
    Time begin = 0, presented = 0, swap = 0, end = 0, cpu = 0;
  };

  static Time now() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
  }

  static Time thread_time() {
    timespec ts{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) != 0) return 0;
    return ts.tv_sec * 1000000000LL + ts.tv_nsec;
  }

  void report(const Sample &s) const {
    if (!s.end) return;
    std::array<EGLnsecsANDROID, names.size()> values{}, ordered{};
    if (s.id && read_) {
      if (read_(display_, surface_, s.id, count_, fields_.data(), values.data())) {
        for (int i = 0; i < count_; ++i) ordered[indices_[i]] = values[i];
      } else {
        eglGetError();
      }
    }
    __android_log_print(ANDROID_LOG_DEBUG, "gUIkitsFrames",
        "swap id=%llu begin=%lld canvas=%lld enter=%lld exit=%lld cpu=%lld "
        "queued=%lld rendered=%lld latched=%lld displayed=%lld periodic=%d",
        static_cast<unsigned long long>(s.id), s.begin, s.presented, s.swap, s.end, s.cpu,
        static_cast<Time>(ordered[0]), static_cast<Time>(ordered[1]),
        static_cast<Time>(ordered[2]), static_cast<Time>(ordered[3]), s.periodic);
  }

  static constexpr std::array<EGLint, 4> names{
      EGL_REQUESTED_PRESENT_TIME_ANDROID, EGL_RENDERING_COMPLETE_TIME_ANDROID,
      EGL_COMPOSITION_LATCH_TIME_ANDROID, EGL_DISPLAY_PRESENT_TIME_ANDROID};
  EGLDisplay display_ = EGL_NO_DISPLAY;
  EGLSurface surface_ = EGL_NO_SURFACE;
  PFNEGLGETNEXTFRAMEIDANDROIDPROC next_ = nullptr;
  PFNEGLGETFRAMETIMESTAMPSANDROIDPROC read_ = nullptr;
  std::array<EGLint, names.size()> fields_{};
  std::array<std::size_t, names.size()> indices_{};
  EGLint count_ = 0;
  std::array<Sample, 5> pending_{};
  unsigned serial_ = 0;
};

} // namespace gUIkits::mobile
