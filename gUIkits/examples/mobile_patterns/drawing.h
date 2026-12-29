#pragma once
#include "gallery.h"
#include <algorithm>
#include <cmath>
#include <gUIkits/render_command.h>

namespace patterns {
using namespace gUIkits;
using std::to_string;
namespace {
constexpr unsigned white = 0xffffff, blue = 0x1377ff, navy = 0x075bcd, green = 0x17b777,
                   orange = 0xff8734, purple = 0x7961db, pink = 0xf24968, teal = 0x08a7a5;
Color rgb(unsigned c, float a = 1) {
  return {float(c >> 16) / 255, float(c >> 8 & 255) / 255, float(c & 255) / 255, a};
}
Paint color(unsigned c, float a = 1) { return Paint::solid(rgb(c, a)); }
enum Icon {
  Plane,
  UploadIcon,
  Check,
  Person,
  BagIcon,
  Coffee,
  Bike,
  Palette,
  Sunrise,
  SearchIcon,
  Bell,
  Swap,
  Heart,
  Wifi,
  CalendarIcon,
  Arrow,
  Star,
  Clock,
  Pin,
  Sun,
  CloudIcon,
  Bolt,
  Copy,
  Grip,
  UTurn,
  Trash,
  Share,
  Car
};
constexpr const char *paths[] = {
    "M2 10 L4 8 L10 10 L17 3 Q20 0 22 3 Q23 5 20 8 L14 13 L16 21 L14 23 L10 16 L6 19 L6 22 L4 22 "
    "L2 18 L1 16 L4 16 L8 13 Z",
    "M12 16 V3 M6 9 L12 3 L18 9 M3 15 V21 H21 V15",
    "M3 12 L9 18 L21 5",
    "M5 22 V19 Q5 14 12 14 Q19 14 19 19 V22 M12 3 C18 3 18 12 12 12 C6 12 6 3 12 3 Z",
    "M6 7 H18 Q20 7 20 10 V19 Q20 21 18 21 H6 Q4 21 4 19 V10 Q4 7 6 7 Z M9 7 V3 H15 V7 M9 11 V17 "
    "M15 11 V17",
    "M3 8 H17 V16 Q17 21 12 21 H8 Q3 21 3 16 Z M17 9 H19 Q24 12 20 15 H17 M6 2 V5 M10 2 V5 M14 2 "
    "V5",
    "M5 12 C11 12 11 21 5 21 C-1 21 -1 12 5 12 M19 12 C25 12 25 21 19 21 C13 21 13 12 19 12 M11 17 "
    "V12 L7 10 L12 5 L16 9 H21 M16 2 L18 4",
    "M12 22 C-2 22 -1 2 12 2 C24 2 25 16 17 15 C9 14 18 22 12 22 Z M6 12 H8 M8 7 H10 M13 6 H15 M17 "
    "10 H19",
    "M2 19 H22 M6 16 C6 8 18 8 18 16 M12 2 V8 M9 5 L12 2 L15 5 M2 10 L5 12 M19 12 L22 10",
    "M10 3 C20 3 20 17 10 17 C0 17 0 3 10 3 Z M15 15 L22 22",
    "M12 4 Q5 4 5 12 L3 17 H21 L19 12 Q19 4 12 4 Z M10 20 Q12 23 14 20 M12 2 V4",
    "M3 8 H21 L17 4 M21 16 H3 L7 20",
    "M12 21 L4 13 C-3 5 8 0 12 7 C16 0 27 5 20 13 Z",
    "M2 8 Q12 0 22 8 M5 12 Q12 6 19 12 M8 16 Q12 12 16 16 M11 20 H13",
    "M3 5 H21 V21 H3 Z M3 10 H21 M8 2 V8 M16 2 V8 M7 15 H10 M13 15 H16",
    "M8 4 L16 12 L8 20",
    "M12 1 L15 8 L23 9 L17 15 L19 23 L12 19 L5 23 L7 15 L1 9 L9 8 Z",
    "M12 2 C25 2 25 22 12 22 C-1 22 -1 2 12 2 M12 6 V12 L16 15",
    "M12 22 C9 19 4 14 4 10 C4 5 8 2 12 2 C16 2 20 5 20 10 C20 14 15 19 12 22 Z M12 7 C16 7 16 13 "
    "12 13 C8 13 8 7 12 7 Z",
    "M12 6 C20 6 20 18 12 18 C4 18 4 6 12 6 M12 1 V4 M12 20 V23 M1 12 H4 M20 12 H23 M4 4 L6 6 M18 "
    "18 L20 20 M4 20 L6 18 M18 6 L20 4",
    "M6 19 C0 19 0 10 5 10 C6 2 18 3 18 11 C24 11 24 19 18 19 Z",
    "M14 2 L4 14 H11 L10 22 L21 9 H14 Z",
    "M8 8 H21 V21 H8 Z M4 16 H3 V3 H16 V4",
    "M8 5 H10 M14 5 H16 M8 12 H10 M14 12 H16 M8 19 H10 M14 19 H16",
    "M8 4 L3 9 L8 14 M3 9 H15 C23 9 23 19 15 19 H10",
    "M3 6 H21 M6 7 L7 21 H17 L18 7 M9 6 V3 H15 V6 M10 10 V17 M14 10 V17",
    "M6 12 L18 5 M6 12 L18 19 M5 10 H7 V14 H3 V10 Z M16 3 H20 V7 H16 Z M16 17 H20 V21 H16 Z",
    "M2 17 V11 L5 5 H19 L22 11 V17 H2 M3 11 H21 M5 14 H8 M16 14 H19 M5 17 V21 M19 17 V21"};

struct Draw {
  RenderCommandList &out;
  Box &box;
  const BoardPalette &ui;

  // Preserve the offline map projection and dim only the raster layer.
  void map_image(const std::string &src, Frame view) {
    out.draw_image(src, view.x, view.y, view.w, view.h);
    if (ui.dark)
      rect(view.x, view.y, view.w, view.h, 0, 0x09162c, .64f);
  }

  // The 1080×660 destination and 720×440 room photos have the same aspect.
  // Use one crop at either end of a shared transition, including in the strip.
  void photo(const std::string &src, Frame frame, float radius, bool dim = false) {
    if (frame.w <= 0 || frame.h <= 0)
      return;
    const auto image = frame.photo_crop();
    out.save();
    if (radius > 0)
      out.clip_rounded_rect(frame.x, frame.y, frame.w, frame.h, radius, true);
    else
      out.clip_rect(frame.x, frame.y, frame.w, frame.h);
    out.draw_image(src, image.x, image.y, image.w, image.h);
    if (dim)
      rect(frame.x, frame.y, frame.w, frame.h, 0, 0x15161a, .30f);
    out.restore();
  }

  void rect(float x, float y, float w, float h, float r, unsigned c, float a = 1) {
    if (w > 0 && h > 0)
      out.draw_rect(x, y, w, h, r, color(c, a), Paint::none(), 0);
  }
  void border(float x, float y, float w, float h, float r, unsigned c, float b = 1) {
    out.draw_rect(x, y, w, h, r, Paint::none(), color(c), b);
  }
  void line(float x, float y, float xx, float yy, unsigned c, float width = 1) {
    out.draw_line(x, y, xx, yy, color(c), width);
  }
  void dot(float x, float y, float r, unsigned c, float a = 1) {
    out.draw_circle(x, y, r, color(c, a), Paint::none(), 0);
  }
  void card(float x, float y, float w, float h, float r = 14,
            std::optional<unsigned> fill = {}, float depth = 1) {
    const unsigned c = fill.value_or(ui.surface);
    const bool primary = c == ui.primary;
    out.set_shadow(
        graphics::Shadow::drop(0, 5 * depth, 12 * depth,
                               rgb(primary ? c : 0x101728, primary ? .22f : (ui.dark ? .2f : .045f) * depth)));
    rect(x, y, w, h, r, c);
    out.clear_shadow();
    out.draw_rect(x, y, w, h, r, Paint::none(), color(ui.ink, .065f), .8f);
  }
  // Redraw only the declared background under the mask. The tint, rim
  // and controls come after restore so they never inherit the filter.
  template <class PaintBackground>
  void frost(Frame r, float radius, float tint, PaintBackground background) {
    const auto &caps = out.capabilities();
    if (!caps.rounded_clip || !caps.blur) {
      card(r.x, r.y, r.w, r.h, radius, ui.surface);
      return;
    }
    out.save();
    out.set_shadow(graphics::Shadow::drop(0, 4, 13, rgb(0x152339, .18f)));
    rect(r.x, r.y, r.w, r.h, radius, ui.surface);
    out.clear_shadow();
    out.clip_rounded_rect(r.x, r.y, r.w, r.h, radius);
    out.save();
    out.set_blur(graphics::BlurFilter{10.f});
    background();
    out.restore();
    if (ui.dark)
      fade(r.x, r.y, r.w, r.h, ui.well, ui.surface, .88f, .80f);
    else
      fade(r.x, r.y, r.w, r.h, white, 0xf5f9ff, tint + .13f, tint);
    out.restore();
    out.draw_rect(r.x + .5f, r.y + .5f, r.w - 1, r.h - 1, radius - .5f, Paint::none(),
                  color(white, ui.dark ? .20f : .83f), 1);
  }

  void map_toolbar(const std::string &src, Frame view, float w, bool hotels) {
    auto map = [&] { map_image(src, view); };
    frost({12, 12, hotels ? 147.f : 44.f, 44}, 22, .54f, map);
    frost({w - 102, 12, 90, 44}, 22, .54f, map);
    map_dividers(w, hotels);
  }

  void wallet_divider(Frame r) {
    line(r.x + 16, r.y + 50, r.x + r.w - 16, r.y + 50, ui.dark ? ui.muted : 0xc6d3e2);
  }

  void map_dividers(float w, bool hotels) {
    line(w - 57, 24, w - 57, 44, ui.dark ? ui.muted : 0xc0cbd6);
    if (hotels)
      line(61, 24, 61, 44, ui.dark ? ui.muted : 0xc0cbd6);
  }

  void text(const std::string &s, float x, float y, float size = 12, std::optional<unsigned> c = {},
            bool bold = false, float alignment = 0) {
    if (s.empty())
      return;
    constexpr auto family = "sans-serif, cjk";
    float width = 0;
    if (alignment != 0)
      box.measure_text_width(s, family, size, bold, width);
    out.draw_text(s, x - width * alignment, y - size * .51f, family, size, bold, rgb(c.value_or(ui.ink)));
  }
  void mid(const std::string &s, float x, float y, float size = 12, std::optional<unsigned> c = {},
           bool bold = false) {
    text(s, x, y, size, c, bold, .5f);
  }
  void right(const std::string &s, float x, float y, float size = 12, std::optional<unsigned> c = {},
             bool bold = false) {
    text(s, x, y, size, c, bold, 1);
  }
  void icon(Icon i, float x, float y, float size, std::optional<unsigned> c = {}, float rotation = 0,
            float stroke = 1.9f) {
    out.save();
    out.translate(x, y);
    out.rotate(rotation);
    out.scale(size / 24, size / 24);
    out.translate(-12, -12);
    if (i == Plane || i == Star)
      out.fill_path(paths[i], color(c.value_or(ui.ink)));
    else
      out.stroke_path(paths[i], color(c.value_or(ui.ink)), stroke);
    out.restore();
  }
  void badge(Icon i, float x, float y, float size, unsigned c) {
    rect(x - size / 2, y - size / 2, size, size, size * .29f, c);
    icon(i, x, y, size * .58f, white);
  }
  void toggle(float x, float y, bool enabled) {
    rect(x, y, 34, 20, 10, enabled ? green : ui.line);
    dot(x + (enabled ? 24 : 10), y + 10, 8, white);
  }
  void fade(float x, float y, float w, float h, unsigned a, unsigned b, float alpha = 1,
            float beta = 1) {
    graphics::LinearGradient g(x / 100, y / 100, x / 100, (y + h) / 100);
    g.add_stop(0, rgb(a, alpha));
    g.add_stop(1, rgb(b, beta));
    out.draw_rect(x, y, w, h, 0, Paint(g), Paint::none(), 0);
  }
};
std::string two(int n) { return (n < 10 ? "0" : "") + to_string(n); }
} // namespace
} // namespace patterns
