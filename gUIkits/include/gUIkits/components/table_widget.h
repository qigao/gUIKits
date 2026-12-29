/*
 * gUIkits - TableWidget
 *
 * Data table - 使用 RenderCommandList 渲染
 */

#ifndef GUIKITS_TABLE_WIDGET_H
#define GUIKITS_TABLE_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/computed_style.h>
#include <gUIkits/core/widget.h>
#include <array>
#include <gUIkits/render_command.h>
#include <string>
#include <vector>
#include <functional>

namespace gUIkits {

namespace detail { struct TableColors; }

class GUIKITS_API TableWidget : public Widget {
public:
  struct Column {
    std::string header;
    float width = 100.0f;
    float flexible_min = 0; // zero keeps a fixed or user-resized column
  };
  struct Cell { std::string text; };

  TableWidget();

  void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
  bool handle_event(const Event& event, Element& elem) override;
  bool wants_mouse_capture() const override { return resizing_col_ >= 0; }
  bool needs_frame_update(const Element& elem) const override {
    (void)elem;
    return false;
  }
  bool state_affects_paint(Symbol state) const override {
    (void)state;
    return false;
  }
  const char* type_name() const override { return "TableWidget"; }
  bool paints_host_box() const override { return true; }

  void add_column(const std::string& header, float width = 100.0f);
  // Share unused space among flexible columns, keeping their minimum widths
  // for horizontal scrolling. Dragging a divider fixes that column's width.
  void add_flexible_column(const std::string& header, float minimum = 100.0f);
  void add_row(const std::vector<std::string>& cells);
  void clear();
  // Clear columns, rows, selection and transient resize state for a new data set.
  void reset_data();
  void set_cell(int row, int col, const std::string& value);

  int selected_row() const { return selected_row_; }
  void set_selected_row(int row);

  using SelectCallback = std::function<void(int row)>;
  void set_select_callback(SelectCallback cb) { on_select_ = std::move(cb); }

private:
  friend class DataTableWidget;
  void build_semantic_tree() override;
  void sync_host_semantics() override;
  void arrange(const Element& host, const Element* header, const Element* row,
               float header_height, float row_height);
  void render_header(RenderCommandList& commands, const Element& elem,
                     const detail::TableColors& colors, float first_inset = 0, float trailing_inset = 0);
  void render_rows(RenderCommandList& commands, const Element& elem,
                   const detail::TableColors& colors, float first_inset = 0);
  bool render_cache_matches(const Element& elem, bool path_drawing) const;
  void update_render_cache_key(const Element& elem, bool path_drawing);
  void invalidate_render_cache();

  std::vector<Column> columns_;
  std::vector<std::vector<Cell>> rows_;
  int selected_row_ = -1;
  int hover_row_ = -1;
  float scroll_y_ = 0;
  float scroll_x_ = 0;
  float row_height_ = 40.0f;
  float header_height_ = 44.0f;
  
  // Resizing state
  int resizing_col_ = -1;
  float resize_start_x_ = 0;
  float resize_start_width_ = 0;
  SelectCallback on_select_;

  bool render_cache_valid_ = false;
  bool cached_path_drawing_ = false;
  uint64_t render_revision_ = 0;
  uint64_t cached_revision_ = 0;
  float cached_width_ = 0.0f;
  float cached_height_ = 0.0f;
  float cached_scroll_x_ = 0.0f;
  float cached_scroll_y_ = 0.0f;
  int cached_selected_row_ = -1;
  int cached_hover_row_ = -1;
  float cached_font_size_ = 0.0f;
  int cached_font_weight_ = 0;
  int cached_font_style_ = 0;
  int cached_text_align_ = 0;
  int cached_text_transform_ = 0;
  int cached_direction_ = 0;
  float cached_letter_spacing_ = 0.0f;
  float cached_word_spacing_ = 0.0f;
  float cached_text_indent_ = 0.0f;
  float cached_tab_size_ = 8.0f;
  std::string cached_font_family_;
  std::array<Color, 13> cached_colors_{};
  float cached_radius_ = 0, cached_stroke_ = 0;
  float cached_row_height_ = 0, cached_header_height_ = 0;
  WhiteSpace cached_white_space_ = WhiteSpace::Normal;
  TextOverflow cached_text_overflow_ = TextOverflow::None;
  std::vector<RenderCommand> render_cache_;
};

} // namespace gUIkits

#endif // GUIKITS_TABLE_WIDGET_H
