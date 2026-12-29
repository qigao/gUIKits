#include "components/common/table_style.h"
#include <gUIkits/components/data_table_widget.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/core/element.h>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

namespace gUIkits {
DataTableWidget::DataTableWidget(std::vector<Column> columns, std::vector<Row> rows,
                                 const std::string &value_column)
    : columns_(std::move(columns)), rows_(std::move(rows)), numbers_(columns_.size()),
      order_(rows_.size()) {
  if (columns_.empty())
    throw std::invalid_argument("data-table requires columns");
  std::unordered_set<std::string> fields, values;
  for (size_t i = 0; i < columns_.size(); ++i) {
    const auto &col = columns_[i];
    if (col.field.empty() || !fields.insert(col.field).second || col.title.empty() ||
        !std::isfinite(col.weight) || col.weight <= 0)
      throw std::invalid_argument("data-table needs unique fields, titles and positive widths");
    if (col.field == value_column && col.numeric)
      payload_ = int(i);
    table_.add_column(col.title);
  }
  if (!value_column.empty() && payload_ < 0)
    throw std::invalid_argument("data-table value-column must name a numeric column");
  for (const auto &row : rows_) {
    if (row.value.empty() || !values.insert(row.value).second ||
        row.cells.size() != columns_.size())
      throw std::invalid_argument("data-table needs unique row values and one cell per column");
    for (size_t i = 0; i < columns_.size(); ++i) {
      if (!columns_[i].numeric)
        continue;
      std::istringstream stream(row.cells[i]);
      stream.imbue(std::locale::classic());
      double n;
      if (!(stream >> std::noskipws >> n) || !stream.eof() || !std::isfinite(n))
        throw std::invalid_argument("data-table expected a finite numeric cell");
      numbers_[i].push_back(n);
    }
  }
  std::iota(order_.begin(), order_.end(), size_t(0));
  refresh();
}

void DataTableWidget::build_semantic_tree() {
  detail::build_table_parts([this](const char* name) { return create_part("table-part", name); });
  for (auto name : {"indicator", "sort"})
    detail::virtual_part(create_part("table-part", name));
}

void DataTableWidget::sync_host_semantics() {
  set_host_attribute("role", "grid");
  set_host_attribute("aria-colcount", std::to_string(columns_.size()));
  set_host_attribute("aria-rowcount", std::to_string(rows_.size() + 1));
  set_host_attribute("data-value", value_);
  set_host_attribute("data-sort", sort_ < 0 ? "" : columns_[sort_].field);
  set_host_attribute("data-direction", sort_ < 0     ? "none"
                                       : descending_ ? "descending"
                                                     : "ascending");
  set_host_attribute("data-selected-row", std::to_string(selected_row()));
}

void DataTableWidget::refresh() {
  table_.clear();
  for (size_t i = 0; i < order_.size(); ++i) {
    const auto &row = row_at(i);
    auto cells = row.cells;
    for (size_t j = 0; j < cells.size(); ++j)
      cells[j].insert(0, columns_[j].prefix);
    table_.add_row(cells);
    if (row.value == value_)
      table_.set_selected_row(int(i));
  }
  table_.scroll_y_ = 0;
  sync_host_semantics();
  if (auto *el = host_element())
    el->mark_paint_dirty();
}

void DataTableWidget::toggle_sort(int column) {
  sort_by(column, sort_ == column ? !descending_ : descending_first_);
}

void DataTableWidget::sort_by(int column, bool descending) {
  if (column < 0 || column >= int(columns_.size()))
    throw std::out_of_range("data-table column");
  sort_ = active_column_ = column;
  descending_ = descending;
  cursor_ = -1;
  std::iota(order_.begin(), order_.end(), size_t(0));
  std::stable_sort(order_.begin(), order_.end(), [&](size_t a, size_t b) {
    if (descending)
      std::swap(a, b);
    return columns_[column].numeric ? numbers_[column][a] < numbers_[column][b]
                                    : rows_[a].cells[column] < rows_[b].cells[column];
  });
  refresh();
}

void DataTableWidget::set_text_value(const std::string &id) {
  if (id == value_)
    return;
  int row = -1;
  if (!id.empty()) {
    for (size_t i = 0; i < order_.size(); ++i)
      if (row_at(i).value == id) {
        row = int(i);
        break;
      }
    if (row < 0)
      throw std::invalid_argument("unknown data-table row value");
  }
  value_ = id;
  table_.set_selected_row(row);
  sync_host_semantics();
  if (auto *el = host_element())
    el->mark_paint_dirty();
}

std::optional<UiActivatedItem> DataTableWidget::activated_item(const Element &,
                                                               const Event &e) const {
  if (e.type != EventType::Change || selected_row() < 0)
    return std::nullopt;
  if (payload_ < 0)
    return UiActivatedItem{value_, "", 0};
  return UiActivatedItem{value_, columns_[payload_].field,
                         numbers_[payload_][order_[selected_row()]]};
}

void DataTableWidget::select(int index) {
  cursor_ = index;
  if (!allow_deselect_ && selected_row() == index)
    return;
  set_text_value(selected_row() == index ? "" : row_at(index).value);
  emit_host_change(value_);
}

float DataTableWidget::limit(const Element &el) const {
  return std::max(0.f, table_.header_height_ + table_.row_height_ * rows_.size() - el.height());
}

void DataTableWidget::arrange(const Element &el) {
  double total = 0;
  for (const auto &col : columns_)
    total += col.weight;
  for (size_t i = 0; i < columns_.size(); ++i)
    table_.columns_[i].width = float(el.width() * (columns_[i].weight / total));
  const float header = std::min(44.f, el.height() * .26f);
  const float body = el.height() - detail::part_height(part("header"), header);
  table_.arrange(el, part("header"), part("row"), header,
                 std::clamp(body / std::max(1, int(rows_.size())), 44.f, 60.f));
}

void DataTableWidget::reveal(const Element &el) {
  if (cursor_ < 0)
    return;
  float top = cursor_ * table_.row_height_;
  float bottom = top + table_.row_height_ + table_.header_height_;
  table_.scroll_y_ =
      std::clamp(std::min(top, std::max(table_.scroll_y_, bottom - el.height())), 0.f, limit(el));
}

// Positive hits are one-based rows, negative hits are one-based header cells.
int DataTableWidget::hit(const Element &el, float x, float y) const {
  if (x < 0 || x >= el.width() || y < 0 || y >= el.height())
    return 0;
  if (y < table_.header_height_) {
    for (size_t i = 0; i < columns_.size(); ++i)
      if ((x -= table_.columns_[i].width) < 0)
        return -int(i) - 1;
    return 0;
  }
  if (table_.row_height_ <= 0) return 0;
  const float index = (y - table_.header_height_ + table_.scroll_y_) / table_.row_height_;
  return index < rows_.size() ? static_cast<int>(index) + 1 : 0;
}

bool DataTableWidget::handle_event(const Event &e, Element &el) {
  if (e.type == EventType::FocusOut) {
    pressed_ = false;
    return false;
  }
  if (el.width() <= 0 || el.height() <= 0 || el.has_state("disabled"))
    return false;
  arrange(el);
  if (e.type == EventType::KeyDown) {
    const int last = int(rows_.size()) - 1;
    switch (e.key) {
    case KeyCode::Left:
    case KeyCode::Right:
      cursor_ = -1;
      active_column_ = std::clamp(active_column_ + (e.key == KeyCode::Left ? -1 : 1), 0,
                                  int(columns_.size()) - 1);
      break;
    case KeyCode::Up:
      cursor_ = std::max(-1, cursor_ - 1);
      break;
    case KeyCode::Down:
      cursor_ = std::min(last, cursor_ + 1);
      break;
    case KeyCode::Home:
      cursor_ = -1;
      break;
    case KeyCode::End:
      cursor_ = last;
      break;
    case KeyCode::Space:
    case KeyCode::Enter:
    case KeyCode::KeypadEnter:
      if (e.repeat)
        return true;
      if (cursor_ < 0)
        toggle_sort(active_column_);
      else
        select(cursor_);
      break;
    default:
      return false;
    }
    reveal(el);
  } else if (e.type == EventType::MouseWheel) {
    float next = std::clamp(table_.scroll_y_ - e.delta_y * 32, 0.f, limit(el));
    if (next == table_.scroll_y_)
      return false;
    table_.scroll_y_ = next;
  } else {
    const auto p = detail::css_render_to_local(&el, graphics::Vec2(e.x, e.y));
    if (e.type == EventType::MouseDown && e.button == MouseButton::Left) {
      down_ = hit(el, p.x, p.y);
      start_x_ = p.x;
      start_y_ = p.y;
      start_scroll_ = table_.scroll_y_;
      moved_ = false;
      pressed_ = down_ != 0;
      return pressed_;
    }
    if (!pressed_)
      return false;
    moved_ |= std::abs(p.x - start_x_) > 7 || std::abs(p.y - start_y_) > 7;
    if (e.type == EventType::MouseMove) {
      if (moved_ && down_ > 0)
        table_.scroll_y_ = std::clamp(start_scroll_ + start_y_ - p.y, 0.f, limit(el));
    } else if (e.type == EventType::MouseUp && e.button == MouseButton::Left) {
      pressed_ = false;
      if (!moved_ && down_ == hit(el, p.x, p.y)) {
        if (down_ < 0)
          toggle_sort(-down_ - 1);
        else
          select(down_ - 1);
      }
    } else
      return false;
  }
  el.mark_paint_dirty();
  return true;
}

void DataTableWidget::emit_render_commands(const Element &el, RenderCommandList &out) {
  if (el.width() <= 0 || el.height() <= 0)
    return;
  arrange(el);
  const auto &style = el.computed_style();
  const detail::TableColors colors(el, [this](const char* name) { return part(name); });
  const auto accent = Paint::solid(detail::part_ink(part("indicator"), {.09f, .42f, .96f, 1}));
  const auto muted = Paint::solid(detail::part_ink(part("sort"), {.56f, .61f, .69f, 1}));
  const float w = el.width(), h = el.height(), header = table_.header_height_;
  const bool focused = el.has_state("focus-visible");
  out.save();
  if (out.capabilities().rounded_clip && style.border_radius[0] > 0)
    out.clip_rounded_rect(0, 0, w, h, style.border_radius[0], true);
  else
    out.clip_rect(0, 0, w, h);
  out.draw_rect(0, 0, w, h, 0, Paint::solid(colors.background), Paint::none(), 0);
  table_.render_header(out, el, colors, 22, 9);
  table_.render_rows(out, el, colors, 22);
  const float stroke = detail::part_stroke(&el, 0);
  if (stroke > 0)
    out.draw_rect(0, 0, w, h, style.border_radius[0], Paint::none(), Paint::solid(colors.border), stroke);
  float x = 0;
  for (int i = 0; header > 0 && i < int(columns_.size()); ++i) {
    const float width = table_.columns_[i].width;
    if (focused && cursor_ < 0 && active_column_ == i && width > 4 && header > 4)
      out.draw_rect(x + 2, 2, width - 4, header - 4, 8, Paint::none(), accent, 1.5f);
    x += width;
    for (int sign : {-1, 1}) {
      const float y = header / 2 + sign * 5;
      const auto &color = sort_ == i && descending_ == (sign > 0) ? accent : muted;
      for (int edge : {-1, 1})
        out.draw_line(x - 15 + edge * 3, y - sign * 3, x - 15, y, color, 1.6f);
    }
  }
  const float row = table_.row_height_;
  if (row <= 0 || header >= h) {
    out.restore();
    return;
  }
  out.clip_rect(0, header, w, h - header);
  for (int i = int(std::min<double>(rows_.size(), table_.scroll_y_ / row)); i < int(rows_.size()); ++i) {
    float y = header + row * i - table_.scroll_y_;
    if (y >= h)
      break;
    if (focused && cursor_ == i && w > 4)
      out.draw_rect(2, y + 2, w - 4, row - 4, 10, Paint::none(), accent, 1.5f);
    y += row / 2;
    if (selected_row() == i) {
      out.draw_circle(18, y, 9, accent, Paint::none(), 0);
      const auto ink = Paint::solid({1, 1, 1, 1});
      out.draw_line(14, y, 17, y + 3, ink, 1.7f);
      out.draw_line(17, y + 3, 22, y - 3, ink, 1.7f);
    } else
      out.draw_circle(18, y, 8, Paint::none(), muted, 1.2f);
  }
  out.restore();
}
} // namespace gUIkits
