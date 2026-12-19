#pragma once

#include <gUIkits/mobile/photo_layout.h>

namespace gUIkits::mobile {

// Standalone camera and RAW controls share a viewport. Title through Tray
// are safe-area relative. Each tool set uses its own scroll content origin.
struct PreviewLayout {
  enum Part {
    Title, Status, Stage, Tray,
    Preview, Jpeg, Hlg, Raw, Live, HlgChart, PqChart, ToneMap,
    Exposure, Warmth, Highlights, Shadows, Slider, Hdr, Clear, Reset, Dng, Png, Count
  };
  using Rect = CameraViewport::Rect;
  std::array<Rect, Count> frames{};
  int content_height = 0;

  static const char *label(int part) {
    static constexpr const char *names[] = {
      "Camera & HDR", "On-device preview  /  No automatic saving", nullptr, nullptr,
      "Preview", "JPEG", "10-bit HLG", "RAW", "Live HDR", "HLG chart", "PQ chart", "Tone map HDR to SDR",
      "Exposure", "Warmth", "Highlights", "Shadows", nullptr, "HDR",
      "Clear", "Reset", "Save original DNG", "Save PNG"
    };
    static_assert(sizeof(names) / sizeof(*names) == Count);
    return part >= 0 && part < Count ? names[part] : nullptr;
  }

  static PhotoLayout::Style style(int part) {
    if (part < 0 || part >= Count) return {};
    const bool primary = part == Preview || part == Dng || part == Png;
    const int role = part <= Stage ? PhotoLayout::Title + part :
                     primary ? PhotoScreen::Shutter : PhotoScreen::Toggle;
    auto style = PhotoLayout::style(PhotoScreen::Idle, role);
    style.text = label(part);
    return style;
  }

  static PreviewLayout measure(int width, int height, int text_percent = 100) {
    PreviewLayout out;
    const CameraViewport v(width, height, text_percent);
    if (!v.valid()) return out;
    auto &frames = out.frames;
    const int gap = v.gap, panel = v.panel;
    const int rows = panel >= 480 * v.scale / 100 ? 3 :
                     panel >= 380 * v.scale / 100 ? 4 : 5;
    // RAW metadata may wrap before the output path on a separate line.
    const int lines = panel < 280 * v.scale / 100 ? 3 : 2;
    const int status = 20 * lines * v.scale / 100;
    // Keep at least a full touch row and a visible image in a short window.
    // Overflow belongs to the tools, never to the preview surface.
    const int reserve = v.side ? status : std::max(status + std::min(120, v.room / 2), v.room / 3);
    const int budget = std::clamp(v.room - reserve - 2 * gap, std::min(48, v.room), v.room);
    const int button = std::clamp((budget + gap) / rows - gap, 48, 56);
    const int step = button + gap;
    out.content_height = rows * step - gap;
    const int visible = std::min(out.content_height, budget);
    v.place(visible, frames[Title], frames[Status], frames[Stage], frames[Tray], lines);

    auto cell = [&](int part, int row, int start, int end, int units) {
      const int x = (panel + gap) * start / units;
      frames[part] = {x, row * step, (panel + gap) * end / units - gap - x, button};
    };
    auto grid = [&](int first, int count, int row, int columns) {
      for (int i = 0; i < count; ++i)
        cell(first + i, row + i / columns, i % columns, i % columns + 1, columns);
    };
    grid(Preview, 4, 0, rows == 3 ? 4 : 2);
    if (rows == 5) {
      cell(Live, 2, 0, 1, 1);
      grid(HlgChart, 2, 3, 2);
    } else {
      grid(Live, 3, rows - 2, 3);
    }
    cell(ToneMap, rows - 1, 0, 1, 1);

    grid(Exposure, 4, 0, rows == 5 ? 2 : 4);
    const int adjustment = rows == 5 ? 2 : 1;
    const int toggle = std::min(panel / 2, 72 * v.scale / 100);
    frames[Slider] = {0, adjustment * step, std::max(0, panel - toggle - gap), button};
    frames[Hdr] = {panel - toggle, adjustment * step, toggle, button};
    if (rows == 3) {
      cell(Clear, 2, 0, 2, 10);
      cell(Reset, 2, 2, 4, 10);
      cell(Dng, 2, 4, 8, 10);
      cell(Png, 2, 8, 10, 10);
    } else {
      grid(Clear, 2, rows - 2, 2);
      cell(Dng, rows - 1, 0, 3, 5);
      cell(Png, rows - 1, 3, 5, 5);
    }
    return out;
  }
};
} // namespace gUIkits::mobile
