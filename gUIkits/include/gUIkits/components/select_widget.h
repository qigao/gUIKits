#ifndef GUIKITS_SELECT_WIDGET_H
#define GUIKITS_SELECT_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <gUIkits/interaction/list_drag.h>
#include <string>
#include <string_view>
#include <functional>
#include <vector>

namespace gUIkits {

class GUIKITS_API RenderCommandList;

namespace detail { struct ComboPopup; }

// The trigger owns label and arrow. The virtual list shares popup, option,
// highlight, selection and disabled-option styles across all rows.
class GUIKITS_API SelectWidget : public Widget, public SelectedValueWidget {
public:
  struct Option {
    std::string label;
    std::string value;
    bool disabled = false;
  };

  explicit SelectWidget(const std::vector<std::string>& options = {},
                       int selected_index = -1);

  void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
  void emit_overlay_commands(const Element& elem, RenderCommandList& commands) override;
  bool handle_event(const Event& event, Element& elem) override;
  bool needs_frame_update(const Element&) const override { return false; }
  void sync_host_semantics_for_layout(Element& elem) override;
  bool emit_part_render_commands(const Element& host, const Element& child,
                                 std::string_view name, RenderCommandList& commands) override;
  bool measure_intrinsic_size(const Element& elem, float available_width,
                              float available_height, float& out_width,
                              float& out_height) const override;
  const char* type_name() const override { return "SelectWidget"; }
  std::string selection() const override { return selected_value(); }
  void select_value(const std::string& value) override { set_selected_index(find_option_index(value)); }
  void project_disabled(bool value) override { if (is_disabled() != value) set_disabled(value); }
  bool paints_host_box() const override { return true; }
  bool has_overlay() const override { return expanded_; }
  bool wants_mouse_capture() const override { return expanded_; }

  // State access
  const std::vector<std::string>& options() const { return options_; }
  void set_options(const std::vector<std::string>& options);
  void set_items(std::vector<Option> items);
  int find_option_index(std::string_view value) const;

  int selected_index() const { return selected_index_; }
  void set_selected_index(int index);
  // Initialize a new data set without notifying change handlers.
  void reset_selection(int index);

  std::string selected_value() const {
    if (selected_index_ >= 0 && selected_index_ < static_cast<int>(options_.size())) {
      return option_value(selected_index_);
    }
    return "";
  }

  bool is_expanded() const { return expanded_; }
  void set_expanded(bool expanded);

  bool is_disabled() const { return disabled_; }
  void set_disabled(bool disabled);

  // Callback
  using ChangeCallback = std::function<void(int index, const std::string& value)>;
  void set_change_callback(ChangeCallback callback) { change_callback_ = callback; }

private:
  void build_semantic_tree() override;
  void sync_host_semantics() override;
  detail::ComboPopup popup(const Element& elem) const;

  bool handle_key_down(const Event& event, Element& elem);

  const std::string& option_value(int index) const;
  bool option_enabled(int index) const;
  void options_changed();
  void toggle_dropdown(Element& elem);

  std::vector<std::string> options_;
  struct OptionMetadata {
    std::string value;
    bool disabled;
  };
  std::vector<OptionMetadata> metadata_;
  int selected_index_ = -1;
  int hovered_index_ = -1;

  bool expanded_ = false;
  bool disabled_ = false;

  interaction::ListDrag drag_;
  float scroll_offset_ = 0.0f;

  ChangeCallback change_callback_;
};

} // namespace gUIkits

#endif // GUIKITS_SELECT_WIDGET_H
