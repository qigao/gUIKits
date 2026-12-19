#pragma once

#include <gUIkits/mobile/camera_screen.h>
#include <algorithm>
#include <array>

namespace gUIkits::mobile {

// Both screens receive the same safe-area origin and use logical units.
// The hosts translate the frames by that origin exactly once.
struct CameraViewport {
  struct Rect { int x = 0, y = 0, width = 0, height = 0; };
  CameraViewport(int w, int h, int text_percent)
      : width(w > 0 && w <= 32768 ? w : 0), height(h > 0 && h <= 32768 ? h : 0),
        scale(std::clamp(text_percent, 100, 160)) {}

  const int width, height, scale;
  int pad = std::min({16, width / 16, height / 20});
  int gap = std::min({8, width / 24, height / 24});
  bool side = width >= 500 && width * 4 >= height * 5;
  int panel = side ? std::clamp(width / 3, 224, 336) : std::min(560, width - 2 * pad);
  int left = side ? width - pad - panel : (width - panel) / 2;
  int room = height - 2 * pad;

  bool valid() const {
    return width && height;
  }

  void place(int controls, Rect &title_frame, Rect &status, Rect &stage, Rect &tray,
             int status_lines = 2) const {
    const int remaining = std::max(0, room - controls - 2 * gap);
    const int line = std::min(20 * status_lines * scale / 100, side ? remaining : remaining / 2);
    const int heading = 34 * scale / 100;
    const bool show_title = room >= controls + line + heading + 4 * gap + (side ? 0 : 120);
    const int title = show_title ? heading + gap : 0;
    const int top = side ? (height - controls - line - gap - title) / 2 : pad;
    title_frame = show_title ? Rect{left, top, panel, heading} : Rect{};
    const int bottom = side ? top + title + line + gap : height - pad - controls;
    const int status_y = std::max(0, bottom - line - gap);
    status = {left, status_y, panel, line};
    stage = side ? Rect{0, 0, left - pad, height}
                 : Rect{0, pad + title, width, std::max(0, status_y - gap - pad - title)};
    tray = {left, bottom, panel, controls};
  }
};

// Coordinates are relative to the usable viewport, in dp or points.
// Slot order matches PhotoScreen events and the Android bridge.
struct PhotoLayout {
  using Screen = PhotoScreen;
  enum Part { Title = Screen::slots, Status, Stage, Count };
  using Rect = CameraViewport::Rect;
  struct Style {
    const char *text;
    std::uint32_t foreground, background;
    int size;
    bool enabled;
  };
  static constexpr std::uint32_t canvas = 0xff0e151b;
  std::array<Rect, Count> frames{};

  static Style style(int state, int part) {
    if (state < Screen::Idle || state >= Screen::Closed) return {};
    const bool review = state == Screen::Reviewing || state == Screen::Writing;
    if (part == Title)
      return {review ? "Review photo" : "Attach a photo", 0xffeff6fa, canvas, 21, true};
    if (part == Status)
      return {"Preview or take a photo", 0xffaec1cc, canvas, 15, true};
    if (part == Stage) return {nullptr, 0, 0xff000000, 0, true};
    const char *label = Screen::label(state, part);
    if (!label) return {};
    const bool enabled = Screen::next(state, part) != Screen::ignored;
    const bool primary = part == (review ? Screen::Use : Screen::Shutter);
    if (!enabled) return {label, 0xff98a9b4, 0xff1e2a32, 15, false};
    if (primary) return {label, 0xff10211c, 0xffaaf1ce, 15, true};
    return {label, 0xffebf2f6, part == Screen::Cancel ? canvas : 0xff25333c, 15, true};
  }

  static PhotoLayout measure(int state, int width, int height, int text_percent = 100) {
    PhotoLayout result;
    CameraViewport viewport(width, height, text_percent);
    if (state < Screen::Idle || state >= Screen::Closed || !viewport.valid()) return result;
    auto &frames = result.frames;
    const int panel = viewport.panel, gap = viewport.gap, scale = viewport.scale;
    // Reserve the same number of rows before and after the shutter so
    // review does not resize the native preview surface.
    const int rows = panel >= 4 * (96 * scale / 100) + 3 * gap ? 1 : 2;
    const int room = viewport.room;
    const int button = std::min(48 + scale / 20, (room - gap * rows) / rows);
    const int controls = button * rows + gap * (rows - 1);
    Rect tray;
    viewport.place(controls, frames[Title], frames[Status], frames[Stage], tray);

    const int count = Screen::label(state, Screen::Use) ? 4 : 3;
    const int columns = rows == 1 ? count : 2;
    int index = 0;
    for (int part = 0; part < Screen::slots; ++part) {
      if (!Screen::label(state, part)) continue;
      const int row = index / columns, column = index % columns;
      const int cells = std::min(columns, count - row * columns);
      const int start = (panel + gap) * column / cells;
      const int end = (panel + gap) * (column + 1) / cells - gap;
      frames[part] = {tray.x + start, tray.y + row * (button + gap),
                      end - start, button};
      ++index;
    }
    return result;
  }
};
} // namespace gUIkits::mobile
