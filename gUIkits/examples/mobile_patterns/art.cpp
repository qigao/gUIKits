#include <gUIkits/core/presentation.h>
#include "drawing.h"
namespace patterns {
namespace {
std::string seat_name(int seat) { return to_string(seat % 8 + 11) + seat_rows[seat / 8]; }
int seat_fee(int seat) { return seat % 8 == 3 ? 120 : (seat / 8 == 1 || seat / 8 == 4 ? 0 : 60); }
// Distances are measured along the projected route, so the marker moves
// at a constant screen speed even where the samples get closer together.
void draw_route(Draw &d, Frame view, float progress) {
  static const auto distance = [] {
    std::array<float, std::size(bus_route)> result{};
    for (size_t i = 1; i < result.size(); ++i) {
      auto a = bus_route[i - 1], b = bus_route[i];
      result[i] = result[i - 1] + std::hypot(b.x - a.x, b.y - a.y);
    }
    return result;
  }();
  static const auto path = [] {
    std::string s;
    for (const auto &p : bus_route)
      s += (s.empty() ? "M" : " L") + to_string(p.x) + " " + to_string(p.y);
    return s;
  }();
  const float z = view.w / 276;
  if (z <= 0 || view.h <= 0)
    return;
  d.out.save();
  d.out.translate(view.x, view.y);
  d.out.scale(z, view.h / 142);
  const float thickness = std::clamp(z, 1.f, 2.f) / z;
  d.out.stroke_path(path, color(white), 4.5f * thickness);
  d.out.stroke_path(path, color(navy), 3.2f * thickness);
  d.out.stroke_path(path, color(blue), 2.2f * thickness);
  d.out.restore();
  if (progress <= 0 || progress >= 1)
    return;
  const float pos = progress * distance.back();
  for (size_t i = 1; i < distance.size(); ++i) {
    if (distance[i] < pos)
      continue;
    const float t = (pos - distance[i - 1]) / (distance[i] - distance[i - 1]);
    auto a = bus_route[i - 1], b = bus_route[i];
    float x = view.x + z * (a.x + (b.x - a.x) * t);
    float y = view.y + view.h / 142 * (a.y + (b.y - a.y) * t);
    d.dot(x, y, 15, blue, .22f);
    d.dot(x, y, 9, white);
    d.dot(x, y, 6, navy);
    break;
  }
}
} // namespace

void Gallery::paint_detail(const std::string &id, RenderCommandList &out) const {
  const auto &v = detail_;
  if (!v.active())
    return;
  const auto &ui = palette();
  Draw d{out, *box_, ui};
  const float w = width_, h = height_, p = std::clamp(float(v.transition.position), 0.f, 1.f);
  const float drop = float(v.drop.position), page = float(v.page.position);
  if (id == "map-left" || id == "map-right") {
    if (id == "map-right" || v.hotelMap) {
      const float x = id == "map-right" ? 45.f : 49.f;
      d.line(x, 12, x, 32, ui.dark ? ui.muted : 0xc0cbd6);
    }
    return;
  }
  if (id == "wallet-glass") {
    d.wallet_divider({0, 0, 192, 100});
    return;
  }
  if (id == "photo-header") {
    const float center = (w - 18) / 2 - 17;
    const int percent = v.zoom_percent();
    const auto caption = to_string(v.image + 1) + " / 3" +
                         (percent > 100 ? "   ·   " + to_string(percent) + "%" : "");
    d.mid(v.origin == Hotel ? "住宿预览" : places[slide_place[v.image]].name, center, 18, 15, white,
          true);
    d.mid(caption, center, 37, 12, 0xd5d8df);
    d.line(w - 66, 17, w - 66, 37, 0x71757d);
    return;
  }
  if (v.extra()) {
    paint_extra(out, v);
    return;
  }
  if (v.hotelMap) {
    paint_hotel_map(out, v);
    return;
  }
  if (v.photo()) {
    const bool rooms = v.origin == Hotel;
    const std::string pics[] = {assets + (lodging_parent_ ? "stay0.jpg"
                                          : rooms         ? "stay2.jpg"
                                                          : "peaks.jpg"),
                                assets + (rooms ? "stay1.jpg" : "dunes.jpg"),
                                assets + (lodging_parent_ ? "stay2.jpg"
                                          : rooms         ? "stay0.jpg"
                                                          : "island.jpg")};
    if (id == "photo-strip") {
      const float center = (w - 18) / 2;
      for (int i = 0; i < 3; ++i) {
        const float x = center - 24 + (i - 1) * 56;
        const bool selected = i == v.image;
        const float inset = selected ? 0.f : 3.f;
        d.photo(pics[i], {x + inset, 10 + inset, 48 - 2 * inset, 38 - 2 * inset}, 9, !selected);
        if (selected)
          d.border(x - 2, 8, 52, 42, 11, white, 2);
      }
      return;
    }
    const float drag = std::min(1.f, std::abs(drop) / std::max(1.f, h * .5f));
    auto target = v.viewport(w, h);
    target.x += page + target.w * drag * .08f;
    target.y += drop + target.h * drag * .08f;
    target.w *= 1 - drag * .16f;
    target.h *= 1 - drag * .16f;
    const float corner = lodging_parent_ ? (lodging_parent_->hotelMap ? 13.f : 14.f)
                                         : (v.origin == Hotel ? 11 : 20) * scale_[v.origin];
    // At rest the image already has the right aspect ratio. The viewport
    // clips it, and a zoomed, opaque image can cover the entire backdrop.
    if (p < 1 || target.x > 0 || target.y > 0 || target.x + target.w < w || target.y + target.h < h)
      d.rect(0, 0, w, h, 0, 0x08090b, p * (1 - drag * .55f));
    if (p == 1)
      out.draw_image(pics[v.image], target.x, target.y, target.w, target.h);
    else
      d.photo(pics[v.image], source_frame().interpolate(target, p), (1 - p) * corner);
    if (std::abs(page) > .1f) {
      auto f = v.fit(w, h);
      int side = page > 0 ? -1 : 1;
      out.save();
      out.set_global_alpha(p);
      out.draw_image(pics[(v.image + side + 3) % 3], f.x + page + side * w, f.y, f.w, f.h);
      out.restore();
    }
    return;
  }
  const Frame source = source_frame();
  if (v.origin == Route) {
    const float top = h - v.sheet.height(), mh = v.mapHeight(h);
    const auto area = source.interpolate({0, 0, w, mh}, p);
    const auto view = source.interpolate(v.viewport(w, h), p);
    out.save();
    if (p < .999f)
      out.clip_rounded_rect(area.x, area.y, area.w, area.h, 13 * (1 - p), true);
    else
      out.clip_rect(0, 0, w, mh);
    d.map_image(assets + "tokyo.png", view);
    draw_route(d, view, v.routeProgress);
    const auto mx = [&](float x) { return view.x + view.w * x / 276; };
    const auto my = [&](float y) { return view.y + view.h * y / 142; };
    auto label = [&](const char *text, float x, float y, float size, unsigned tint) {
      if (mx(x) > area.x + 35 && mx(x) < area.x + area.w - 35 && my(y) > area.y + 52 &&
          my(y) < area.y + area.h - 56)
        d.mid(text, mx(x), my(y), size, tint, true);
    };
    label("东京湾", 215, 82, 14, ui.dark ? 0xc4e8ff : 0x477faa);
    label("东京", 154, 27, 16, ui.dark ? white : ui.secondary);
    label("世田谷区", 81, 56, 12, ui.dark ? white : ui.muted);
    for (int i = 0; i < 2; ++i) {
      float x = mx(stops[i].x), y = my(stops[i].y);
      unsigned tint = i ? pink : blue;
      bool on = i == v.stop;
      if (on)
        d.dot(x, y, 29, tint, .17f);
      d.dot(x, y, on ? 18 : 12, white);
      d.dot(x, y, on ? 15 : 9, tint);
      if (on)
        d.icon(i ? Check : Plane, x, y, 18, white, i ? 0 : 44);
      else
        d.dot(x, y, 4, white);
      const float length = i ? 59 : 83;
      bool left = x + length + 28 > area.x + area.w;
      float label = left ? x - length - 21 : x + 21;
      d.card(label, y - 15, length, 30, 11, on ? tint : ui.surface);
      d.mid(i ? "新宿站" : "羽田机场", label + length / 2, y, 13, on ? white : ui.ink, true);
    }
    out.restore();
    if (!styled_backdrops_ && v.open && p > .96f)
      d.map_toolbar(assets + "tokyo.png", view, w, false);
    if (p < .12f)
      return;
    out.save();
    out.translate(0, (1 - p) * (h - top + 36));
    out.set_global_alpha(p);
    d.card(0, top, w, h - top + 38, 24);
    d.rect(w / 2 - 19, top + 10, 38, 5, 3, ui.dark ? ui.muted : 0xced2d8);
    float ww = std::min(w - 32, 480.f), left = (w - ww) / 2;
    out.save();
    out.translate(left, top);
    d.text("机场巴士", 4, 41, 21, ui.ink, true);
    d.right("42 分钟", ww - 4, 41, 17, ui.accent, true);
    d.rect(0, 66, ww, 43, 13, ui.well);
    float tab = (ww - 6) / 2;
    d.card(3 + v.stop * tab, 69, tab, 37, 11, ui.raised, .45f);
    d.mid("羽田机场", 3 + tab / 2, 87, 14, v.stop ? ui.secondary : ui.ink, !v.stop);
    d.mid("新宿站", 3 + tab * 1.5f, 87, 14, v.stop ? ui.ink : ui.secondary, v.stop);
    out.save();
    out.clip_rect(0, 117, ww, std::max(0.f, h - top - 117));
    out.translate(0, -v.sheet.scroll());
    d.line(15, 161, 15, 244, ui.selected, 3);
    for (int i = 0; i < 2; i++) {
      float y = 159 + i * 85;
      d.dot(15, y, 10, white);
      d.dot(15, y, 7, i ? pink : blue);
      d.dot(15, y, 3, white);
      d.text(i ? "新宿高速巴士总站" : "羽田机场", 36, y, 16, ui.ink, true);
      d.right(i ? "18:55" : "18:13", ww - 4, y, 16, ui.ink, true);
      d.text(i ? "到达  ·  新宿站南口" : "出发  ·  国际航班到达层", 36, y + 26, 12, ui.muted);
    }
    d.line(4, 293, ww - 4, 293, ui.line);
    d.text("乘车提示", 4, 323, 17, ui.ink, true);
    const char *titles[] = {"预留换乘时间", "保管好行李票", "离线查看"};
    const char *notes[] = {"按到达大厅的巴士标志前往乘车点。", "下车时凭票取回托运行李。",
                           "路线与时间仅作示例，以现场信息为准。"};
    for (int i = 0; i < 3; i++) {
      float y = 367 + i * 80;
      d.badge(i == 0   ? Clock
              : i == 1 ? BagIcon
                       : Pin,
              20, y + 9, 34,
              i == 0   ? orange
              : i == 1 ? purple
                       : teal);
      d.text(titles[i], 48, y, 15, ui.ink, true);
      d.text(notes[i], 48, y + 24, 12, ui.secondary);
    }
    out.restore();
    out.restore();
    d.rect((w - 282) / 2, top - 25, 282, 18, 8, ui.surface, .94f);
    d.mid("OpenFreeMap · © OpenMapTiles · © OpenStreetMap (ODbL)", w / 2, top - 16, 9, ui.secondary);
    out.restore();
    return;
  }
  // The pass identity stays tied to the traveler as the stack opens.
  const float cw = v.cardWidth(w, h), ch = cw * 1.02f;
  const float selected = float(v.selected.position);
  out.save();
  out.set_global_alpha(p);
  d.mid("登机牌", w / 2, 33, 18, ui.ink, true);
  d.mid("上海浦东  →  东京羽田", w / 2, 64, 13, ui.secondary);
  out.restore();
  const unsigned tones[] = {0x1768e4, 0x00887e, 0x33375e};
  const char *names[] = {"林  /  LIN", "周  /  ZHOU", "许  /  XU"};
  auto pass = [&](int i, float amount, bool sampling = false) {
    float top = v.stackY(h) + i * v.spacing(h);
    const float expanded = std::max(88.f, (h - ch) / 2);
    Frame card =
        source.interpolate({(w - cw) / 2, top + (expanded - top + drop) * amount, cw, ch}, p);
    float x = card.x, y = card.y, a = card.w, b = card.h;
    const float font = std::min(1.f, a / 330);
    out.save();
    if (i != v.highlighted)
      out.set_global_alpha(p * (1 - amount));
    if (!sampling) {
      d.card(x, y, a, b, 22, ui.surface, 1.4);
      out.clip_rounded_rect(x, y, a, b, 26, true);
    }
    d.rect(x, y, a, b * .51f, sampling ? 22 : 0, tones[i]);
    d.dot(x + a - 42, y + 34, 124, white, .065f);
    d.dot(x + a - 26, y + 14, 84, white, .06f);
    // The fallback only replays the pass artwork, without header labels.
    if (sampling) {
      out.restore();
      return;
    }
    d.icon(Plane, x + 27, y + 28, 22, white, 45);
    d.text(flight_number(), x + 47, y + 28, 16, white, true);
    d.right(names[i], x + a - 20, y + 28, 14, white, true);
    d.text("PVG", x + 20, y + b * .27f, 33 * font, white, true);
    d.right("HND", x + a - 20, y + b * .27f, 33 * font, white, true);
    d.line(x + a * .36f, y + b * .27f, x + a * .64f, y + b * .27f, 0xa9d8ff);
    d.icon(Plane, x + a / 2, y + b * .27f, 20, white, 45);
    d.text("上海浦东", x + 20, y + b * .404f, 13, white);
    d.right("东京羽田", x + a - 20, y + b * .404f, 13, white);
    // In the stationary stack the next card hides the complete lower
    // section, including its 64 barcode bars. During a fade both can show.
    if (p == 1 && selected == 0 && i < 2 && v.spacing(h) + 26 <= b * .51f) {
      out.restore();
      return;
    }
    for (int j = 0; j < 3; j++) {
      const float tx = x + 20 + j * (a - 24) / 3;
      d.text(j == 0 ? "登机口" : j == 1 ? "座位" : "登机", tx, y + b * .58f, 12, ui.muted);
      d.text(j == 0   ? (gate_changed_ ? "B7" : "B12")
             : j == 1 ? (i == 0   ? seat_name(seat_)
                         : i == 1 ? "16A"
                                  : "16B")
                      : "19:20",
             tx, y + b * .65f, 18 * font, ui.ink, true);
    }
    if (ui.dark)
      d.rect(x + 17, y + b * .744f - 6, a - 34, b * .143f + 12, 6, white);
    for (int k = 0; k < 64; k++) {
      float unit = (a - 48) / 64;
      d.rect(x + 24 + k * unit, y + .744f * b, unit * (.32f + .11f * ((k * 7 + i) % 5)), b * .143f,
             0, 0x15161a);
    }
    d.mid("示例票证  ·  不可用于登机", x + a / 2, y + b * .945f, 11, ui.muted);
    if (i == 2 || amount > 0)
      for (float cut : {x, x + a})
        d.dot(cut, y + b * .51f, 7, ui.canvas);
    out.restore();
  };
  if (selected * p < 1) {
    for (int i = 0; i < 3; i++)
      if (i != v.highlighted || selected <= 0)
        pass(i, 0);
    if (selected > 0)
      d.rect(0, 78, w, h - 78, 0, ui.canvas, selected * p);
  }
  if (selected > 0)
    pass(v.highlighted, selected);
  if (p > .85f && h > 480)
    d.mid(v.pass < 0 ? "轻点查看登机牌  ·  长按显示操作" : "轻点或下拉收起", w / 2, h - 34, 13,
          ui.secondary);
  if (v.menu && !styled_backdrops_) {
    const auto r = v.menuFrame(w, h);
    d.frost(r, 21, .72f, [&] { pass(v.highlighted, selected, true); });
    d.wallet_divider(r);
  }
}

void Gallery::paint(Tile tile, RenderCommandList &out) const {
  const auto &ui = palette();
  Draw d{out, *box_, ui};
  const auto &p = panels[tile];
  const float w = p.width, h = p.height;
  const std::string photos[] = {assets + "peaks.jpg", assets + "dunes.jpg", assets + "island.jpg"};
  if (focus_ == tile) {
    const char *source = tile == Itinerary ? "拖拽排序   dnd-kit"
                         : tile == Seats     ? "气泡提示   floating-ui"
                         : tile == Phone     ? "消息弹窗   sonner"
                         : tile == Explore   ? "搜索面板   cmdk    轮播图   embla-carousel"
                                             : get(tile).attribute("aria-label")->c_str();
    float len = 0;
    box_->measure_text_width(source, "sans-serif, cjk", 10, true, len);
    d.card(0, -28, len + 30, 18, 9, ui.surface, .65f);
    d.dot(10, -19, 2.5f, ui.accent);
    d.text(source, 18, -19, 10, ui.secondary, true);
    for (int i = 0; i < 4; ++i) {
      out.save();
      out.translate(i & 1 ? w + 4 : -4, i & 2 ? h + 4 : -4);
      out.scale(i & 1 ? -1 : 1, i & 2 ? -1 : 1);
      out.stroke_path("M0 8 V4 Q0 0 4 0 H8", color(blue, .68f), .8f);
      out.restore();
    }
  }
  switch (tile) {
  case Help: {
    d.card(0, 0, w, h);
    constexpr const char *questions[] = {"能免费改几次？", "行李超重怎么办？", "小孩要买票吗？"};
    constexpr const char *answers[] = {"起飞前可免费改签一次。", "线上提前买，比柜台便宜一半。",
                                       "儿童需要购买儿童票。"};
    float y = 4;
    for (int i = 0; i < 3; ++i) {
      if (i == faq_) {
        d.rect(6, y, 230, 56, 8, ui.well);
        d.text(answers[i], 15, y + 38, 10, ui.muted);
      }
      d.text(questions[i], 15, y + 15, 11, ui.ink, true);
      d.icon(Arrow, 222, y + 15, 10, ui.muted, i == faq_ ? -90 : 90);
      y += i == faq_ ? 56 : 30;
    }
    break;
  }
  case Pass: {
    d.card(0, 0, w, h);
    d.text("上海", 14, 20, 10, ui.muted);
    d.right("东京", 228, 20, 10, ui.muted);
    d.text("PVG", 14, 40, 20, ui.ink, true);
    d.right("HND", 228, 40, 20, ui.ink, true);
    for (int j = 0; j < 23; ++j)
      d.dot(73 + j * 4.4f, 41 - 15 * std::sin(j * 3.14f / 22), 1, 0xb3bcce);
    d.icon(Plane, 136, 27, 15, ui.accent, 55);
    d.dot(0, 62, 6, ui.canvas);
    d.dot(w, 62, 6, ui.canvas);
    d.text("航班", 14, 75, 10, ui.muted);
    d.text("登机", 102, 75, 10, ui.muted);
    d.text("登机口", 184, 75, 10, ui.muted);
    d.text(flight_number(), 14, 92, 13, ui.ink, true);
    d.text("19:20", 102, 92, 13, ui.ink, true);
    d.text(gate_changed_ ? "B7" : "B12", 184, 92, 13, ui.ink, true);
    if (ui.dark)
      d.rect(10, 109, 222, 37, 5, white);
    for (int i = 0; i < 75; ++i)
      d.rect(14 + i * 2.86f, 113, ((i * 13) % 7) * .23f + .65f, 29, 0, 0x15161a);
    d.mid("查看登机牌  ·  3 张", 121, 157, 11, ui.accent, true);
    break;
  }
  case Party: {
    for (int i = 0; i < 5; ++i) {
      constexpr unsigned colors[] = {pink, blue, purple, teal, orange};
      constexpr const char *who[] = {"林", "周", "许", "沈", "颜"};
      d.dot(16 + i * 24, 15, 14.5f, ui.surface);
      d.dot(16 + i * 24, 15, 13, colors[i]);
      d.mid(who[i], 16 + i * 24, 15, 11, white, true);
    }
    d.text("5 人同行", 139, 15, 11, ui.secondary);
    int left = std::max(0, 8074 - int(clock_ / 1000));
    for (int i = 0; i < 3; ++i) {
      float x = i * 85.f;
      d.card(x, 46, 72, 62, 12);
      d.mid(two(i == 0   ? left / 3600
                : i == 1 ? left / 60 % 60
                         : left % 60),
            x + 36, 70, 22, ui.ink, true);
      d.mid(i == 0 ? "时" : i == 1 ? "分" : "秒", x + 36, 92, 10, ui.muted);
    }
    break;
  }
  case Options: {
    d.rect(0, 0, w, 30, 9, ui.well);
    d.card(2 + trip_ * 60, 2, 60, 26, 7, ui.raised, .65);
    for (int i = 0; i < 3; ++i)
      d.mid(i == 0   ? "往返"
            : i == 1 ? "单程"
                     : "多程",
            32 + 60 * i, 15, 11, i == trip_ ? ui.ink : ui.secondary, i == trip_);
    d.card(0, 46, 140, 36, 11);
    d.icon(Bolt, 17, 64, 14);
    d.text("只看直飞", 30, 64, 11, ui.ink, true);
    d.toggle(97, 54, direct_);
    d.card(148, 46, 36, 36, 11);
    d.icon(Bell, 166, 64, 15);
    if (bell_) {
      d.dot(181, 47, 8, pink);
      d.mid("3", 181, 47, 10, white, true);
    }
    d.text("预算", 1, 104, 11, ui.secondary);
    d.right(money(budget_), 183, 104, 11, ui.ink, true);
    float x = 12 + 16 * (budget_ / 1000 - 1);
    d.rect(0, 121, w, 4, 2, ui.line);
    d.rect(0, 121, x, 4, 2, ui.accent);
    d.card(x - 10, 113, 20, 20, 10);
    break;
  }
  case Weather: {
    d.card(0, 0, w, h);
    d.icon(Sun, 27, 27, 23, 0xff9900);
    d.rect(14, 27, 24, 12, 4, ui.surface);
    d.icon(CloudIcon, 26, 34, 21, 0xff9900);
    d.text("9°", 49, 24, 22, ui.ink, true);
    d.text("东京，多云", 49, 43, 10, ui.muted);
    for (int i = 0; i < 4; ++i) {
      constexpr const char *days[] = {"周四", "周五", "周六", "周日"};
      constexpr const char *temp[] = {"11°", "8°", "3°", "7°"};
      float x = 26 + i * 44.f;
      d.mid(days[i], x, 65, 10, ui.muted);
      d.icon(i == 1 ? CloudIcon : Sun, x, 84, 14, 0x7189be);
      d.mid(temp[i], x, 103, 10, ui.ink, true);
    }
    break;
  }
  case Currency: {
    d.card(0, 0, w, h);
    d.text(exchange_ ? "日元" : "人民币", 14, 17, 10, ui.muted);
    d.text(exchange_ ? "人民币" : "日元", 114, 17, 10, ui.muted);
    d.text(exchange_ ? "24,000" : "1,200", 14, 40, 16, ui.ink, true);
    d.icon(Swap, 89, 31, 14, ui.accent);
    d.text(exchange_ ? "1,200" : "24,000", 110, 40, 16, ui.ink, true);
    break;
  }
  case Actions: {
    d.card(0, 0, 119, h, 12);
    for (int i = 0; i < 2; i++) {
      d.card(130, i * 67, 54, 57, 13);
      if (i)
        d.icon(BagIcon, 157, 86, 18, teal);
      else
        out.stroke_path("M144 25 L152 15 L159 21 L170 11", color(ui.accent), 2.5f);
      d.mid(i ? "找住宿" : "看票价", 157, 41 + i * 67, 10, ui.ink, true);
    }
    for (int i = 0; i < 4; ++i) {
      constexpr Icon marks[] = {UTurn, Share, CalendarIcon, Trash};
      constexpr const char *items[] = {"改签", "分享行程", "加到日历", "退票"};
      d.icon(marks[i], 18, 17 + 30 * i, 13, i == 3 ? ui.danger : ui.ink);
      d.text(items[i], 33, 17 + 30 * i, 11, i == 3 ? ui.danger : ui.ink);
    }
    break;
  }
  case Ticket:
    d.card(0, 0, w, h, 11);
    d.text("预订号", 12, 21, 10, ui.muted);
    d.text(feedback_.empty() ? "K7Q2MX" : feedback_, 53, 21, 11, ui.ink, true);
    d.icon(Copy, 166, 21, 14);
    break;
  case Bag:
    d.card(71, 0, 113, 31, 15);
    out.save();
    out.clip_rounded_rect(75, 4, 23, 23, 9, true);
    out.draw_image(photos[track_], 68, 4, 38, 23);
    out.restore();
    d.text("旅途音乐", 103, 15, 10, ui.ink, true);
    if (playing_) {
      d.rect(161, 10, 3, 11, 1, ui.accent);
      d.rect(167, 10, 3, 11, 1, ui.accent);
    } else
      out.fill_path("M162 10 L171 15.5 L162 21 Z", color(ui.accent));
    d.card(0, 0, 64, 31, 15);
    d.icon(Heart, 16, 15, 13, pink);
    d.text(liked_ ? "已收藏" : "收藏", 27, 15, 10, ui.ink, true);
    d.card(0, 54, w, 66, 13);
    d.dot(33, 87, 19, ui.line);
    d.dot(33, 87, 16, ui.surface);
    for (int i = 0; i < 71; ++i)
      d.dot(33 + 17.5f * std::sin(i * .063f), 87 - 17.5f * std::cos(i * .063f), 1.8f, green);
    d.icon(BagIcon, 33, 87, 14);
    d.text("18 公斤", 64, 78, 13, ui.ink, true);
    d.text("免费托运 25 公斤", 64, 96, 10, ui.muted);
    break;

  case Explore: {
    out.save();
    out.clip_rounded_rect(0, 52, 304, 184, 20, true);
    for (int i = -2; i <= 2; ++i) {
      float x = 304 * (offset_.position + i);
      if (std::abs(x) >= 304)
        continue;
      int idx = (slide_ + i + 3) % 3;
      if (detail_.origin == Explore && idx == detail_.image) {
        d.rect(x, 52, 304, 184, 0, ui.line);
        continue;
      }
      d.photo(photos[idx], {x, 52, 304, 184}, 0);
      d.fade(x, 154, 304, 82, 0x102038, 0x101422, 0, .67f);
      auto &place = places[slide_place[idx]];
      d.text(place.name, x + 16, 212, 20, white, true);
      d.text(place.duration, x + 65, 215, 12, white);
    }
    out.restore();
    for (int i = 0; i < 2; ++i) {
      float x = i ? 280 : 24;
      d.dot(x, 145, 13, ui.surface, .94f);
      d.icon(Arrow, x, 145, 13, ui.ink, i ? 0 : 180, 2.5);
    }
    float start = 136;
    for (int i = 0; i < 3; ++i) {
      float size = i == slide_ ? 15 : 5;
      d.rect(start, 245, size, 5, 2.5f, i == slide_ ? ui.ink : ui.line);
      start += size + 4;
    }
    float list_height = searching_ ? std::max(1, int(matches_.size())) * 41 + 8 : 0;
    d.card(0, 0, 304, 40 + list_height, 14, ui.surface, searching_ ? 1.6f : 1.f);
    if (searching_)
      d.border(0, 0, 304, 40 + list_height, 14, ui.accent, 1.2f);
    d.icon(SearchIcon, 18, 20, 15, ui.muted);
    out.save();
    out.clip_rect(31, 3, 216, 35);
    d.text(query_.empty() ? "想去哪儿" : query_, 33, 20, 13, query_.empty() ? ui.muted : ui.ink,
           !query_.empty());
    if (searching_ && int(clock_ / 500) % 2 == 0) {
      float len = 0;
      box_->measure_text_width(query_, "sans-serif, cjk", 13, true, len);
      d.rect(32 + len, 12, 1.3, 16, .6, ui.accent);
    }
    out.restore();
#ifndef __ANDROID__
    d.rect(258, 11, 36, 18, 5, ui.well);
    d.mid("Ctrl K", 276, 20, 10, ui.muted, true);
#endif
    if (searching_) {
      if (matches_.empty())
        d.mid("没有匹配的目的地", 152, 62, 12, ui.muted);
      for (size_t i = 0; i < matches_.size(); ++i) {
        const auto &place = places[matches_[i]];
        float y = 64 + i * 41;
        if (i == size_t(match_))
          d.rect(7, y - 19, 290, 38, 9, ui.tint);
        d.badge(place.slide == 1 ? Sun : Pin, 26, y, 23,
                matches_[i] == 2   ? purple
                : place.slide == 1 ? orange
                                   : teal);
        d.text(place.name, 46, y, 13, ui.ink, true);
        d.text(place.duration, matches_[i] == 2 ? 110 : 82, y + 1, 11, ui.muted);
        d.right(money(place.price), 286, y, 13, ui.ink, true);
      }
    }
    break;
  }
  case Itinerary:
    itinerary_.paint(out, *box_, ui, h);
    break;
  case Route: {
    d.card(8, 0, 288, h);
    out.save();
    out.translate(14, 6);
    out.clip_rounded_rect(0, 0, 276, 142, 13, true);
    // Web Mercator, centered at 139.74 E, 35.62 N. Keep pins and labels
    // at screen size as the offline Tokyo map and route zoom beneath them.
    const float zoom = float(map_zoom_.position);
    const float dx = (zoom - 1) * (map_x_ - 138);
    const float dy = (zoom - 1) * (map_y_ - 71);
    d.map_image(assets + "tokyo.png", {dx, dy, 276 * zoom, 142 * zoom});
    draw_route(d, {dx, dy, 276 * zoom, 142 * zoom}, 1);
    auto point = [&](float x, float y, const char *name, unsigned tint, bool left) {
      x = x * zoom + dx;
      y = y * zoom + dy;
      d.dot(x, y, 7, white);
      d.dot(x, y, 5.5f, tint);
      d.dot(x, y, 2.3f, white);
      const float label = x + (left ? -27 : 37);
      d.card(label - (left ? 17 : 27), y - 10, left ? 34 : 54, 20, 7, ui.surface, .65f);
      d.mid(name, label, y, 10, ui.ink, true);
    };
    d.mid("东京湾", 217 * zoom + dx, 86 * zoom + dy, 11, ui.dark ? 0xc4e8ff : 0x457da9, true);
    d.mid("东京", 154 * zoom + dx, 27 * zoom + dy, 12, ui.dark ? white : ui.secondary, true);
    point(stops[1].x, stops[1].y, "新宿", pink, true);
    point(stops[0].x, stops[0].y, "羽田机场", blue, false);
    d.card(239, 8, 28, 28, 9, ui.surface, .85f);
    d.line(247, 22, 259, 22, ui.accent, 2);
    if (!map_detail_)
      d.line(253, 16, 253, 28, ui.accent, 2);
    out.restore();
    d.icon(Car, 29, 164, 15, ui.accent);
    d.text("机场巴士  42 分钟", 43, 164, 12, ui.ink, true);
    d.right("18:55 到", 260, 164, 11, ui.muted);
    d.icon(Arrow, 274, 164, 13, ui.accent);
    d.mid("OpenFreeMap · © OpenMapTiles · © OpenStreetMap (ODbL)", 152, 184, 9, ui.secondary);
    break;
  }
  case Tags: {
    constexpr const char *items[] = {"带老人", "吃素", "宠物同行", "夜航"};
    for (int i = 0; i < 4; ++i) {
      bool on = preferences_ & (1 << i);
      d.card(2 + i * 76, 6, 72, 31, 15, on ? ui.ink : ui.surface, .7f);
      d.icon(i == 0   ? Person
             : i == 1 ? BagIcon
             : i == 2 ? Heart
                      : Clock,
             15 + 76 * i, 21, 12, on ? ui.surface : ui.ink);
      d.mid(items[i], 46 + i * 76, 21, 10, on ? ui.surface : ui.ink, true);
    }
    break;
  }
  case Seats: {
    d.card(12, 0, 328, 250);
    d.rect(23, 12, 306, 186, 13, ui.well);
    for (int r = 0; r < 6; ++r) {
      float y = 31 + r * 27 + (r >= 3 ? 21 : 0);
      d.mid(std::string(1, seat_rows[r]), 32, y, 10, ui.muted);
      for (int c = 0; c < 8; ++c) {
        int id = r * 8 + c;
        float x = 51 + c * 36.5f;
        if (!r)
          d.mid(to_string(c + 11), x, 109, 10, ui.muted);
        if (id == seat_) {
          d.card(x - 13, y - 10, 26, 20, 6, ui.primary, .65f);
          d.icon(Check, x, y, 13, white, 0, 2.6f);
        } else if (!available(r, c))
          d.rect(x - 13, y - 10, 26, 20, 6, ui.line);
        else {
          d.rect(x - 13, y - 10, 26, 20, 6, c == 3 ? ui.selected : ui.surface);
          d.border(x - 13, y - 10, 26, 20, 6,
                   hover_ == id ? ui.accent
                   : c == 3     ? ui.accent
                                : ui.dark ? ui.raised : 0xc6d8f2,
                   hover_ == id ? 2 : 1);
        }
      }
    }
    d.text("已选座位", 27, 211, 10, ui.muted);
    d.text("选座费", 81, 211, 10, ui.muted);
    d.text(seat_name(seat_), 27, 231, 16, ui.ink, true);
    d.text(money(seat_fee(seat_)), 81, 231, 16, ui.ink, true);
    d.card(250, 207, 78, 32, 9, confirmed_ ? 0x087b5b : ui.primary, .75);
    d.mid(confirmed_ ? "已选定" : "就坐这里", 289, 223, 12, white, true);
    if (hover_ >= 0) {
      int r = hover_ / 8, c = hover_ % 8;
      float anchor = 51 + c * 36.5f, x = std::clamp(anchor - 51, 18.f, 232.f),
            y = 31 + r * 27 + (r >= 3 ? 21 : 0);
      bool below = r == 0;
      float top = below ? y + 18 : y - 46;
      d.card(x, top, 102, 28, 9, 0x181b20, 1.5);
      out.save();
      out.translate(anchor, below ? top : top + 28);
      out.scale(1, below ? -1 : 1);
      out.fill_path("M-6 -1 L0 5 L6 -1 Z", color(0x181b20));
      out.restore();
      d.text(seat_name(hover_), x + 9, top + 14, 11, white, true);
      d.text((r == 0 || r == 5)   ? "靠窗"
             : (r == 1 || r == 4) ? "中间"
                                  : "过道",
             x + 37, top + 14, 10, 0xced1d8);
      d.right(seat_fee(hover_) ? money(seat_fee(hover_)) : "免费", x + 94, top + 14, 10, 0x92caff,
              true);
    }
    break;
  }
  case Hotel: {
    d.card(12, 0, 328, h);
    for (int i = 0; i < 3; ++i) {
      const auto thumb = Frame::hotel_thumbnail(i);
      if (detail_.origin == Hotel && !lodging_parent_ && detail_.image == i)
        d.rect(thumb.x, thumb.y, thumb.w, thumb.h, 11, ui.well);
      else
        d.photo(assets + "stay" + to_string(2 - i) + ".jpg", thumb, 11);
    }
    d.text("悬崖边的小旅馆", 23, 150, 13, ui.ink, true);
    d.text("离海滩 200 米，含早餐", 23, 172, 10, ui.muted);
    d.icon(Star, 244, 157, 13, 0xffad13);
    d.text("4.9", 254, 157, 11, ui.ink, true);
    d.right("¥860 / 晚", 329, 157, 12, ui.ink, true);
    break;
  }
  case Review:
    d.card(12, 0, 328, h);
    d.dot(43, 33, 16, purple);
    d.mid("许", 43, 33, 13, white, true);
    d.text("许言", 70, 23, 11, ui.ink, true);
    d.text("早上六点去山顶，云就在脚下面。值得早起。", 70, 42, 10, ui.secondary);
    d.right("”", 326, 36, 32, ui.line, true);
    break;

  case Phone: {
    d.card(0, 0, w, h, 34, 0x14151a, 2);
    graphics::LinearGradient sunset(0, .06f, 0, 3.8f);
    sunset.add_stop(0, rgb(0x140f5e, 1));
    sunset.add_stop(.31f, rgb(0x912e64, .82f));
    sunset.add_stop(.49f, rgb(0xf17b4f, .67f));
    sunset.add_stop(.69f, rgb(0x8c294a, .76f));
    sunset.add_stop(1, rgb(0x370820, .9f));
    out.save();
    out.clip_rounded_rect(6, 6, 170, 374, 29);
    out.draw_image(assets + "clouds.jpg", 6, 6, 170, 374);
    out.draw_rect(6, 6, 170, 374, 0, Paint(sunset), Paint::none(), 0);
    out.restore();
    for (int i = 38; i > 0; --i)
      d.dot(132, 157, i, 0xffedbd, .055f);
    d.border(1, 1, w - 2, h - 2, 34, 0x34353c, 1.5f);
    d.text("18:42", 22, 20, 9, white, true);
    d.icon(Wifi, 143, 20, 11, white);
    d.border(152, 17, 11, 6, 2, white, .75f);
    d.rect(153, 18, 7, 4, 1, white);
    float amount = float(island_.position), y = 50 + amount * 74;
    d.mid("12月23日 星期三", 91, y, 10, white, true);
    d.mid("18:42", 91, y + 34, 45, white, true);
    d.rect(57 - 44 * amount, 12, 68 + 88 * amount, 18 + 67 * amount, 9 + 12 * amount, 0x030305);
    if (amount < .6f) {
      d.badge(Plane, 68, 21, 12, blue);
      d.right("38 分", 117, 21, 9, 0xffbc37, true);
    } else {
      d.badge(Plane, 36, 36, 26, blue);
      d.text("开始登机", 55, 29, 12, white, true);
      d.text(flight_number() + " 飞往东京", 55, 44, 9, 0xb7bac0);
      d.dot(145, 35, 13, 0xffb438);
      d.dot(145, 35, 10, 0x15161a);
      d.mid("38", 145, 35, 10, white, true);
      for (int i = 0; i < 2; ++i) {
        d.rect(22 + i * 72, 60, 66, 27, 9, i ? blue : 0x252931);
        d.mid(i ? "去 B12" : "登机牌", 55 + i * 72, 73, 11, white, true);
      }
    }
    d.rect(14, 269, 154, 90, 16, 0x1b061d, .69f);
    d.badge(Plane, 30, 285, 13, blue);
    d.text(flight_number(), 41, 285, 10, white, true);
    d.right("准时", 158, 285, 10, 0x90e8b1, true);
    d.text("PVG", 24, 307, 15, white, true);
    d.right("HND", 158, 307, 15, white, true);
    d.line(61, 307, 119, 307, 0xd2bdc9);
    d.icon(Plane, 91, 307, 13, white, 45);
    for (int i = 0; i < 3; ++i) {
      d.text(i == 0 ? "登机口" : i == 1 ? "座位" : "登机", 24 + i * 50, 327, 9, 0xd5bfc8);
      d.text(i == 0   ? (gate_changed_ ? "B7" : "B12")
             : i == 1 ? seat_name(seat_)
                      : "19:20",
             24 + i * 50, 343, 11, white, true);
    }
    d.rect(59, 372, 64, 2.6, 1.3, white);
    for (int i = notices_.count() - 1; i >= 0; --i) {
      const int id = notices_.count() - 1 - i;
      const auto card = motion::stack_placement(i, 49.f * i, float(expand_.position), 5, 6,
                                                notices_.progress(id), 16);
      const float x = 14 + card.inset, top = 116 + card.top + displacement_;
      out.save();
      out.set_global_alpha(card.opacity);
      d.card(x, top, 182 - 2 * x, 43, 13, ui.surface);
      d.badge(id == 0   ? Swap
              : id == 1 ? BagIcon
                        : Person,
              x + 19, top + 21, 24,
              id == 0   ? orange
              : id == 1 ? green
                        : blue);
      d.text(id == 0   ? "登机口改到 B7"
             : id == 1 ? "行李已装机"
                       : "周远到登机口了",
             x + 37, top + 14, 10, ui.ink, true);
      d.text(id == 0   ? "走过去大约 6 分钟"
             : id == 1 ? "1 件，18 公斤"
                       : "帮你占了座",
             x + 37, top + 29, 9, ui.muted);
      out.restore();
    }
    break;
  }
  case Coupon:
    d.card(8, 0, 166, 70, 14, 0xff644e);
    d.rect(8, 0, 166, 70, 14, 0xff902f, .25f);
    d.text("满 2,000 可用", 22, 17, 10, white);
    d.text("¥150", 22, 43, 21, white, true);
    d.rect(119, 23, 43, 25, 12, white);
    d.mid(claimed_ ? "已领" : "领取", 140, 35, 11, 0xf75c49, true);
    break;
  case Rating:
    d.card(8, 0, 166, h);
    d.mid("这趟玩得怎么样", 91, 24, 12, ui.ink, true);
    for (int i = 0; i < 5; ++i)
      d.icon(Star, 25 + 33 * i, 56, 20, i < rating_ ? 0xffaf1a : ui.line);
    d.mid(rating_ >= 5 ? "非常满意" : rating_ == 4 ? "还挺满意" : "感谢反馈", 91, 88, 11, ui.muted);
    break;
  case Network:
  case Alert: {
    bool wifi = tile == Network;
    d.card(8, 0, 166, h);
    d.icon(wifi ? Wifi : Bell, 27, 26, 14);
    d.text(wifi ? "机上网络" : "降价提醒", 40, 26, 12, ui.ink, true);
    d.toggle(128, 16, wifi ? network_ : alerts_);
    d.text(wifi ? "平飞以后自动连接" : "查看近期票价走势", 20, 55, 10, wifi ? ui.muted : ui.accent);
    if (!wifi)
      d.icon(Arrow, 152, 55, 12, ui.accent);
    break;
  }
  default:
    break;
  }
}
} // namespace patterns
