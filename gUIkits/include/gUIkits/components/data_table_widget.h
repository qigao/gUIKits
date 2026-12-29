#pragma once

#include <gUIkits/export.h>

#include <gUIkits/text_value_widget.h>
#include <gUIkits/components/table_widget.h>

namespace gUIkits {

// Column widths are relative weights. Rows keep their original identity when sorted.
class GUIKITS_API DataTableWidget final : public Widget, public TextValueWidget {
public:
  struct Column {
    std::string field, title;
    float weight = 1;
    bool numeric = false;
    std::string prefix;
  };
  struct Row {
    std::string value;
    std::vector<std::string> cells;
  };
  DataTableWidget(std::vector<Column> columns, std::vector<Row> rows,
                  const std::string &value_column = "");
  const char *type_name() const override { return "DataTableWidget"; }
  bool needs_frame_update(const Element &) const override { return false; }
  bool paints_host_box() const override { return true; }
  bool wants_mouse_capture() const override { return pressed_; }
  bool handle_event(const Event &, Element &) override;
  void emit_render_commands(const Element &, RenderCommandList &) override;
  std::optional<UiActivatedItem> activated_item(const Element &, const Event &) const override;

  const std::string &text_value() const override { return value_; }
  void set_text_value(const std::string &id) override;
  TextValueObserverId add_edit_observer(EditObserver observer) override {
    return add_change_observer(std::move(observer));
  }
  bool remove_edit_observer(TextValueObserverId id) override { return remove_change_observer(id); }

  void sort_by(int column, bool descending);
  void set_descending_first(bool enabled) { descending_first_ = enabled; }
  void set_allow_deselect(bool enabled) { allow_deselect_ = enabled; }
  const Row &row_at(size_t index) const { return rows_.at(order_.at(index)); }
  int selected_row() const { return table_.selected_row(); }
  int sort_column() const { return sort_; }
  bool descending() const { return descending_; }

private:
  void build_semantic_tree() override;
  void sync_host_semantics() override;
  void arrange(const Element &el);
  void refresh();
  void toggle_sort(int column);
  void select(int index);
  void reveal(const Element &el);
  float limit(const Element &el) const;
  int hit(const Element &el, float x, float y) const;
  TableWidget table_;
  std::vector<Column> columns_;
  std::vector<Row> rows_;
  std::vector<std::vector<double>> numbers_;
  std::vector<size_t> order_;
  std::string value_;
  int payload_ = -1, sort_ = -1, cursor_ = -1, active_column_ = 0;
  bool descending_first_ = false, allow_deselect_ = true;
  bool descending_ = false, pressed_ = false, moved_ = false;
  int down_ = 0;
  float start_x_ = 0, start_y_ = 0, start_scroll_ = 0;
};
} // namespace gUIkits
