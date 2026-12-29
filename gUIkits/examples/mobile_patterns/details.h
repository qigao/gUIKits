#pragma once
#include <gUIkits/interaction/swipe_reveal.h>
#include <gUIkits/motion/layout.h>
#include <gUIkits/motion/spring.h>
#include "layout.h"
#include "tokyo_route.h"
#include <algorithm>
#include <cmath>
#include <gUIkits/interaction/navigation.h>
#include <gUIkits/interaction/pan_zoom.h>
#include <gUIkits/interaction/refresh_scroll.h>
#include <gUIkits/interaction/snap_sheet.h>

namespace patterns {
struct Frame {
  float x, y, w, h;
  static Frame hotel_thumbnail(int index) {
    return index == 2 ? Frame{19, 7, 211, 122} : Frame{236, index == 1 ? 7.f : 70.f, 97, 59};
  }
  Frame photo_crop() const {
    const auto cover = gUIkits::interaction::PanZoom::Layout::cover(w, h, 1080, 660);
    return {x + (w - cover.content_width) / 2, y + (h - cover.content_height) / 2,
            cover.content_width, cover.content_height};
  }
  Frame interpolate(Frame b, float t) const {
    return gUIkits::motion::SharedElement<Frame>{*this, b}.sample(t);
  }
};

inline constexpr RoutePoint hotel_pins[] = {{127, 72}, {107, 29}, {142, 104}};
inline constexpr RoutePoint stops[] = {bus_route[0], bus_route[std::size(bus_route) - 1]};

// List geometry in viewport units. The scrollable region sits between two
// stationary toolbars, including when a landscape viewport fits only one row.
struct StayLayout {
  static constexpr float top = 64, collapse = 62, action = 88, first = 194;
  float left, right, width, footer, rowHeight, imageWidth;
  StayLayout(float w, float h) {
    width = std::max(1.f, std::min(w - 32, 480.f));
    left = (w - width) / 2;
    right = left + width;
    footer = std::max(top + 1, h - (h < 520 ? 76 : 100));
    rowHeight = std::clamp((footer - first - 48) / 3, 112.f, 150.f);
    imageWidth = std::clamp(width * .34f, 88.f, 150.f);
  }
  float row(int i) const { return first + (rowHeight + 14) * i; }
  void configure(gUIkits::interaction::RefreshScroll &scroll) const {
    scroll.resize(row(2) + rowHeight + 20 - top, footer - top, collapse);
  }
  void reveal(gUIkits::interaction::RefreshScroll &scroll, int index) const {
    const float y = row(index), bottom = y + rowHeight;
    if (y - scroll.offset() < top + 8)
      scroll.jump(y - top - 8);
    else if (bottom - scroll.offset() > footer - 8)
      scroll.jump(std::min(y - top - 8, bottom - footer + 8));
  }
  int hit(float x, float y, float scroll) const {
    if (x < left || x >= right || y < top || y >= footer) return -1;
    for (int i = 0; i < 3; ++i)
      if (y + scroll >= row(i) && y + scroll < row(i) + rowHeight)
        return i;
    return -1;
  }
};

struct Detail {
  enum Drag { Idle, Pending, Sheet, Map, Page, Dismiss, Pan, Card, Adjust, Held, ScrollList, SwipeRow };
  Tile origin = Count, returnTo = Count;
  bool open = false, menu = false;
  bool active() const { return origin != Count; }
  bool photo() const { return origin == Explore || origin == Hotel; }
  // The wallet and photo viewer animate over the stage's theme color.
  // Other details crossfade with the board until the transition settles.
  bool covers_board() const {
    return active() && (origin == Pass || photo() || transition.position == 1);
  }
  int zoom_percent() const { return int(std::round(camera.zoom * 100)); }
  bool hotelMap = false;
  bool stays() const { return origin == Actions && !hotelMap; }
  gUIkits::interaction::RefreshScroll list;
  gUIkits::interaction::SwipeReveal swipe{StayLayout::action};
  int swiped = -1, pressed = -1, listAnchor = -1;
  bool stoppingList = false;
  bool map() const { return origin == Route || hotelMap; }
  bool extra() const {
    return origin == Alert || stays() || origin == Bag;
  }
  gUIkits::interaction::SnapSheet sheet;
  gUIkits::motion::Spring transition, selected, page, drop;
  int stop = 0, image = 0, pass = -1, highlighted = 0;
  gUIkits::interaction::PanZoom camera;
  float routeProgress = 0;
  static constexpr float loadingDuration = 920;
  float loadingMs = 0;
  float startX = 0, startY = 0, initialX = 0, initialY = 0, held = 0;
  float lastTap = -1000, tapX = 0, tapY = 0;
  Drag drag = Idle;
  void resetZoom() { camera = {}; }
  void resize(float w, float h) {
    if (origin == Actions)
      StayLayout(w, h).configure(list);
    if (hotelMap) {
      const float expanded = std::min(480.f, std::max(112.f, h - 160));
      sheet.resize(std::min(112.f, expanded), std::min(254.f, expanded * .68f), expanded, 480);
    } else {
      sheet.resize(std::min(128.f, h * .32f), std::min(358.f, h * .46f),
                   std::min(530.f, std::max(h * .52f, h - 166)), 616);
    }
    resetZoom();
  }
  float mapHeight(float h) const { return h - sheet.height() + 20; }
  Frame fit(float w, float h) const {
    const float z = std::min(w / 1080, std::max(1.f, h - 148) / 660);
    return {(w - 1080 * z) / 2, (h - 660 * z) / 2, 1080 * z, 660 * z};
  }
  gUIkits::interaction::PanZoom::Layout layout(float w, float h) const {
    if (photo()) {
      const auto f = fit(w, h);
      return {w, h, f.w, f.h};
    }
    return gUIkits::interaction::PanZoom::Layout::cover(w, mapHeight(h), 276, 142);
  }
  Frame viewport(float w, float h) const {
    auto f = camera.bounds(layout(w, h));
    return {f.x, f.y, f.w, f.h};
  }
  void showStop(float w, float h) {
    if (!map() || drag == Map)
      return;
    const auto pin = hotelMap ? hotel_pins[stop] : stops[stop];
    const float side = hotelMap ? 48.f : 30.f;
    camera.reveal(layout(w, h), pin.x / 276, pin.y / 142,
                  {side, 74, w - 2 * side, mapHeight(h) - 146});
  }
  float cardWidth(float w, float h) const {
    return std::max(1.f, std::min({w - 36, 394.f, std::max(180.f, (h - 134) * .92f)}));
  }
  Frame menuFrame(float w, float h) const {
    const float cw = cardWidth(w, h);
    return {(w + cw) / 2 - 201, std::max(76.f, (h - cw * 1.02f) / 2 - 46), 192, 100};
  }
  float stackY(float h) const { return std::max(86.f, (h - 654) * .38f + 86); }
  float spacing(float h) const { return std::clamp((h - 370) / 2, 48.f, 94.f); }
  int hitPass(float y, float h) const {
    return std::clamp(int((y - stackY(h)) / spacing(h)), 0, 2);
  }
};
} // namespace patterns
