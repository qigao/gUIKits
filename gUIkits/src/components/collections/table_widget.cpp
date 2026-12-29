/*
 * gUIkits - TableWidget Implementation
 */

#include <gUIkits/components/table_widget.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_layout.h>
#include <algorithm>
#include "components/common/table_style.h"
#include <cmath>
#include <graphics/svg_path_format.h>

namespace gUIkits {

namespace {

void sync_table_host(Element* host, size_t column_count, size_t row_count,
                     int selected_row) {
  if (!host) {
    return;
  }

  const bool has_selection =
      selected_row >= 0 && static_cast<size_t>(selected_row) < row_count;

  host->set_attribute("role", "table");
  host->set_attribute("data-state", row_count == 0 || column_count == 0
                                        ? "empty"
                                        : has_selection ? "selected" : "idle");
  host->set_attribute("data-column-count", std::to_string(column_count));
  host->set_attribute("data-row-count", std::to_string(row_count));
  host->set_attribute("data-selected-count", has_selection ? "1" : "0");
  host->set_attribute("aria-colcount", std::to_string(column_count));
  host->set_attribute("aria-rowcount", std::to_string(row_count));

  if (has_selection) {
    host->set_attribute("data-selected-row", std::to_string(selected_row));
  } else {
    host->remove_attribute("data-selected-row");
  }

  host->set_state("selected", has_selection);
}

} // namespace

TableWidget::TableWidget() = default;

void TableWidget::build_semantic_tree() {
  detail::build_table_parts([this](const char* name) { return create_part("table-part", name); });
}

void TableWidget::sync_host_semantics() {
  sync_table_host(host_element(), columns_.size(), rows_.size(), selected_row_);
}

void TableWidget::arrange(const Element& host, const Element* header, const Element* row,
                          float header_height, float row_height) {
  float used = 0;
  size_t flexible = 0;
  for (const auto& column : columns_) {
    used += column.flexible_min > 0 ? column.flexible_min : column.width;
    if (column.flexible_min > 0) ++flexible;
  }
  if (flexible) {
    const float extra = std::max(0.f, host.width() - used) / static_cast<float>(flexible);
    for (auto& column : columns_)
      if (column.flexible_min > 0) column.width = column.flexible_min + extra;
  }
  scroll_x_ = std::clamp(scroll_x_, 0.f, std::max(0.f, used - host.width()));
  header_height_ = std::min(std::max(host.height(), 0.f), detail::part_height(header, header_height));
  row_height_ = detail::part_height(row, row_height);
  scroll_y_ = std::clamp(scroll_y_, 0.f, std::max(0.f,
      header_height_ + row_height_ * rows_.size() - host.height()));
}

void TableWidget::invalidate_render_cache() {
  if (auto* host = host_element()) host->mark_paint_dirty();
  ++render_revision_;
  render_cache_valid_ = false;
  dirty_ = true;
}

void TableWidget::add_column(const std::string& header, float width) {
  columns_.push_back({header, width});
  invalidate_render_cache();
  sync_table_host(host_element(), columns_.size(), rows_.size(), selected_row_);
}

void TableWidget::add_flexible_column(const std::string& header, float minimum) {
  minimum = std::isfinite(minimum) ? std::max(10.f, minimum) : 100.f;
  add_column(header, minimum);
  columns_.back().flexible_min = minimum;
}

void TableWidget::add_row(const std::vector<std::string>& cells) {
  std::vector<Cell> row;
  for (const auto& text : cells) row.push_back({text});
  rows_.push_back(row);
  invalidate_render_cache();
  sync_table_host(host_element(), columns_.size(), rows_.size(), selected_row_);
}

void TableWidget::clear() {
  rows_.clear();
  scroll_y_ = scroll_x_ = 0;
  selected_row_ = -1;
  hover_row_ = -1;
  invalidate_render_cache();
  sync_table_host(host_element(), columns_.size(), rows_.size(), selected_row_);
}

void TableWidget::reset_data() {
  columns_.clear();
  render_cache_.clear();
  resizing_col_ = -1;
  resize_start_x_ = resize_start_width_ = 0;
  clear();
}

void TableWidget::set_cell(int row, int col, const std::string& value) {
  if (row >= 0 && row < static_cast<int>(rows_.size()) &&
      col >= 0 && col < static_cast<int>(rows_[row].size())) {
    rows_[row][col].text = value;
    invalidate_render_cache();
  }
}

void TableWidget::set_selected_row(int row) {
  if (row >= -1 && row < static_cast<int>(rows_.size())) {
    selected_row_ = row;
    invalidate_render_cache();
    sync_table_host(host_element(), columns_.size(), rows_.size(), selected_row_);
  }
}

bool TableWidget::render_cache_matches(const Element& elem, bool path_drawing) const {
  if (!render_cache_valid_ || cached_path_drawing_ != path_drawing ||
      cached_revision_ != render_revision_ ||
      cached_width_ != elem.width() || cached_height_ != elem.height() ||
      cached_scroll_x_ != scroll_x_ || cached_scroll_y_ != scroll_y_ ||
      cached_selected_row_ != selected_row_ || cached_hover_row_ != hover_row_) {
    return false;
  }

  const auto* style = &elem.computed_style();
  const float font_size = style->font_size;
  const std::string font_family = style->font_family;
  const int font_weight =
      style ? static_cast<int>(style->font_weight) : 0;
  const int font_style =
      style ? static_cast<int>(style->font_style) : 0;
  const int text_align =
      style ? static_cast<int>(style->text_align) : 0;
  const int text_transform =
      style ? static_cast<int>(style->text_transform) : 0;
  const int direction =
      style ? static_cast<int>(style->direction) : 0;
  const float letter_spacing = style ? style->letter_spacing : 0.0f;
  const float word_spacing = style ? style->word_spacing : 0.0f;
  const float text_indent = style ? style->text_indent : 0.0f;
  const float tab_size = style ? style->tab_size : 8.0f;
  if (cached_font_size_ != font_size || cached_font_family_ != font_family ||
      cached_font_weight_ != font_weight ||
      cached_font_style_ != font_style ||
      cached_text_align_ != text_align ||
      cached_text_transform_ != text_transform ||
      cached_direction_ != direction ||
      cached_letter_spacing_ != letter_spacing ||
      cached_word_spacing_ != word_spacing ||
      cached_text_indent_ != text_indent ||
      cached_tab_size_ != tab_size) {
    return false;
  }
  return cached_row_height_ == row_height_ && cached_header_height_ == header_height_ &&
         cached_white_space_ == (style ? style->white_space : WhiteSpace::Normal) &&
         cached_text_overflow_ == (style ? style->text_overflow : TextOverflow::None);
}

void TableWidget::update_render_cache_key(const Element& elem, bool path_drawing) {
  render_cache_valid_ = true;
  dirty_ = false;
  cached_revision_ = render_revision_;
  cached_path_drawing_ = path_drawing;
  cached_width_ = elem.width();
  cached_height_ = elem.height();
  cached_scroll_x_ = scroll_x_;
  cached_scroll_y_ = scroll_y_;
  cached_selected_row_ = selected_row_;
  cached_hover_row_ = hover_row_;

  const auto* style = &elem.computed_style();
  cached_font_size_ = style->font_size;
  cached_font_weight_ = style ? static_cast<int>(style->font_weight) : 0;
  cached_font_style_ = style ? static_cast<int>(style->font_style) : 0;
  cached_text_align_ = style ? static_cast<int>(style->text_align) : 0;
  cached_text_transform_ =
      style ? static_cast<int>(style->text_transform) : 0;
  cached_direction_ = style ? static_cast<int>(style->direction) : 0;
  cached_letter_spacing_ = style ? style->letter_spacing : 0.0f;
  cached_word_spacing_ = style ? style->word_spacing : 0.0f;
  cached_text_indent_ = style ? style->text_indent : 0.0f;
  cached_tab_size_ = style ? style->tab_size : 8.0f;
  cached_font_family_ = style ? style->font_family : std::string();
  cached_row_height_ = row_height_;
  cached_header_height_ = header_height_;
  cached_white_space_ =
      style ? style->white_space : WhiteSpace::Normal;
  cached_text_overflow_ =
      style ? style->text_overflow : TextOverflow::None;
}

void TableWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
  if (elem.width() <= 0.0f || elem.height() <= 0.0f) return;

  const bool path_drawing = commands.capabilities().path_drawing;
  arrange(elem, part("header"), part("row"), 44, 40);
  const detail::TableColors colors(elem, [this](const char* name) { return part(name); });
  const float radius = detail::part_radius(&elem, 8);
  const float stroke = detail::part_stroke(&elem, 1);
  if (render_cache_matches(elem, path_drawing) && cached_colors_ == colors.key() &&
      cached_radius_ == radius && cached_stroke_ == stroke) {
    commands.append(render_cache_);
    return;
  }

  RenderCommandList rebuilt(commands.capabilities());
  rebuilt.draw_rect(0, 0, elem.width(), elem.height(), radius,
                    Paint::solid(colors.background), Paint::none(), 0);
  if (stroke > 0)
    rebuilt.draw_rect(0, 0, elem.width(), elem.height(), radius, Paint::none(),
                      Paint::solid(colors.border), stroke);
  render_header(rebuilt, elem, colors);
  render_rows(rebuilt, elem, colors);

  cached_colors_ = colors.key();
  cached_radius_ = radius;
  cached_stroke_ = stroke;
  render_cache_ = rebuilt.commands();
  update_render_cache_key(elem, path_drawing);
  commands.append(render_cache_);
}

void TableWidget::render_header(RenderCommandList& commands, const Element& elem,
                                const detail::TableColors& colors, float first_inset, float trailing_inset) {
  if (header_height_ <= 0) return;
  const auto* style = &elem.computed_style();

  const auto header_bg = colors.header;
  const auto header_text = colors.heading;
  const auto divider_color = colors.header_divider;
  commands.save();
  commands.clip_rect(0, 0, elem.width(), std::min(elem.height(), header_height_));
  commands.draw_rect(0, 0, elem.width(), header_height_, 0,
                     Paint::solid(header_bg), Paint::none(), 0);

  float x = -scroll_x_; // Apply horizontal scroll
  for (const auto& col : columns_) {
    // Only draw visible columns optimization (optional but nice)
    if (x + col.width > 0 && x < elem.width()) {
      // Column text (Uppercase look for professional feel)
      std::string header_upper = col.header;
      for (auto& c : header_upper) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
      }

      // Center text vertically in header
      if (style) {
        const auto text_block = layout_text_block(
            style, header_upper, x + 12.0f + first_inset, 0.0f,
            std::max(0.0f, col.width - 24.0f - first_inset - trailing_inset), header_height_, header_text,
            TextVerticalAlign::Middle);
        emit_text_block(commands, text_block);
      }

      // Column divider (interactive zone hint)
      char path[64];
      gUIkits::graphics::format_svg_path(path, sizeof(path), "M %.4g 12 L %.4g %.4g",
                                      x + col.width, x + col.width, header_height_ - 12);
      if (commands.capabilities().path_drawing) {
        commands.stroke_path(path, Paint::solid(divider_color), 1);
      }
    }
    x += col.width;
    first_inset = 0;
  }

  // Header bottom border
  char bottom_path[64];
  gUIkits::graphics::format_svg_path(bottom_path, sizeof(bottom_path), "M 0 %.4g L %.4g %.4g",
                                  header_height_, elem.width(), header_height_);
  if (commands.capabilities().path_drawing) {
    commands.stroke_path(bottom_path, Paint::solid(divider_color), 1);
  }
  commands.restore();
}

void TableWidget::render_rows(RenderCommandList& commands, const Element& elem,
                              const detail::TableColors& colors, float first_inset) {
  const float visible_h = elem.height() - header_height_;
  if (visible_h <= 0.0f || row_height_ <= 0) return;

  const auto* style = &elem.computed_style();

  const auto divider_color = colors.row_divider;
  const int count = static_cast<int>(rows_.size());
  const int start_row = static_cast<int>(std::min<double>(count, scroll_y_ / row_height_));
  const int end_row = static_cast<int>(std::min<double>(count,
      std::ceil((scroll_y_ + visible_h) / row_height_)));

  commands.save();
  commands.clip_rect(0, header_height_, elem.width(), visible_h);

  for (int i = start_row; i < end_row; ++i) {
    const float y = header_height_ + i * row_height_ - scroll_y_;
    const auto fill = i == selected_row_ ? colors.selected : i == hover_row_ ? colors.hover :
                      i % 2 ? colors.stripe : colors.body;
    const auto text_color = i == selected_row_ ? colors.selected_ink :
                            i == hover_row_ ? colors.hover_ink : colors.text;
    if (fill.a > 0)
      commands.draw_rect(0, y, elem.width(), row_height_, 0, Paint::solid(fill), Paint::none(), 0);

    float x = -scroll_x_;
    for (size_t c = 0; c < columns_.size() && c < rows_[i].size(); c++) {
      if (x + columns_[c].width > 0 && x < elem.width()) {
         if (style) {
           const float inset = c == 0 ? first_inset : 0;
           const auto text_block = layout_text_block(
               style, rows_[i][c].text, x + 12.0f + inset, y,
               std::max(0.0f, columns_[c].width - 24.0f - inset), row_height_, text_color,
               TextVerticalAlign::Middle);
           emit_text_block(commands, text_block);
         }
      }
      x += columns_[c].width;
    }

    // Row divider
    if (i < static_cast<int>(rows_.size()) - 1) {
        char path[64];
        gUIkits::graphics::format_svg_path(path, sizeof(path), "M 0 %.4g L %.4g %.4g",
                                        y + row_height_, elem.width(), y + row_height_);
        if (commands.capabilities().path_drawing) {
          commands.stroke_path(path, Paint::solid(divider_color), 1);
        }
    }
  }

  commands.restore();
}

bool TableWidget::handle_event(const Event& event, Element& elem) {
  arrange(elem, part("header"), part("row"), 44, 40);
  const gUIkits::graphics::Vec2 local_pos =
      detail::css_render_to_local(&elem, gUIkits::graphics::Vec2(event.x, event.y));
  float local_x = local_pos.x;
  float local_y = local_pos.y;

  const auto row_at = [&]() {
    if (row_height_ <= 0 || local_x < 0 || local_x >= elem.width() ||
        local_y < header_height_ || local_y >= elem.height()) return -1;
    const float index = (local_y - header_height_ + scroll_y_) / row_height_;
    return index >= 0 && index < rows_.size() ? static_cast<int>(index) : -1;
  };
  if (event.type == EventType::MouseDown && event.button == MouseButton::Left) {
    // Check if dragging column separator
    if (local_y >= 0 && local_y < header_height_) {
        float x = -scroll_x_;
        for (int i = 0; i < (int)columns_.size(); ++i) {
            x += columns_[i].width;
            if (std::abs(x - local_x) < 5) { // 5px grab zone
            resizing_col_ = i;
            resize_start_x_ = local_x;
            resize_start_width_ = columns_[i].width;
                return true;
            }
        }
    }

    const int row = row_at();
    if (row < 0) return false;
    set_selected_row(row);
    if (on_select_) on_select_(row);
    return true;
  }

  if (event.type == EventType::MouseMove) {
      if (resizing_col_ >= 0) {
          float delta = local_x - resize_start_x_;
          columns_[resizing_col_].flexible_min = 0;
          columns_[resizing_col_].width = (std::max)(10.0f, resize_start_width_ + delta);
          invalidate_render_cache();
          elem.mark_paint_dirty();
          return true;
      }

  }
  if (event.type == EventType::MouseMove || event.type == EventType::MouseLeave) {
    const int row = event.type == EventType::MouseLeave ? -1 : row_at();
    if (row != hover_row_) {
      hover_row_ = row;
      invalidate_render_cache();
    }
  }

  if (event.type == EventType::MouseUp) {
      if (resizing_col_ >= 0) {
          resizing_col_ = -1;
          return true;
      }
  }

  if (event.type == EventType::MouseWheel) {
    const float previous_x = scroll_x_;
    const float previous_y = scroll_y_;
    if (event.mods & (int)KeyMod::Shift) { // Horizontal scroll
        float total_width = 0;
        for(const auto& c : columns_) total_width += c.width;
        float max_scroll_x = (std::max)(0.0f, total_width - elem.width());
        scroll_x_ = std::clamp(scroll_x_ - event.delta_y * 30, 0.0f, max_scroll_x);
    } else { // Vertical scroll
        const float body_height = (std::max)(0.0f, elem.height() - header_height_);
        float max_scroll = (std::max)(0.0f, rows_.size() * row_height_ - body_height);
        scroll_y_ = std::clamp(scroll_y_ - event.delta_y * 30, 0.0f, max_scroll);
    }
    if (scroll_x_ == previous_x && scroll_y_ == previous_y) return false;
    invalidate_render_cache();
    elem.mark_paint_dirty();
    return true;
  }

  return false;
}

} // namespace gUIkits
