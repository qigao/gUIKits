#include "components/common/part_style.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <gUIkits/core/box.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/core/element.h>
#include <gUIkits/components/picker_widgets.h>
#include <stdexcept>
#include <unordered_set>

namespace gUIkits {
namespace {
auto local(const Event &event, const Element &el) {
  return detail::css_render_to_local(&el, graphics::Vec2(event.x, event.y));
}
float width_of(const Element &el, const std::string &text, float size, bool bold = false) {
  float width = 0;
  if (el.owner_box_ &&
      el.owner_box_->measure_text_width(text, el.computed_style().font_family, size, bold, width))
    return width;
  return size * .6f * text.size();
}
void chevron(RenderCommandList &out, float x, float y, float sign, const Color &color) {
  auto brush = Paint::solid(color);
  out.draw_line(x - 3 * sign, y - 5, x + 2 * sign, y, brush, 2);
  out.draw_line(x + 2 * sign, y, x - 3 * sign, y + 5, brush, 2);
}
std::string folded(std::string text) {
  for (char &c : text)
    if (c >= 'A' && c <= 'Z')
      c += 'a' - 'A';
  return text;
}
struct ListLayout {
  float header, row;
  int visible;
  ListLayout(const Element &el, int count, bool thumbnails) {
    header = std::min(58.f, el.height() * .35f);
    const float height = el.height() - header;
    visible = std::max(1, std::min(count, int(height / (thumbnails ? 56 : 42))));
    row = std::min(thumbnails ? 80.f : 57.f, height / visible);
  }
};
int serial(Date d) {
  const int y = d.year - 1;
  int days = y * 365 + y / 4 - y / 100 + y / 400 + d.day;
  for (int month = 1; month < d.month; ++month)
    days += CalendarWidget::days_in_month(d.year, month);
  return days;
}
Date parse_date(const std::string &s) {
  auto invalid = []() {
    throw std::invalid_argument("date-range requires valid YYYY-MM-DD dates");
  };
  if (s.size() != 10 || s[4] != '-' || s[7] != '-')
    invalid();
  auto number = [&](int start, int count) {
    int n = 0;
    for (int i = start; i < start + count; ++i) {
      if (s[i] < '0' || s[i] > '9')
        invalid();
      n = n * 10 + s[i] - '0';
    }
    return n;
  };
  Date d{number(0, 4), number(5, 2), number(8, 2)};
  if (d.year < 1 || d.day < 1 || d.day > CalendarWidget::days_in_month(d.year, d.month))
    invalid();
  return d;
}
std::string iso(Date d) {
  char text[32];
  std::snprintf(text, sizeof(text), "%04d-%02d-%02d", d.year, d.month, d.day);
  return text;
}
Date by_month(Date d, int delta) {
  int m = d.month - 1 + delta;
  if (m < 0) {
    --d.year;
    m += 12;
  }
  if (m >= 12) {
    ++d.year;
    m -= 12;
  }
  d.month = m + 1;
  d.day = std::min(d.day, CalendarWidget::days_in_month(d.year, d.month));
  return d;
}
Date by_day(Date d, int delta) {
  d.day += delta;
  if (d.day < 1) {
    int day = d.day;
    d = by_month(d, -1);
    d.day = CalendarWidget::days_in_month(d.year, d.month) + day;
  } else if (int days = CalendarWidget::days_in_month(d.year, d.month); d.day > days) {
    d.day -= days;
    d = by_month(d, 1);
  }
  return d;
}
struct Grid {
  float width, header, week, row;
  int first;
  Grid(const Element &el, Date view) {
    width = el.width() / 7;
    header = std::min(48.f, el.height() * .17f);
    week = std::min(31.f, el.height() * .1f);
    row = (el.height() - header - week) / 6;
    first = (CalendarWidget::day_of_week(view.year, view.month, 1) + 6) % 7;
  }
};
} // namespace

CommandPaletteWidget::CommandPaletteWidget(std::vector<Command> commands, std::string placeholder,
                                           std::string empty)
    : InputWidget(placeholder), commands_(std::move(commands)), empty_(std::move(empty)) {
  std::unordered_set<std::string> ids;
  for (auto &cmd : commands_) {
    if (cmd.label.empty() || cmd.value.empty() || !ids.insert(cmd.value).second)
      throw std::invalid_argument(
          "command-palette needs labels and unique nonempty command values");
    if (!std::isfinite(cmd.aspect) || cmd.aspect <= 0)
      throw std::invalid_argument("command requires a positive image aspect");
    thumbnails_ |= !cmd.src.empty();
    cmd.keywords = folded(cmd.label + " " + cmd.keywords);
  }
  filter();
}
void CommandPaletteWidget::build_semantic_tree() {
  for (auto name : {"field", "highlight", "hint"})
    detail::virtual_part(create_part("command-part", name));
  set_host_attribute("aria-autocomplete", "list");
  set_host_attribute("aria-keyshortcuts", "ArrowUp ArrowDown Enter");
  set_host_attribute("data-result-count", std::to_string(results_.size()));
}
void CommandPaletteWidget::filter() {
  const std::string query = folded(text());
  results_.clear();
  for (int i = 0; i < int(commands_.size()); ++i) {
    if (commands_[i].keywords.find(query) != std::string::npos)
      results_.push_back(i);
  }
  active_ = first_ = 0;
  pressed_ = -1;
  set_host_attribute("data-result-count", std::to_string(results_.size()));
  if (auto *el = host_element())
    el->mark_paint_dirty();
}
void CommandPaletteWidget::set_text_value(const std::string &value) {
  if (text() == value)
    return;
  InputWidget::set_text_value(value);
  filter();
}
void CommandPaletteWidget::choose(int index) {
  if (index < 0 || index >= int(results_.size()))
    return;
  const auto id = commands_[results_[index]].value;
  emit_host_submit(id);
}
void CommandPaletteWidget::reveal(int visible) {
  if (active_ < first_)
    first_ = active_;
  if (active_ >= first_ + visible)
    first_ = active_ - visible + 1;
  first_ = std::clamp(first_, 0, std::max(0, int(results_.size()) - visible));
}
bool CommandPaletteWidget::handle_event(const Event &e, Element &el) {
  if (is_disabled() || el.has_state("disabled"))
    return false;
  const ListLayout layout(el, int(commands_.size()), thumbnails_);
  const int count = int(results_.size());
  if (e.type == EventType::KeyDown) {
    if (e.key == KeyCode::Enter || e.key == KeyCode::KeypadEnter) {
      if (!e.repeat)
        choose(active_);
      return true;
    }
    if (e.key == KeyCode::Up || e.key == KeyCode::Down) {
      if (count)
        active_ = (active_ + (e.key == KeyCode::Up ? -1 : 1) + count) % count;
      reveal(layout.visible);
      el.mark_paint_dirty();
      return true;
    }
  }
  if (e.type == EventType::FocusOut)
    pressed_ = -1;
  if (el.width() > 0 && layout.row > 0 &&
      (e.type == EventType::MouseDown || e.type == EventType::MouseMove ||
       e.type == EventType::MouseUp || e.type == EventType::MouseWheel)) {
    auto p = local(e, el);
    const int offset = int(std::floor((p.y - layout.header) / layout.row));
    const int i = offset + first_;
    const bool valid =
        offset >= 0 && offset < layout.visible && i < count && p.x >= 0 && p.x < el.width();
    if (e.type == EventType::MouseDown && e.button == MouseButton::Left) {
      if (p.y < layout.header) {
        if (!text().empty() && p.x >= el.width() - 42 && !is_readonly()) {
          select_all();
          return handle_event(Event::key_down(KeyCode::Backspace), el);
        }
        set_cursor_pos(text().size());
      } else if (valid) {
        pressed_ = active_ = i;
        initial_first_ = first_;
        press_y_ = p.y;
        scrolled_ = false;
      }
      el.mark_paint_dirty();
      return true;
    }
    if (e.type == EventType::MouseMove && pressed_ < 0 && valid) {
      if (active_ != i) {
        active_ = i;
        el.mark_paint_dirty();
      }
      return true;
    }
    if (e.type == EventType::MouseWheel || (pressed_ >= 0 && e.type == EventType::MouseMove)) {
      int next = first_;
      if (e.type == EventType::MouseWheel)
        next += e.delta_y > 0 ? -1 : 1;
      else {
        scrolled_ |= std::abs(p.y - press_y_) > 7;
        next = initial_first_ + int(std::round((press_y_ - p.y) / layout.row));
      }
      first_ = std::clamp(next, 0, std::max(0, count - layout.visible));
      active_ = std::clamp(active_, first_, first_ + layout.visible - 1);
      el.mark_paint_dirty();
      return true;
    }
    if (e.type == EventType::MouseUp && pressed_ >= 0 && e.button == MouseButton::Left) {
      const bool select = valid && !scrolled_ && i == pressed_;
      pressed_ = -1;
      if (select)
        choose(i);
      return true;
    }
  }
  const auto previous = text();
  bool handled = InputWidget::handle_event(e, el);
  if (previous != text())
    filter();
  return handled;
}
float CommandPaletteWidget::caret_advance(const Element &el) const {
  return width_of(el, text().substr(0, cursor_byte_offset()), el.computed_style().font_size);
}
void CommandPaletteWidget::get_caret_rect(const Element &el, float &x, float &y, float &w,
                                          float &h) const {
  const auto size = el.computed_style().font_size;
  x = std::min(el.width() - 40, 40 + caret_advance(el));
  h = size + 4;
  y = (ListLayout(el, int(commands_.size()), thumbnails_).header - h) / 2;
  w = 1.8f;
}
void CommandPaletteWidget::emit_render_commands(const Element &el, RenderCommandList &out) {
  if (el.width() < 90 || el.height() < 48)
    return;
  const auto &style = el.computed_style();
  const ListLayout layout(el, int(commands_.size()), thumbnails_);
  reveal(layout.visible);
  const float width = el.width(), size = style.font_size, cy = layout.header / 2;
  const auto &font = style.font_family;
  const auto accent = detail::part_ink(part("highlight"), {.06f, .4f, .94f, 1});
  const auto bg = detail::part_fill(part("highlight"), {.9f, .94f, 1, 1});
  const auto muted = detail::part_ink(part("hint"), {.36f, .42f, .52f, 1});
  const auto brush = Paint::solid(muted);
  const auto* field = part("field");
  const auto input_color = detail::part_ink(field, style.text_color);
  out.save();
  out.clip_rect(0, 0, width, el.height());
  out.draw_rect(1, 1, width - 2, layout.header - 6, detail::part_radius(part("field"), 15),
                Paint::solid(detail::part_fill(part("field"), {.95f, .96f, .98f, 1})),
                el.has_state("focus") ? Paint::solid(accent) : Paint::none(), 1.5f);
  out.draw_circle(20, cy - 4, 6, Paint::none(), brush, 1.8f);
  out.draw_line(24, cy, 30, cy + 6, brush, 1.8f);
  float cx, y, w, h;
  get_caret_rect(el, cx, y, w, h);
  out.save();
  out.clip_rect(38, 0, width - 74, layout.header);
  auto [a, b] = selection_byte_range();
  const float start = cx - caret_advance(el);
  if (a != b) {
    const float left = width_of(el, text().substr(0, a), size);
    out.draw_rect(start + left, y - 2, width_of(el, text().substr(a, b - a), size), h, 2,
                  Paint::solid(bg), Paint::none(), 0);
  }
  out.draw_text(text().empty() ? placeholder() : text(), start, cy - size * .5f - 2, font, size,
                false, text().empty() ? muted : input_color);
  if (el.has_state("focus") && a == b)
    out.draw_rect(cx, y - 2, w, h, 1, Paint::solid(accent), Paint::none(), 0);
  out.restore();
  if (!text().empty()) {
    out.draw_circle(width - 20, cy - 2, 9, brush, Paint::none(), 0);
    for (int sign : {-1, 1})
      out.draw_line(width - 23, cy - 2 + 3 * sign, width - 17, cy - 2 - 3 * sign,
                    Paint::solid({1, 1, 1, 1}), 1.6f);
  }
  if (results_.empty())
    out.draw_text(empty_, 14, layout.header + 20, font, size, false, muted);
  for (int j = 0; j < layout.visible && first_ + j < int(results_.size()); ++j) {
    int i = first_ + j;
    const auto &cmd = commands_[results_[i]];
    float top = layout.header + j * layout.row, mid = top + layout.row / 2;
    if (i == active_)
      out.draw_rect(1, top + 2, width - 2, layout.row - 4, detail::part_radius(part("highlight"), 14), Paint::solid(bg), Paint::none(), 0);
    const bool stacked = thumbnails_ && layout.row >= 50 && width >= 170;
    const auto label_color = i == active_ ? accent : style.text_color;
    const float hint_size = size * .83f;
    float left = 14;
    if (stacked && !cmd.src.empty()) {
      const float side = std::min(54.f, layout.row - 16);
      const float iw = std::max(side, side * cmd.aspect), ih = iw / cmd.aspect;
      out.save();
      out.clip_rounded_rect(11, mid - side / 2, side, side, 12, true);
      out.draw_image(cmd.src, 11 + (side - iw) / 2, mid - ih / 2, iw, ih);
      out.restore();
      left = 24 + side;
    }
    const float hint_x = width - 40 - width_of(el, cmd.hint, hint_size);
    const bool trailing = !stacked && hint_x > 60;
    out.save();
    out.clip_rect(left, top, (trailing ? hint_x - 7 : width - 32) - left, layout.row);
    const bool two_lines = stacked && !cmd.hint.empty();
    out.draw_text(cmd.label, left, mid - size / 2 - (two_lines ? 11 : 0), font, size, true,
                  label_color);
    if (two_lines)
      out.draw_text(cmd.hint, left, mid + 4, font, hint_size, false, muted);
    out.restore();
    if (trailing)
      out.draw_text(cmd.hint, hint_x, mid - hint_size / 2, font, hint_size, false, muted);
    chevron(out, width - 19, mid, 1, i == active_ ? accent : muted);
  }
  out.restore();
}

DateRangeWidget::DateRangeWidget(std::string minimum, std::string maximum, int max_nights,
                                 std::string locale)
    : min_(parse_date(minimum)), max_(parse_date(maximum)), cursor_(min_), max_nights_(max_nights),
      chinese_(locale == "zh" || locale == "zh-CN") {
  if (serial(max_) <= serial(min_) || max_nights < 0)
    throw std::invalid_argument(
        "date-range requires min-date before max-date and nonnegative max-nights");
  if (!chinese_ && locale != "en")
    throw std::invalid_argument("date-range locale must be en, zh or zh-CN");
}
void DateRangeWidget::set_interval(const std::string &arrival, const std::string &departure) {
  const auto first = parse_date(arrival), last = parse_date(departure);
  const int count = serial(last) - serial(first);
  if (serial(first) < serial(min_) || serial(last) > serial(max_) || count <= 0 ||
      (max_nights_ && count > max_nights_))
    throw std::invalid_argument("date-range interval must fit its date and night limits");
  anchor_.reset();
  cursor_ = first;
  start_ = first;
  end_ = last;
  if (auto *el = host_element()) {
    sync_host_semantics();
    el->mark_paint_dirty();
  }
}
int DateRangeWidget::nights() const { return start_ ? serial(*end_) - serial(*start_) : 0; }
std::string DateRangeWidget::interval() const {
  return start_ ? iso(*start_) + "/" + iso(*end_) : "";
}
std::optional<UiActivatedItem> DateRangeWidget::activated_item(const Element &,
                                                               const Event &event) const {
  if (event.type != EventType::Change || !start_)
    return std::nullopt;
  return UiActivatedItem{iso(*start_), iso(*end_), double(nights())};
}
void DateRangeWidget::build_semantic_tree() {
  for (auto name : {"endpoint", "range", "weekday", "disabled-day"})
    detail::virtual_part(create_part("date-part", name));
}

void DateRangeWidget::sync_host_semantics() {
  set_host_attribute("role", "grid");
  set_host_attribute("data-value", interval());
  set_host_attribute("data-cursor", iso(cursor_));
  set_host_attribute("data-picking", anchor_ ? "end" : "start");
  set_host_attribute("data-nights", std::to_string(nights()));
}
void DateRangeWidget::navigate_month(int delta) {
  Date next = by_month(cursor_, delta);
  if (serial(next) < serial(min_))
    next = min_;
  if (serial(next) > serial(max_))
    next = max_;
  cursor_ = next;
}
bool DateRangeWidget::allowed(Date d) const {
  const int n = serial(d);
  if (n < serial(min_) || n > serial(max_))
    return false;
  if (!anchor_)
    return !(d == max_);
  return !max_nights_ || n - serial(*anchor_) <= max_nights_;
}
void DateRangeWidget::pick(Date d) {
  if (!allowed(d))
    return;
  cursor_ = d;
  if (!anchor_ || serial(d) <= serial(*anchor_)) {
    anchor_ = d;
    return;
  }
  start_ = anchor_;
  end_ = d;
  anchor_.reset();
  sync_host_semantics();
  emit_host_change(interval());
}
int DateRangeWidget::hit_test(const Event &e, const Element &el) const {
  const Grid g(el, cursor_);
  const auto p = local(e, el);
  if (g.width <= 0 || g.row <= 0 || p.x < 0 || p.x >= el.width() || p.y < 0 || p.y >= el.height())
    return 0;
  if (p.y < g.header)
    return p.x < 44 ? -1 : p.x > el.width() - 44 ? -2 : 0;
  if (p.y < g.header + g.week)
    return 0;
  const int row = int((p.y - g.header - g.week) / g.row);
  const int col = int(p.x / g.width);
  const int day = row * 7 + col - g.first + 1;
  return day >= 1 && day <= CalendarWidget::days_in_month(cursor_.year, cursor_.month) ? day : 0;
}
bool DateRangeWidget::handle_event(const Event &e, Element &el) {
  if (e.type == EventType::FocusOut) {
    pressed_ = 0;
    anchor_.reset();
    cursor_ = start_.value_or(min_);
  } else if (e.type == EventType::KeyDown) {
    int days = 0;
    switch (e.key) {
    case KeyCode::Left:
      days = -1;
      break;
    case KeyCode::Right:
      days = 1;
      break;
    case KeyCode::Up:
      days = -7;
      break;
    case KeyCode::Down:
      days = 7;
      break;
    case KeyCode::PageUp:
      navigate_month(-1);
      break;
    case KeyCode::PageDown:
      navigate_month(1);
      break;
    case KeyCode::Home:
      cursor_.day = 1;
      break;
    case KeyCode::End:
      cursor_.day = CalendarWidget::days_in_month(cursor_.year, cursor_.month);
      break;
    case KeyCode::Space:
    case KeyCode::Enter:
    case KeyCode::KeypadEnter:
      if (!e.repeat)
        pick(cursor_);
      break;
    default:
      return false;
    }
    cursor_ = by_day(cursor_, days);
    if (serial(cursor_) < serial(min_))
      cursor_ = min_;
    if (serial(cursor_) > serial(max_))
      cursor_ = max_;
  } else if (e.type == EventType::MouseDown && e.button == MouseButton::Left) {
    pressed_ = hit_test(e, el);
    return pressed_ != 0;
  } else if (e.type == EventType::MouseUp && e.button == MouseButton::Left && pressed_) {
    const int hit = pressed_;
    pressed_ = 0;
    if (hit != hit_test(e, el))
      return true;
    if (hit < 0)
      navigate_month(hit == -1 ? -1 : 1);
    else
      pick({cursor_.year, cursor_.month, hit});
  } else
    return false;
  sync_host_semantics();
  el.mark_paint_dirty();
  return e.type != EventType::FocusOut;
}
void DateRangeWidget::emit_render_commands(const Element &el, RenderCommandList &out) {
  if (el.height() <= 0 || el.width() <= 0)
    return;
  static const char *english[] = {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"};
  static const char *chinese[] = {"一", "二", "三", "四", "五", "六", "日"};
  const auto &style = el.computed_style();
  const auto accent = detail::part_fill(part("endpoint"), {.09f, .43f, .98f, 1});
  const auto fill = detail::part_fill(part("range"), {.89f, .94f, 1, 1});
  const auto ink = style.text_color;
  const auto muted = detail::part_ink(part("weekday"), {.39f, .44f, .53f, 1});
  const auto disabled = detail::part_ink(part("disabled-day"), {.76f, .79f, .84f, 1});
  const auto on_accent = detail::part_ink(part("endpoint"), {1, 1, 1, 1});
  const Grid g(el, cursor_);
  const float size = std::min({style.font_size, g.row * .62f, g.width * .46f});
  const float r = std::min({g.row * .45f, g.width * .46f, 21.f});
  auto center = [&](const std::string &label, float x, float y, float font_size, bool bold,
                    const Color &color) {
    out.draw_text(label, x - width_of(el, label, font_size, bold) / 2, y - font_size / 2,
                  style.font_family, font_size, bold, color);
  };
  const auto title =
      chinese_ ? std::to_string(cursor_.year) + " 年 " + std::to_string(cursor_.month) + " 月"
               : iso(cursor_).substr(0, 7);
  const auto hint = chinese_ ? (anchor_ ? "选择返程" : "选择出发") : (anchor_ ? "End" : "Start");
  const float mid = el.width() / 2;
  center(title, mid - 33, g.header / 2, size * 1.05f, true, ink);
  center(hint, mid + 64, g.header / 2, size * .83f, false, accent);
  const int m = cursor_.year * 12 + cursor_.month;
  chevron(out, 20, g.header / 2, -1, m == min_.year * 12 + min_.month ? disabled : accent);
  chevron(out, el.width() - 20, g.header / 2, 1,
          m == max_.year * 12 + max_.month ? disabled : accent);
  for (int col = 0; col < 7; ++col)
    center(chinese_ ? chinese[col] : english[col], (col + .5f) * g.width, g.header + g.week / 2,
           size * .78f, false, muted);
  const auto start = anchor_ ? anchor_ : start_;
  const int first = start ? serial(*start) : -1, last = anchor_ ? first : end_ ? serial(*end_) : -1;
  int n = serial({cursor_.year, cursor_.month, 1});
  for (int day = 1; day <= CalendarWidget::days_in_month(cursor_.year, cursor_.month); ++day, ++n) {
    int slot = g.first + day - 1, col = slot % 7;
    float x = (col + .5f) * g.width, y = g.header + g.week + (slot / 7 + .5f) * g.row;
    bool selected = n == first || n == last;
    bool within = n >= first && n <= last;
    if (within && last > first) {
      float x1 = n == first ? x : x - g.width / 2;
      float x2 = n == last ? x : x + g.width / 2;
      out.draw_rect(x1, y - r, x2 - x1, 2 * r, 0, Paint::solid(fill), Paint::none(), 0);
    }
    if (selected)
      out.draw_circle(x, y, r, Paint::solid(accent), Paint::none(), 0);
    else if (cursor_.day == day && el.has_state("focus-visible"))
      out.draw_circle(x, y, r, Paint::none(), Paint::solid(accent), 1.5f);
    const bool available = allowed({cursor_.year, cursor_.month, day});
    center(std::to_string(day), x, y, size, selected || within,
           selected    ? on_accent
           : within    ? accent
           : available ? ink
                       : disabled);
  }
}
} // namespace gUIkits
