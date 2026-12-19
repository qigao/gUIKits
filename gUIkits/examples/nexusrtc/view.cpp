#include "view.h"

#include <gUIkits/text_util.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace nexusrtc {
namespace {

using Color = gUIkits::Color;
Color rgb(unsigned n, float a = 1) {
  return {((n >> 16) & 255) / 255.0f, ((n >> 8) & 255) / 255.0f, (n & 255) / 255.0f, a};
}

const Color clear = rgb(0, 0);
const Color white = rgb(0xf8fafc);
const Color light = rgb(0xe2e8f0);
const Color muted = rgb(0x94a3b8);
const Color faint = rgb(0x64748b);
const Color slate = rgb(0x1e293b);
const Color raised = rgb(0x334155);
const Color panel = rgb(0x12192b);
const Color deep = rgb(0x0b1120);
const Color field = rgb(0x0f172a);
const Color edge = rgb(0x28354a);
const Color green = rgb(0x10b981);
const Color mint = rgb(0x6ee7b7);
const Color iris = rgb(0xc7d2fe);
const Color purple = rgb(0x272848);
const Color amber = rgb(0xfcd34d);
const Color blue = rgb(0x7dd3fc);
const Color red = rgb(0xfda4af);
const Color rose = rgb(0xe11d48);

Color hsl(int hue, float saturation, float lightness, float alpha = 1) {
  const float chroma = (1 - std::abs(2 * lightness - 1)) * saturation;
  const float h = hue / 60.0f;
  const float other = chroma * (1 - std::abs(std::fmod(h, 2.0f) - 1));
  const std::array<Color, 6> sections{{{chroma, other, 0, alpha},
                                       {other, chroma, 0, alpha},
                                       {0, chroma, other, alpha},
                                       {0, other, chroma, alpha},
                                       {other, 0, chroma, alpha},
                                       {chroma, 0, other, alpha}}};
  auto c = sections[static_cast<int>(h) % sections.size()];
  const float m = lightness - chroma / 2;
  c.r += m;
  c.g += m;
  c.b += m;
  return c;
}

Rect intersect(Rect a, Rect b) {
  const float x = std::max(a.x, b.x), y = std::max(a.y, b.y);
  return {x, y, std::max(0.0f, std::min(a.right(), b.right()) - x),
          std::max(0.0f, std::min(a.bottom(), b.bottom()) - y)};
}

struct Glyph {
  std::string_view name, path;
};

constexpr Glyph icons[] = {
    {"people", "M17 21v-2a4 4 0 0 0-4-4H5a4 4 0 0 0-4 4v2 M23 21v-2a4 4 0 0 0-3-3.87 M16 3.13a4 4 "
               "0 0 1 0 7.75 M13 7a4 4 0 1 0-8 0a4 4 0 1 0 8 0"},
    {"mobile", "M8 2h8q2 0 2 2v16q0 2-2 2H8q-2 0-2-2V4q0-2 2-2z M11 18h2"},
    {"monitor", "M4 3h16q2 0 2 2v10q0 2-2 2H4q-2 0-2-2V5q0-2 2-2z M8 22h8m-4-5v5"},
    {"layers", "m12 2 10 5-10 5L2 7z M22 12l-10 5-10-5m20 5-10 5-10-5"},
    {"mic", "M12 2a3 3 0 0 1 3 3v7a3 3 0 0 1-6 0V5a3 3 0 0 1 3-3z M5 10v2a7 7 0 0 0 14 0v-2 M12 "
            "19v3m-3 0h6"},
    {"muted", "m3 3 18 18M9 9v3a3 3 0 0 0 5.1 2.1M9 6V5a3 3 0 0 1 6 0v5m-10 0v2a7 7 0 0 0 11.3 "
              "5.5M19 10v2a7 7 0 0 1-.35 2.2M12 19v3m-3 0h6"},
    {"video", "M4 5h10q2 0 2 2v10q0 2-2 2H4q-2 0-2-2V7q0-2 2-2z M16 10l6-3v10l-6-3"},
    {"signal", "M4 20v-3m5 3v-6m5 6v-9m5 9V6"},
    {"phone", "M5 3h4l1 5-2 2a12 12 0 0 0 6 6l2-2 5 1v4q0 2-2 2A17 17 0 0 1 3 5q0-2 2-2z"},
    {"backspace", "M10 4h10q2 0 2 2v12q0 2-2 2H10L2 12z M12 9l6 6m0-6-6 6"},
    {"pin", "M16 3l5 5-3 1-1 5-3 3-3-3-6 6m5-7-3-3 3-3 5-1z"},
    {"search", "M17 10.5a6.5 6.5 0 1 0-13 0a6.5 6.5 0 1 0 13 0m-1 5.5 5 5"},
    {"close", "m6 6 12 12M18 6 6 18"}};

const char *family(bool emoji, bool mono) {
  if (emoji)
    return gUIkits::get_emoji_font_name();
  return mono ? "nexus-mono" : "sans-serif";
}

} // namespace

bool Rect::contains(float px, float py) const {
  return px >= x && px < right() && py >= y && py < bottom();
}

Rect Rect::inset(float x_space, float y_space) const {
  return {x + x_space, y + y_space, w - x_space * 2, h - y_space * 2};
}

View::View(Conference &conference, Controls controls)
    : room_(conference), controls_(std::move(controls)) {}

void View::shape(Rect r, Color fill, float radius, Color stroke, float line) {
  if (r.w <= 0 || r.h <= 0)
    return;
  out_->draw_rect(r.x, r.y, r.w, r.h, radius, gUIkits::Paint::solid(fill),
                  line > 0 ? gUIkits::Paint::solid(stroke) : gUIkits::Paint::none(), line);
}

void View::gradient(Rect r, Color from, Color to, float radius) {
  if (r.w <= 0 || r.h <= 0)
    return;
  gUIkits::graphics::LinearGradient paint(r.x / 100, r.y / 100, r.right() / 100, r.bottom() / 100);
  paint.add_stop(0, from);
  paint.add_stop(1, to);
  out_->draw_rect(r.x, r.y, r.w, r.h, radius, gUIkits::Paint(paint), gUIkits::Paint::none(), 0);
}

void View::circle(float x, float y, float radius, Color fill, Color stroke, float line) {
  if (radius <= 0)
    return;
  out_->draw_circle(x, y, radius, gUIkits::Paint::solid(fill),
                    line > 0 ? gUIkits::Paint::solid(stroke) : gUIkits::Paint::none(), line);
}

void View::symbol(std::string_view name, Rect r, Color ink) {
  const auto it = std::find_if(std::begin(icons), std::end(icons),
                               [name](const Glyph &icon) { return icon.name == name; });
  if (it == std::end(icons))
    return;
  out_->save();
  out_->translate(r.x, r.y);
  out_->scale(r.w / 24, r.h / 24);
  out_->stroke_path(std::string(it->path), gUIkits::Paint::solid(ink), 1.9f);
  out_->restore();
}
float View::measure(std::string_view text, float size, bool bold, bool mono) const {
  float result = 0;
  for (const auto &run : gUIkits::segment_text(std::string(text))) {
    const bool emoji = run.type == gUIkits::TextSegmentType::Emoji;
    result += controls_.measure(run.text, family(emoji, mono), size, bold && !emoji);
  }
  return result;
}

void View::label(std::string_view text, Rect r, float size, Color ink, bool bold, bool center,
                 bool mono) {
  if (text.empty() || r.w < 1 || r.h < 1)
    return;
  auto shortened = std::string(text);
  float width = measure(shortened, size, bold, mono);
  if (width > r.w) {
    std::vector<std::size_t> stops{0};
    for (std::size_t offset = 0; offset < shortened.size();) {
      gUIkits::utf8_next_scalar(shortened, offset);
      stops.push_back(offset);
    }
    auto limit = stops.size() - 1;
    while (limit > 0 &&
           measure(std::string_view(shortened).substr(0, stops[limit]), size, bold, mono) + size >
               r.w)
      --limit;
    shortened.resize(stops[limit]);
    shortened += "…";
    width = measure(shortened, size, bold, mono);
  }
  float x = r.x + (center ? std::max(0.0f, (r.w - width) / 2) : 0);
  for (const auto &run : gUIkits::segment_text(shortened)) {
    const bool emoji = run.type == gUIkits::TextSegmentType::Emoji;
    auto *font = family(emoji, mono);
    out_->draw_text(run.text, x, r.y + (r.h - size) / 2, font, size, bold && !emoji, ink);
    x += controls_.measure(run.text, font, size, bold && !emoji);
  }
}

std::vector<std::string> View::wrap(std::string text, float size, float width) const {
  std::istringstream words(text);
  std::vector<std::string> lines;
  std::string line, word;
  while (words >> word) {
    if (!line.empty() && measure(line + " " + word, size) > width) {
      lines.push_back(std::move(line));
      line.clear();
    }
    if (!line.empty())
      line += ' ';
    line += word;
  }
  if (!line.empty())
    lines.push_back(std::move(line));
  return lines;
}

void View::paragraph(std::string text, Rect r, float size, Color ink, float leading) {
  for (const auto &line : wrap(std::move(text), size, r.w)) {
    if (r.h < leading)
      break;
    label(line, {r.x, r.y, r.w, leading}, size, ink);
    r.y += leading;
    r.h -= leading;
  }
}

void View::hit(Rect box, std::string name, std::function<void()> fn) {
  const auto area = intersect(box, clip_);
  if (area.w > 2 && area.h > 2)
    buttons_.push_back({area, std::move(name), std::move(fn)});
}

void View::button(Rect r, std::string text, std::function<void()> fn, Color fill, Color ink,
                  Color border, float font, bool mono, std::string name) {
  if (name.empty())
    name = text;
  shape(r, fill, std::min(9.0f, r.h / 3), border, border.a > 0 ? 1 : 0);
  if (fn && r.contains(mouse_x_, mouse_y_) && clip_.contains(mouse_x_, mouse_y_)) {
    shape(r, rgb(0xffffff, .09f), std::min(9.0f, r.h / 3));
  }
  if (fn && name == focused_)
    shape(r, clear, std::min(9.0f, r.h / 3), blue, 2);
  label(text, r.inset(5, 0), font, ink, true, true, mono);
  if (fn)
    hit(r, std::move(name), std::move(fn));
}

void View::input_at(Field id, Rect r, bool mono) {
  shape(r, field, 10, edge, 1);
  fields_[id] = r.inset(mono ? 10 : 11, 2);
}

void View::clipping(Rect r, const std::function<void()> &paint) {
  const auto parent = clip_;
  clip_ = intersect(clip_, r);
  if (clip_.w > 0 && clip_.h > 0) {
    out_->save();
    out_->clip_rect(clip_.x, clip_.y, clip_.w, clip_.h);
    paint();
    out_->restore();
  }
  clip_ = parent;
}

void View::scrollbar(Rect r, float offset, float max) {
  if (max <= 0)
    return;
  const auto height = std::max(18.0f, r.h * r.h / (r.h + max));
  shape({r.right() - 3, r.y + (r.h - height) * offset / max, 3, height}, rgb(0x94a3b8, .30f), 1.5f);
}

void View::reset_scroll() { scroll_ = audio_scroll_ = filter_scroll_ = modal_scroll_ = 0; }
void View::reset_roster_scroll() {
  if (room_.tab == Tab::People)
    scroll_ = 0;
}

void View::change_preview() {
  room_.handset = !room_.handset;
  room_.page = 0;
  room_.drawer.reset();
  reset_scroll();
}

void View::show(Dialog dialog) {
  if (dialog != Dialog::None) {
    modal_trigger_ = focused_;
    focused_ = dialog == Dialog::DialIn ? "Close dial-in" : "Close scaling";
  } else {
    focused_ = std::move(modal_trigger_);
  }
  room_.dialog = dialog;
  modal_scroll_ = 0;
}

void View::tab(Tab selected) {
  room_.tab = selected;
  scroll_ = selected == Tab::Chat ? 1000000 : 0;
}

void View::dial() {
  if (!room_.dial(controls_.read(Destination), controls_.read(Guest)))
    room_.notify(room_.in_call ? "Enter a phone number or SIP URI"
                               : "Rejoin the conference to dial out");
}

void View::send_chat() {
  if (room_.send_chat(controls_.read(Message))) {
    controls_.write(Message, "");
    scroll_ = 1000000;
  }
}

void View::paint(float width, float height, gUIkits::RenderCommandList &commands,
                 bool reduced_motion) {
  out_ = &commands;
  motion_ = !reduced_motion;
  window_ = {0, 0, width, height};
  clip_ = window_;
  fields_.fill({});
  buttons_.clear();
  scroll_area_ = audio_area_ = filter_area_ = modal_area_ = {};
  app_ = window_;

  gradient(window_, rgb(0x172036), rgb(0x070a12), 0);
  if (room_.handset && width > 418) {
    const auto h = std::min(840.0f, height - 20);
    const Rect frame{(width - 396) / 2, (height - h) / 2, 396, h};
    out_->set_shadow(gUIkits::graphics::Shadow::drop(0, 24, 40, rgb(0, .55f)));
    shape(frame, rgb(0x263147), 40);
    out_->clear_shadow();
    app_ = frame.inset(6, 6);
    shape(app_, deep, 34);
  }
  compact_ = app_.w < 640;
  overlay_ = app_.w < 1024;
  show_sidebar_ = room_.drawer.value_or(!overlay_);
  const float header_height = compact_ ? 87 : app_.w < 992 ? 80 : 56;
  const float dock_height = compact_ ? 63 : 58;
  const Rect body{app_.x, app_.y + header_height, app_.w,
                  std::max(0.0f, app_.h - header_height - dock_height)};
  const auto side_width = compact_ ? body.w : 356.0f;
  side_ = {body.right() - side_width, body.y, side_width, body.h};
  stage_ = body;
  if (!overlay_ && show_sidebar_)
    stage_.w -= side_width;
  const auto gallery = room_.gallery(compact_);
  clipping(app_, [&] {
    header(gallery, {app_.x, app_.y, app_.w, header_height});
    stage(gallery);
    if (show_sidebar_)
      sidebar(side_);
    dock({app_.x, app_.bottom() - dock_height, app_.w, dock_height});
  });
  if (room_.dialog != Dialog::None)
    modal(gallery);
  if (!room_.toast.empty()) {
    const auto w = std::min(window_.w - 24, measure(room_.toast, 12, true) + 28);
    const Rect note{(window_.w - w) / 2, std::min(app_.y + 65, window_.h - 38), w, 33};
    shape(note, field, 16, rgb(0x10b981, .65f), 1);
    label(room_.toast, note.inset(10, 0), 12, white, true, true);
  }
  out_ = nullptr;
}

void View::header(const Gallery &gallery, Rect r) {
  const auto group = [&](float x, float y, float w, float h) {
    shape({x, y, w, h}, deep, 9, edge, 1);
  };
  shape(r, rgb(0x141d31, .95f), room_.handset ? 20 : 0, edge, 1);
  const float pad = compact_ ? 11 : 16;
  const float x = r.x + pad;
  gradient({x, r.y + 9, 36, 36}, rgb(0x34d399), rgb(0x4f46e5), 11);
  symbol("people", {x + 8, r.y + 17, 20, 20}, white);
  const float left = x + 46;
  label("Global All-Hands • Con-Call", {left, r.y + 7, compact_ ? r.w - 70 : 225, 23},
        compact_ ? 13 : 14, white, true);
  if (r.w >= 1240) {
    const auto tier = std::string(gallery.layer.substr(0, gallery.layer.find(" ")));
    const auto status = std::string("● SFU: ") + std::to_string(gallery.subscribed) + " Live • " +
                        std::to_string(gallery.paused) + " Paused (" + tier + ")";
    const auto w = measure(status, 10, true, true) + 16;
    shape({left + 188, r.y + 9, w, 19}, rgb(0x103b36), 10, rgb(0x206657), 1);
    label(status, {left + 195, r.y + 9, w - 14, 19}, 10, mint, true, true, true);
  }
  button(
      {left, r.y + 28, 104, 19}, "PIN: 849-201# ⧉",
      [this] { controls_.copy("849-201#", "Room PIN copied"); }, clear, muted, clear, 10, true,
      "Copy room PIN");
  const auto call =
      room_.in_call ? "• " + call_time(room_.elapsed) : "• Left " + call_time(room_.elapsed);
  label(call, {left + 105, r.y + 29, 94, 17}, 10, light, false, false, true);
  if (room_.low_data) {
    const Rect badge{left + 167, r.y + 30, 65, 16};
    shape(badge, rgb(0x453119), 5);
    label("Audio-Only", badge, 9, amber, true, true);
  }

  const float y = r.y + (compact_ ? 51 : r.w < 992 ? 48 : 14);
  const float preset_w = compact_ ? (r.w < 354 ? 22.0f : 27.0f) : 29.0f;
  const float prefix = compact_ ? 0 : 70;
  const float group_width = preset_w * 3 + 6 + prefix;
  const float preset_x = compact_ || r.w < 992 ? x
                                               : std::min(r.x + (r.w - group_width) / 2 + 14,
                                                          r.right() - 427 - group_width);
  group(preset_x, y, group_width, 27);
  if (!compact_)
    label("ATTENDEES:", {preset_x + 9, y, prefix - 12, 27}, 9, muted, true, false, true);
  const int presets[] = {4, 8, 36};
  for (int i = 0; i < 3; ++i) {
    const int amount = presets[i];
    const auto text = std::to_string(amount);
    const auto selected = room_.people.size() == static_cast<std::size_t>(amount);
    button(
        {preset_x + prefix + 3 + i * preset_w, y + 2, preset_w, 23}, text,
        [this, amount] {
          room_.load(amount);
          controls_.write(Search, "");
          reset_scroll();
          room_.notify("Loaded " + std::to_string(amount) + " attendees (" +
                       std::to_string(room_.count(Filter::Mobile)) + " Mobile PSTN/SIP Bridged)");
        },
        selected ? green : clear, selected ? deep : light, clear, 11, false,
        "Load " + text + " attendees");
  }
  float bx = compact_ ? preset_x + group_width + 7 : r.right() - 419;
  const float dial_width = compact_ ? (r.w < 354 ? 48.0f : 59.0f) : 83.0f;
  button(
      {bx, y, dial_width, 27}, "Dial-In", [this] { show(Dialog::DialIn); }, rgb(0x11372f), mint,
      rgb(0x226452), 11);
  bx += dial_width + 7;
  const float grid_w = compact_ ? 35 : 42,
              speaker_w = compact_ ? (r.w < 354 ? 46.0f : 52.0f) : 57.0f;
  group(bx, y, grid_w + speaker_w + 5, 27);
  button(
      {bx + 2, y + 2, grid_w, 23}, "Grid",
      [this] {
        room_.speaker = false;
        room_.page = 0;
      },
      room_.speaker ? clear : raised, room_.speaker ? muted : white, clear);
  button(
      {bx + grid_w + 2, y + 2, speaker_w, 23}, "Speaker",
      [this] {
        room_.speaker = true;
        room_.page = 0;
      },
      room_.speaker ? raised : clear, room_.speaker ? white : muted, clear);
  bx += grid_w + speaker_w + 12;
  const float arch_width = compact_ ? 32 : 102;
  const Rect scale{bx, y, arch_width, 27};
  button(
      scale, compact_ ? "" : "SFU Scaling", [this] { show(Dialog::Scaling); }, purple, iris,
      rgb(0x4a4881), 11, false, "SFU Scaling");
  if (compact_)
    symbol("layers", scale.inset(8, 5), iris);
  bx += arch_width + 7;
  const Rect preview{bx, y, compact_ ? std::max(31.0f, r.right() - pad - bx) : 95.0f, 27};
  const bool icon_only = preview.w < 58;
  button(
      preview,
      icon_only       ? ""
      : room_.handset ? "Desktop"
                      : "Mobile",
      [this] { change_preview(); }, slate, light, edge, 11, false,
      room_.handset ? "Desktop preview" : "Mobile preview");
  if (icon_only)
    symbol(room_.handset ? "monitor" : "mobile", {preview.x + (preview.w - 16) / 2, y + 5, 16, 16},
           light);
}

float View::stage_toolbar(const Gallery &g, Rect r) {
  const bool wrap_controls = r.w < 824;
  const auto first = g.first;
  const int last = first == 0 ? 0 : first + static_cast<int>(g.tiles.size()) - 1;
  const auto summary = "Tiles " + std::to_string(first) + "–" + std::to_string(last) + " of " +
                       std::to_string(g.total) + " (" + std::to_string(room_.people.size()) +
                       " Total)";
  shape({r.x, r.y, compact_ ? 165.0f : 175.0f, 26}, field, 8, edge, 1);
  label(summary, {r.x + 8, r.y, compact_ ? 149.0f : 160.0f, 26}, 10, light, false, false, true);
  float x = r.x + (compact_ ? 171 : 181);
  float y = r.y;
  if (wrap_controls) {
    x = r.x;
    y += 31;
  }
  const auto sort = std::string("⚡ ") +
                    (compact_ ? "Speaker Priority" : "Active-Speaker Priority:") +
                    (room_.priority ? " ON" : " OFF");
  const float sort_w = compact_ ? 140 : 183;
  button(
      {x, y, sort_w, 26}, sort,
      [this] {
        room_.priority = !room_.priority;
        room_.page = 0;
      },
      room_.priority ? rgb(0x12382f) : slate, room_.priority ? mint : light, edge);
  x += sort_w + 6;
  const std::string collapse = compact_ ? "📱 Audio Strip" : "📱 Compact PSTN/Audio Strip:";
  button(
      {x, y, compact_ ? 123.0f : 198.0f, 26}, collapse + (room_.ribbon ? " ON" : " OFF"),
      [this] {
        room_.ribbon = !room_.ribbon;
        room_.page = 0;
        audio_scroll_ = 0;
      },
      room_.ribbon ? rgb(0x12382f) : slate, room_.ribbon ? mint : light, edge);
  const float page_x = r.right() - 117;
  shape({page_x, r.y, 117, 26}, field, 9, edge, 1);
  button({page_x + 3, r.y + 1, 23, 24}, "‹",
         g.page > 0 ? std::function<void()>([this, page = g.page] { room_.page = page - 1; })
                    : nullptr,
         clear, g.page > 0 ? white : faint, clear, 16, false, "Previous gallery page");
  label("Page " + std::to_string(g.page + 1) + " / " + std::to_string(g.pages),
        {page_x + 24, r.y, 69, 26}, 10, white, false, true, true);
  button({page_x + 91, r.y + 1, 23, 24}, "›",
         g.page + 1 < g.pages
             ? std::function<void()>([this, page = g.page] { room_.page = page + 1; })
             : nullptr,
         clear, g.page + 1 < g.pages ? white : faint, clear, 16, false, "Next gallery page");
  if (!compact_ && r.w >= 796) {
    const float dx = page_x - 137;
    shape({dx, r.y, 131, 26}, field, 8, edge, 1);
    const int sizes[] = {6, 9, 12};
    for (int i = 0; i < 3; ++i) {
      const int density = sizes[i];
      button(
          {dx + 3 + i * 42, r.y + 2, 42, 22}, std::to_string(density) + "/pg",
          [this, density] {
            room_.density = density;
            room_.page = 0;
          },
          room_.density == density ? raised : clear, room_.density == density ? white : muted,
          clear, 10, true);
    }
  } else if (!compact_) {
    const float dx = page_x - 67;
    button(
        {dx, r.y, 61, 26}, std::to_string(room_.density) + "/pg",
        [this] {
          room_.density = room_.density == 12 ? 6 : room_.density + 3;
          room_.page = 0;
        },
        slate, white, edge, 10, true, "Cycle tiles per page");
  }
  return wrap_controls ? 65 : 34;
}

void View::stage(const Gallery &g) {
  if (stage_.h <= 0)
    return;
  clipping(stage_, [&] {
    auto r = stage_.inset(compact_ ? 10 : 16, 10);
    if (room_.pending) {
      const Rect banner{r.x, r.y, r.w, 30};
      shape(banner, rgb(0x352b20), 12, rgb(0x70502b), 1);
      circle(r.x + 11, r.y + 15, 3, amber);
      label("Dialing " + room_.pending->destination + " (" + room_.pending->label +
                ") • 180 Ringing...",
            {r.x + 21, r.y, r.w - 89, 30}, 11, amber, true);
      button(
          {r.right() - 63, r.y + 3, 60, 24}, "Cancel", [this] { room_.cancel_dial(); },
          rgb(0x58402c), amber, clear, 10, false, "Cancel outbound call");
      r.y += 39;
      r.h -= 39;
    }
    if (!room_.in_call) {
      const Rect intermission{r.x + (r.w - std::min(r.w, 390.0f)) / 2, r.y + r.h * .29f,
                              std::min(r.w, 390.0f), 180};
      shape(intermission, panel, 22, edge, 1);
      label("You left the conference", {intermission.x, intermission.y + 40, intermission.w, 34},
            18, white, true, true);
      label("Global All-Hands • Con-Call",
            {intermission.x, intermission.y + 78, intermission.w, 20}, 12, muted, false, true);
      button(
          {intermission.x + (intermission.w - 100) / 2, intermission.y + 115, 100, 36},
          "Rejoin Call", [this] { room_.set_in_call(true); }, green, deep, clear, 12, false,
          "Rejoin conference");
      return;
    }
    const float toolbar = stage_toolbar(g, r);
    r.y += toolbar;
    r.h -= toolbar;
    if (!g.audio.empty()) {
      audio_ribbon(g, {r.x, r.y, r.w, 40});
      r.y += 48;
      r.h -= 48;
    }
    if (room_.captions) {
      const auto caption = room_.current_caption();
      const auto w = std::min(640.0f, r.w);
      const float h = compact_ ? 66 : 49;
      const Rect box{r.x + (r.w - w) / 2, r.bottom() - h, w, h};
      shape(box, rgb(0x090f1e), 13, edge, 1);
      label(caption.name, {box.x + 12, box.y + 4, box.w - 24, 16}, 11, mint, true);
      paragraph(std::string(caption.text), {box.x + 12, box.y + 20, box.w - 24, h - 21}, 11, white,
                14);
      r.h -= h + 8;
    }
    if (g.spotlight || g.share) {
      const auto strip = g.tiles.empty() ? 0.0f : std::min(compact_ ? 103.0f : 124.0f, r.h * .37f);
      tile(g.share ? nullptr : g.spotlight, {r.x, r.y, r.w, r.h - strip - 8}, true);
      r.y += r.h - strip;
      r.h = strip;
    }
    const auto n = static_cast<int>(g.tiles.size());
    if (n > 0 && r.h > 0) {
      const int columns = g.spotlight || g.share ? (compact_ ? 3 : 6)
                          : compact_             ? (n <= 2 ? 1 : 2)
                          : n <= 4               ? std::min(n, 2)
                          : n <= 9 || r.w < 820  ? 3
                                                 : 4;
      const int rows = (n + columns - 1) / columns;
      const float gap = compact_ ? 8 : 10;
      const float tile_w = (r.w - gap * (columns - 1)) / columns;
      const float tile_h = (r.h - gap * (rows - 1)) / rows;
      for (int i = 0; i < n; ++i) {
        tile(g.tiles[i], {r.x + (i % columns) * (tile_w + gap),
                          r.y + (i / columns) * (tile_h + gap), tile_w, tile_h});
      }
    }
    if (motion_) {
      for (std::size_t i = 0; i < room_.reactions.size(); ++i) {
        const auto &reaction = room_.reactions[i];
        const float time = std::chrono::duration<float>(Clock::now() - reaction.start).count();
        const float y = stage_.bottom() - 33 - std::clamp(time / 2.4f, 0.0f, 1.0f) * 155;
        const float x = stage_.x + stage_.w * (.25f + .12f * (i % 5));
        label(reaction.emoji, {x, y, 38, 33}, 27,
              rgb(0xffffff, std::clamp((2.4f - time) / .45f, 0.0f, 1.0f)), true, true);
      }
    }
  });
}

void View::audio_ribbon(const Gallery &g, Rect r) {
  shape(r, field, 12, edge, 1);
  label("Audio Only", {r.x + 9, r.y, 67, r.h}, 10, amber, true);
  audio_area_ = {r.x + 77, r.y + 3, r.w - 83, r.h - 6};
  const float card_w = compact_ ? 118 : 155;
  audio_max_ = std::max(0.0f, g.audio.size() * (card_w + 5) - audio_area_.w);
  audio_scroll_ = std::clamp(audio_scroll_, 0.0f, audio_max_);
  clipping(audio_area_, [&] {
    float x = audio_area_.x - audio_scroll_;
    for (const auto *p : g.audio) {
      const Rect chip{x, r.y + 6, card_w, 28};
      if (intersect(chip, audio_area_).w > 0) {
        button(
            chip, (p->muted ? "🔇 " : "🎙 ") + p->name,
            [this, id = p->id] { room_.toggle_mute(id); }, slate,
            p->join == Join::Pstn ? amber : light, edge, 10, false, "Toggle audio for " + p->name);
      }
      x += card_w + 5;
    }
  });
}

void View::tile(const Participant *p, Rect r, bool primary) {
  if (r.w < 18 || r.h < 22)
    return;
  const bool stream = p && p->video && !room_.low_data && p->join == Join::WebRtc;
  const bool phone = p && p->join != Join::WebRtc;
  const double level = p ? room_.audio_level(*p) : 0;
  const auto outline = p && p->pinned ? blue : level > .42 ? green : edge;
  const float radius = std::min(15.0f, r.h / 4);
  if (stream) {
    gradient(r, hsl(p->hue, .38f, .25f), hsl(p->hue, .42f, .105f), radius);
    const float cx =
        r.x + r.w * .5f + (motion_ ? std::sin(room_.animation_time() + p->hue) * 2.3f : 0);
    const float cy = r.y + r.h * .41f;
    const float head = std::min(r.w, r.h) * .162f;
    const float shoulder_y = cy + head * 2.1f;
    clipping({r.x + 2, r.y + 2, r.w - 4, std::max(0.0f, shoulder_y - r.y)}, [&] {
      out_->draw_ellipse(cx, shoulder_y, head * 1.9f, head * 1.2f,
                         gUIkits::Paint::solid(hsl(p->hue, .30f, .36f)), gUIkits::Paint::none(), 0);
    });
    circle(cx, cy, head, hsl(p->hue, .35f, .49f));
    if (level > .10)
      circle(cx, cy, head + 5 + float(level * 5), clear,
             rgb(0x34d399, static_cast<float>(level * .85)), 2);
  } else if (p) {
    shape(r, rgb(0x101728), radius);
    const auto radius = std::min(r.w, r.h) * .18f;
    const float cx = r.x + r.w * .5f, cy = r.y + r.h * .45f;
    if (level > .08)
      circle(cx, cy, std::min(radius + 7 + float(level * 10), r.h * .33f), clear,
             rgb(phone ? 0xfbbf24 : 0x10b981, .23f), 1.5f);
    circle(cx, cy, radius, phone ? rgb(0x442d24) : hsl(p->hue, .55f, .27f),
           phone ? rgb(0x9a6b37) : hsl(p->hue, .65f, .56f), 1.5f);
    label(phone ? (p->join == Join::Sip ? "☎️" : "📱") : initials(p->person),
          {cx - radius, cy - radius, radius * 2, radius * 2},
          std::clamp(radius * .76f, 10.0f, 32.0f), white, true, true);
  } else {
    gradient(r, rgb(0x0c192c), rgb(0x09111e), radius);
    label("LIVE SCREEN SHARE • VIEWPORT LAST-N SFU STREAM",
          {r.x + r.w * .08f, r.y + r.h * .17f, r.w * .84f, 20}, 12, light, true);
    float px = r.x + r.w * .08f, py = r.y + r.h * .55f;
    for (int i = 0; i <= 36; ++i) {
      const float x = r.x + (i / 36.0f * .84f + .08f) * r.w;
      const float y =
          r.y +
          (.55f + std::sin(i * .35f + (motion_ ? room_.animation_time() * 3 : 0)) * .12f) * r.h;
      out_->draw_line(px, py, x, y, gUIkits::Paint::solid(mint), 2);
      px = x;
      py = y;
    }
  }
  shape(r, clear, radius, outline, p && p->pinned ? 2 : 1.2f);
  const bool dense = r.w < 155 || r.h < 120;
  const std::string codec = !p                      ? "Screen Share"
                            : p->join == Join::Pstn ? "📱 PSTN"
                            : p->join == Join::Sip  ? "☎ SIP"
                                                    : "WebRTC";
  const float cw = std::min(r.w - 39, measure(codec, 9, false, true) + 15);
  shape({r.x + 7, r.y + 7, cw, 18}, rgb(0x020617, .73f), 5, rgb(0xffffff, .09f), 1);
  label(codec, {r.x + 13, r.y + 7, cw - 11, 18}, 9, phone ? amber : blue, true, false, true);
  if (p) {
    const Rect pin{r.right() - 30, r.y + 5, 25, 24};
    button(
        pin, "", [this, id = p->id] { room_.toggle_pin(id); },
        p->pinned ? rgb(0x144667) : rgb(0x0b1222, .80f), light, rgb(0xffffff, .11f), 10, false,
        "Pin " + p->name);
    symbol("pin", {pin.x + 6, pin.y + 5, 13, 13}, p->pinned ? blue : light);
    if (p->hand) {
      const Rect raised_hand{pin.x - 28, pin.y + 2, 24, 19};
      shape(raised_hand, rgb(0xfbbf24), 10);
      label("✋", raised_hand, 12, deep, false, true);
    }
  }
  const float bar_h = dense ? 30 : 39;
  const Rect bar{r.x + 5, r.bottom() - bar_h - 5, r.w - 10, bar_h};
  shape(bar, rgb(0x020617, .75f), 8);
  const float name_w = bar.w - (p ? 57 : 16);
  label(p ? p->name : "You • Screen Share", {bar.x + 8, bar.y + 2, name_w, dense ? 26.0f : 20.0f},
        primary ? 13 : 11, white, true);
  if (!dense)
    label(p ? p->subtitle : "SFU Presentation Stream", {bar.x + 8, bar.y + 20, name_w, 15}, 9,
          muted);
  if (p) {
    for (int i = 0; i < 3; ++i) {
      const float h = 3 + static_cast<float>(level) * (9 + (i == 1 ? 4 : 0));
      shape({bar.right() - 49 + 4.0f * i, bar.y + bar.h / 2 + 5 - h, 2.5f, h},
            p->muted ? faint : mint, 1.2f);
    }
    const Rect mute{bar.right() - 30, bar.y + (bar.h - 24) / 2, 24, 24};
    button(
        mute, "", [this, id = p->id] { room_.toggle_mute(id); }, p->muted ? rgb(0x482037) : slate,
        light, clear, 10, false, std::string(p->muted ? "Unmute " : "Mute ") + p->name);
    symbol(p->muted ? "muted" : "mic", mute.inset(5, 5), p->muted ? red : mint);
  }
}

void View::dock(Rect r) {
  const float button_h = compact_ ? 37 : 34;
  const float gap = compact_ ? 5 : 7;
  struct Item {
    std::string text, name;
    float width;
    Color fill, ink;
    std::function<void()> fn;
  };
  const bool muted_self = room_.local().muted;
  const bool video = room_.local().video && !room_.low_data;
  auto toggle_mic = [this] {
    if (room_.in_call)
      room_.toggle_mute(0);
  };
  auto toggle_cam = [this] {
    if (room_.in_call && !room_.low_data) {
      auto *self = room_.find(0);
      self->video = !self->video;
    }
  };
  auto toggle_share = [this] {
    if (room_.in_call) {
      room_.sharing = !room_.sharing;
      room_.page = 0;
    }
  };
  const auto dim = room_.in_call ? light : faint;
  std::vector<Item> items{
      {compact_ ? (muted_self ? "🔇" : "🎙️") : (muted_self ? "🔇 Unmute" : "🎙️ Mute"),
       muted_self ? "Unmute microphone" : "Mute microphone", compact_ ? 38.0f : 78.0f,
       muted_self ? rgb(0x452638) : slate, dim, toggle_mic},
      {compact_ ? (video ? "📹" : "🚫") : (video ? "📹 Video" : "🚫 Video Off"),
       video ? "Turn video off" : "Turn video on", compact_ ? 38.0f : 83.0f,
       video ? slate : rgb(0x452638), dim, toggle_cam},
      {compact_        ? "🖥️"
       : room_.sharing ? "🖥️ Stop Share"
                       : "🖥️ Share",
       "Toggle screen share",
       compact_        ? 38.0f
       : room_.sharing ? 106.0f
                       : 80.0f,
       room_.sharing ? rgb(0x194b47) : slate, dim, toggle_share},
      {compact_ ? "📶" : "📶 Low-Data", "Toggle low-data mode", compact_ ? 38.0f : 100.0f,
       room_.low_data ? rgb(0x58421f) : slate, room_.low_data ? amber : dim,
       [this] {
         room_.low_data = !room_.low_data;
         if (room_.low_data)
           room_.sharing = false;
         room_.notify(room_.low_data ? "Low-data audio-only mode is on"
                                     : "Normal video mode restored");
       }},
      {"✋", "Raise or lower hand", 38, room_.local().hand ? rgb(0x644618) : slate, dim, [this] {
         if (room_.in_call) {
           auto *self = room_.find(0);
           self->hand = !self->hand;
           room_.page = 0;
           if (self->hand)
             room_.react("✋");
         }
       }}};
  if (!compact_) {
    for (const auto *emoji : {"👍", "🎉", "🔥"}) {
      items.push_back({emoji, std::string("React ") + emoji, 32, field, light, [this, emoji] {
                         room_.react(emoji);
                         if (!motion_ && room_.in_call)
                           room_.notify(std::string(emoji) + " Reaction sent");
                       }});
    }
  }
  items.push_back({"CC", "Toggle captions", 37, room_.captions ? rgb(0x194b47) : slate,
                   room_.captions ? mint : dim, [this] { room_.captions = !room_.captions; }});
  items.push_back({"👥 " + std::to_string(room_.people.size()), "Toggle attendee drawer",
                   compact_ ? 45.0f : 61.0f, purple, iris,
                   [this] { room_.drawer = !show_sidebar_; }});
  items.push_back({room_.in_call ? "📞 Leave" : "📞 Rejoin",
                   room_.in_call ? "Leave conference" : "Rejoin conference",
                   compact_ ? 68.0f : 84.0f, room_.in_call ? rose : green,
                   room_.in_call ? white : deep, [this] { room_.set_in_call(!room_.in_call); }});
  float width = 20 + gap * static_cast<float>(items.size() - 1);
  for (const auto &item : items)
    width += item.width;
  const float factor = std::min(1.0f, (r.w - 12) / width);
  width *= factor;
  const Rect dock{r.x + (r.w - width) / 2, r.y + 4, width, button_h + 13};
  out_->set_shadow(gUIkits::graphics::Shadow::drop(0, 8, 18, rgb(0, .32f)));
  shape(dock, rgb(0x111a2c), 16, rgb(0x3c475c), 1);
  out_->clear_shadow();
  float x = dock.x + 10 * factor;
  for (auto &item : items) {
    const float w = item.width * factor;
    const Rect target{x, dock.y + 6, w, button_h};
    std::string_view icon;
    if (compact_) {
      if (item.name == "Mute microphone" || item.name == "Unmute microphone")
        icon = muted_self ? "muted" : "mic";
      else if (item.name == "Toggle screen share")
        icon = "monitor";
      else if (item.name == "Turn video off" || item.name == "Turn video on")
        icon = "video";
      else if (item.name == "Toggle low-data mode")
        icon = "signal";
    }
    button(target, icon.empty() ? std::move(item.text) : "", std::move(item.fn), item.fill,
           item.ink, edge, compact_ ? 11 : 12, false, std::move(item.name));
    if (!icon.empty())
      symbol(icon, {x + (w - 16) / 2, target.y + 10, 16, 16}, item.ink);
    x += w + gap * factor;
  }
}

void View::sidebar(Rect r) {
  clipping(r, [&] {
    if (overlay_) {
      // Cover the stage's hit regions while keeping the conference dock reachable.
      hit(r, "Participant drawer", [] {});
    }
    shape(r, panel, 0, edge, 1);
    const float x = r.x + 10, y = r.y + 10;
    const Rect segment{x, y, r.w - (overlay_ ? 62 : 20), 33};
    shape(segment, deep, 10, edge, 1);
    const auto tab_width = (segment.w - 8) / 3;
    const std::string labels[] = {"Roster (" + std::to_string(room_.people.size()) + ")",
                                  "+ Call Phone", "Chat"};
    const Tab tabs[] = {Tab::People, Tab::DialOut, Tab::Chat};
    for (int i = 0; i < 3; ++i) {
      button(
          {x + 4 + i * tab_width, y + 4, tab_width, 25}, labels[i],
          [this, selected = tabs[i]] { tab(selected); }, room_.tab == tabs[i] ? raised : clear,
          room_.tab == tabs[i] ? white : muted, clear, 11, false,
          i == 0   ? "People tab"
          : i == 1 ? "Dial Out tab"
                   : "Chat tab");
    }
    if (overlay_) {
      const Rect close{r.right() - 42, y, 32, 32};
      button(
          close, "", [this] { room_.drawer = false; }, slate, white, edge, 11, false,
          "Close drawer");
      symbol("close", close.inset(8, 8), muted);
    }
    shape({r.x, y + 43, r.w, 1}, edge);
    const auto body = Rect{r.x + 12, y + 62, r.w - 24, r.h - 84};
    switch (room_.tab) {
    case Tab::People:
      roster(body);
      break;
    case Tab::DialOut:
      dial_out(body);
      break;
    case Tab::Chat:
      chat(body);
      break;
    }
  });
}

void View::roster(Rect r) {
  const Rect search{r.x, r.y, r.w, 31};
  input_at(Search, search);
  fields_[Search].x += 21;
  fields_[Search].w -= 41;
  symbol("search", {r.x + 10, r.y + 8, 14, 14}, muted);
  const auto query = controls_.read(Search);
  if (!query.empty()) {
    const Rect clear_search{search.right() - 30, search.y + 3, 26, 25};
    button(
        clear_search, "×",
        [this] {
          controls_.write(Search, "");
          scroll_ = 0;
        },
        clear, light, clear, 14, false, "Clear attendee search");
  }
  filter_area_ = {r.x, r.y + 39, r.w, 26};
  const char *filters[] = {"All", "🎙 Unmuted", "✋ Hands", "📱 Mobile/SIP", "🔇 Muted"};
  std::array<std::string, 5> captions;
  float total_chips = 0;
  for (int i = 0; i < 5; ++i) {
    captions[i] =
        std::string(filters[i]) + " (" + std::to_string(room_.count(static_cast<Filter>(i))) + ")";
    total_chips += measure(captions[i], 10, true) + 14 + 4;
  }
  filter_max_ = std::max(0.0f, total_chips - filter_area_.w);
  filter_scroll_ = std::clamp(filter_scroll_, 0.0f, filter_max_);
  clipping(filter_area_, [&] {
    float x = filter_area_.x - filter_scroll_;
    for (int i = 0; i < 5; ++i) {
      const auto selected = static_cast<Filter>(i);
      const auto w = measure(captions[i], 10, true) + 14;
      button(
          {x, filter_area_.y, w, 23}, captions[i],
          [this, selected] {
            room_.filter = selected;
            scroll_ = 0;
          },
          room_.filter == selected ? green : deep, room_.filter == selected ? deep : muted, edge,
          10);
      x += w + 4;
    }
  });
  const auto people = room_.roster(query);
  label(std::to_string(people.size()) + " of " + std::to_string(room_.people.size()) + " shown",
        {r.x, r.y + 72, r.w - 167, 24}, 10, muted, false, false, true);
  button(
      {r.right() - 153, r.y + 73, 82, 22}, "Lower Hands", [this] { room_.lower_hands(); }, slate,
      amber, edge, 10);
  button(
      {r.right() - 66, r.y + 73, 66, 22}, "Mute All", [this] { room_.mute_all(); }, slate, light,
      edge, 10);
  const auto y = r.y + 111;
  scroll_area_ = {r.x, y, r.w, std::max(0.0f, r.bottom() - 46 - y)};
  const float step = 55;
  max_scroll_ = std::max(0.0f, step * people.size() - scroll_area_.h);
  scroll_ = std::clamp(scroll_, 0.0f, max_scroll_);
  clipping(scroll_area_, [&] {
    if (people.empty())
      label("No matching attendees", {r.x, y + 13, r.w, 35}, 12, muted, false, true);
    float row_y = y - scroll_;
    for (const auto *p : people) {
      const Rect row{r.x, row_y, r.w - 4, step - 6};
      row_y += step;
      if (intersect(row, scroll_area_).h <= 0)
        continue;
      shape(row, field, 12, rgb(0x202c41), 1);
      const bool phone = p->join != Join::WebRtc;
      const auto tint = phone ? rgb(0x51402e) : hsl(p->hue, .40f, .27f);
      const auto icon = p->join == Join::Pstn         ? "📱"
                        : p->join == Join::Sip        ? "☎️"
                        : p->video && !room_.low_data ? "📹"
                                                      : "🎧";
      shape({row.x + 9, row.y + 10, 28, 28}, tint, 9, hsl(p->hue, .55f, .48f, .40f), 1);
      label(icon, {row.x + 9, row.y + 10, 28, 28}, 13, white, false, true);
      const float text_w = row.w - 157;
      label(p->name + (p->hand ? " ✋" : ""), {row.x + 48, row.y + 7, text_w, 17}, 11, white, true);
      label(p->subtitle, {row.x + 48, row.y + 25, text_w, 15}, 10, muted, false, false, true);
      const float action_y = row.y + 13;
      const bool local = p->local();
      const float end = row.right() - (local ? 8 : 35);
      const Rect pin{end - 70, action_y, 23, 23};
      button(
          pin, "", [this, id = p->id] { room_.toggle_pin(id); }, p->pinned ? rgb(0x164964) : slate,
          white, edge, 10, false, "Roster pin " + p->name);
      symbol("pin", pin.inset(5, 5), p->pinned ? blue : muted);
      button(
          {end - 43, action_y, 43, 23}, p->muted ? "Muted" : "Live",
          [this, id = p->id] { room_.toggle_mute(id); }, p->muted ? rgb(0x392033) : rgb(0x123a31),
          p->muted ? red : mint, clear, 9, false, "Roster mute " + p->name);
      if (!local) {
        button(
            {row.right() - 30, action_y, 22, 23}, "×", [this, id = p->id] { room_.remove(id); },
            slate, muted, edge, 13, false, "Remove " + p->name);
      }
    }
  });
  scrollbar(scroll_area_, scroll_, max_scroll_);
  shape({r.x, r.bottom() - 41, r.w, 1}, edge);
  const Rect add{r.x, r.bottom() - 34, r.w - 70, 34};
  button(
      add, "📲 +1 Mobile Call-In", [this] { room_.add_mobile(); }, rgb(0x059669), white, clear, 12);
  button(
      {r.right() - 62, r.bottom() - 34, 62, 34}, "Fill 36",
      [this] {
        room_.load(36);
        controls_.write(Search, "");
        reset_scroll();
        room_.notify("Loaded 36 participants");
      },
      slate, iris, edge, 11);
}

void View::dial_out(Rect r) {
  scroll_area_ = r;
  const float h = 358;
  max_scroll_ = std::max(0.0f, h - r.h);
  scroll_ = std::clamp(scroll_, 0.0f, max_scroll_);
  clipping(r, [&] {
    const float y = r.y - scroll_;
    shape({r.x, y, r.w, 64}, purple, 14, rgb(0x474477), 1);
    label("Outbound PSTN / SIP Dial-Out", {r.x + 12, y + 7, r.w - 24, 19}, 12, iris, true);
    paragraph("Bridge a mobile phone or SIP room system into this conference.",
              {r.x + 12, y + 28, r.w - 24, 30}, 11, muted, 14);
    label("Participant Label", {r.x, y + 74, r.w, 17}, 11, light, true);
    input_at(Guest, {r.x, y + 94, r.w, 33});
    label("Phone Number or SIP URI", {r.x, y + 134, r.w, 17}, 11, light, true);
    input_at(Destination, {r.x, y + 154, r.w, 35}, true);
    const auto key_w = (r.w - 12) / 3;
    const std::string keys = "123456789+0<";
    for (int i = 0; i < 12; ++i) {
      const char key = keys[i];
      const Rect target{r.x + (i % 3) * (key_w + 6), y + 200 + (i / 3) * 31, key_w, 27};
      button(
          target, key == '<' ? "" : std::string(1, key),
          [this, key] {
            auto number = controls_.read(Destination);
            if (key == '<' && !number.empty()) {
              auto start = number.size() - 1;
              while (start > 0 && (static_cast<unsigned char>(number[start]) & 0xc0) == 0x80)
                --start;
              number.resize(start);
            } else if (key != '<' && number.size() < 128)
              number += key;
            controls_.write(Destination, std::move(number));
          },
          slate, key == '<' ? red : white, edge, 13, false, key == '<' ? "Delete last digit" : "");
      if (key == '<')
        symbol("backspace", {target.x + (target.w - 16) / 2, target.y + 5, 16, 16}, red);
    }
    button(
        {r.x, y + 327, r.w, 31}, "📞 Call & Bridge into Conference", [this] { dial(); }, green,
        deep, clear, 12, false, "Call and bridge");
  });
  for (const Field id : {Guest, Destination}) {
    const auto visible = intersect(fields_[id], r);
    if (visible.h + .01f < fields_[id].h)
      fields_[id] = {};
  }
  scrollbar(r, scroll_, max_scroll_);
}

void View::chat(Rect r) {
  label("SCTP DataChannel • Encrypted Room Chat", {r.x + 3, r.y, r.w - 6, 17}, 10, muted, false,
        false, true);
  const Rect feed{r.x, r.y + 22, r.w, std::max(0.0f, r.h - 68)};
  scroll_area_ = feed;
  struct LineSet {
    std::vector<std::string> lines;
    float height;
  };
  std::vector<LineSet> entries;
  float total = 0;
  for (const auto &entry : room_.chat) {
    auto lines = wrap(entry.text, 11, r.w - (entry.system ? 23 : 35));
    const auto h = (entry.system ? 14 : 32) + 16.0f * lines.size();
    total += h + 8;
    entries.push_back({std::move(lines), h});
  }
  max_scroll_ = std::max(0.0f, total - feed.h);
  scroll_ = std::clamp(scroll_, 0.0f, max_scroll_);
  clipping(feed, [&] {
    float y = feed.y - scroll_;
    for (std::size_t i = 0; i < entries.size(); ++i) {
      const auto &entry = room_.chat[i];
      const auto &layout = entries[i];
      const Rect row{feed.x + (entry.local ? 16 : 0), y, feed.w - (entry.system ? 0 : 16),
                     layout.height};
      y += row.h + 8;
      if (intersect(row, feed).h <= 0)
        continue;
      const auto bg = entry.system ? rgb(0x143630) : entry.local ? rgb(0x3b36a0) : field;
      shape(row, bg, 12, entry.system ? rgb(0x286451) : edge, 1);
      float ly = row.y + 7;
      if (!entry.system) {
        label(entry.author, {row.x + 10, ly, row.w - 95, 15}, 10, white, true);
        label(entry.time, {row.right() - 64, ly, 55, 15}, 10, muted, false, true);
        ly += 17;
      }
      for (const auto &line : layout.lines) {
        label(line, {row.x + 10, ly, row.w - 20, 16}, 11, entry.system ? mint : light);
        ly += 16;
      }
    }
  });
  scrollbar(feed, scroll_, max_scroll_);
  input_at(Message, {r.x, r.bottom() - 36, r.w - 64, 35});
  button(
      {r.right() - 56, r.bottom() - 36, 56, 35}, "Send", [this] { send_chat(); }, green, deep,
      clear, 12, false, "Send room message");
}

void View::modal(const Gallery &gallery) {
  fields_.fill({});
  buttons_.clear();
  shape(window_, rgb(0x020617, .79f));
  const bool dial = room_.dialog == Dialog::DialIn;
  const float width = std::min(window_.w - 24, dial ? 512.0f : 668.0f);
  const float desired = dial ? 348 : width < 560 ? 583 : 390;
  const float height = std::min(window_.h - 26, desired);
  const Rect r{(window_.w - width) / 2, (window_.h - height) / 2, width, height};
  out_->set_shadow(gUIkits::graphics::Shadow::drop(0, 18, 35, rgb(0, .50f)));
  shape(r, panel, 22, raised, 1);
  out_->clear_shadow();
  const Rect inner = r.inset(18, 15);
  modal_area_ = inner;
  modal_max_ = std::max(0.0f, desired - r.h);
  modal_scroll_ = std::clamp(modal_scroll_, 0.0f, modal_max_);
  clipping(inner, [&] {
    const Rect content{inner.x, inner.y - modal_scroll_, inner.w, desired - 30};
    if (dial)
      dial_in(content);
    else
      scaling(gallery, content);
  });
  scrollbar(inner, modal_scroll_, modal_max_);
  const Rect close{r.right() - 49, r.y + 14, 32, 32};
  button(
      close, "", [this] { show(Dialog::None); }, slate, white, edge, 11, false,
      dial ? "Close dial-in" : "Close scaling");
  symbol("close", close.inset(8, 8), light);
}

void View::dial_in(Rect r) {
  const auto tag = Rect{r.x, r.y, std::min(184.0f, r.w - 44), 20};
  shape(tag, rgb(0x15382f), 10, rgb(0x2b6253), 1);
  label("PSTN + SIP + WEBRTC BRIDGE", tag.inset(8, 0), 10, mint, false, true, true);
  label("Join by Mobile Phone or App", {r.x, r.y + 23, r.w - 43, 30}, 17, white, true);
  const auto method = [&](float y, std::string title, std::string value, std::string feedback,
                          Color ink) {
    shape({r.x, y, r.w, 76}, field, 14, edge, 1);
    label(title, {r.x + 12, y + 8, r.w - 24, 19}, 11, ink, true);
    const Rect code{r.x + 10, y + 33, r.w - 20, 32};
    shape(code, deep, 8, edge, 1);
    label(value, {code.x + 9, code.y, code.w - 66, code.h}, 11, light, false, false, true);
    button(
        {code.right() - 50, code.y + 4, 46, 24}, "Copy",
        [this, value, feedback] { controls_.copy(value, feedback); }, slate, ink, clear, 11, false,
        "Copy " + title);
  };
  method(r.y + 63, "1. Mobile Cellular One-Tap Dial (Auto-PIN)", "+14158904420,,849201#",
         "One-Tap Mobile Dial string copied!", mint);
  method(r.y + 149, "2. SIP Trunk URI & App Deep Link",
         "sip:849201@sip-bridge.nexusrtc.io;transport=tls", "SIP URI copied!", iris);
  const Rect tip{r.x, r.y + 235, r.w, 33};
  label("DTMF *6 Mute • *9 Hand", tip.inset(4, 0), 10, muted, false, false, true);
  const Rect add{r.x, r.y + 269, r.w, 45};
  shape(add, rgb(0x132f2b), 13, rgb(0x255247), 1);
  label("Simulate a mobile PSTN caller", {add.x + 10, add.y, add.w - 148, add.h}, 11, light);
  button(
      {add.right() - 135, add.y + 6, 129, 33}, "+ Add Mobile Caller",
      [this] {
        room_.add_mobile();
        show(Dialog::None);
      },
      green, deep, clear, 11);
}

void View::scaling(const Gallery &g, Rect r) {
  const Rect tag{r.x, r.y, std::min(248.0f, r.w - 44), 21};
  shape(tag, purple, 10, rgb(0x4b477a), 1);
  label("8 TO 100+ ATTENDEE SCALING ENGINE", tag.inset(7, 0), 10, iris, false, true, true);
  const bool stack = r.w < 525;
  const std::string heading = "How SFU Viewport Pagination & Simulcast Scale to 36+ Attendees";
  if (stack) {
    paragraph(heading, {r.x, r.y + 25, r.w, 45}, 16, white, 21);
  } else
    label(heading, {r.x, r.y + 23, r.w - 38, 29}, 17, white, true);
  struct Description {
    const char *title, *copy;
    Color accent;
  };
  const Description details[] = {{"1. Last-N Viewport Pause",
                                  "The 6–12 visible tiles on the current page subscribe to SFU "
                                  "video. Off-page tiles show zero video traffic.",
                                  mint},
                                 {"2. Adaptive Simulcast Layers",
                                  "Spotlight runs at L2 720p. The 8-tile grid shows L1 360p. Dense "
                                  "layouts use L0 180p at 15 fps.",
                                  blue},
                                 {"3. Opus DTX + Audio Mixing",
                                  "Muted or silent peers use 2 kbps comfort noise. The audio mixer "
                                  "selects the three loudest talkers.",
                                  amber}};
  const float deck_y = r.y + (stack ? 76 : 64);
  const float w = stack ? r.w : (r.w - 18) / 3;
  const float h = stack ? 92 : 133;
  for (int i = 0; i < 3; ++i) {
    const auto &card = details[i];
    const Rect box{r.x + (stack ? 0.0f : i * (w + 9)), deck_y + (stack ? i * (h + 7) : 0.0f), w, h};
    shape(box, field, 13, edge, 1);
    label(card.title, {box.x + 10, box.y + 8, box.w - 20, 23}, 11, card.accent, true);
    paragraph(card.copy, {box.x + 10, box.y + 33, box.w - 20, h - 37}, 11, muted, 15);
  }
  const auto stats_y = deck_y + (stack ? (h + 7) * 3 : h + 12);
  const int columns = stack ? 2 : 4;
  const float stat_w = (r.w - (columns - 1) * 8) / columns;
  char bitrate[32];
  const double rate = room_.low_data ? .08 : std::min(3.2, g.subscribed * .22);
  std::snprintf(bitrate, sizeof(bitrate), "%.2f Mbps Down", rate);
  const std::string keys[] = {"TOTAL ATTENDEES", "ACTIVE VIDEO STREAMS", "SIMULCAST PROFILE",
                              "AUDIO / SFU RTT"};
  const std::string primary[] = {std::to_string(room_.people.size()) + " Endpoints",
                                 std::to_string(g.subscribed) + " Video Subscribed",
                                 std::string(g.layer), "19 ms / 2.1 ms"};
  const std::string secondary[] = {
      std::to_string(room_.count(Filter::Mobile)) + " Mobile PSTN / SIP",
      std::to_string(g.paused) + " Off-Page Paused", bitrate, "Top-3 Loudest Mix"};
  const Color accents[] = {amber, mint, blue, iris};
  for (int i = 0; i < 4; ++i) {
    const Rect stat{r.x + (i % columns) * (stat_w + 8), stats_y + (i / columns) * 78, stat_w, 69};
    shape(stat, deep, 12, edge, 1);
    label(keys[i], {stat.x + 8, stat.y + 7, stat.w - 16, 16}, 9, muted, false, false, true);
    label(primary[i], {stat.x + 8, stat.y + 25, stat.w - 16, 18}, 12, white, true);
    label(secondary[i], {stat.x + 8, stat.y + 46, stat.w - 16, 15}, 9, accents[i], false, false,
          true);
  }
}

bool View::input(const gUIkits::Event &e) {
  using gUIkits::EventType;
  using gUIkits::KeyCode;
  if (e.type == EventType::KeyDown) {
    if (e.key == KeyCode::Escape) {
      if (room_.dialog != Dialog::None)
        show(Dialog::None);
      else if (show_sidebar_ && overlay_)
        room_.drawer = false;
      else
        return false;
      return true;
    }
    if (e.key == KeyCode::PageUp || e.key == KeyCode::PageDown) {
      const auto movement = (e.key == KeyCode::PageDown ? 1 : -1);
      if (room_.dialog != Dialog::None)
        modal_scroll_ =
            std::clamp(modal_scroll_ + movement * modal_area_.h * .82f, 0.0f, modal_max_);
      else if (show_sidebar_ && e.mods == 0 && max_scroll_ > 0)
        scroll_ = std::clamp(scroll_ + movement * scroll_area_.h * .78f, 0.0f, max_scroll_);
      else
        room_.page = std::clamp(room_.gallery(compact_).page + movement, 0,
                                room_.gallery(compact_).pages - 1);
      return true;
    }
    const auto it = std::find_if(buttons_.begin(), buttons_.end(),
                                 [&](const Button &button) { return button.name == focused_; });
    if ((e.key == KeyCode::Enter || e.key == KeyCode::Space) && it != buttons_.end()) {
      auto activate = it->activate;
      activate();
      return true;
    }
    if (e.key == KeyCode::Tab && !buttons_.empty()) {
      const bool back = (e.mods & static_cast<int>(gUIkits::KeyMod::Shift)) != 0;
      const int size = static_cast<int>(buttons_.size());
      const int index =
          it == buttons_.end() ? (back ? size : -1) : static_cast<int>(it - buttons_.begin());
      const int next = index + (back ? -1 : 1);
      if (next < 0 || next >= size) {
        if (room_.dialog == Dialog::None) {
          focused_.clear();
          return false;
        }
        focused_ = buttons_[next < 0 ? size - 1 : 0].name;
      } else
        focused_ = buttons_[next].name;
      return true;
    }
    return false;
  }
  if (e.type == EventType::FocusOut) {
    pressed_ = dragging_ = false;
    focused_.clear();
    return true;
  }
  if (e.type == EventType::MouseLeave && !pressed_) {
    mouse_x_ = mouse_y_ = -1;
    return true;
  }
  if (e.type == EventType::MouseWheel) {
    if (room_.dialog != Dialog::None) {
      if (modal_area_.contains(e.x, e.y))
        modal_scroll_ -= e.delta_y * 36;
      return true;
    }
    const float amount = (e.delta_x == 0 ? e.delta_y : e.delta_x) * 45;
    if (filter_area_.contains(e.x, e.y))
      filter_scroll_ -= amount;
    else if (audio_area_.contains(e.x, e.y))
      audio_scroll_ -= amount;
    else if (scroll_area_.contains(e.x, e.y))
      scroll_ -= e.delta_y * 45;
    else
      return false;
    return true;
  }
  if (e.type == EventType::MouseDown || e.type == EventType::TouchStart) {
    if (e.type == EventType::MouseDown && e.button != gUIkits::MouseButton::Left)
      return false;
    press_x_ = drag_x_ = e.x;
    press_y_ = drag_y_ = e.y;
    pressed_ = true;
    dragging_ = false;
    return true;
  }
  if (e.type == EventType::MouseMove || e.type == EventType::TouchMove) {
    mouse_x_ = e.x;
    mouse_y_ = e.y;
    if (pressed_ && (dragging_ || std::hypot(e.x - press_x_, e.y - press_y_) > 5)) {
      dragging_ = true;
      if (room_.dialog != Dialog::None) {
        if (modal_area_.contains(press_x_, press_y_))
          modal_scroll_ -= e.y - drag_y_;
      } else if (filter_area_.contains(press_x_, press_y_))
        filter_scroll_ -= e.x - drag_x_;
      else if (audio_area_.contains(press_x_, press_y_))
        audio_scroll_ -= e.x - drag_x_;
      else if (scroll_area_.contains(press_x_, press_y_))
        scroll_ -= e.y - drag_y_;
      drag_x_ = e.x;
      drag_y_ = e.y;
    }
    return true;
  }
  if (e.type != EventType::MouseUp && e.type != EventType::TouchEnd)
    return false;
  if (!pressed_ || (e.type == EventType::MouseUp && e.button != gUIkits::MouseButton::Left))
    return false;
  pressed_ = false;
  if (dragging_) {
    dragging_ = false;
    return true;
  }
  for (auto it = buttons_.rbegin(); it != buttons_.rend(); ++it) {
    if (!it->area.contains(e.x, e.y) || !it->area.contains(press_x_, press_y_))
      continue;
    focused_ = it->name;
    auto activate = it->activate;
    activate();
    return true;
  }
  return room_.dialog != Dialog::None;
}

} // namespace nexusrtc
