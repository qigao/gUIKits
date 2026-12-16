#include "view.h"

#include <gUIkits/text_util.h>
#include <unicode.h>
#ifdef TELEMOJI_MOBILE
#include <pugixml.hpp>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numeric>

namespace telemoji {
namespace {

const Color clear = color(0, 0);
const Color white = color(0xffffff);
const Color sky = color(0x00a6e6);
constexpr float split_pane_width = 768;
constexpr float inline_search_width = 380;
constexpr float inline_call_width = 440;

std::vector<std::size_t> grapheme_boundaries(const std::string &text) {
  std::vector<std::size_t> boundaries{0};
  std::size_t cursor = 0;
  vstr cluster{};
  const auto input = vstr_from_buf(text.data(), text.size());
  while (cursor < text.size() &&
         unicode_grapheme_next(input, &cursor, &cluster) == SALTS_UNICODE_OK) {
    boundaries.push_back(cursor);
  }
  return boundaries;
}
int jumbo_count(const Json &msg) {
  if (msg.contains("attachment") || msg.contains("replyTo"))
    return 0;
  const auto trimmed = trim(value(msg, "text"));
  if (trimmed.empty())
    return 0;
  int count = 0;
  for (const auto &segment : gUIkits::segment_text(trimmed)) {
    if (segment.type == gUIkits::TextSegmentType::Emoji) {
      count += static_cast<int>(grapheme_boundaries(segment.text).size()) - 1;
    } else if (!trim(segment.text).empty()) {
      return 0;
    }
  }
  return count <= 3 ? count : 0;
}

float attachment_height(const Json &a) {
  const auto type = value(a, "type");
  if (type == "photo")
    return 108;
  if (type == "file")
    return 66;
  if (type == "voice")
    return 50;
  if (type == "poll")
    return 50 + 38.0f * static_cast<float>(a.at("options").size());
  return 0;
}

std::string sender(const Json &chat, const Json &msg) {
  if (value(msg, "sender") == "me")
    return "You";
  const auto name = value(msg, "senderName");
  return name.empty() ? value(chat, "name") : name;
}

Rect intersect(Rect a, Rect b) {
  const float left = std::max(a.x, b.x), top = std::max(a.y, b.y);
  return {left, top, std::min(a.right(), b.right()) - left, std::min(a.bottom(), b.bottom()) - top};
}

} // namespace

bool Rect::contains(float px, float py) const {
  return px >= x && px < right() && py >= y && py < bottom();
}

Rect Rect::inset(float x_margin, float y_margin) const {
  return {x + x_margin, y + y_margin, w - 2 * x_margin, h - 2 * y_margin};
}

Color color(unsigned rgb, float alpha) {
  return {((rgb >> 16) & 255) / 255.0f, ((rgb >> 8) & 255) / 255.0f, (rgb & 255) / 255.0f, alpha};
}

View::View(Chat &chat, Controls controls)
    : chat_(chat), controls_(std::move(controls)), drafts_(chat.chats.size()) {
#ifdef TELEMOJI_MOBILE
  for (const auto &[name, source] : chat_.data.at("icons").items()) {
    pugi::xml_document document;
    const auto svg = source.get<std::string>();
    if (!document.load_buffer(svg.data(), svg.size(), pugi::parse_default | pugi::parse_fragment))
      continue;
    auto &shapes = icons_[name];
    for (const auto &node : document.children()) {
      const std::string_view tag = node.name();
      const auto number = [&](const char *attribute) { return node.attribute(attribute).as_float(); };
      if (tag == "path") {
        shapes.push_back({IconShape::Kind::Path, node.attribute("d").value(), {}, 0});
      } else if (tag == "circle") {
        shapes.push_back({IconShape::Kind::Circle, {}, {number("cx"), number("cy")}, number("r")});
      } else if (tag == "rect") {
        shapes.push_back({IconShape::Kind::Rectangle, {},
                          {number("x"), number("y"), number("width"), number("height")}, number("rx")});
      }
    }
  }
#endif
}

void View::palette() {
  const bool dark = chat_.dark;
  surface_ = dark ? color(0x0f172b) : white;
  muted_bg_ = dark ? color(0x1d293d) : color(0xf1f5f9);
  line_ = dark ? color(0x314158) : color(0xe2e8f0);
  ink_ = dark ? color(0xf1f5f9) : color(0x1d293d);
  muted_ = dark ? color(0xcbd5e1) : color(0x45556c);
  faint_ = color(0x90a1b9);
  blue_ = dark ? color(0x38bdf8) : sky;
  pale_ = dark ? color(0x12334b) : color(0xe0f2fe);
  wallpaper_ = dark ? color(0x0b1424) : color(0xe6eff6);
}

void View::box(Rect r, Color fill, float radius, Color stroke, float border) {
  if (r.w <= 0 || r.h <= 0)
    return;
  out_->draw_rect(r.x, r.y, r.w, r.h, radius, gUIkits::Paint::solid(fill),
                  border > 0 ? gUIkits::Paint::solid(stroke) : gUIkits::Paint::none(), border);
}

void View::gradient(Rect r, Color from, Color to, float radius) {
#ifdef TELEMOJI_MOBILE
  // Keep decorative fills within the GLES frame's sampler budget.
  box(r, {(from.r + to.r) / 2, (from.g + to.g) / 2, (from.b + to.b) / 2,
          (from.a + to.a) / 2}, radius);
#else
  stun::graphics::LinearGradient fill(r.x / 100, r.y / 100, r.right() / 100, r.bottom() / 100);
  fill.add_stop(0, from);
  fill.add_stop(1, to);
  out_->draw_rect(r.x, r.y, r.w, r.h, radius, gUIkits::Paint(fill), gUIkits::Paint::none(), 0);
#endif
}

void View::shadow(Rect r, Color fill, float radius, Color stroke, float depth) {
  auto under = r;
  under.y += depth;
  box(under, color(0x0f172b, depth > 2 ? .12f : .045f), radius);
  box(r, fill, radius, stroke, stroke.a > 0 ? 1.0f : 0.0f);
}

void View::circle(float x, float y, float radius, Color fill) {
  out_->draw_circle(x, y, radius, gUIkits::Paint::solid(fill), gUIkits::Paint::none(), 0);
}

void View::glyph(std::string_view name, float x, float y, float size, Color stroke) {
#ifdef TELEMOJI_MOBILE
  const auto icon = icons_.find(std::string(name));
  if (icon == icons_.end()) return;
  const auto paint = gUIkits::Paint::solid(stroke);
  out_->save();
  out_->translate(x, y);
  out_->scale(size / 24, size / 24);
  for (const auto &shape : icon->second) {
    const auto &r = shape.bounds;
    switch (shape.kind) {
      case IconShape::Kind::Path:
        out_->stroke_path(shape.path, paint, 2);
        break;
      case IconShape::Kind::Circle:
        out_->draw_circle(r.x, r.y, shape.radius, gUIkits::Paint::none(), paint, 2);
        break;
      case IconShape::Kind::Rectangle:
        out_->draw_rect(r.x, r.y, r.w, r.h, shape.radius, gUIkits::Paint::none(), paint, 2);
        break;
    }
  }
  out_->restore();
#else
  const auto shape = value(chat_.data.at("icons"), name);
  if (shape.empty())
    return;
  const auto channel = [](float v) { return static_cast<unsigned>(std::lround(v * 255)); };
  char hex[8];
  std::snprintf(hex, sizeof(hex), "#%02x%02x%02x", channel(stroke.r), channel(stroke.g),
                channel(stroke.b));
  std::string svg =
      R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24"><g fill="none" stroke=")";
  svg += hex;
  svg += R"(" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">)";
  svg += shape;
  svg += "</g></svg>";
  out_->draw_svg_data(std::move(svg), x, y, size, size);
#endif
}

float View::width_of(std::string_view text, float size, bool bold) const {
  float width = 0;
  for (const auto &run : gUIkits::segment_text(std::string(text))) {
    width += controls_.measure(run.text, size, bold, run.type == gUIkits::TextSegmentType::Emoji);
  }
  return width;
}
std::vector<std::string> View::wrap(const std::string &s, float width, float size) const {
  if (s.empty())
    return {};
  std::vector<std::string> lines;
  std::string line;
  std::size_t pos = 0;
  while (pos < s.size()) {
    const auto end = s.find_first_of(" \n", pos);
    const auto len = end == std::string::npos ? s.size() - pos : end - pos;
    std::string token = s.substr(pos, len);
    if (!line.empty() && width_of(line + token, size) > width) {
      while (!line.empty() && line.back() == ' ')
        line.pop_back();
      lines.push_back(std::move(line));
      line.clear();
    }
    if (width_of(token, size) > width) {
      const auto breaks = grapheme_boundaries(token);
      auto begin = breaks.front();
      for (std::size_t i = 1; i < breaks.size(); ++i) {
        auto glyph = token.substr(begin, breaks[i] - begin);
        if (!line.empty() && width_of(line + glyph, size) > width) {
          lines.push_back(std::move(line));
          line.clear();
        }
        line += glyph;
        begin = breaks[i];
      }
    } else {
      line += token;
    }
    if (end == std::string::npos)
      break;
    if (s[end] == '\n') {
      lines.push_back(std::move(line));
      line.clear();
    } else {
      line += ' ';
    }
    pos = end + 1;
  }
  lines.push_back(std::move(line));
  return lines;
}

void View::text(std::string_view label, float x, float y, float size, Color ink, bool bold) {
  if (label.empty())
    return;
  const auto runs = gUIkits::segment_text(std::string(label));
  for (const auto &run : runs) {
    const bool emoji = run.type == gUIkits::TextSegmentType::Emoji;
    out_->draw_text(run.text, x, y, emoji ? gUIkits::get_emoji_font_name() : "sans-serif", size,
                    bold && !emoji, ink);
    x += controls_.measure(run.text, size, bold, emoji);
  }
}

void View::centered(std::string_view label, Rect r, float size, Color ink, bool bold) {
  text(label, r.x + (r.w - width_of(label, size, bold)) / 2, r.y + (r.h - size) / 2, size, ink,
       bold);
}

void View::clipped(std::string_view label, Rect r, float size, Color ink, bool bold) {
  if (r.w < 1)
    return;
  auto text_value = std::string(label.substr(0, label.find('\n')));
  if (width_of(text_value, size, bold) > r.w) {
    auto boundaries = grapheme_boundaries(text_value);
    while (boundaries.size() > 1 &&
           width_of(std::string_view(text_value).substr(0, boundaries.back()), size, bold) + size >
               r.w) {
      boundaries.pop_back();
    }
    text_value.resize(boundaries.back());
    text_value += "…";
  }
  text(text_value, r.x, r.y + (r.h - size) / 2, size, ink, bold);
}

bool View::hovered(Rect r) const {
  return r.contains(mouse_x_, mouse_y_) && hit_clip_.contains(mouse_x_, mouse_y_);
}

void View::clip(Rect r) {
  out_->save();
  out_->clip_rect(r.x, r.y, r.w, r.h);
  hit_clip_ = r;
}

void View::unclip() {
  out_->restore();
  hit_clip_ = window_;
}

void View::action(Rect r, std::string label, std::function<void()> apply) {
  if (chat_.popup == Popup::Settings) {
    actions_.push_back({r, std::move(label), std::move(apply)});
    return;
  }
  r = intersect(r, hit_clip_);
  if (r.w > 0 && r.h > 0)
    actions_.push_back({r, std::move(label), std::move(apply)});
}

void View::button(Rect r, std::string_view icon, std::string label, Color ink,
                  std::function<void()> apply, float size) {
  if (hovered(r))
    box(r, color(0x64748b, .14f), r.h / 2);
  glyph(icon, r.x + (r.w - size) / 2, r.y + (r.h - size) / 2, size, ink);
  action(r, std::move(label), std::move(apply));
}

void View::avatar(const Json &entry, Rect r, bool dot, Color dot_border) {
  const auto ramp = value(entry, "avatarGradient");
  Color from = color(0x38bdf8), to = color(0x155dfb);
  if (ramp == "from-violet-500 to-purple-600") {
    from = color(0x8e51ff);
    to = color(0x9810fa);
  }
  if (ramp == "from-emerald-400 to-teal-600") {
    from = color(0x00d492);
    to = color(0x009689);
  }
  if (ramp == "from-amber-400 to-orange-500") {
    from = color(0xffba00);
    to = color(0xff6900);
  }
  if (ramp == "from-sky-500 to-indigo-500") {
    from = sky;
    to = color(0x615fff);
  }
  if (value(entry, "initials") == "ME") {
    from = color(0x00bcff);
    to = color(0x714bff);
  }
  gradient(r, from, to, r.w / 2);
  const bool saved = entry.value("isSavedMessages", false);
  centered(saved ? "📌" : value(entry, "initials"), r, saved ? 16 : std::min(24.0f, r.w * .30f),
           white, true);
  if (dot && entry.value("online", false) && !saved) {
    circle(r.right() - 4, r.bottom() - 4, 7, dot_border);
    circle(r.right() - 4, r.bottom() - 4, 5, color(0x00d492));
  }
}

void View::card(Rect r) { shadow(r, surface_, 16, line_, 4); }

void View::popover(Rect r, std::string label, float radius) {
  for (auto &field : fields_) {
    const Rect overlap = intersect(field, r);
    if (overlap.w > 0 && overlap.h > 0)
      field = {};
  }
  shadow(r, surface_, radius, line_, 4);
  action(r, std::move(label), [] {});
}

void View::pill(std::string_view label, Rect r, Color fill, Color ink, float size) {
  box(r, fill, r.h / 2);
  centered(label, r, size, ink, true);
}

void View::menu_row(Rect r, std::string_view icon, std::string title, std::function<void()> apply,
                    Color ink, std::string_view description) {
  if (hovered(r))
    box(r, pale_, 10);
  const bool detailed = !description.empty();
  if (detailed)
    box({r.x + 12, r.y + 10, 32, 32}, pale_, 16);
  glyph(icon, r.x + (detailed ? 20 : 11), r.y + (r.h - 16) / 2, 16, ink);
  text(title, r.x + (detailed ? 56 : 36), r.y + (detailed ? 11 : (r.h - 12) / 2), 12,
       detailed ? ink_ : ink, true);
  if (detailed)
    text(description, r.x + 56, r.y + 29, 10, faint_);
  action(r, std::move(title), std::move(apply));
}

void View::toggle(Popup popup) {
  chat_.popup = chat_.popup == popup ? Popup::None : popup;
  chat_.selected.clear();
}

void View::choose(int index) {
  if (index == chat_.active) {
    chat_.thread_open = true;
    chat_.current()["unread"] = 0;
    chat_.popup = Popup::None;
    chat_.selected.clear();
    return;
  }
  if (chat_.edit.empty())
    drafts_[chat_.active] = controls_.read(Composer);
  chat_.select(index);
  controls_.write(Composer, drafts_[chat_.active]);
  controls_.write(SearchMessages, "");
}

void View::return_to_chats() {
  chat_.thread_open = false;
  chat_.popup = Popup::None;
  chat_.selected.clear();
  chat_.recording = {};
}

void View::toggle_message_search() {
  chat_.popup = Popup::None;
  chat_.search_messages = !chat_.search_messages;
  chat_.scroll_from_bottom = 0;
  controls_.write(SearchMessages, "");
  if (chat_.search_messages)
    controls_.focus(SearchMessages);
}

void View::cancel_edit() {
  if (chat_.edit.empty())
    return;
  chat_.edit.clear();
  controls_.write(Composer, drafts_[chat_.active]);
}

void View::send(Json attachment) {
  auto input = controls_.read(Composer);
  if (trim(input).empty() && attachment.is_null())
    return;
  const bool editing = !chat_.edit.empty();
  chat_.send(std::move(input), std::move(attachment));
  chat_.edit.clear();
  controls_.write(Composer, editing ? drafts_[chat_.active] : std::string{});
  controls_.focus(Composer);
}

void View::insert(std::string emoji) {
  auto existing = controls_.read(Composer);
  controls_.write(Composer, std::move(existing) + emoji);
  auto &recent = chat_.recent;
  recent.erase(std::remove(recent.begin(), recent.end(), emoji), recent.end());
  recent.insert(recent.begin(), std::move(emoji));
  if (recent.size() > 14)
    recent.resize(14);
  controls_.focus(Composer);
}

void View::paint(float width, float height, gUIkits::RenderCommandList &commands) {
  out_ = &commands;
  if (width != window_.w || height != window_.h) {
    focus_index_ = -1;
    dragging_ = pressed_ = false;
    hovered_message_.clear();
  }
  window_ = {0, 0, width, height};
  hit_clip_ = window_;
  fields_.fill({});
  actions_.clear();
  message_regions_.clear();
  list_ = timeline_ = emoji_list_ = settings_body_ = {};
  palette();
  compact_ = width < split_pane_width;
  const float sidebar_width = compact_ ? width : std::clamp(width / 3, 256.0f, 380.0f);
  sidebar_ = {0, 0, sidebar_width, height};
  conversation_ = compact_ ? window_ : Rect{sidebar_width, 0, width - sidebar_width, height};
  const bool show_chats = !compact_ || !chat_.thread_open;
  const bool show_thread = !compact_ || chat_.thread_open;
  const bool settings = chat_.popup == Popup::Settings;
  if (!settings || !compact_) {
    if (show_chats)
      side();
    if (show_thread)
      thread();
  }
  if (settings) {
    fields_.fill({});
    actions_.clear();
    message_regions_.clear();
    show_settings();
  } else if (chat_.popup == Popup::Status ? show_chats : show_thread) {
    popups();
  } else {
    chat_.popup = Popup::None;
  }
  if (restore_settings_focus_) {
    const auto trigger = std::find_if(actions_.begin(), actions_.end(),
                                      [](const Action &item) { return item.label == "Settings"; });
    focus_index_ = trigger == actions_.end() ? -1 : static_cast<int>(trigger - actions_.begin());
    restore_settings_focus_ = false;
  }
  if (!chat_.toast.empty()) {
    const auto msg = chat_.toast_emoji + "  " + chat_.toast;
    const auto w = width_of(msg, 12) + 34;
    shadow({(width - w) / 2, height - 114, w, 34}, color(0x0f172b, .94f), 17, clear);
    centered(msg, {(width - w) / 2, height - 114, w, 34}, 12, white);
  }
  if (focus_index_ >= 0 && focus_index_ < static_cast<int>(actions_.size())) {
    auto focus = actions_[focus_index_].area;
    if (settings && focus_index_ > 0)
      focus = intersect(focus, settings_body_);
    if (focus.w > 0 && focus.h > 0)
      box(focus, clear, 8, blue_, 2);
  }
  out_ = nullptr;
}

void View::side() {
  const Rect r = sidebar_;
  box(r, surface_);
  if (!compact_)
    box({r.right() - 1, r.y, 1, r.h}, line_);
  const float profile_width = std::min(140.0f, r.w - 131);
  const Rect settings{r.right() - 58, r.y + 10, 46, 46};
  text("Chats", r.x + 16, r.y + 22, 19, ink_, true);
  box(settings, pale_, settings.h / 2);
  button(settings, "Settings", "Settings", chat_.dark ? blue_ : color(0x0369a1),
         [this] { open_settings(); }, 21);
  profile_ = {settings.x - profile_width - 8, r.y + 10, profile_width, 46};
  box(profile_, muted_bg_, 25);
  avatar({{"initials", "ME"}}, {profile_.x + 5, profile_.y + 7, 32, 32});
  text("Alex " + (chat_.status.empty() ? std::string("✨") : chat_.status), profile_.x + 43,
       profile_.y + 7, 14, ink_, true);
  clipped("Set emoji status", {profile_.x + 43, profile_.y + 24, profile_.w - 47, 17}, 11, blue_);
  action(profile_, "Set Custom Emoji Status", [this] { toggle(Popup::Status); });
  const Rect search{r.x + 14, r.y + 76.5f, r.w - 29, 38};
  box(search, muted_bg_, 19);
  glyph("Search", search.x + 14, search.y + 11, 16, faint_);
  fields_[SearchChats] = {search.x + 41, search.y + 1, search.w - 48, 36};

  const char *folders[] = {"All", "Personal", "Work"};
  const float folder_width = (search.w - 8) / 3;
  for (int i = 0; i < 3; ++i) {
    const std::string folder = folders[i];
    const Rect tab{search.x + i * (folder_width + 4), r.y + 128.5f, folder_width, 32};
    const int unread =
        std::accumulate(chat_.chats.begin(), chat_.chats.end(), 0, [&](int n, const Json &entry) {
          return n + (i == 0 || value(entry, "category") == folder ? entry.value("unread", 0) : 0);
        });
    const bool selected = chat_.category == folder;
    if (selected || hovered(tab))
      box(tab, pale_, 16);
    const auto ink = selected ? (chat_.dark ? blue_ : color(0x0069a8)) : muted_;
    if (unread > 0) {
      const float label_w = width_of(folder, 12, true);
      const float x = tab.x + (tab.w - label_w - 21) / 2;
      text(folder, x, tab.y + 10, 12, ink, true);
      pill(std::to_string(unread), {x + label_w + 5, tab.y + 8, 17, 16},
           selected ? color(0xb9e6fe) : muted_bg_, ink, 10);
    } else
      centered(folder, tab, 12, ink, true);
    action(tab, folder, [this, folder] {
      chat_.category = folder;
      chat_.list_scroll = 0;
    });
  }
  box({r.x, r.y + 166, r.w - 1, 1}, line_);
  list_ = {r.x, r.y + 166, r.w - (compact_ ? 0 : 1), std::max(0.0f, r.h - 166)};
  const auto query = trim(controls_.read(SearchChats));
  std::vector<int> items;
  for (int i = 0; i < static_cast<int>(chat_.chats.size()); ++i) {
    const auto &entry = chat_.chats[i];
    const auto &messages = entry.at("messages");
    if (chat_.category != "All" && value(entry, "category") != chat_.category)
      continue;
    if (!matches(value(entry, "name"), query) &&
        (messages.empty() || !matches(content(messages.back()), query)))
      continue;
    items.push_back(i);
  }
  std::stable_partition(items.begin(), items.end(),
                        [&](int index) { return chat_.chats[index].value("pinned", false); });
  list_max_ = std::max(0.0f, 8 + items.size() * 70.0f - list_.h);
  chat_.list_scroll = std::clamp(chat_.list_scroll, 0.0f, list_max_);
  if (items.empty()) {
    centered("No conversations match your search", {list_.x, list_.y + 15, list_.w, 50}, 13,
             faint_);
    return;
  }
  clip(list_);
  float y = r.y + 169.5f - chat_.list_scroll;
  for (const int index : items) {
    const auto &entry = chat_.chats[index];
    const auto &messages = entry.at("messages");
    const Rect row{r.x + 8, y, r.w - 17, 68};
    y += 70;
    if (row.bottom() < list_.y || row.y > list_.bottom())
      continue;
    const bool selected = !compact_ && index == chat_.active;
    if (selected || hovered(row))
      box(row, selected ? sky : muted_bg_, 16);
    avatar(entry, {row.x + 10, row.y + 10, 48, 48}, true, selected ? sky : surface_);
    const auto time = messages.empty() ? "" : value(messages.back(), "time");
    const auto time_width = width_of(time, 11);
    if (!messages.empty() && value(messages.back(), "sender") == "me") {
      glyph(value(messages.back(), "status") == "read" ? "CheckCheck" : "Check",
            row.right() - time_width - 29, row.y + 17, 13, selected ? white : blue_);
    }
    const auto name = value(entry, "name") + " " + value(entry, "statusEmoji");
    clipped(name, {row.x + 70, row.y + 13, row.w - 90 - time_width, 21}, 14,
            selected ? white : ink_, selected);
    text(time, row.right() - 12 - time_width, row.y + 18, 11, selected ? white : faint_);
    const bool typing = index == chat_.active && chat_.typing();
    const auto desc = typing             ? std::string("typing...")
                      : messages.empty() ? std::string("No messages yet")
                                         : content(messages.back());
    const auto prefix =
        !typing && !messages.empty() && value(messages.back(), "sender") == "me" ? "You: " : "";
    const int unread = entry.value("unread", 0);
    const bool pinned = entry.value("pinned", false);
    const float reserved = unread > 0 ? 38 : pinned ? 28 : 14;
    clipped(prefix + desc, {row.x + 70, row.y + 35, row.w - 70 - reserved, 20}, 12,
            selected     ? color(0xe0f2fe)
            : typing     ? blue_
            : chat_.dark ? faint_
                         : color(0x62748e));
    if (unread > 0)
      pill(std::to_string(unread), {row.right() - 34, row.y + 36, 22, 18}, selected ? white : sky,
           selected ? color(0x0069a8) : white);
    else if (pinned)
      glyph("Pin", row.right() - 24, row.y + 40, 12, selected ? white : faint_);
    action(row, value(entry, "name"), [this, index] { choose(index); });
  }
  unclip();
}

void View::open_settings() {
  toggle(Popup::Settings);
  settings_scroll_ = 0;
  if (focus_index_ >= 0)
    focus_index_ = 0;
}

void View::close_settings() {
  chat_.popup = Popup::None;
  restore_settings_focus_ = focus_index_ >= 0;
  focus_index_ = -1;
}

void View::reveal_settings_action() {
  if (focus_index_ <= 0)
    return;
  const auto &area = actions_[focus_index_].area;
  const float offset = std::min(0.0f, area.y - settings_body_.y) +
                       std::max(0.0f, area.bottom() - settings_body_.bottom());
  settings_scroll_ = std::clamp(settings_scroll_ + offset, 0.0f, settings_max_);
}

void View::show_settings() {
  constexpr float header = 66;
  constexpr float content_height = 394;
  Rect panel = window_;
  if (!compact_) {
    const float height = std::min(header + content_height, window_.h - 28);
    panel = {(window_.w - 460) / 2, (window_.h - height) / 2, 460, height};
    box(window_, color(0x0f172a, .56f));
  }
  const Color background = chat_.dark ? color(0x111c2e) : color(0xf5f8fb);
  box(panel, background, compact_ ? 0 : 22, line_, compact_ ? 0 : 1);
  // Keep the dismiss control visible while the preferences scroll.
  const Rect close{compact_ ? panel.x + 10 : panel.right() - 56, panel.y + 10, 46, 46};
  button(close, compact_ ? "ArrowLeft" : "X", "Close settings", muted_,
         [this] { close_settings(); }, 21);
  text("Settings", panel.x + (compact_ ? 62 : 22), panel.y + 21, 22, ink_, true);
  box({panel.x + 1, panel.y + header - 1, panel.w - 2, 1}, line_);

  settings_body_ = {panel.x + 1, panel.y + header, panel.w - 2,
                    std::max(0.0f, panel.h - header - (compact_ ? 0 : 10))};
  settings_max_ = std::max(0.0f, content_height - settings_body_.h);
  settings_scroll_ = std::clamp(settings_scroll_, 0.0f, settings_max_);
  clip(settings_body_);
  const float x = panel.x + 18;
  const float y = settings_body_.y + 18 - settings_scroll_;
  const float w = panel.w - 36;
  const Rect profile{x, y, w, 72};
  box(profile, surface_, 17, line_, 1);
  avatar({{"initials", "ME"}}, {x + 14, y + 13, 46, 46});
  text("Alex " + (chat_.status.empty() ? std::string("✨") : chat_.status), x + 72, y + 17,
       16, ink_, true);
  text("Demo profile", x + 72, y + 41, 12, muted_);

  text("Appearance", x + 2, y + 99, 13, muted_, true);
  const float theme_width = (w - 10) / 2;
  const auto theme_option = [&](Rect area, bool dark, const char *title, const char *icon) {
    const bool selected = chat_.dark == dark;
    const Color accent = chat_.dark ? blue_ : color(0x0369a1);
    box(area, selected || hovered(area) ? pale_ : surface_, 13, selected ? accent : line_, 1);
    const Rect sample{area.x + 10, area.y + 12, 32, 32};
    box(sample, dark ? color(0x243249) : color(0xfdebc4), 10);
    glyph(icon, sample.x + 7, sample.y + 7, 18, dark ? color(0xbdd8ff) : color(0x8a4e0c));
    text(title, area.x + 50, area.y + 20, 14, ink_, true);
    if (selected)
      glyph("Check", area.right() - 24, area.y + 20, 16, accent);
    action(area, std::string(title) + (selected ? " theme, selected" : " theme"), [this, dark] {
      if (chat_.dark == dark)
        return;
      chat_.dark = dark;
      controls_.save_preferences();
    });
  };
  theme_option({x, y + 122, theme_width, 56}, false, "Light", "Sun");
  theme_option({x + theme_width + 10, y + 122, theme_width, 56}, true, "Dark", "Moon");

  text("Messages", x + 2, y + 206, 13, muted_, true);
  const Rect group{x, y + 229, w, 128};
  box(group, surface_, 17, line_, 1);
  const auto toggle_row = [&](Rect area, const char *title, const char *description, bool &enabled) {
    if (hovered(area))
      box(area.inset(2, 1), pale_, 12);
    text(title, area.x + 14, area.y + 13, 14, ink_, true);
    clipped(description, {area.x + 14, area.y + 32, area.w - 78, 20}, 12, muted_);
    const Rect track{area.right() - 56, area.y + 20, 42, 24};
    box(track, enabled ? color(0x007bb6) : (chat_.dark ? color(0x475569) : color(0x64748b)), 12);
    const float cx = enabled ? track.right() - 12 : track.x + 12;
    circle(cx, track.y + 12, 9, white);
    if (enabled)
      glyph("Check", cx - 5, track.y + 7, 10, color(0x0369a1));
    action(area, std::string(title) + (enabled ? ", on" : ", off"), [this, value = &enabled] {
      *value = !*value;
      controls_.save_preferences();
    });
  };
  toggle_row({x, group.y, w, 64}, "Large emoji", "Enlarge emoji-only messages",
             chat_.preferences.large_emoji);
  box({x + 14, group.y + 63, w - 28, 1}, line_);
  toggle_row({x, group.y + 64, w, 64}, "Demo replies", "Automatically reply in demo chats",
             chat_.preferences.demo_replies);
  unclip();
}

void View::thread() {
  const Rect r = conversation_;
  box(r, wallpaper_);
  const float header_h = 64;
  box({r.x, r.y, r.w, header_h}, surface_);
  box({r.x, r.y + header_h - 1, r.w, 1}, line_);
  const auto &entry = chat_.current();
  float x = r.x + 14;
  if (compact_) {
    button({r.x + 4, r.y + 10, 40, 44}, "ArrowLeft", "Back to chats", muted_,
           [this] { return_to_chats(); });
    x = r.x + 48;
  }
  avatar(entry, {x, r.y + 12, 40, 40}, true, surface_);
  const bool saved = entry.value("isSavedMessages", false);
  const auto title = value(entry, "name") + " " + value(entry, "statusEmoji");
  float icon_x = r.right() - 10;
  const auto header_button = [&] {
    icon_x -= 40;
    return Rect{icon_x, r.y + 12, 40, 40};
  };
  chat_menu_ = header_button();
  button(chat_menu_, "MoreVertical", "More options", muted_, [this] { toggle(Popup::Chat); });
  if (!saved && r.w >= inline_call_width) {
    button(header_button(), "Phone", "Voice Call", muted_,
           [this] { toggle(Popup::Call); });
  }
  if (r.w >= inline_search_width) {
    const Rect search_button = header_button();
    if (chat_.search_messages)
      box(search_button, sky, 20);
    button(search_button, "Search", "Search in conversation", chat_.search_messages ? white : muted_,
           [this] { toggle_message_search(); });
  }
  const float title_width = icon_x - x - 58;
  clipped(title, {x + 50, r.y + 12, title_width, 23}, 14, ink_, true);
  clipped(chat_.typing() ? "typing..." : value(entry, "lastSeen"),
          {x + 50, r.y + 34, title_width, 17}, 12,
          chat_.typing() || entry.value("online", false) ? blue_ : faint_);
  float y = r.y + header_h;
  if (chat_.search_messages) {
    box({r.x, y, r.w, 37}, surface_);
    box({r.x, y + 36, r.w, 1}, line_);
    glyph("Search", r.x + 16, y + 10, 16, blue_);
    fields_[SearchMessages] = {r.x + 40, y + 1, r.w - 138, 34};
    const auto q = trim(controls_.read(SearchMessages));
    const int count = static_cast<int>(
        std::count_if(chat_.messages().begin(), chat_.messages().end(), [&](const Json &msg) {
          return matches(value(msg, "text"), q) ||
                 (msg.contains("attachment") && matches(value(msg.at("attachment"), "title"), q));
        }));
    text(std::to_string(count) + " found", r.right() - 88, y + 11, 12, faint_);
    button(
        {r.right() - 36, y + 5, 27, 27}, "X", "Close conversation search", faint_,
        [this] {
          toggle_message_search();
        },
        14);
    y += 37;
  }
  const auto pin = value(entry, "pinnedMessageId");
  if (const auto *msg = chat_.message(pin)) {
    box({r.x, y, r.w, 49}, surface_);
    box({r.x, y + 48, r.w, 1}, line_);
    box({r.x + 16, y + 8, 4, 33}, sky, 2);
    glyph("Pin", r.x + 28, y + 8, 12, blue_);
    text("Pinned Message", r.x + 44, y + 8, 11, blue_, true);
    clipped(content(*msg), {r.x + 28, y + 23, r.w - 76, 19}, 12, muted_);
    action({r.x, y, r.w - 42, 49}, "Jump to pinned message",
           [this, pin] { chat_.show_message(pin); });
    button(
        {r.right() - 42, y + 8, 34, 32}, "X", "Unpin message", faint_,
        [this, pin] { chat_.pin(pin); }, 15);
    y += 49;
  }
  const float margin = compact_ ? 12 : 24;
  const float composer_width = std::min(r.w - 2 * margin, 768.0f);
  const auto draft = controls_.read(Composer);
  const auto lines = wrap(draft, std::max(50.0f, composer_width - 146), 14);
  const float banner = !chat_.reply.empty() || !chat_.edit.empty() ? 54 : 0;
  const float composer_bottom = r.bottom() - 13;
  const float extra_height = std::clamp(composer_bottom - y - banner - 51 - 64, 0.0f, 80.0f);
  const float composer_height =
      51 + std::clamp((static_cast<float>(lines.size()) - 1) * 20, 0.0f, extra_height);
  const Rect compose{r.x + (r.w - composer_width) / 2, composer_bottom - composer_height,
                     composer_width, composer_height};
  timeline_ = {r.x, y, r.w, std::max(0.0f, compose.y - banner - 8 - y)};
  feed();
  composer(compose);
}

View::MessageLayout View::measure(const Json &msg, float space) const {
  const auto id = value(msg, "id");
  const bool mine = value(msg, "sender") == "me";
  const int jumbo = chat_.preferences.large_emoji ? jumbo_count(msg) : 0;
  const float max_width = space * (compact_ ? .86f : .72f);
  const float tool_width = mine ? 325 : 295;
  const float tools =
      !compact_ || chat_.selected == id ? (compact_ && tool_width > space ? 69.0f : 42.0f) : 0.0f;
  const float reactions = msg.at("reactions").empty() ? 0 : 27;
  const auto label = value(msg, "text");
  if (jumbo > 0) {
    const float size = jumbo == 1 ? 60 : jumbo == 2 ? 48 : 36;
    return {&msg, {}, width_of(label, size) + 14, size * 1.25f + 29, tools, reactions, jumbo};
  }
  const auto lines = wrap(label, std::max(44.0f, max_width - 30), 14);
  float width = 90;
  for (const auto &line : lines)
    width = std::max(width, width_of(line, 14) + 30);
  const float quote = msg.contains("replyTo") ? 43 : 0;
  const float name = !mine && msg.contains("senderName") ? 18 : 0;
  float attach = 0;
  if (msg.contains("attachment")) {
    attach = attachment_height(msg.at("attachment"));
    width = std::max(width, 244.0f);
  }
  if (quote)
    width =
        std::max(width, std::min(max_width, width_of(value(msg.at("replyTo"), "text"), 12) + 54));
  if (lines.size() > 1)
    width = max_width;
  return {&msg,
          lines,
          std::min(width, max_width),
          39 + static_cast<float>(lines.size()) * 22.75f + quote + name + attach,
          tools,
          reactions,
          0};
}

void View::feed() {
  const auto q = chat_.search_messages ? trim(controls_.read(SearchMessages)) : "";
  const Rect area = timeline_;
  const float width = std::min(area.w - (compact_ ? 24 : 48), 768.0f);
  const float x = area.x + (area.w - width) / 2;
  std::vector<MessageLayout> rows;
  float height = 60;
  for (const auto &msg : chat_.messages()) {
    if (!matches(value(msg, "text"), q) &&
        (!msg.contains("attachment") || !matches(value(msg.at("attachment"), "title"), q)))
      continue;
    rows.push_back(measure(msg, width));
    height += rows.back().row_height() + 12;
  }
  if (chat_.typing())
    height += 37;
  max_scroll_ = std::max(0.0f, height - area.h);
  if (!chat_.jump.empty()) {
    float top = 48;
    for (const auto &row : rows) {
      if (value(*row.message, "id") == chat_.jump) {
        chat_.scroll_from_bottom = max_scroll_ + area.h / 2 - top - row.row_height() / 2;
        break;
      }
      top += row.row_height() + 12;
    }
    chat_.jump.clear();
  }
  chat_.scroll_from_bottom = std::clamp(chat_.scroll_from_bottom, 0.0f, max_scroll_);
  float y = area.y - max_scroll_ + chat_.scroll_from_bottom;
  clip(area);
  const auto hint = compact_ ? "✨ Tap any message to react or manage"
                            : "✨ Hover or tap any message to react or manage";
  const float hint_width = std::min(width, width_of(hint, 11) + 24);
  pill(hint, {x + (width - hint_width) / 2, y + 17, hint_width, 24},
       chat_.dark ? surface_ : color(0xffffff, .76f), muted_);
  y += 48;
  for (const auto &layout : rows) {
    const Rect row{x, y, width, layout.row_height()};
    if (row.bottom() >= area.y && row.y < area.bottom())
      draw_message(layout, row);
    y += row.h + 12;
  }
  if (chat_.typing()) {
    shadow({x, y, 64, 28}, surface_, 14, line_, 1);
    for (int i = 0; i < 3; ++i)
      circle(x + 20 + i * 12, y + 14, 3, blue_);
  }
  unclip();
}

void View::draw_message(const MessageLayout &layout, Rect row) {
  const auto &msg = *layout.message;
  const auto id = value(msg, "id");
  const bool mine = value(msg, "sender") == "me";
  const bool jumbo = layout.jumbo > 0;
  const bool selected = chat_.selected == id;
  const float x = mine ? row.right() - layout.width : row.x;
  const Rect bubble{x, row.y + layout.tools, layout.width, layout.height};
  const auto bubble_fill =
      mine ? (chat_.dark ? color(0x0084c7) : color(0xeffdde)) : (chat_.dark ? muted_bg_ : surface_);
  const auto stroke = mine && !chat_.dark ? color(0xcceccc) : line_;
  if (!jumbo) {
    shadow(bubble, bubble_fill, 16, stroke, 1);
    box({mine ? bubble.right() - 12 : bubble.x + 1, bubble.bottom() - 11, 11, 10}, bubble_fill, 2);
  }
  if (chat_.highlight == id)
    box(bubble, clear, 16, blue_, 2);
  const Rect hit = intersect(row, timeline_);
  if (hit.h > 0)
    message_regions_.emplace_back(hit, id);
  action(bubble, "Message actions", [this, id] {
    chat_.selected = chat_.selected == id ? "" : id;
    chat_.popup = Popup::None;
  });

  const Rect inner = bubble.inset(jumbo ? 10 : 14, 0);
  float y = bubble.y + 12;
  const auto msg_ink = mine && chat_.dark ? white : ink_;
  const auto name = value(msg, "senderName");
  if (!mine && !name.empty() && !jumbo) {
    text(name, inner.x, y, 12, blue_, true);
    y += 18;
  }
  if (msg.contains("replyTo")) {
    const auto &quote = msg.at("replyTo");
    const Rect reply_rect{inner.x, y, inner.w, 36};
    box(reply_rect, mine && !chat_.dark ? color(0xe1f4d0) : pale_, 8);
    box({inner.x, y, 2, 36}, sky, 1);
    clipped(value(quote, "senderName"), {inner.x + 10, y + 1, inner.w - 16, 16}, 12, blue_, true);
    clipped(value(quote, "text"), {inner.x + 10, y + 16, inner.w - 16, 18}, 12, muted_);
    action(reply_rect, "Jump to replied message",
           [this, to = value(quote, "id")] { chat_.show_message(to); });
    y += 43;
  }
  if (msg.contains("attachment")) {
    const auto h = attachment_height(msg.at("attachment"));
    draw_attachment(msg, {inner.x, y, inner.w, h - 6});
    y += h;
  }
  if (jumbo) {
    const float size = layout.jumbo == 1 ? 60 : layout.jumbo == 2 ? 48 : 36;
    text(value(msg, "text"), inner.x - 4, y - 10, size, ink_);
  } else {
    for (const auto &line : layout.lines) {
      text(line, inner.x, y, 14, msg_ink);
      y += 22.75f;
    }
  }
  const auto time = value(msg, "time");
  const bool pinned = value(chat_.current(), "pinnedMessageId") == id;
  const auto stamp = msg.value("edited", false) ? "edited  " + time : time;
  const auto stamp_color = mine ? (chat_.dark ? color(0xdff2fe) : color(0x5d876f)) : faint_;
  const float time_w = width_of(stamp, 10);
  const float stamp_right = bubble.right() - (jumbo ? 9 : 14);
  float time_x = stamp_right - time_w - (mine ? 18 : 0);
  const float time_y = bubble.bottom() - (jumbo ? 18 : 22);
  if (jumbo)
    box({time_x - (pinned ? 20 : 8), time_y - 4, time_w + (mine ? 34 : 16) + (pinned ? 12 : 0), 19},
        chat_.dark ? surface_ : color(0xffffff, .88f), 10);
  if (pinned)
    glyph("Pin", time_x - 14, time_y, 10, stamp_color);
  text(stamp, time_x, time_y, 10, stamp_color);
  if (mine)
    glyph(value(msg, "status") == "read" ? "CheckCheck" : "Check", stamp_right - 14, time_y - 1, 14,
          chat_.dark ? white : color(0x0084c7));

  float reaction_x = mine ? bubble.right() : bubble.x;
  const auto &reactions = msg.at("reactions");
  if (mine) {
    for (const auto &reaction : reactions) {
      reaction_x -= 39 + width_of(std::to_string(reaction.value("count", 0)), 11);
    }
    if (!reactions.empty())
      reaction_x += 4;
  }
  for (const auto &reaction : reactions) {
    const auto emoji = value(reaction, "emoji");
    const auto count = std::to_string(reaction.value("count", 0));
    const float width = 35 + width_of(count, 11);
    const Rect r{reaction_x, bubble.bottom() + 4, width, 22};
    const bool own = reaction.value("me", false);
    shadow(r, own ? sky : surface_, 11, own ? sky : line_, 1);
    text(emoji, r.x + 8, r.y + 4, 13, own ? white : muted_);
    text(count, r.x + 24, r.y + 5, 11, own ? white : muted_);
    action(r, "React " + emoji, [this, id, emoji] { chat_.react(id, emoji); });
    reaction_x += r.w + 4;
  }

  if (selected || (!compact_ && hovered_message_ == id && chat_.selected.empty())) {
    const float tools_width = std::min(row.w, mine ? 325.0f : 295.0f);
    draw_tools(msg,
               {mine ? row.right() - tools_width : row.x, row.y, tools_width, layout.tools - 4});
  }
}

void View::draw_tools(const Json &msg, Rect r) {
  card(r);
  const auto id = value(msg, "id");
  const bool mine = value(msg, "sender") == "me";
  const bool can_edit = mine && !value(msg, "text").empty();
  float x = r.x + 5;
  float y = r.y + 3;
  const auto add = [&](std::string_view icon, std::string name, std::function<void()> fn) {
    if (x + 28 > r.right() - 2) {
      x = r.x + 5;
      y += 30;
    }
    button({x, y, 27, 29}, icon, std::move(name), muted_, std::move(fn), 15);
    x += 27;
  };
  for (const auto &reaction : chat_.data.at("reactions")) {
    const auto emoji = reaction.get<std::string>();
    const Rect target{x, y, 25, 29};
    if (hovered(target))
      box(target, pale_, 8);
    centered(emoji, target, 16, ink_);
    action(target, "React " + emoji, [this, id, emoji] { chat_.react(id, emoji); });
    x += 25;
  }
  x += 3;
  add("Reply", "Reply", [this, id] {
    cancel_edit();
    chat_.reply = id;
    chat_.selected.clear();
    controls_.focus(Composer);
  });
  if (can_edit) {
    add("Edit2", "Edit", [this, id, text = value(msg, "text")] {
      if (chat_.edit.empty())
        drafts_[chat_.active] = controls_.read(Composer);
      chat_.reply.clear();
      chat_.edit = id;
      chat_.selected.clear();
      controls_.write(Composer, text);
      controls_.focus(Composer);
    });
  }
  add("Copy", "Copy", [this, text = content(msg)] {
    controls_.copy(text);
    chat_.selected.clear();
  });
  add("Pin", value(chat_.current(), "pinnedMessageId") == id ? "Unpin" : "Pin",
      [this, id] { chat_.pin(id); });
  add("Trash2", "Delete", [this, id] {
    if (chat_.edit == id)
      cancel_edit();
    chat_.erase(id);
  });
}

void View::draw_attachment(const Json &msg, Rect r) {
  const auto &a = msg.at("attachment");
  const auto type = value(a, "type");
  const auto title = value(a, "title");
  const auto id = value(msg, "id");
  if (type == "photo") {
    gradient(r, sky, color(0xad46ff), 12);
    centered("🎨✨", {r.x, r.y + 13, r.w, 48}, 36, white);
    centered(title, {r.x, r.y + 64, r.w, 19}, 12, white, true);
  } else if (type == "file") {
    box(r, color(0, chat_.dark ? .14f : .05f), 12);
    box({r.x + 10, r.y + 10, 40, 40}, sky, 12);
    glyph("FileText", r.x + 20, r.y + 20, 20, white);
    clipped(title, {r.x + 62, r.y + 9, r.w - 69, 21}, 12, ink_, true);
    const auto size = value(a, "size");
    text((size.empty() ? "1.8 MB" : size) + " • PDF", r.x + 62, r.y + 32, 11, muted_);
  } else if (type == "voice") {
    box({r.x, r.y + 4, 36, 36}, sky, 18);
    glyph("Volume2", r.x + 10, r.y + 14, 16, white);
    const int bars[] = {45, 75, 60, 95, 50, 80, 100, 65, 40, 85, 55, 70, 45, 60};
    for (int i = 0; i < 14; ++i) {
      const float h = bars[i] / 5.0f;
      box({r.x + 48 + i * 6, r.y + 22 - h, 4, h}, chat_.dark ? color(0xb9e6fe) : sky, 2);
    }
    text(value(a, "duration"), r.x + 48, r.y + 26, 10, muted_);
  } else if (type == "poll") {
    glyph("BarChart2", r.x, r.y + 1, 15, blue_);
    text("INTERACTIVE POLL", r.x + 21, r.y + 1, 11, blue_, true);
    clipped(title, {r.x, r.y + 18, r.w, 20}, 13, ink_, true);
    const auto &options = a.at("options");
    const int total =
        std::accumulate(options.begin(), options.end(), 0,
                        [](int n, const Json &option) { return n + option.value("votes", 0); });
    for (std::size_t i = 0; i < options.size(); ++i) {
      const auto &option = options[i];
      const auto votes = option.value("votes", 0);
      const bool own = option.value("voted", false);
      const Rect target{r.x, r.y + 41 + 38 * static_cast<float>(i), r.w, 32};
      box(target, clear, 10, own ? sky : line_, 1);
      if (total > 0)
        box({target.x, target.y, target.w * votes / total, target.h}, color(0x00a6e6, .20f), 10);
      const auto label = (own ? "✅ " : "") + value(option, "text");
      clipped(label, {target.x + 8, target.y, target.w - 32, 32}, 12, ink_, own);
      text(std::to_string(votes), target.right() - 18, target.y + 10, 11, muted_);
      action(target, label, [this, id, i] { chat_.vote(id, i); });
    }
  }
}

void View::composer(Rect r) {
  const auto id = chat_.edit.empty() ? chat_.reply : chat_.edit;
  if (const auto *msg = chat_.message(id)) {
    const Rect quote{r.x, r.y - 53, r.w, 46};
    shadow(quote, surface_, 16, line_);
    const bool edit = !chat_.edit.empty();
    glyph(edit ? "Edit2" : "Reply", quote.x + 14, quote.y + 15, 16, blue_);
    box({quote.x + 40, quote.y + 8, 2, 30}, sky, 1);
    text(edit ? "Edit Message" : "Reply to " + sender(chat_.current(), *msg), quote.x + 52,
         quote.y + 8, 12, blue_, true);
    clipped(content(*msg), {quote.x + 52, quote.y + 24, quote.w - 97, 17}, 12, muted_);
    button(
        {quote.right() - 36, quote.y + 7, 30, 32}, "X", "Cancel reply or edit", faint_,
        [this] {
          cancel_edit();
          chat_.reply.clear();
        },
        15);
  }
  const Rect input{r.x, r.y, r.w - 57, r.h};
  shadow(input, surface_, 25, line_, 1);
  const Rect send_button{r.right() - 48, r.bottom() - 48, 48, 48};
  const bool recording = chat_.recording != Clock::time_point{};
  const bool typed = !trim(controls_.read(Composer)).empty();
  if (recording) {
    const auto sec =
        std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - chat_.recording).count();
    circle(input.x + 22, input.y + 26, 4, color(0xff2056));
    text(duration(static_cast<int>(sec)), input.x + 36, input.y + 17, 14, ink_, true);
    text("Recording...", input.x + 84, input.y + 18, 12, faint_);
    button({input.right() - 42, input.y + 7, 36, 36}, "X", "Cancel recording", faint_,
           [this] { chat_.recording = {}; });
    box(send_button, sky, 24);
    button(send_button, "Square", "Send Voice Note", white, [this] { finish_voice(); }, 18);
    return;
  }
  emoji_button_ = {input.x + 7, input.bottom() - 44, 38, 37};
  button(
      emoji_button_, "Smile", "Emoji Picker", chat_.popup == Popup::Emoji ? blue_ : faint_,
      [this] { toggle(Popup::Emoji); }, 22);
  attach_button_ = {input.right() - 41, input.bottom() - 44, 35, 37};
  button(
      attach_button_, "Paperclip", "Attach Photo, File, or Poll",
      chat_.popup == Popup::Attachment ? blue_ : faint_, [this] { toggle(Popup::Attachment); }, 21);
  fields_[Composer] = {input.x + 55, input.y + 8, std::max(10.0f, input.w - 98), input.h - 17};
  shadow(send_button, typed ? sky : surface_, 24, typed ? clear : line_, 1);
  button(
      send_button, typed ? (chat_.edit.empty() ? "Send" : "Check") : "Mic",
      typed ? (chat_.edit.empty() ? "Send Message" : "Save Changes") : "Record Voice Note",
      typed ? white : faint_,
      [this, typed] {
        if (typed)
          send();
        else {
          chat_.recording = Clock::now();
          chat_.popup = Popup::None;
        }
      },
      21);
}

void View::finish_voice() {
  const auto seconds =
      std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - chat_.recording).count();
  const auto formatted = duration(std::max(1, static_cast<int>(seconds)));
  chat_.recording = {};
  send(
      {{"type", "voice"}, {"title", "Voice message (" + formatted + ")"}, {"duration", formatted}});
  chat_.notify("Voice note sent", "🎙️");
}

void View::popups() {
  switch (chat_.popup) {
  case Popup::Status:
    status_popup();
    break;
  case Popup::Chat:
    chat_popup();
    break;
  case Popup::Emoji:
    emoji_popup();
    break;
  case Popup::Attachment:
    attachment_popup();
    break;
  case Popup::Poll:
    poll_popup();
    break;
  case Popup::Call:
    call_popup();
    break;
  case Popup::None:
  case Popup::Settings:
    break;
  }
}

void View::status_popup() {
  const float width = std::min(256.0f, sidebar_.w - 24);
  const Rect r{std::clamp(profile_.right() - width, sidebar_.x + 12,
                          sidebar_.right() - width - 12),
               profile_.bottom() + 5, width, 186};
  popover(r, "Emoji Status");
  glyph("Sparkles", r.x + 15, r.y + 14, 14, blue_);
  text("EMOJI STATUS", r.x + 35, r.y + 15, 12, blue_, true);
  button(
      {r.right() - 34, r.y + 7, 28, 28}, "X", "Close status picker", faint_,
      [this] { chat_.popup = Popup::None; }, 14);
  int i = 0;
  const float column = (r.w - 28) / 2;
  for (const auto &status : chat_.data.at("statuses")) {
    const auto emoji = value(status, "emoji");
    const auto label = value(status, "label");
    const Rect target{r.x + 12 + (column + 4) * (i % 2), r.y + 36 + 35 * (i / 2), column, 33};
    ++i;
    const bool active = emoji == chat_.status || (chat_.status.empty() && emoji == "✨");
    if (active || hovered(target))
      box(target, active ? sky : muted_bg_, 12);
    text(emoji, target.x + 8, target.y + 8, 16, active ? white : ink_);
    clipped(label, {target.x + 31, target.y, target.w - 36, target.h}, 12, active ? white : muted_);
    action(target, label, [this, emoji, label] {
      chat_.status = emoji;
      chat_.popup = Popup::None;
      chat_.notify("Status set to " + label, emoji);
      controls_.save_preferences();
    });
  }
}

void View::chat_popup() {
  const bool search_in_menu = conversation_.w < inline_search_width;
  const bool call_in_menu = conversation_.w < inline_call_width &&
                            !chat_.current().value("isSavedMessages", false);
  const float height = 12 + 36 * (2 + search_in_menu + call_in_menu + compact_);
  const Rect r{chat_menu_.right() - 208, chat_menu_.bottom() + 5, 208, height};
  popover(r, "Conversation options");
  float y = r.y + 6;
  const auto next_row = [&] {
    const Rect row{r.x + 5, y, r.w - 10, 36};
    y += row.h;
    return row;
  };
  if (search_in_menu) {
    menu_row(next_row(), "Search", chat_.search_messages ? "Close Search" : "Search Messages",
             [this] { toggle_message_search(); }, muted_);
  }
  if (call_in_menu) {
    menu_row(next_row(), "Phone", "Voice Call", [this] { toggle(Popup::Call); }, muted_);
  }
  const bool pinned = chat_.current().value("pinned", false);
  menu_row(
      next_row(), "Pin", pinned ? "Unpin Conversation" : "Pin Conversation",
      [this, pinned] {
        chat_.current()["pinned"] = !pinned;
        chat_.popup = Popup::None;
        chat_.notify(pinned ? "Chat unpinned from sidebar" : "Chat pinned in sidebar", "📌");
      },
      muted_);
  if (compact_) {
    menu_row(
        next_row(), chat_.dark ? "Sun" : "Moon",
        chat_.dark ? "Light Theme" : "Dark Theme",
        [this] {
          chat_.dark = !chat_.dark;
          chat_.popup = Popup::None;
          controls_.save_preferences();
        },
        muted_);
  }
  menu_row(
      next_row(), "Trash2", "Clear History",
      [this] {
        cancel_edit();
        chat_.clear();
      },
      color(0xff2056));
}

void View::emoji_popup() {
  const auto query = trim(controls_.read(SearchEmoji));
  const auto &categories = chat_.data.at("categories");
  std::vector<std::pair<std::string, std::string>> emojis;
  std::string selected_label;
  for (const auto &cat : categories) {
    const bool selected = value(cat, "id") == chat_.emoji_category;
    if (selected)
      selected_label = value(cat, "label");
    if (query.empty() && !selected)
      continue;
    for (const auto &item : cat.at("emojis")) {
      auto emoji = value(item, "char");
      auto name = value(item, "name");
      if (query.empty() || matches(emoji, query) || matches(name, query)) {
        emojis.emplace_back(std::move(emoji), std::move(name));
      }
    }
  }
  const float recent_height = query.empty() && !chat_.recent.empty() ? 64 : 0;
  const float scroll_content = 27 + recent_height + 40 * std::ceil(emojis.size() / 7.0f);
  const float head = query.empty() ? 88 : 51;
  const float width = std::min(350.0f, conversation_.w - 24);
  const float bottom = fields_[Composer].y - 16;
  const float scroll_height = std::max(0.0f, std::min({224.0f, scroll_content, bottom - head - 8}));
  const float x = std::clamp(emoji_button_.x - 7, conversation_.x + 12,
                             conversation_.right() - width - 12);
  const Rect r{x, std::max(8.0f, bottom - head - scroll_height), width, head + scroll_height};
  popover(r, "Emoji Picker", 24);
  const Rect search{r.x + 10, r.y + 10, r.w - 20, 30};
  box(search, muted_bg_, 15);
  glyph("Search", search.x + 10, search.y + 8, 14, faint_);
  fields_[SearchEmoji] = {search.x + 31, search.y, search.w - 58, 30};
  if (!query.empty()) {
    button(
        {search.right() - 28, search.y + 2, 26, 26}, "X", "Clear emoji search", faint_,
        [this] {
          controls_.write(SearchEmoji, "");
          chat_.emoji_scroll = 0;
        },
        14);
  }
  box({r.x + 1, r.y + 50, r.w - 2, 1}, line_);
  if (query.empty()) {
    const float w = (r.w - 16) / categories.size();
    float x = r.x + 8;
    for (const auto &cat : categories) {
      const auto id = value(cat, "id");
      const Rect tab{x, r.y + 54, w, 29};
      if (chat_.emoji_category == id || hovered(tab))
        box(tab, pale_, 10);
      centered(value(cat, "icon"), tab, 16, ink_);
      action(tab, value(cat, "label"), [this, id] {
        chat_.emoji_category = id;
        chat_.emoji_scroll = 0;
      });
      x += w;
    }
    box({r.x + 1, r.y + 87, r.w - 2, 1}, line_);
  }
  if (scroll_height <= 1)
    return;
  emoji_list_ = {r.x + 1, r.y + head, r.w - 2, scroll_height - 1};
  emoji_max_ = std::max(0.0f, scroll_content - scroll_height);
  chat_.emoji_scroll = std::clamp(chat_.emoji_scroll, 0.0f, emoji_max_);
  clip(emoji_list_);
  const float w = (r.w - 20) / 7;
  const auto draw_emoji = [&](const std::string &emoji, std::string name, int index, float y) {
    const Rect cell{r.x + 10 + index % 7 * w, y + 40 * (index / 7), w - 3, 36};
    if (hovered(cell))
      box(cell, pale_, 12);
    if (cell.bottom() > emoji_list_.y && cell.y < emoji_list_.bottom()) {
      centered(emoji, cell, 20, ink_);
      action(cell, std::move(name), [this, emoji] { insert(emoji); });
    }
  };
  float y = emoji_list_.y + 9 - chat_.emoji_scroll;
  if (recent_height > 0) {
    text("RECENTLY USED", r.x + 14, y, 10, faint_, true);
    for (int i = 0; i < std::min(7, static_cast<int>(chat_.recent.size())); ++i) {
      draw_emoji(chat_.recent[i], chat_.recent[i], i, y + 15);
    }
    y += recent_height;
  }
  text(query.empty() ? selected_label : "SEARCH RESULTS (" + std::to_string(emojis.size()) + ")",
       r.x + 14, y, 10, faint_, true);
  if (emojis.empty()) {
    centered("No matching emojis found", {r.x, y + 15, r.w, 36}, 12, faint_);
  }
  for (int i = 0; i < static_cast<int>(emojis.size()); ++i) {
    draw_emoji(emojis[i].first, emojis[i].second, i, y + 15);
  }
  unclip();
}

void View::attachment_popup() {
  const float width = std::min(208.0f, conversation_.w - 24);
  const float x = std::clamp(attach_button_.right() - width, conversation_.x + 12,
                             conversation_.right() - width - 12);
  const Rect r{x, std::max(8.0f, fields_[Composer].y - 184), width, 168};
  popover(r, "Attachments");
  menu_row(
      {r.x + 5, r.y + 5, r.w - 10, 52}, "Image", "Photo or Visual",
      [this] {
        send({{"type", "photo"},
              {"title", "UI_Concept_Preview.png"},
              {"caption", "✨ Fresh preview from our design board!"}});
      },
      sky, "Send instant mock card");
  menu_row(
      {r.x + 5, r.y + 57, r.w - 10, 52}, "FileText", "Document File",
      [this] {
        send({{"type", "file"}, {"title", "Telemoji_Design_Specs_v2.pdf"}, {"size", "2.4 MB"}});
      },
      color(0x615fff), "Share spec sheet PDF");
  menu_row(
      {r.x + 5, r.y + 109, r.w - 10, 52}, "BarChart2", "Create Poll",
      [this] {
        chat_.popup = Popup::Poll;
        controls_.focus(Question);
      },
      color(0xfe9a00), "Ask group to vote");
}

void View::submit_poll() {
  const auto question = trim(controls_.read(Question));
  auto options = Json::array();
  for (int i = 0; i < chat_.poll_options; ++i) {
    const auto label = trim(controls_.read(static_cast<Field>(Option1 + i)));
    if (label.empty())
      continue;
    options.push_back({{"id", "opt_" + std::to_string(options.size())},
                       {"text", label},
                       {"votes", options.empty() ? 1 : 0},
                       {"voted", options.empty()}});
  }
  if (question.empty() || options.size() < 2)
    return;
  send({{"type", "poll"}, {"title", question}, {"options", std::move(options)}});
  for (int i = Question; i <= Option4; ++i)
    controls_.write(static_cast<Field>(i), "");
  chat_.poll_options = 2;
}

void View::poll_popup() {
  fields_.fill({});
  actions_.clear();
  box(window_, color(0x020618, .54f));
  const float w = std::min(384.0f, window_.w - 24);
  const bool can_add = chat_.poll_options < 4;
  const float extra = can_add ? 27 : 5;
  const float fixed_height = 144 + extra + 6 * chat_.poll_options;
  const float field_height = std::clamp(
      (window_.h - 24 - fixed_height) / (chat_.poll_options + 1), 24.0f, 38.0f);
  const float h = fixed_height + field_height * (chat_.poll_options + 1);
  const Rect r{(window_.w - w) / 2, (window_.h - h) / 2, w, h};
  shadow(r, surface_, 24, line_, 4);
  glyph("BarChart2", r.x + 24, r.y + 18, 20, blue_);
  text("New Poll", r.x + 52, r.y + 20, 16, ink_, true);
  button(
      {r.right() - 48, r.y + 11, 32, 32}, "X", "Close New Poll", faint_,
      [this] { chat_.popup = Popup::None; }, 16);
  text("Question", r.x + 24, r.y + 54, 12, blue_, true);
  const auto form_field = [&](Field field, float y) {
    const Rect input{r.x + 24, y, r.w - 48, field_height};
    box(input, muted_bg_, 12, line_, 1);
    fields_[field] = input.inset(10, 1);
  };
  form_field(Question, r.y + 72);
  const float options_label_y = r.y + 80 + field_height;
  text("Options", r.x + 24, options_label_y, 12, blue_, true);
  float y = options_label_y + 17;
  for (int i = 0; i < chat_.poll_options; ++i, y += field_height + 6) {
    form_field(static_cast<Field>(Option1 + i), y);
  }
  if (can_add) {
    glyph("Plus", r.x + 24, y + 2, 14, blue_);
    text("Add Option", r.x + 43, y + 2, 12, blue_, true);
    action({r.x + 22, y - 3, 98, 24}, "Add Option", [this] { ++chat_.poll_options; });
  }
  const Rect send_button{r.right() - 109, y + extra, 85, 33};
  const Rect cancel_button{send_button.x - 74, send_button.y, 68, 33};
  pill("Send Poll", send_button, sky, white, 12);
  centered("Cancel", cancel_button, 12, ink_, true);
  action(send_button, "Send Poll", [this] { submit_poll(); });
  action(cancel_button, "Cancel", [this] { chat_.popup = Popup::None; });
}

void View::call_popup() {
  fields_.fill({});
  actions_.clear();
  box(window_, color(0x020618, .80f));
  const float width = std::min(320.0f, window_.w - 24);
  const float height = std::min(316.0f, window_.h - 24);
  const Rect r{(window_.w - width) / 2, (window_.h - height) / 2, width, height};
  const auto &entry = chat_.current();
  shadow(r, color(0x0f172b), 24, color(0x1d293d), 4);
  centered("🔒 END-TO-END ENCRYPTED: 🦄 🚀 🌈 🎧", {r.x, r.y + 24, r.w, 25}, 11, color(0x38bdf8),
           true);
  const float avatar_size = std::clamp(height - 220, 48.0f, 96.0f);
  const float avatar_bottom = r.bottom() - 151;
  circle(r.x + r.w / 2, avatar_bottom - avatar_size / 2, avatar_size / 2 + 4, color(0x00a6e6, .30f));
  avatar(entry, {r.x + (r.w - avatar_size) / 2, avatar_bottom - avatar_size, avatar_size, avatar_size});
  centered(value(entry, "name") + " " + value(entry, "statusEmoji"), {r.x, r.bottom() - 132, r.w, 25}, 18,
           white, true);
  centered("Ringing...", {r.x, r.bottom() - 104, r.w, 20}, 12, color(0x38bdf8));
  const Rect end{r.x + (r.w - 56) / 2, r.bottom() - 76, 56, 56};
  box(end, color(0xff2056), 28);
  out_->save();
  out_->translate(end.x + 28, end.y + 28);
  out_->rotate(135);
  glyph("Phone", -12, -12, 24, white);
  out_->restore();
  action(end, "End voice call", [this] { chat_.popup = Popup::None; });
}

bool View::input(const gUIkits::Event &e) {
  using gUIkits::EventType;
  using gUIkits::KeyCode;
  const bool settings = chat_.popup == Popup::Settings;
  if (e.type == EventType::KeyDown) {
    if (e.key == KeyCode::Escape) {
      if (settings)
        close_settings();
      else if (chat_.popup != Popup::None)
        chat_.popup = Popup::None;
      else if (!chat_.selected.empty())
        chat_.selected.clear();
      else if (compact_)
        return_to_chats();
      return true;
    }
    if (e.key == KeyCode::Tab && !actions_.empty()) {
      const int n = static_cast<int>(actions_.size());
      const bool back = (e.mods & static_cast<int>(gUIkits::KeyMod::Shift)) != 0;
      if (settings) {
        focus_index_ = focus_index_ < 0 ? (back ? n - 1 : 0)
                                        : (focus_index_ + (back ? n - 1 : 1)) % n;
        reveal_settings_action();
        return true;
      }
      if ((back && focus_index_ <= 0) || (!back && focus_index_ >= n - 1)) {
        focus_index_ = -1;
        return false;
      }
      focus_index_ = back ? focus_index_ - 1 : focus_index_ + 1;
      return true;
    }
    if ((e.key == KeyCode::Enter || e.key == KeyCode::Space) && focus_index_ >= 0 &&
        focus_index_ < static_cast<int>(actions_.size())) {
      auto apply = actions_[focus_index_].apply;
      apply();
      return true;
    }
    if (e.key == KeyCode::PageUp || e.key == KeyCode::PageDown) {
      if (settings) {
        const float step = e.key == KeyCode::PageUp ? -settings_body_.h : settings_body_.h;
        settings_scroll_ = std::clamp(settings_scroll_ + step, 0.0f, settings_max_);
        return true;
      }
      chat_.scroll_from_bottom = std::clamp(
          chat_.scroll_from_bottom + (e.key == KeyCode::PageUp ? timeline_.h : -timeline_.h), 0.0f,
          max_scroll_);
      return true;
    }
    return false;
  }
  if (e.type == EventType::FocusOut) {
    focus_index_ = -1;
    dragging_ = false;
    return false;
  }
  if (e.type == EventType::MouseLeave) {
    mouse_x_ = mouse_y_ = -1;
    hovered_message_.clear();
    return true;
  }
  if (e.type == EventType::MouseMove || e.type == EventType::TouchMove) {
    mouse_x_ = e.x;
    mouse_y_ = e.y;
    if (dragging_ && (touch_dragged_ || std::abs(e.y - drag_y_) > 3)) {
      touch_dragged_ = true;
      if (settings) {
        settings_scroll_ = std::clamp(settings_scroll_ - e.y + drag_y_, 0.0f, settings_max_);
      } else if (timeline_.contains(drag_x_, drag_y_)) {
        chat_.scroll_from_bottom =
            std::clamp(chat_.scroll_from_bottom + e.y - drag_y_, 0.0f, max_scroll_);
      } else if (list_.contains(drag_x_, drag_y_)) {
        chat_.list_scroll = std::clamp(chat_.list_scroll - e.y + drag_y_, 0.0f, list_max_);
      } else if (emoji_list_.contains(drag_x_, drag_y_)) {
        chat_.emoji_scroll = std::clamp(chat_.emoji_scroll - e.y + drag_y_, 0.0f, emoji_max_);
      }
      drag_y_ = e.y;
    }
    hovered_message_.clear();
    for (const auto &[r, id] : message_regions_) {
      if (r.contains(e.x, e.y)) {
        hovered_message_ = id;
        break;
      }
    }
    return true;
  }
  if (e.type == EventType::MouseWheel) {
    const float steps = e.delta_y * 48;
    if (settings) {
      if (settings_body_.contains(e.x, e.y))
        settings_scroll_ = std::clamp(settings_scroll_ - steps, 0.0f, settings_max_);
    } else if (emoji_list_.contains(e.x, e.y)) {
      chat_.emoji_scroll = std::clamp(chat_.emoji_scroll - steps, 0.0f, emoji_max_);
    } else if (list_.contains(e.x, e.y)) {
      chat_.list_scroll = std::clamp(chat_.list_scroll - steps, 0.0f, list_max_);
    } else if (timeline_.contains(e.x, e.y)) {
      chat_.scroll_from_bottom = std::clamp(chat_.scroll_from_bottom + steps, 0.0f, max_scroll_);
    }
    return true;
  }
  if (e.type == EventType::TouchStart ||
      (e.type == EventType::MouseDown && e.button == gUIkits::MouseButton::Left)) {
    pressed_ = true;
    touch_dragged_ = false;
    if (settings ? (settings_max_ > 0 && settings_body_.contains(e.x, e.y))
                 : ((compact_ || e.type == EventType::TouchStart) &&
                    chat_.popup != Popup::Call && chat_.popup != Popup::Poll &&
                    (list_.contains(e.x, e.y) || timeline_.contains(e.x, e.y) ||
                     emoji_list_.contains(e.x, e.y)))) {
      drag_x_ = e.x;
      drag_y_ = e.y;
      dragging_ = true;
      touch_dragged_ = false;
    }
    return false;
  }
  if (e.type != EventType::MouseUp && e.type != EventType::TouchEnd)
    return false;
  dragging_ = false;
  if (!pressed_ || (e.type == EventType::MouseUp && e.button != gUIkits::MouseButton::Left))
    return false;
  pressed_ = false;
  if (touch_dragged_) {
    touch_dragged_ = false;
    return true;
  }
  focus_index_ = -1;
  for (auto it = actions_.rbegin(); it != actions_.rend(); ++it) {
    if (!it->area.contains(e.x, e.y))
      continue;
    if (settings && &*it != &actions_.front() && !settings_body_.contains(e.x, e.y))
      continue;
    auto apply = it->apply;
    apply();
    return true;
  }
  if (!settings && chat_.popup != Popup::Call && chat_.popup != Popup::Poll)
    chat_.popup = Popup::None;
  chat_.selected.clear();
  return true;
}

} // namespace telemoji
