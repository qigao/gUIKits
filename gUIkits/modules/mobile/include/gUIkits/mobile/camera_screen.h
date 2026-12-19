#pragma once

#include <cstddef>
#include <cstdint>

namespace gUIkits::mobile {

// Screen policy shared by the media demo and the JPEG attachment route.
// The host owns permission UI and native surfaces. Device shutdown is
// acknowledged separately through MediaSession.
struct CameraScreen {
  enum Mode { Preview = 1, Jpeg, HlgStill, HlgStream, HlgChart, PqChart, Raw };
  // These bits form the Android screen bridge ABI. Zero rejects a request.
  enum Requirement { Camera = 1, Live = 2, VideoLayer = 4 };

  static constexpr int requirements(int mode, bool attachment) {
    if (attachment && mode != Preview && mode != Jpeg) return 0;
    switch (mode) {
    case Preview:
    case HlgStream: return Camera | Live | VideoLayer;
    case HlgStill: return Camera | VideoLayer;
    case Jpeg:
    case Raw: return Camera;
    case HlgChart:
    case PqChart: return VideoLayer;
    default: return 0;
    }
  }

  // Interleaved advertised width/height pairs. Preserve native order on
  // ties and never substitute a different encoding or a synthetic extent.
  static int select(int mode, const int *pairs, std::size_t length) {
    if (!pairs || length % 2 || length > 16384 ||
        (mode != Jpeg && mode != HlgStill && mode != HlgStream && mode != Raw)) return -1;
    int best = -1;
    std::int64_t pixels = 0;
    for (std::size_t i = 0; i < length; i += 2) {
      const int w = pairs[i], h = pairs[i + 1];
      if (w < 1 || h < 1 || w > 16384 || h > 16384) continue;
      const auto area = std::int64_t(w) * h;
      if (mode == Raw ? area > 16 * 1024 * 1024 : w > 1920 || h > 1080) continue;
      if ((mode == HlgStill || mode == HlgStream) && ((w | h) & 1)) continue;
      if (area > pixels) {
        pixels = area;
        best = static_cast<int>(i / 2);
      }
    }
    return best;
  }
};
// The attachment screen is a value on the UI owner. Both hosts render
// these four slots in order and send the same events. Native callbacks
// must still match the current capture generation before dispatch.
struct PhotoScreen {
  enum State { Idle, Previewing, Capturing, Reviewing, Writing, Closed };
  enum Event { Toggle, Shutter, Use, Cancel, Decoded, WriteFailed, Saved, Reset };
  static constexpr int slots = 4;
  static constexpr int ignored = -1;

  static constexpr int next(int state, int event) {
    if (state < Idle || state >= Closed) return ignored;
    switch (event) {
    case Toggle:
      if (state == Writing) return ignored;
      return state == Idle ? Previewing : Idle;
    case Shutter:
      return state == Idle || state == Previewing || state == Reviewing ? Capturing : ignored;
    case Use: return state == Reviewing ? Writing : ignored;
    case Cancel: return state == Writing ? ignored : Closed;
    case Decoded: return state == Capturing ? Reviewing : ignored;
    case WriteFailed: return state == Writing ? Reviewing : ignored;
    case Saved: return state == Writing ? Closed : ignored;
    case Reset: return Idle;
    default: return ignored;
    }
  }

  static constexpr const char *label(int state, int slot) {
    if (state < Idle || state >= Closed) return nullptr;
    switch (slot) {
    case Toggle: return state == Idle ? "Preview" : state == Previewing ? "Stop" : "Clear";
    case Shutter: return state == Reviewing || state == Writing ? "Retake" : "Take photo";
    case Use: return state == Reviewing || state == Writing ? "Use photo" : nullptr;
    case Cancel: return "Cancel";
    default: return nullptr;
    }
  }
};
} // namespace gUIkits::mobile
