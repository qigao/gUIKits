#include "components/common/part_style.h"
#include <gUIkits/core/presentation.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <gUIkits/core/box.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/core/element.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_input_common.h>
#include <gUIkits/components/mobile_widgets.h>
#include <stdexcept>

namespace gUIkits {
namespace {
bool reduced(const Element &el) {
  return el.owner_box_ && el.owner_box_->media_environment().prefers_reduced_motion;
}
float now(const Element &el) { return el.owner_box_ ? el.owner_box_->time() : 0; }
void wake(const Element &el) {
  if (el.owner_box_)
    el.owner_box_->request_animation_frame();
}
auto local(const Event &event, Element &el) {
  return detail::css_render_to_local(&el, graphics::Vec2(event.x, event.y));
}
bool digit(char c) { return '0' <= c && c <= '9'; }
} // namespace

CarouselWidget::CarouselWidget(std::vector<std::string> images, float aspect, int index)
    : images_(std::move(images)), aspect_(aspect), index_(index), page_(std::to_string(index)) {
  if (images_.empty() ||
      std::any_of(images_.begin(), images_.end(), [](const auto &path) { return path.empty(); }))
    throw std::invalid_argument("carousel requires nonempty image sources");
  if (!std::isfinite(aspect_) || aspect_ <= 0 || index < 0 || index >= int(images_.size()))
    throw std::invalid_argument("carousel requires a positive aspect and valid initial index");
}
void CarouselWidget::set_text_value(const std::string &value) {
  int page = 0;
  auto parsed = std::from_chars(value.data(), value.data() + value.size(), page);
  if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || page < 0 ||
      page >= int(images_.size()))
    throw std::invalid_argument("carousel value must be a valid page index");
  if (page == index_)
    return;
  index_ = page;
  page_ = std::to_string(index_);
  offset_ = {};
  pressed_ = false;
  sync_host_semantics();
  if (auto *el = host_element())
    el->mark_paint_dirty();
}
void CarouselWidget::build_semantic_tree() {
  detail::virtual_part(create_part("carousel-indicators", "indicators"));
  for (auto name : {"dot", "current"})
    detail::virtual_part(create_part("carousel-part", name));
}
void CarouselWidget::sync_host_semantics() {
  set_host_attribute("role", "region");
  set_host_attribute("aria-roledescription", "carousel");
  set_host_attribute("data-index", std::to_string(index_));
  set_host_attribute("data-count", std::to_string(images_.size()));
}
void CarouselWidget::select(int index) {
  pressed_ = false;
  index = std::clamp(index, 0, int(images_.size()) - 1);
  int delta = index - index_;
  index_ = index;
  offset_.position = std::clamp(offset_.position + delta, -1., 1.);
  if (auto *el = host_element()) {
    spring_ = motion::spring_config(el->computed_style());
    if (reduced(*el) || std::abs(delta) > 1)
      offset_ = {};
    el->mark_paint_dirty();
    if (needs_frame_update(*el))
      wake(*el);
  } else
    offset_ = {};
  if (delta) {
    page_ = std::to_string(index_);
    sync_host_semantics();
    emit_host_change(page_);
  }
}
bool CarouselWidget::handle_event(const Event &e, Element &el) {
  if (images_.size() < 2 || el.width() <= 0)
    return false;
  if (e.type == EventType::KeyDown) {
    switch (e.key) {
    case KeyCode::Left:
      select(index_ - 1);
      break;
    case KeyCode::Right:
      select(index_ + 1);
      break;
    case KeyCode::Home:
      select(0);
      break;
    case KeyCode::End:
      select(int(images_.size()) - 1);
      break;
    default:
      return false;
    }
    return true;
  }
  if (e.type == EventType::MouseDown && e.button == MouseButton::Left) {
    auto p = local(e, el);
    start_x_ = p.x;
    start_y_ = p.y;
    start_offset_ = float(offset_.position);
    speed_.reset(p.x, now(el));
    pressed_ = true;
    return true;
  }
  if (!pressed_)
    return false;
  if (e.type == EventType::FocusOut) {
    select(index_);
    return false;
  }
  if (e.type != EventType::MouseMove && e.type != EventType::MouseUp)
    return false;
  if (e.type == EventType::MouseUp && e.button != MouseButton::Left)
    return false;
  const auto p = local(e, el);
  float dx = p.x - start_x_, dy = p.y - start_y_;
  float pages = std::clamp(start_offset_ + dx / el.width(), -1.f, 1.f);
  if ((index_ == 0 && pages > 0) || (index_ + 1 == int(images_.size()) && pages < 0))
    pages *= .16f;
  offset_ = {pages, 0};
  el.mark_paint_dirty();
  if (e.type == EventType::MouseMove)
    speed_.move(p.x, now(el));
  else {
    int step = 0;
    if (std::hypot(dx, dy) < 6)
      step = p.x < el.width() / 2 ? -1 : 1;
    else if (std::abs(dx) > std::abs(dy)) {
      float projected = dx + .1f * std::clamp(speed_.release(now(el)), -2200.f, 2200.f);
      if (std::abs(projected) > el.width() * .2f)
        step = projected < 0 ? 1 : -1;
    }
    select(index_ + step);
  }
  return true;
}
bool CarouselWidget::needs_frame_update(const Element &) const {
  return !pressed_ && (offset_.position != 0 || offset_.velocity != 0);
}
void CarouselWidget::update(float ms, Element &el) {
  offset_.advance(ms / 1000., 0, spring_.frequency, spring_.damping);
  if (reduced(el) || (std::abs(offset_.position) < .0003 && std::abs(offset_.velocity) < .008))
    offset_ = {};
  else
    wake(el);
  el.mark_paint_dirty();
}
void CarouselWidget::emit_render_commands(const Element &el, RenderCommandList &out) {
  const auto layout = el.layout_transform();
  const bool resize = out.capabilities().scaling && (layout.scale_x != 1 || layout.scale_y != 1);
  const float w = el.width() * (resize ? layout.scale_x : 1);
  const float h = el.height() * (resize ? layout.scale_y : 1);
  if (w <= 0 || h <= 0)
    return;
  const float iw = std::max(w, h * aspect_), ih = iw / aspect_;
  out.save();
  // Recompute cover cropping in the presented bounds. A portrait photo
  // opening from a landscape card must keep its original aspect ratio.
  if (resize)
    out.scale(1 / layout.scale_x, 1 / layout.scale_y);
  const float r = el.computed_style().border_radius[0];
  if (r > 0 && out.capabilities().rounded_clip)
    out.clip_rounded_rect(0, 0, w, h, r);
  else
    out.clip_rect(0, 0, w, h);
  for (int d = -1; d <= 1; d++) {
    int i = index_ + d;
    float x = w * (d + float(offset_.position));
    if (i < 0 || i >= int(images_.size()) || x <= -w || x >= w)
      continue;
    out.save();
    out.clip_rect(x, 0, w, h);
    out.draw_image(images_[i], x + (w - iw) / 2, (h - ih) / 2, iw, ih);
    out.restore();
  }
  const int count = std::min(int(images_.size()), 7);
  const auto *bar = part("indicators");
  const auto *dot = part("dot");
  const auto *current = part("current");
  const float height = detail::part_height(bar, 20);
  const float gap = bar ? std::max(0.f, bar->computed_style().gap) : 6.f;
  const float normal = detail::part_width(dot, 5);
  const float active = detail::part_width(current, 14);
  const float width = (count - 1) * (normal + gap) + active + 20;
  if (count > 1 && height > 0 && h >= height + 4 && w >= width) {
    const float inset = height / 2 + 2;
    const float top = bar ? bar->computed_style().top : NAN;
    const float y = std::clamp(std::isfinite(top) ? top + height / 2 : h * .9f, inset, h - inset);
    float x = (w - width) / 2;
    out.draw_rect(x, y - height / 2, width, height, detail::part_radius(bar, height / 2),
                  Paint::solid(detail::part_fill(bar, {0, 0, 0, .32f})), Paint::none(), 0);
    x += 10;
    int first = std::clamp(index_ - 3, 0, int(images_.size()) - count);
    for (int i = first; i < first + count; i++) {
      const auto *marker = i == index_ ? current : dot;
      const float mw = i == index_ ? active : normal;
      const float mh = std::min(height, detail::part_height(marker, 5));
      const auto fill = detail::part_fill(marker, {1, 1, 1, i == index_ ? 1.f : .57f});
      out.draw_rect(x, y - mh / 2, mw, mh, detail::part_radius(marker, mh / 2),
                    Paint::solid(fill), Paint::none(), 0);
      x += mw + gap;
    }
  }
  out.restore();
}

BottomSheetWidget::BottomSheetWidget(std::string points, int index) {
  const char *p = points.c_str();
  float last = 0;
  for (int i = 0; i < 3; i++) {
    char *end = nullptr;
    float value = std::strtof(p, &end);
    if (!std::isfinite(value) || value <= last || value > 100 || *end != '%' ||
        end[1] != (i == 2 ? '\0' : ','))
      throw std::invalid_argument(
          "bottom-sheet requires three increasing percentages in (0%,100%]");
    points_[i] = value / 100;
    last = value;
    if (i < 2)
      p = end + 2;
  }
  if (index < 0 || index > 2)
    throw std::invalid_argument("bottom-sheet index must be 0, 1 or 2");
  sheet_.snap(index);
}
void BottomSheetWidget::build_semantic_tree() {
  detail::virtual_part(create_part("sheet-handle", "handle"));
}
std::optional<float> BottomSheetWidget::preferred_auto_height(const Element &el) const {
  if (!el.owner_box_) return std::nullopt;
  const float viewport = el.owner_box_->viewport_height();
  return viewport == viewport_ && height_ >= 0 ? height_ : points_[index()] * viewport;
}
void BottomSheetWidget::sync_host_semantics() {
  if (height_ < 0)
    set_host_attribute("data-nearest-index", std::to_string(index()));
  set_host_attribute("role", "group");
  set_host_attribute("data-index", std::to_string(index()));
}
void BottomSheetWidget::publish_height(Element &el) {
  if (height_ == sheet_.height())
    return;
  height_ = sheet_.height();
  // Let styles reveal content as space opens, independently of the stop
  // committed on release. Only crossing a midpoint changes this attribute.
  const float midpoint = points_[1] * viewport_;
  const int nearest = height_ < (points_[0] * viewport_ + midpoint) * .5f ? 0
                    : height_ > (points_[2] * viewport_ + midpoint) * .5f ? 2 : 1;
  set_host_attribute("data-nearest-index", std::to_string(nearest));
  el.mark_layout_dirty();
}
void BottomSheetWidget::resize(Element &el) {
  if (!el.owner_box_ || viewport_ == el.owner_box_->viewport_height())
    return;
  viewport_ = el.owner_box_->viewport_height();
  pressed_ = moving_ = false;
  sheet_.resize(points_[0] * viewport_, points_[1] * viewport_, points_[2] * viewport_, 0);
  publish_height(el);
}
void BottomSheetWidget::commit(int previous) {
  pressed_ = false;
  moving_ = true;
  if (auto *el = host_element()) {
    spring_ = motion::spring_config(el->computed_style());
    if (reduced(*el))
      update(0, *el);
    else
      wake(*el);
  }
  if (index() != previous) {
    sync_host_semantics();
    emit_host_change(std::to_string(index()));
  }
}
void BottomSheetWidget::snap(int i) {
  int previous = index();
  sheet_.snap(i);
  commit(previous);
}
bool BottomSheetWidget::handle_event(const Event &e, Element &el) {
  if (e.type == EventType::KeyDown) {
    switch (e.key) {
    case KeyCode::Up:
      snap(index() + 1);
      break;
    case KeyCode::Down:
      snap(index() - 1);
      break;
    case KeyCode::Home:
      snap(0);
      break;
    case KeyCode::End:
      snap(2);
      break;
    default:
      return false;
    }
    return true;
  }
  if (e.type == EventType::MouseDown && e.button == MouseButton::Left && local(e, el).y < 36) {
    // An interactive child may share the header with the drag handle.
    for (auto *source = e.target; source && source != &el; source = source->parent_elem())
      if (source->widget || source->focusable)
        return false;
    resize(el);
    start_y_ = e.y;
    sheet_.begin(e.y, now(el), true);
    pressed_ = true;
    dragged_ = false;
    moving_ = false;
    return true;
  }
  if (!pressed_)
    return false;
  if (e.type == EventType::MouseMove) {
    dragged_ |= std::abs(e.y - start_y_) >= 5;
    sheet_.move(e.y, now(el));
    publish_height(el);
    return true;
  }
  if ((e.type == EventType::MouseUp && e.button == MouseButton::Left) ||
      e.type == EventType::FocusOut) {
    int previous = index();
    if (e.type == EventType::MouseUp && !dragged_ && std::abs(e.y - start_y_) < 5)
      sheet_.snap(index() == 2 ? 1 : index() + 1);
    else {
      if (e.type == EventType::MouseUp)
        sheet_.move(e.y, now(el));
      sheet_.end(now(el), e.type == EventType::FocusOut, true);
    }
    commit(previous);
    return e.type == EventType::MouseUp;
  }
  return false;
}
bool BottomSheetWidget::needs_frame_update(const Element &el) const {
  return moving_ || (el.owner_box_ && viewport_ != el.owner_box_->viewport_height());
}
void BottomSheetWidget::update(float ms, Element &el) {
  resize(el);
  if (moving_) {
    moving_ = sheet_.advance(ms, reduced(el), spring_.frequency, spring_.damping) && !reduced(el);
    publish_height(el);
    if (moving_)
      wake(el);
  }
}
void BottomSheetWidget::emit_render_commands(const Element &el, RenderCommandList &out) {
  const auto *handle = part("handle");
  const float width = std::min(el.width(), detail::part_width(handle, std::min(38.f, el.width() * .4f)));
  const float height = detail::part_height(handle, 5);
  if (width <= 0 || height <= 0) return;
  out.draw_rect((el.width() - width) / 2, 12, width, height, detail::part_radius(handle, height / 2),
                Paint::solid(detail::part_fill(handle, {.55f, .57f, .61f, .53f})), Paint::none(), 0);
}

NumberFlowWidget::NumberFlowWidget(float duration_ms) : duration_(duration_ms) {
  if (!std::isfinite(duration_) || duration_ < 0)
    throw std::invalid_argument("number-flow duration must be nonnegative");
}
void NumberFlowWidget::sample(const Element &el) {
  if (to_ == el.text())
    return;
  from_ = to_;
  to_ = el.text();
  age_ = 0;
  auto numeric = [](const std::string &text) {
    return !text.empty() && std::all_of(text.begin(), text.end(), [](char c) {
      return digit(c) || c == ',' || c == '.' || c == '-' || c == '+';
    });
  };
  if (duration_ == 0 || reduced(el) || !numeric(to_) || !numeric(from_))
    from_.clear();
  if (!from_.empty()) {
    auto magnitude = [](const std::string &s) {
      auto copy = s;
      copy.erase(std::remove(copy.begin(), copy.end(), ','), copy.end());
      return std::strtod(copy.c_str(), nullptr);
    };
    direction_ = magnitude(to_) < magnitude(from_) ? -1 : 1;
    wake(el);
  }
}
bool NumberFlowWidget::needs_frame_update(const Element &el) const {
  return !from_.empty() || to_ != el.text();
}
void NumberFlowWidget::update(float ms, Element &el) {
  sample(el);
  if (from_.empty())
    return;
  age_ += ms;
  if (age_ >= duration_ || reduced(el))
    from_.clear();
  else
    wake(el);
  el.mark_paint_dirty();
}
void NumberFlowWidget::emit_render_commands(const Element &el, RenderCommandList &out) {
  sample(el);
  if (to_.empty())
    return;
  const auto &style = el.computed_style();
  const auto &family = style.font_family;
  const float size = style.font_size, y = (el.height() - size) / 2;
  const bool bold = style.font_weight >= FontWeight::SemiBold;
  out.save();
  out.clip_rect(0, 0, el.width(), el.height());
  auto draw = [&](const std::string &text, float x, float top) {
    out.draw_text(text, x, top, family, size, bold, style.text_color);
  };
  if (from_.empty())
    draw(to_, 0, y);
  else {
    float t = 1 - age_ / duration_;
    float shift = direction_ * el.height();
    float x = 0;
    for (int i = 0; i < int(to_.size()); i++) {
      int j = i + int(from_.size()) - int(to_.size());
      std::string next(1, to_[i]);
      if (digit(to_[i]) && j >= 0 && digit(from_[j]) && from_[j] != to_[i]) {
        draw(std::string(1, from_[j]), x, y - shift * (1 - t * t * t));
        draw(next, x, y + shift * t * t * t);
      } else
        draw(next, x, y);
      float width = 0;
      if (!el.owner_box_ || !el.owner_box_->measure_text_width(next, family, size, bold, width))
        width = size * .6f;
      x += width;
    }
  }
  out.restore();
}

namespace {
std::string digits_only(const std::string &value, size_t count) {
  std::string digits;
  for (char c : value) {
    if (digits.size() == count)
      break;
    if (digit(c))
      digits += c;
  }
  return digits;
}

struct Slots {
  float gap, width;
  Slots(const Element &el, int length) {
    const float cell = el.width() / length;
    gap = std::clamp(el.computed_style().gap, 0.f, cell * .35f);
    width = (el.width() - (length - 1) * gap) / length;
  }
  float left(int i) const { return i * (width + gap); }
};

float text_width(const Element &el, const std::string &text, float size, bool bold) {
  float width = 0;
  if (el.owner_box_ &&
      el.owner_box_->measure_text_width(text, el.computed_style().font_family, size, bold, width))
    return width;
  return size * .6f * text.size();
}
} // namespace

InputOtpWidget::InputOtpWidget(int length) : length_(length) {
  if (length < 1 || length > 12)
    throw std::invalid_argument("input-otp length must be between 1 and 12");
}
void InputOtpWidget::build_semantic_tree() {
  for (auto name : {"cell", "focus", "selection", "caret"})
    detail::virtual_part(create_part("otp-part", name));
  set_host_attribute("inputmode", "numeric");
  set_host_attribute("autocomplete", "one-time-code");
  set_host_attribute("maxlength", std::to_string(length_));
}
void InputOtpWidget::set_text_value(const std::string &value) {
  InputWidget::set_text_value(digits_only(value, length_));
}
bool InputOtpWidget::measure_intrinsic_size(const Element &el, float, float, float &w,
                                            float &h) const {
  w = length_ * 36.f + (length_ - 1) * std::max(0.f, el.computed_style().gap);
  h = 48;
  return true;
}
bool InputOtpWidget::handle_event(const Event &e, Element &el) {
  if (is_disabled() || el.has_state("disabled"))
    return false;
  if (e.type == EventType::MouseDown && e.button == MouseButton::Left && el.width() > 0) {
    const Slots slots(el, length_);
    auto p = local(e, el);
    const int i =
        std::clamp(int((p.x + slots.gap / 2) / (slots.width + slots.gap)), 0, int(text().size()));
    if (int(text().size()) == length_)
      select_all();
    else {
      clear_selection();
      set_cursor_pos(i);
    }
    el.mark_paint_dirty();
    return true;
  }
  const bool paste = e.type == EventType::KeyDown && e.key == KeyCode::V &&
                     (e.mods & (int(KeyMod::Control) | int(KeyMod::Super)));
  if (e.type != EventType::TextInput && !paste)
    return InputWidget::handle_event(e, el);
  if (is_readonly() || el.has_state("readonly"))
    return false;
  std::string input;
  if (paste && !text_input_common::read_clipboard_text(el, input))
    return true;
  auto digits = digits_only(paste ? input : e.text, length_);
  if (digits.empty())
    return true;
  if (int(digits.size()) == length_)
    select_all();
  size_t retained = text().size() - selected_text().size();
  if (retained >= size_t(length_))
    return true;
  digits.resize(std::min(digits.size(), length_ - retained));
  return InputWidget::handle_event(Event::text_input(std::move(digits), e.key_input_id), el);
}
void InputOtpWidget::get_caret_rect(const Element &el, float &x, float &y, float &w,
                                    float &h) const {
  if (el.width() <= 0) {
    x = y = w = h = 0;
    return;
  }
  const Slots slots(el, length_);
  const int i = std::min(int(cursor_pos()), length_ - 1);
  x = slots.left(i) + slots.width * .5f;
  if (i < int(text().size()))
    x += cursor_pos() == text().size() ? slots.width * .3f : -slots.width * .3f;
  h = el.height() * .46f;
  y = (el.height() - h) / 2;
  w = detail::part_width(part("caret"), 1.8f);
}
void InputOtpWidget::emit_render_commands(const Element &el, RenderCommandList &out) {
  if (el.width() <= 0 || el.height() <= 0)
    return;
  const auto &style = el.computed_style();
  const Slots slots(el, length_);
  const float h = el.height();
  const float size = std::min({style.font_size, h * .74f, slots.width * .85f});
  const bool focused = el.has_state("focus") && !is_disabled();
  const auto *cell = part("cell");
  const auto *focus = part("focus");
  const auto accent = detail::part_border(focus, {.08f, .43f, .98f, 1});
  const auto bg = detail::part_fill(cell, {.95f, .96f, .98f, 1});
  const auto edge = detail::part_border(cell, {.86f, .88f, .92f, 1});
  const auto selection = detail::part_fill(part("selection"), {.88f, .93f, 1, 1});
  const float radius = std::min({slots.width / 2, h / 2, detail::part_radius(cell, 12)});
  const float outline = detail::part_stroke(focus, 2), stroke = detail::part_stroke(cell, 1);
  const int current = std::min(int(cursor_pos()), length_ - 1);
  const auto [start, end] = selection_byte_range();
  for (int i = 0; i < length_; ++i) {
    const float x = slots.left(i);
    const bool active = focused && i == current;
    const bool marked = focused && i >= start && i < end;
    out.draw_rect(x + 1, 1, std::max(0.f, slots.width - 2), std::max(0.f, h - 2), radius,
                  Paint::solid(marked ? selection : bg), Paint::solid(active ? accent : edge),
                  active ? outline : stroke);
    if (i < int(text().size())) {
      auto value = text().substr(i, 1);
      out.draw_text(value, x + (slots.width - text_width(el, value, size, true)) / 2,
                    (h - size) / 2, style.font_family, size, true, style.text_color);
    }
  }
  if (focused && start == end && !is_readonly()) {
    float x, y, w, height;
    get_caret_rect(el, x, y, w, height);
    if (w > 0)
      out.draw_rect(x - w / 2, y, w, height, 1,
                    Paint::solid(detail::part_fill(part("caret"), accent)), Paint::none(), 0);
  }
}

void SortableListWidget::build_semantic_tree() {
  for (auto name : {"row", "active", "ordinal", "grip"})
    detail::virtual_part(create_part("sortable-part", name));
}
void SortableListWidget::sync_host_semantics() {
  set_host_attribute("role", "group");
  set_host_attribute("aria-keyshortcuts", "Alt+ArrowUp Alt+ArrowDown");
}
void SortableListWidget::sample(const Element &el) {
  if (value_ == el.text())
    return;
  value_ = el.text();
  rows_.clear();
  for (size_t start = 0; start < value_.size();) {
    size_t end = value_.find('\n', start);
    auto row = value_.substr(start, end - start);
    if (!row.empty() && row.back() == '\r')
      row.pop_back();
    if (!row.empty())
      rows_.push_back(std::move(row));
    if (end == std::string::npos)
      break;
    start = end + 1;
  }
  active_ = 0;
  source_ = target_ = -1;
  moving_ = false;
  offsets_.assign(rows_.size(), {});
}
int SortableListWidget::destination(int i) const {
  if (source_ >= 0) {
    if (i > source_ && i <= target_)
      return i - 1;
    if (i < source_ && i >= target_)
      return i + 1;
  }
  return i;
}
void SortableListWidget::move(float y, Element &el) {
  const float h = el.height() / rows_.size();
  top_ = std::clamp(y - grab_, 0.f, el.height() - h);
  target_ = std::clamp(int(std::round(top_ / h)), 0, int(rows_.size()) - 1);
  moving_ = true;
  if (reduced(el))
    update(0, el);
  else
    wake(el);
  el.mark_paint_dirty();
}
void SortableListWidget::cancel(Element &el) {
  source_ = target_ = -1;
  moving_ = false;
  offsets_.assign(rows_.size(), {});
  el.mark_paint_dirty();
}
void SortableListWidget::commit(int from, int to, Element &el) {
  cancel(el);
  if (from == to)
    return;
  auto label = std::move(rows_[from]);
  rows_.erase(rows_.begin() + from);
  rows_.insert(rows_.begin() + to, std::move(label));
  active_ = to;
  value_.clear();
  for (auto &row : rows_) {
    if (!value_.empty())
      value_ += '\n';
    value_ += row;
  }
  el.set_text(value_);
  emit_host_change(value_);
}
bool SortableListWidget::handle_event(const Event &e, Element &el) {
  sample(el);
  if (rows_.size() < 2 || el.height() <= 0)
    return false;
  const int last = int(rows_.size()) - 1;
  const float height = el.height() / rows_.size();
  if (e.type == EventType::KeyDown && source_ < 0) {
    int next = active_;
    switch (e.key) {
    case KeyCode::Up:
      next = std::max(0, active_ - 1);
      break;
    case KeyCode::Down:
      next = std::min(last, active_ + 1);
      break;
    case KeyCode::Home:
      next = 0;
      break;
    case KeyCode::End:
      next = last;
      break;
    default:
      return false;
    }
    if (e.mods & int(KeyMod::Alt))
      commit(active_, next, el);
    else {
      active_ = next;
      el.mark_paint_dirty();
    }
    return true;
  }
  if (e.type == EventType::MouseDown && e.button == MouseButton::Left) {
    const float y = local(e, el).y;
    source_ = target_ = active_ = std::clamp(int(y / height), 0, last);
    top_ = source_ * height;
    grab_ = y - top_;
    el.mark_paint_dirty();
    return true;
  }
  if (source_ < 0)
    return false;
  if (e.type == EventType::FocusOut || (e.type == EventType::KeyDown && e.key == KeyCode::Escape)) {
    cancel(el);
    return e.type == EventType::KeyDown;
  }
  if (e.type == EventType::MouseMove) {
    move(local(e, el).y, el);
    return true;
  }
  if (e.type == EventType::MouseUp && e.button == MouseButton::Left) {
    move(local(e, el).y, el);
    commit(source_, target_, el);
    return true;
  }
  return false;
}
void SortableListWidget::update(float ms, Element &el) {
  sample(el);
  moving_ = false;
  for (int i = 0; i < int(rows_.size()); i++) {
    auto &spring = offsets_[i];
    const int goal = destination(i) - i;
    spring.advance(ms / 1000., goal, 32, 1);
    if (reduced(el) || std::abs(spring.position - goal) < .001)
      spring = {double(goal), 0};
    else
      moving_ = true;
  }
  el.mark_paint_dirty();
  if (moving_)
    wake(el);
}
void SortableListWidget::emit_render_commands(const Element &el, RenderCommandList &out) {
  sample(el);
  if (rows_.empty() || el.height() <= 0 || el.width() < 81)
    return;
  const auto &style = el.computed_style();
  const float w = el.width(), h = el.height() / rows_.size(),
              size = std::min(style.font_size, h * .54f);
  const auto *row = part("row");
  const auto *active = part("active");
  const auto accent = detail::part_ink(part("ordinal"), {.08f, .42f, .96f, 1});
  const auto bg = detail::part_fill(row, {.95f, .96f, .98f, 1});
  const auto lift = detail::part_fill(active, {.89f, .94f, 1, 1});
  const auto grip = Paint::solid(detail::part_ink(part("grip"), {.48f, .53f, .61f, .9f}));
  const auto border = Paint::solid(detail::part_border(active, accent));
  const float stroke = detail::part_stroke(active, 1.5f);
  const float radius = std::min(detail::part_radius(row, 14), h * .33f);
  out.save();
  out.clip_rect(0, 0, w, el.height());
  auto draw = [&](int i, float y) {
    const bool held = i == source_;
    const bool selected = held || (source_ < 0 && i == active_ && el.has_state("focus-visible"));
    const float mid = y + h / 2;
    const int position = (held ? target_ : destination(i)) + 1;
    const auto ordinal = (position < 10 ? "0" : "") + std::to_string(position);
    out.draw_rect(1, y + 3, w - 2, std::max(0.f, h - 6), radius,
                  Paint::solid(held ? lift : bg), selected ? border : Paint::none(),
                  selected ? stroke : 0.f);
    out.draw_text(ordinal, 14, mid - size * .43f, style.font_family, size * .86f, true, accent);
    out.save();
    out.clip_rect(43, y, w - 80, h);
    out.draw_text(rows_[i], 43, mid - size * .5f, style.font_family, size, false, style.text_color);
    out.restore();
    for (int line = -1; line <= 1; ++line)
      out.draw_rect(w - 31, mid + line * 4 - 1, 16, 1.8f, .9f, held ? Paint::solid(accent) : grip,
                    Paint::none(), 0);
  };
  for (int i = 0; i < int(rows_.size()); i++)
    if (i != source_)
      draw(i, h * (i + float(offsets_[i].position)));
  if (source_ >= 0)
    draw(source_, top_);
  out.restore();
}
} // namespace gUIkits
