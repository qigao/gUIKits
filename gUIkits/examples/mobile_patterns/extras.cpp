#include <gUIkits/interaction/swipe_reveal.h>
#include "drawing.h"

namespace patterns {
namespace {
constexpr int fares[] = {1920, 1680, 1740, 1870, 1920, 1690, 1620, 1450, 1560, 1480,
                         1390, 1320, 1490, 1560, 1670, 1470, 1420, 1580, 1590, 1670,
                         1780, 1540, 1590, 1390, 1280, 1320, 1490, 1340, 1370, 1240};
constexpr int rates[] = {860, 720, 1080};
constexpr const char *amenities[] = {"含早餐  ·  海景", "步行至车站 6 分钟", "整套出租  ·  可做饭"};
constexpr const char *ratings[] = {"4.87", "4.93", "4.81"};
struct HotelSheet {
  float top, width, left, scroll, footer;
  HotelSheet(const Detail &v, float w, float h)
      : top(h - v.sheet.height()), width(std::min(w - 32, 480.f)), left((w - width) / 2),
        scroll(v.sheet.scroll()), footer(v.sheet.height() >= 204 ? h - 86 : h) {}
  float row(int index) const { return top + 58 + 110 * index - scroll; }
};
constexpr const char *hotels[] = {"悬崖边的小旅馆", "新宿庭院酒店", "东京湾度假屋"};
constexpr const char *tracks[] = {"雪线之上", "流沙", "蓝色海岸"};
constexpr const char *locations[] = {"富士山  ·  山间晨雾", "鸟取  ·  黄昏沙丘",
                                     "东京湾  ·  岛屿漫步"};
constexpr const char *covers[] = {"peaks.jpg", "dunes.jpg", "island.jpg"};
constexpr unsigned backdrop[] = {0x316daa, 0xaa573b, 0x126c78};
constexpr unsigned deep[] = {0x0e203d, 0x341921, 0x081d2e};
struct Stage {
  float scale, x, y;
  Stage(float w, float h) {
    scale = std::min({(w - 8) / 360, (h - 80) / 614, 1.35f});
    scale = std::max(scale, .1f);
    x = (w - 360 * scale) / 2;
    y = (h - 614 * scale + 54) / 2;
  }
};
std::string duration(int seconds) { return to_string(seconds / 60) + ":" + two(seconds % 60); }
} // namespace
void Gallery::track(int step) {
  track_ = (track_ + step + 3) % 3;
  played_ = 0;
  refresh(Bag);
  dirty_detail();
}

void Gallery::prepare_cover(int index) {
  auto palette = sample_cover(assets + covers[index]);
  // Retain spatial variation from the cover. Increase saturation, then
  // darken the bottom rows behind the playback controls.
  constexpr float light[] = {.66f, .40f, .81f, .33f, .48f, .29f, .28f, .15f, .32f};
  constexpr int source[] = {0, 4, 2, 6, 1, 8, 5, 7, 3};
  auto sampled = palette;
  for (int i = 0; i < 9; ++i) {
    const auto &c = sampled[source[i]];
    const float grey = (c.r + c.g + c.b) / 3;
    auto tone = [&](float channel) {
      return std::clamp(grey + (channel - grey) * 1.85f, 0.f, 1.f) * light[i];
    };
    const auto accent = rgb(i < 5 ? backdrop[index] : deep[index]);
    palette[i] =
        Mesh::mix({tone(c.r), tone(c.g), tone(c.b)}, accent, i == 1 || i == 7 ? .5f : .24f);
  }
  palettes_[index] = palette;
}

// Sampling uses the renderer's path cache. The photo strip, carousel and
// player share these three images. Never enqueue a frame just to warm them.
void Gallery::prepare_idle_photo() {
  if (!sample_cover || showing_detail() || searching_ || drag_ >= 0 || !in_view(Explore))
    return;
  for (int step = 1; step < 3; ++step) {
    const int next = (slide_ + step) % 3;
    if (!palettes_[next]) {
      prepare_cover(next);
      return;
    }
  }
}

bool Gallery::update_mesh(float ms, bool reduced) {
  if (detail_.origin != Bag || !detail_.open || !sample_cover || !upload_mesh)
    return false;
  constexpr float blend_ms = 420;
  const bool switched = track_ != mesh_track_;
  if (switched) {
    if (!palettes_[track_])
      prepare_cover(track_);
    previous_palette_ = mesh_.colors;
    mesh_age_ = mesh_track_ < 0 ? blend_ms : 0;
    mesh_track_ = track_;
  }
  const bool moving = playing_ && !reduced;
  const bool reset = reduced && mesh_phase_ != 0;
  if (!switched && !moving && !reset && mesh_age_ >= blend_ms)
    return false;
  mesh_elapsed_ += ms;
  if (moving)
    mesh_phase_ = std::fmod(mesh_phase_ + ms * .00048f, 6.2831853f);
  if (reduced)
    mesh_phase_ = 0;
  // Do not re-upload an image at the display refresh rate for a slow color drift.
  if (!switched && !reduced && mesh_elapsed_ < 1000.f / 24)
    return true;
  mesh_age_ = reduced ? blend_ms : std::min(blend_ms, mesh_age_ + mesh_elapsed_);
  mesh_elapsed_ = 0;
  const float t = mesh_age_ / blend_ms;
  for (int i = 0; i < 9; ++i)
    mesh_.colors[i] =
        Mesh::mix(previous_palette_[i], (*palettes_[mesh_track_])[i], t * t * (3 - 2 * t));
  mesh_.center_x = .5f + .22f * std::sin(mesh_phase_);
  mesh_.center_y = .48f + .15f * std::sin(2 * mesh_phase_ + .55f);
  mesh_.rasterize(mesh_pixels_);
  upload_mesh(mesh_source, mesh_pixels_);
  dirty_detail();
  return moving || mesh_age_ < blend_ms;
}

void Gallery::paint_extra(RenderCommandList &out, const Detail &v) const {
  if (v.stays()) {
    paint_stays(out, v);
    return;
  }
  const auto kind = v.origin;
  Stage s(width_, height_);
  const auto &ui = palette();
  Draw d{out, *box_, ui};
  const float progress = std::clamp(float(v.transition.position), 0.f, 1.f);
  out.save();
  out.set_global_alpha(progress);
  if (kind == Bag) {
    if (mesh_track_ >= 0)
      out.draw_image(mesh_source, 0, 0, width_, height_);
    else
      d.fade(0, 0, width_, height_, backdrop[track_], deep[track_]);
    graphics::LinearGradient scrim(0, 0, 0, height_ / 100);
    scrim.add_stop(0, rgb(0x080e18, .36f));
    scrim.add_stop(.24f, rgb(0x080e18, 0));
    scrim.add_stop(.38f, rgb(0x080e18, 0));
    scrim.add_stop(1, rgb(0x080e18, .48f));
    out.draw_rect(0, 0, width_, height_, 0, Paint(scrim), Paint::none(), 0);
  } else
    d.rect(0, 0, width_, height_, 0, ui.canvas);
  d.mid(kind == Bag ? "旅途音乐" : "票价走势",
        width_ / 2, 34, 17, kind == Bag ? white : ui.ink, true);
  out.translate(s.x, s.y + (1 - progress) * 80);
  out.scale(s.scale, s.scale);
  if (kind == Bag) {
    const float size = playing_ ? 300 : 270;
    const auto &bag = get(Bag);
    const float a = scale_[Bag];
    Frame tiny = {(bag.absolute_x() + 75 * a - s.x) / s.scale,
                  (bag.absolute_y() + 4 * a - s.y) / s.scale, 23 * a / s.scale, 23 * a / s.scale};
    auto r = tiny.interpolate({180 - size / 2, 162 - size / 2, size, size}, progress);
    d.card(r.x, r.y, r.w, r.h, 21, deep[track_], 1.8f);
    out.save();
    out.clip_rounded_rect(r.x, r.y, r.w, r.h, 24, true);
    out.draw_image(assets + covers[track_], r.x - r.w * .318f, r.y, r.w * 1.636f, r.h);
    out.restore();
    d.text(tracks[track_], 27, 352, 23, white, true);
    d.text(locations[track_], 27, 380, 14, 0xe0e6f4);
    for (int i = 0; i < 5; i++) {
      float b = playing_ && !reduced_motion_ ? 6 + 18 * std::abs(std::sin(i * 2.3f + played_ * 4))
                                             : 6 + (i % 3) * 4;
      d.rect(296 + i * 7, 365 - b / 2, 4, b, 2, white);
    }
    d.rect(28, 415, 304, 5, 2.5, white, .24f);
    d.rect(28, 415, 304 * played_ / 213, 5, 2.5, white);
    d.dot(28 + 304 * played_ / 213, 417, 5, white);
    d.text(duration(int(played_)), 28, 438, 12, white);
    d.right("-" + duration(213 - int(played_)), 332, 438, 12, white);
    d.dot(180, 493, 39, white, .13f);
    d.dot(180, 493, 34, white);
    if (!playing_)
      out.fill_path("M172 479 L195 493 L172 507 Z", color(deep[track_]));
    else
      for (int x : {170, 183})
        d.rect(x, 481, 7, 24, 2, deep[track_]);
    for (int i : {-1, 1}) {
      out.save();
      out.translate(180 + i * 92, 493);
      out.scale(i, 1);
      out.fill_path("M-13 -10 L2 0 L-13 10 Z M1 -10 L16 0 L1 10 Z", color(white));
      out.restore();
    }
    for (int x : {30, 327}) {
      out.save();
      out.translate(x, 557);
      out.fill_path("M-8 -3 H-4 L1 -8 V8 L-4 3 H-8 Z", color(white));
      if (x > 30)
        out.stroke_path("M4 -4 Q8 0 4 4 M7 -7 Q14 0 7 7", color(white), 1.6f);
      out.restore();
    }
    d.rect(54, 555, 252, 4, 2, white, .26f);
    d.rect(54, 555, 252 * volume_, 4, 2, white);
    d.dot(54 + 252 * volume_, 557, 7, white);
    d.mid("界面演示  ·  无音频", 180, 597, 12, 0xd1d9e5);
  } else if (kind == Alert) {
    d.card(7, 15, 346, 419, 23);
    d.text("上海  →  东京", 25, 48, 19, ui.ink, true);
    d.right("单人往返", 332, 48, 12, ui.secondary);
    d.text(money(fares[fare_day_]), 24, 98, 38, ui.ink, true);
    d.right("12 月 " + to_string(fare_day_ + 1) + " 日", 332, 102, 14, ui.secondary);
    auto x = [&](int i) { return 26 + 304.f * (i - 30 + fare_days_) / (fare_days_ - 1); };
    auto y = [&](int i) { return 323 - (fares[i] - 1200) * .22f; };
    for (int row = 0; row < 4; row++)
      d.line(26, 153 + row * 57, 330, 153 + row * 57, ui.line);
    out.save();
    out.clip_rect(25, 130, 306, 200);
    std::string area = "M26 330";
    for (int i = 30 - fare_days_; i < 30; i++)
      area += " L" + to_string(x(i)) + " " + to_string(y(i));
    out.fill_path(area + " L330 330 Z", color(ui.accent, .08f));
    for (int i = 31 - fare_days_; i < 30; i++) {
      float xa = x(i - 1), xb = x(i), ya = y(i - 1), yb = y(i);
      d.line(xa, ya, xb, yb, ui.accent, 3);
      d.dot(xa, ya, 1.5f, ui.accent);
    }
    out.restore();
    const float xx = x(fare_day_), yy = y(fare_day_);
    d.line(xx, 143, xx, 330, 0x8caada);
    d.dot(xx, yy, 7, ui.accent);
    d.dot(xx, yy, 3.5, white);
    d.text("12/" + to_string(31 - fare_days_), 25, 348, 12, ui.muted);
    d.right("12/30", 330, 348, 12, ui.muted);
    d.rect(23, 376, 314, 42, 13, ui.well);
    for (int i = 0; i < 3; i++) {
      const int n = i == 0 ? 7 : i == 1 ? 14 : 30;
      if (n == fare_days_)
        d.card(26 + i * 103, 379, 102, 36, 10, ui.raised, .6f);
      d.mid(to_string(n) + " 天", 77 + i * 103, 397, 14, n == fare_days_ ? ui.ink : ui.secondary, true);
    }
    d.card(7, 451, 346, 90, 20);
    d.icon(Bell, 36, 496, 22, ui.accent);
    d.text("降价提醒", 61, 484, 16, ui.ink, true);
    d.text("低于 ¥2,200 时提醒", 61, 508, 13, ui.muted);
    d.toggle(287, 486, alerts_);
    d.mid("左右滑动查看每日价格  ·  示例数据", 180, 576, 13, ui.secondary);
  }
  out.restore();
}

void Gallery::paint_stays(RenderCommandList &out, const Detail &v) const {
  const auto &ui = palette();
  Draw d{out, *box_, ui};
  const StayLayout l(width_, height_);
  const float t = v.list.collapse(), pull = v.list.pull();
  const float x = l.left, w = l.width, h = l.rowHeight;
  const float shift = pull - v.list.offset();
  const float mid = width_ / 2;
  const float text = x + l.imageWidth + 23;
  const float progress = std::clamp(float(v.transition.position), 0.f, 1.f);
  out.save();
  out.set_global_alpha(progress);
  d.rect(0, 0, width_, height_, 0, ui.canvas);
  out.translate(0, (1 - progress) * 32);
  // The same title moves into the space between close and map.
  const float compactX = (width_ - 92) / 2;
  d.text("东京住宿", x + 2 + t * (compactX - x - 2), 91 - 57 * t, 30 - 13 * t, ui.ink, true, t * .5f);
  if (t < .5f) {
    out.save();
    out.set_global_alpha(progress * (1 - 2 * t));
    const auto count = std::count(favorites_.begin(), favorites_.end(), true);
    d.right(count ? to_string(count) + " 家已收藏" : "3 家可选", l.right - 3, 96 - 57 * t,
            13, ui.secondary);
    out.restore();
  }
  out.save();
  out.clip_rect(0, l.top, width_, l.footer - l.top);
  if (pull > 24 && !v.loadingMs) {
    const float y = 126 + pull / 2;
    const unsigned tone = v.list.armed() ? ui.accent : ui.secondary;
    d.icon(Arrow, mid - 47, y, 15, tone, 90 + 180 * v.list.progress());
    d.mid(v.list.armed() ? "松开刷新" : "下拉刷新", mid + 8, y, 14, tone, true);
  }
  out.translate(0, shift);
  d.card(x, 126, w, 50, 16);
  d.icon(CalendarIcon, x + 23, 151, 19, ui.accent);
  d.text(stay_dates(), x + 43, 151, 15, ui.ink, true);
  d.right(people_ + " 人  ·  " + to_string(nights()) + " 晚", l.right - 31, 151, 14,
          ui.secondary);
  d.icon(Arrow, l.right - 17, 151, 12, ui.accent);
  // The three loading cards use a single gradient surface on mobile.
  std::string placeholders;
  auto bar = [&](float left, float top, float width, float height, float r) {
    auto point = [&](float u, float v) {
      return to_string(int(left + u)) + " " + to_string(int(top + v)) + " ";
    };
    placeholders += "M" + point(r, 0) + "L" + point(width - r, 0) + "Q" + point(width, 0) +
                    point(width, r) + "L" + point(width, height - r) + "Q" + point(width, height) +
                    point(width - r, height) + "L" + point(r, height) + "Q" + point(0, height) +
                    point(0, height - r) + "L" + point(0, r) + "Q" + point(0, 0) + point(r, 0) + "Z ";
  };
  for (int i = 0; i < 3; ++i) {
    const float y = l.row(i);
    if (y + shift + h <= l.top || y + shift >= l.footer) continue;
    if (v.loadingMs > 0) {
      d.card(x, y, w, h, 20);
      bar(x + 9, y + 9, l.imageWidth, h - 18, 14);
      bar(text, y + 20, i == 1 ? 88 : 110, 16, 7);
      bar(text, y + 50, i == 2 ? 114 : 84, 11, 5);
      bar(text, y + h - 36, 70, 15, 7);
      bar(l.right - 34, y + 18, 18, 18, 9);
      continue;
    }
    const float offset = v.swiped == i ? v.swipe.offset() : 0;
    out.save();
    if (offset > 0) {
      out.clip_rounded_rect(x, y, w, h, 20, true);
      const float center = l.right - StayLayout::action / 2;
      d.rect(l.right - offset - 22, y, offset + 22, h, 0, favorites_[i] ? 0x556279 : 0xd52e59);
      if (offset > 30) {
        d.icon(Heart, center, y + h / 2 - 13, 22, white);
        d.mid(favorites_[i] ? "取消收藏" : "收藏", center, y + h / 2 + 16, 14, white, true);
      }
      out.translate(-offset, 0);
    }
    d.card(x, y, w, h, 20);
    if (hotel_ == i)
      d.border(x + 1, y + 1, w - 2, h - 2, 19, ui.accent, 1.6f);
    if (lodging_parent_ && detail_.image == i)
      d.rect(x + 9, y + 9, l.imageWidth, h - 18, 14, ui.well);
    else
      d.photo(assets + "stay" + to_string(i) + ".jpg", {x + 9, y + 9, l.imageWidth, h - 18}, 14);
    d.text(hotels[i], text, y + 28, w < 325 ? 15 : 17, ui.ink, true);
    d.text(amenities[i], text, y + 54, 13, ui.secondary);
    d.text(money(rates[i]) + " / 晚", text, y + h - 28, w < 325 ? 14 : 16, ui.ink, true);
    d.icon(Star, l.right - 59, y + h - 28, 14, orange);
    d.right(ratings[i], l.right - 14, y + h - 28, 13, ui.secondary, true);
    d.icon(Heart, l.right - 25, y + 27, 21, favorites_[i] ? pink : ui.secondary, 0, favorites_[i] ? 3 : 2);
    out.restore();
  }
  if (v.loadingMs > 0) {
    const float sweep = -220 + (width_ + 480) * (1 - v.loadingMs / Detail::loadingDuration);
    graphics::LinearGradient light(sweep / 100, 0, (sweep + 165) / 100, -.28f);
    light.add_stop(0, rgb(ui.well));
    light.add_stop(.5f, rgb(ui.dark ? ui.raised : 0xf6f8fb));
    light.add_stop(1, rgb(ui.well));
    out.fill_path(placeholders, Paint(light));
  }
  out.restore();
  d.rect(0, l.footer, width_, height_ - l.footer, 0, ui.surface);
  d.line(0, l.footer, width_, l.footer, ui.line);
  if (v.loadingMs > 0)
    d.mid("正在加载住宿", mid, l.footer + 37, 15, ui.secondary);
  else {
    d.text(hotels[hotel_], x + 2, l.footer + 23, 14, ui.secondary, true);
    d.text(money(rates[hotel_] * nights()), x + 2, l.footer + 51, 23, ui.ink, true);
    if (height_ >= 520)
      d.mid("示例房源  ·  位置为示意", mid, l.footer + 81, 12, ui.secondary);
  }
  out.restore();
}

void Gallery::toggle_hotel_map() {
  auto &v = detail_;
  cancel_drag();
  v.swipe = interaction::SwipeReveal(StayLayout::action);
  if (!v.hotelMap)
    v.listAnchor = hotel_;
  v.hotelMap = !v.hotelMap;
  v.stop = hotel_;
  v.sheet.snap(1);
  v.resize(width_, height_);
  if (!v.hotelMap && v.listAnchor != hotel_)
    StayLayout(width_, height_).reveal(v.list, hotel_);
  v.showStop(width_, height_);
  detail_controls();
  box_->set_focus(box_->get_by_id("detail"));
  dirty_detail();
}

void Gallery::select_hotel(int index) {
  if (hotel_ != index && selection_feedback)
    selection_feedback();
  detail_.stop = hotel_ = index;
  detail_controls();
  detail_.showStop(width_, height_);
  dirty_detail();
}

void Gallery::reserve_hotel() {
  reserved_hotel_ = reserved_hotel_ == hotel_ ? -1 : hotel_;
  if (detail_.stays())
    detail_.swipe.close();
  detail_controls();
  if (selection_feedback)
    selection_feedback();
  dirty_detail();
}

Frame Gallery::room_frame(const Detail &parent, int index) const {
  if (parent.hotelMap) {
    const HotelSheet s(parent, width_, height_);
    return {s.left + 7, s.row((index + 3 - hotel_) % 3) + 7, 92, 86};
  }
  const StayLayout l(width_, height_);
  const float shift = parent.list.pull() - parent.list.offset();
  return {l.left + 9, l.row(index) + 9 + shift, l.imageWidth, l.rowHeight - 18};
}

void Gallery::preview_room(int index) {
  cancel_drag();
  lodging_parent_ = detail_;
  if (detail_.stays())
    lodging_parent_->listAnchor = index;
  detail_ = Detail{};
  detail_.origin = Hotel;
  detail_.open = true;
  detail_.image = index;
  detail_.resize(width_, height_);
  detail_controls();
  box_->set_focus(box_->get_by_id("detail"));
  dirty_detail();
}

void Gallery::paint_hotel_map(RenderCommandList &out, const Detail &v) const {
  const auto &ui = palette();
  Draw d{out, *box_, ui};
  auto f = v.viewport(width_, height_);
  out.save();
  out.set_global_alpha(std::clamp(float(v.transition.position), 0.f, 1.f));
  out.save();
  out.clip_rect(0, 0, width_, v.mapHeight(height_));
  d.map_image(assets + "tokyo.png", f);
  auto label = [&](const char *name, float u, float vpos, unsigned tint) {
    const float x = f.x + f.w * u / 276, y = f.y + f.h * vpos / 142;
    if (x > 36 && x < width_ - 36 && y > 68 && y < v.mapHeight(height_) - 60)
      d.mid(name, x, y, 14, tint, true);
  };
  label("东京", 154, 27, ui.dark ? white : ui.secondary);
  label("东京湾", 181, 80, ui.dark ? 0xc4e8ff : 0x477faa);
  label("世田谷区", 88, 57, ui.dark ? white : ui.secondary);
  for (int j = 2; j >= 0; --j) {
    int i = (hotel_ + j) % 3;
    float x = f.x + f.w * hotel_pins[i].x / 276;
    float y = f.y + f.h * hotel_pins[i].y / 142;
    const bool active = i == hotel_;
    unsigned bg = active ? ui.ink : ui.surface;
    d.card(x - 39, y - 19, 78, 38, 19, bg, 1.6f);
    out.save();
    out.translate(x, y);
    out.fill_path("M-7 18 L0 25 L7 18 Z", color(bg));
    out.restore();
    d.mid(money(rates[i]), x, y, 15, active ? ui.surface : ui.ink, true);
    if (favorites_[i])
      d.dot(x + 31, y - 13, 5, pink);
  }
  out.restore();
  if (!styled_backdrops_ && v.open && v.transition.position > .96 && !lodging_parent_)
    d.map_toolbar(assets + "tokyo.png", f, width_, true);
  paint_hotel_sheet(out, v);
  out.restore();
}

void Gallery::paint_hotel_sheet(RenderCommandList &out, const Detail &v) const {
  const auto &ui = palette();
  Draw d{out, *box_, ui};
  const HotelSheet s(v, width_, height_);
  const float w = s.width, x = s.left;
  d.rect((width_ - 282) / 2, s.top - 25, 282, 18, 8, ui.surface, .94f);
  d.mid("OpenFreeMap · © OpenMapTiles · © OpenStreetMap (ODbL)", width_ / 2, s.top - 16, 9,
        ui.secondary);
  d.card(0, s.top, width_, height_ - s.top + 28, 26, ui.surface, 1.6f);
  d.rect(width_ / 2 - 19, s.top + 10, 38, 5, 3, ui.dark ? ui.muted : 0xced2d8);
  d.text("东京住宿", x + 2, s.top + 36, 19, ui.ink, true);
  d.right("3 家  ·  位置示意", x + w - 2, s.top + 36, 13, ui.secondary);
  if (height_ - s.top < 160) {
    d.text(hotels[hotel_], x + 2, s.top + 79, 16, ui.ink, true);
    d.right(money(rates[hotel_]) + " / 晚", x + w - 2, s.top + 79, 15, ui.accent, true);
    return;
  }
  out.save();
  out.clip_rect(x - 3, s.top + 54, w + 6, s.footer - s.top - 54);
  for (int j = 0; j < 3; ++j) {
    const int i = (hotel_ + j) % 3;
    const float y = s.row(j);
    if (y >= s.footer || y + 100 <= s.top + 54)
      continue;
    d.rect(x, y, w, 100, 18, j == 0 ? ui.tint : ui.well);
    if (lodging_parent_ && detail_.image == i)
      d.rect(x + 7, y + 7, 92, 86, 13, ui.line);
    else
      d.photo(assets + "stay" + to_string(i) + ".jpg", {x + 7, y + 7, 92, 86}, 13);
    d.text(hotels[i], x + 111, y + 24, 15, ui.ink, true);
    d.text(amenities[i], x + 111, y + 49, 12, ui.secondary);
    d.text(money(rates[i]) + " / 晚", x + 111, y + 77, 14, ui.ink, true);
    d.icon(Star, x + w - 52, y + 77, 13, orange);
    d.right(ratings[i], x + w - 12, y + 77, 12, ui.ink, true);
    d.icon(Heart, x + w - 24, y + 24, 20, favorites_[i] ? pink : ui.muted, 0, favorites_[i] ? 3 : 2);
    if (j == 0)
      d.border(x, y, w, 100, 18, ui.dark ? ui.accent : 0xb9d2fb, 1.3f);
  }
  out.restore();
  if (s.footer < height_) {
    d.line(x, s.footer, x + w, s.footer, ui.line);
    d.text(money(rates[hotel_] * nights()), x + 2, s.footer + 30, 23, ui.ink, true);
    d.text(people_ + " 人  ·  " + to_string(nights()) + " 晚总价", x + 2, s.footer + 58,
           13, ui.secondary);
  }
}

void Gallery::hotel_map_tap(float x, float y) {
  auto &v = detail_;
  const HotelSheet s(v, width_, height_);
  if (y < s.top) {
    auto f = v.camera.bounds(v.layout(width_, height_));
    for (int j = 0; j < 3; ++j) {
      int i = (hotel_ + j) % 3;
      if (std::abs(x - f.project_x(hotel_pins[i].x / 276)) < 42 &&
          std::abs(y - f.project_y(hotel_pins[i].y / 142)) < 25) {
        select_hotel(i);
        v.sheet.snap(1);
        break;
      }
    }
  } else if (y < s.top + 54 || height_ - s.top < 160) {
    v.sheet.snap((v.sheet.target() + 1) % 3);
  } else if (y < s.footer && x >= s.left && x <= s.left + s.width) {
    for (int j = 0; j < 3; ++j) {
      if (y < s.row(j) || y >= s.row(j) + 100)
        continue;
      int i = (hotel_ + j) % 3;
      if (x >= s.left + s.width - 48 && y < s.row(j) + 48)
        favorite_hotel(i);
      else if (x >= s.left + 7 && x <= s.left + 99 && y >= s.row(j) + 7 && y <= s.row(j) + 93)
        preview_room(i);
      else {
        select_hotel(i);
        v.sheet.snap(1);
      }
      break;
    }
  }
}

void Gallery::favorite_hotel(int index) {
  favorites_[index] = !favorites_[index];
  if (selection_feedback)
    selection_feedback();
  dirty_detail();
}

bool Gallery::stays_input(const Event &e) {
  auto &v = detail_;
  const StayLayout l(width_, height_);
  if (e.type == EventType::FocusOut) {
    cancel_drag();
    return false;
  }
  if (e.type == EventType::KeyDown || e.type == EventType::MouseWheel) {
    if (e.key == KeyCode::Tab)
      return false;
    cancel_drag();
    v.swipe.close();
    if (e.type == EventType::MouseWheel)
      v.list.jump(v.list.offset() - e.delta_y * 40);
    else if (e.key == KeyCode::Home)
      v.list.jump(0);
    else if (e.key == KeyCode::End)
      v.list.jump(l.row(2) + l.rowHeight);
    else if (e.key == KeyCode::Left || e.key == KeyCode::Right ||
             e.key == KeyCode::Up || e.key == KeyCode::Down) {
      select_hotel((hotel_ + (e.key == KeyCode::Left || e.key == KeyCode::Up ? 2 : 1)) % 3);
      l.reveal(v.list, hotel_);
    } else if (e.key == KeyCode::F)
      favorite_hotel(hotel_);
    else if (e.key == KeyCode::Enter || e.key == KeyCode::Space)
      toggle_hotel_map();
    else
      return false;
    dirty_detail();
    return true;
  }
  if (e.type == EventType::MouseDown) {
    if (e.button != MouseButton::Left)
      return back();
    if (e.y < l.top || e.y >= l.footer) {
      v.swipe.close();
      dirty_detail();
      return true;
    }
    v.startX = e.x;
    v.startY = e.y;
    v.stoppingList = v.list.moving();
    v.pressed = l.hit(e.x, e.y, v.list.offset());
    v.drag = Detail::Pending;
    v.list.begin(e.y, input_ms_);
    if (v.stoppingList)
      dirty_detail();
    return true;
  }
  if ((e.type != EventType::MouseMove && e.type != EventType::MouseUp) || v.drag == Detail::Idle)
    return false;
  const float dx = e.x - v.startX, dy = e.y - v.startY;
  if (v.drag == Detail::Pending && std::hypot(dx, dy) >= 8) {
    if (std::abs(dx) > 1.25f * std::abs(dy) && v.pressed >= 0) {
      v.list.release(input_ms_, true);
      if (v.pressed != v.swiped) {
        v.swiped = v.pressed;
        v.swipe = interaction::SwipeReveal(StayLayout::action);
      }
      v.swipe.begin();
      v.drag = Detail::SwipeRow;
    } else {
      v.swipe.close();
      v.drag = Detail::ScrollList;
    }
  }
  if (v.drag == Detail::SwipeRow)
    v.swipe.drag(dx);
  else if (v.drag == Detail::ScrollList)
    v.list.move(e.y, input_ms_);
  if (e.type == EventType::MouseUp) {
    const auto action = v.drag;
    v.drag = Detail::Idle;
    if (action == Detail::SwipeRow) {
      if (v.swipe.release(false) && selection_feedback)
        selection_feedback();
    } else if (action == Detail::ScrollList) {
      if (v.list.release(input_ms_))
        reload_stays();
    } else {
      v.list.release(input_ms_, true);
      if (v.stoppingList) {
        dirty_detail();
        return true;
      }
      const int row = l.hit(e.x, e.y, v.list.offset());
      const float y = e.y + v.list.offset();
      if (v.swipe.open()) {
        if (row == v.swiped && row == v.pressed && e.x >= l.right - v.swipe.offset())
          favorite_hotel(row);
        v.swipe.close();
      } else if (row >= 0 && v.pressed == row) {
        if (e.x >= l.right - 50 && y < l.row(row) + 52)
          favorite_hotel(row);
        else if (e.x >= l.left + 9 && e.x < l.left + 9 + l.imageWidth &&
                 y >= l.row(row) + 9 && y < l.row(row) + l.rowHeight - 9)
          preview_room(row);
        else
          select_hotel(row);
      } else if (e.x >= l.left && e.x < l.right && y >= 126 && y < 176 && e.y >= l.top) {
        v.returnTo = Booking;
        close_detail();
        constexpr float pad[4] = {8, 8, 8, 8};
        box_->get_by_id("scroll")->scroll_descendant_into_view(&get(Booking), pad, pad);
      }
    }
  }
  dirty_detail();
  return true;
}

bool Gallery::extra_input(const Event &e) {
  auto &v = detail_;
  if (v.loadingMs > 0)
    return e.key != KeyCode::Tab;
  if (v.stays())
    return stays_input(e);
  Stage stage(width_, height_);
  const float x = (e.x - stage.x) / stage.scale, y = (e.y - stage.y) / stage.scale;
  const int step = e.key == KeyCode::Left ? -1 : e.key == KeyCode::Right ? 1 : 0;
  const bool press =
      e.type == EventType::KeyDown && (e.key == KeyCode::Space || e.key == KeyCode::Enter);
  if (e.type == EventType::KeyDown) {
    if (e.key == KeyCode::Tab)
      return false;
    if (v.origin == Alert) {
      fare_day_ = std::clamp(fare_day_ + step, 30 - fare_days_, 29);
      if (press)
        alerts_ = !alerts_;
    } else if (v.origin == Bag) {
      if (step)
        track(step);
      if (press)
        playing_ = !playing_;
    }
  } else {
    if (e.type == EventType::MouseDown) {
      if (e.button != MouseButton::Left)
        return back();
      v.startX = x;
      v.startY = y;
      v.drag = Detail::Pending;
      if ((v.origin == Alert && y > 123 && y < 360) ||
          (v.origin == Bag && (std::abs(y - 417) < 25 || std::abs(y - 557) < 25)))
        v.drag = Detail::Adjust;
    }
    if (v.drag == Detail::Idle)
      return false;
    if (e.type != EventType::MouseDown && e.type != EventType::MouseMove &&
        e.type != EventType::MouseUp)
      return false;
    if (v.drag == Detail::Adjust) {
      if (v.origin == Alert)
        fare_day_ = 30 - fare_days_ +
                    int(std::round(std::clamp((x - 26) / 304, 0.f, 1.f) * (fare_days_ - 1)));
      else if (v.startY < 480)
        played_ = std::clamp((x - 28) / 304, 0.f, 1.f) * 213;
      else
        volume_ = std::clamp((x - 54) / 252, 0.f, 1.f);
    } else if (e.type == EventType::MouseUp && std::hypot(x - v.startX, y - v.startY) < 16) {
      if (v.origin == Alert) {
        if (y >= 365 && y <= 426) {
          fare_days_ = x < 130 ? 7 : x < 232 ? 14 : 30;
          fare_day_ = std::max(fare_day_, 30 - fare_days_);
        } else if (y > 451 && y < 541)
          alerts_ = !alerts_;
      } else if (v.origin == Bag) {
        if (y >= 453 && y <= 530) {
          if (std::abs(x - 180) < 48)
            playing_ = !playing_;
          else
            track(x < 180 ? -1 : 1);
        }
      }
    }
    if (e.type == EventType::MouseUp)
      v.drag = Detail::Idle;
  }
  if (v.origin == Bag)
    refresh(Bag);
  if (v.origin == Alert)
    refresh(Alert);
  dirty_detail();
  return true;
}
} // namespace patterns
