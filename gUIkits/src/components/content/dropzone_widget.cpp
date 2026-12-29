#include <gUIkits/components/dropzone_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/core/element.h>
#include "components/common/part_style.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unicode.h>

namespace gUIkits {
namespace {
std::string lower(std::string s) {
  for (char &c : s)
    if (c >= 'A' && c <= 'Z')
      c += 'a' - 'A';
  return s;
}
std::string size_label(std::int64_t size) {
  if (size < 1000)
    return std::to_string(size) + " B";
  if (size < 1000000)
    return std::to_string(size / 1000) + " KB";
  const auto fraction = size / 100000 % 10;
  return std::to_string(size / 1000000) + (fraction ? "." + std::to_string(fraction) : "") + " MB";
}
float remove_width(const Element& host, const Element* button) {
  return std::min(detail::part_width(button, 48), std::max(0.f, host.width() - 62));
}
} // namespace

DropzoneWidget::DropzoneWidget(std::string accept, std::int64_t max_bytes, std::string label,
                               std::string locale)
    : label_(std::move(label)), limit_(max_bytes), zh_(locale == "zh" || locale == "zh-CN") {
  if (limit_ <= 0 || (!zh_ && locale != "en"))
    throw std::invalid_argument("dropzone needs a positive size limit and locale en, zh or zh-CN");
  if (label_.empty())
    label_ = zh_ ? "选择文件" : "Choose a file";
  if (!accept.empty()) {
    for (size_t pos = 0;;) {
      const auto end = accept.find(',', pos);
      auto ext = lower(accept.substr(pos, end - pos));
      ext.erase(0, ext.find_first_not_of(" "));
      ext.erase(ext.find_last_not_of(" ") + 1);
      if (ext.size() < 2 || ext[0] != '.' ||
          ext.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789", 1) != std::string::npos)
        throw std::invalid_argument("dropzone accepts comma-separated extensions like .jpg,.png");
      extensions_.push_back(ext);
      if (!hint_.empty())
        hint_ += " / ";
      hint_ += ext.substr(1);
      if (end == std::string::npos)
        break;
      pos = end + 1;
    }
    hint_ += "   ·   ";
  }
  hint_ += (zh_ ? "最大 " : "Max ") + size_label(limit_);
}

void DropzoneWidget::build_semantic_tree() {
  for (const char* name : {"icon", "hint", "error", "remove"})
    detail::virtual_part(create_part("dropzone-part", name));
}

void DropzoneWidget::sync_host_semantics() {
  set_host_attribute("role", "button");
  set_host_attribute("aria-label", filename_.empty() ? label_ : filename_);
  set_host_attribute("aria-live", "polite");
  set_host_boolean_attribute("aria-invalid", error_ != Error::None);
  set_host_attribute("data-state", over_                   ? "dragging"
                                   : error_ != Error::None ? "error"
                                   : filename_.empty()     ? "empty"
                                                           : "ready");
  set_host_attribute("data-error", error_ == Error::Name   ? "name"
                                   : error_ == Error::Type ? "type"
                                   : error_ == Error::Size ? "size"
                                                           : "");
}

void DropzoneWidget::changed() {
  sync_host_semantics();
  if (auto *el = host_element())
    el->mark_paint_dirty();
}

void DropzoneWidget::set_drag_over(bool over) {
  if (over_ == over)
    return;
  over_ = over;
  changed();
}

bool DropzoneWidget::offer(std::string name, std::int64_t bytes) {
  over_ = false;
  const auto path = name.find_last_of("/\\");
  if (path != std::string::npos)
    name.erase(0, path + 1);
  std::vector<size_t> ends{0};
  if (name.size() <= 1024) {
    while (ends.back() < name.size()) {
      const auto offset = ends.back();
      const auto text = vstr_from_buf(name.data() + offset, name.size() - offset);
      size_t consumed = 0;
      vstr cluster{};
      if (unicode_grapheme_next(text, &consumed, &cluster) != SALTS_UNICODE_OK || !consumed)
        break;
      ends.push_back(offset + consumed);
    }
  }
  const auto dot = name.rfind('.');
  const auto ext = dot == std::string::npos ? "" : lower(name.substr(dot));
  if (name.empty() || name == "." || name == ".." || ends.back() != name.size() ||
      std::any_of(name.begin(), name.end(), [](unsigned char c) { return c < 32 || c == 127; }))
    error_ = Error::Name;
  else if (!extensions_.empty() && (dot == 0 || std::find(extensions_.begin(), extensions_.end(),
                                                          ext) == extensions_.end()))
    error_ = Error::Type;
  else if (bytes <= 0 || bytes > limit_)
    error_ = Error::Size;
  else {
    error_ = Error::None;
    filename_ = std::move(name);
    boundaries_ = std::move(ends);
    bytes_ = bytes;
  }
  changed();
  if (error_ != Error::None)
    return false;
  emit_host_change(filename_);
  return true;
}

void DropzoneWidget::clear() {
  bool had_file = !filename_.empty();
  error_ = Error::None;
  over_ = false;
  filename_.clear();
  boundaries_.clear();
  bytes_ = 0;
  changed();
  if (had_file)
    emit_host_change("");
}

std::optional<UiActivatedItem> DropzoneWidget::activated_item(const Element &,
                                                              const Event &e) const {
  if (e.type != EventType::Change || filename_.empty())
    return std::nullopt;
  return UiActivatedItem{filename_, "bytes", double(bytes_)};
}

void DropzoneWidget::open() {
  emit_host_submit();
  if (browse_)
    browse_();
}

bool DropzoneWidget::handle_event(const Event &e, Element &el) {
  if (e.type == EventType::FocusOut) {
    pressed_ = false;
    return false;
  }
  if (el.has_state("disabled") || !el.is_effectively_visible())
    return false;
  if (e.type == EventType::FileDrop) {
    offer(e.text, e.file_bytes);
    return true;
  }
  if (e.type == EventType::KeyDown) {
    if (e.key == KeyCode::Enter || e.key == KeyCode::KeypadEnter || e.key == KeyCode::Space) {
      if (!e.repeat)
        open();
      return true;
    }
    if (e.key == KeyCode::Delete || e.key == KeyCode::Backspace) {
      clear();
      return true;
    }
  }
  if (e.button != MouseButton::Left)
    return false;
  auto p = detail::css_render_to_local(&el, graphics::Vec2(e.x, e.y));
  if (e.type == EventType::MouseDown) {
    pressed_ = true;
    x_ = p.x;
    y_ = p.y;
    return true;
  }
  if (!pressed_)
    return false;
  if (e.type == EventType::MouseMove && (std::abs(x_ - p.x) > 8 || std::abs(y_ - p.y) > 8)) {
    pressed_ = false;
    return true;
  }
  if (e.type != EventType::MouseUp)
    return false;
  pressed_ = false;
  if (p.x >= 0 && p.x < el.width() && p.y >= 0 && p.y < el.height() && std::abs(x_ - p.x) <= 8 &&
      std::abs(y_ - p.y) <= 8) {
    const float remove = el.width() - remove_width(el, part("remove"));
    if (!filename_.empty() && p.x >= remove && x_ >= remove)
      clear();
    else if (filename_.empty() || (p.x < remove && x_ < remove))
      open();
  }
  return true;
}

void DropzoneWidget::emit_render_commands(const Element &el, RenderCommandList &out) {
  if (el.width() < 95 || el.height() < 42)
    return;
  const auto &s = el.computed_style();
  const bool ready = !filename_.empty(), invalid = error_ != Error::None;
  const float w = el.width(), h = el.height(), y = h / 2;
  const auto* icon = part("icon");
  const auto accent = detail::part_ink(icon, {.08f, .4f, .95f, 1});
  const auto muted = detail::part_ink(part("hint"), {.38f, .43f, .51f, 1});
  const auto status = invalid ? detail::part_ink(part("error"), {.76f, .15f, .12f, 1}) : accent;
  const auto bg = detail::part_fill(&el, {.95f, .97f, 1, 1});
  const auto stroke = Paint::solid(status);
  const bool outlined = over_ || invalid || el.has_state("focus-visible");
  const float line = detail::part_stroke(&el, outlined ? 1.6f : 0.f);
  const auto border = line > 0 ? Paint::solid(detail::part_border(&el, status)) : Paint::none();
  out.draw_rect(1, 1, w - 2, h - 2, detail::part_radius(&el, 17), Paint::solid(bg), border, line);
  out.draw_circle(32, y, 18, Paint::solid(detail::part_fill(icon, Color::White)), Paint::none(), 0);
  if (ready && !invalid) {
    out.draw_line(25, y, 30, y + 5, stroke, 2);
    out.draw_line(30, y + 5, 39, y - 5, stroke, 2);
  } else {
    out.draw_line(32, y - 8, 32, y + 4, stroke, 2);
    out.draw_line(26, y - 2, 32, y - 8, stroke, 2);
    out.draw_line(38, y - 2, 32, y - 8, stroke, 2);
    out.draw_line(24, y + 8, 40, y + 8, stroke, 2);
  }
  std::string caption =
      ready ? size_label(bytes_) + (zh_ ? "   ·   点击替换" : "   ·   Replace") : hint_;
  if (error_ == Error::Name)
    caption = zh_ ? "文件名无效" : "Invalid file name";
  if (error_ == Error::Size)
    caption = (zh_ ? "大小无效，最大 " : "Invalid size, max ") + size_label(limit_);
  if (error_ == Error::Type)
    caption = (zh_ ? "请选择 " : "Choose ") + hint_.substr(0, hint_.find("   ·"));
  const auto title = over_ ? (zh_ ? "松开以添加" : "Drop file here") : ready ? filename_ : label_;
  const auto* remove = part("remove");
  const float trailing = ready ? remove_width(el, remove) : 12;
  const float width = std::max(0.f, w - 62 - trailing);
  const float font = std::min(s.font_size, h * .31f);
  out.save();
  out.clip_rect(62, 0, width, h);
  std::string shown = title;
  if (ready && !over_ && el.owner_box_) {
    float measured = 0;
    const auto pos = title.rfind('.');
    const auto suffix = pos == std::string::npos || title.size() - pos > 9 ? "" : title.substr(pos);
    if (el.owner_box_->measure_text_width(title, s.font_family, font, true, measured) &&
        measured > width) {
      // Keep the extension and never split a combined character or emoji.
      size_t lo = 0, hi = boundaries_.size();
      while (lo + 1 < hi) {
        const size_t mid = (lo + hi) / 2;
        const auto candidate = title.substr(0, boundaries_[mid]) + "…" + suffix;
        if (boundaries_[mid] <= title.size() - suffix.size() &&
            el.owner_box_->measure_text_width(candidate, s.font_family, font, true, measured) &&
            measured <= width)
          lo = mid;
        else
          hi = mid;
      }
      shown = title.substr(0, boundaries_[lo]) + "…" + suffix;
    }
  }
  out.draw_text(shown, 62, y - font - 3, s.font_family, font, true, ready ? s.text_color : status);
  out.draw_text(caption, 62, y + 4, s.font_family, font * .81f, false, invalid ? status : muted);
  out.restore();
  if (ready && trailing > 0) {
    const float cx = w - trailing / 2;
    const float radius = std::min(11.f, trailing / 2);
    const float arm = std::min(4.f, radius / 2);
    out.draw_circle(cx, y, radius, Paint::solid(detail::part_fill(remove, muted)), Paint::none(), 0);
    const auto ink = Paint::solid(detail::part_ink(remove, Color::White));
    for (int sign : {-1, 1})
      out.draw_line(cx - arm, y + arm * sign, cx + arm, y - arm * sign, ink, 1.7f);
  }
}
} // namespace gUIkits
