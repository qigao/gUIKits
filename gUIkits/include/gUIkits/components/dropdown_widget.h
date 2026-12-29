#ifndef GUIKITS_DROPDOWN_WIDGET_H
#define GUIKITS_DROPDOWN_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <gUIkits/interaction/list_drag.h>
#include <string>
#include <string_view>
#include <vector>
#include <functional>

namespace gUIkits {

class GUIKITS_API RenderCommandList;

namespace detail { struct ComboPopup; }

// The trigger owns label and arrow. The virtual list shares popup, option,
// highlight, selection and disabled-option styles across all rows.
class GUIKITS_API DropdownWidget : public Widget, public SelectedValueWidget {
public:
  struct Option {
    std::string label;
    std::string value;
    bool disabled = false;
  };

  explicit DropdownWidget(const std::string& placeholder = "Select...");

  void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
  void emit_overlay_commands(const Element& elem, RenderCommandList& commands) override;
  bool has_overlay() const override { return open_; }
  bool handle_event(const Event& event, Element& elem) override;
  bool needs_frame_update(const Element&) const override { return false; }
  void sync_host_semantics_for_layout(Element& elem) override;
  bool emit_part_render_commands(const Element& host, const Element& child,
                                 std::string_view name, RenderCommandList& commands) override;
  const char* type_name() const override { return "DropdownWidget"; }
  std::string selection() const override { return selected_value(); }
  void select_value(const std::string& value) override { set_selected_value(value); }
  bool paints_host_box() const override { return true; }
  bool wants_mouse_capture() const override { return open_; }

  // Options
  void add_option(const std::string& label, const std::string& value, bool disabled = false);
  void clear_options();
  const std::vector<Option>& options() const { return options_; }

  // Selection
  const std::string& selected_value() const { return selected_value_; }
  void set_selected_value(const std::string& value);
  int selected_index() const { return selected_index_; }
  void set_selected_index(int index);

  // Placeholder
  const std::string& placeholder() const { return placeholder_; }
  void set_placeholder(const std::string& p);

  // State
  bool is_open() const { return open_; }
  void open();
  void close();
  void toggle();

  // Callback
  using ChangeCallback = std::function<void(const std::string& value)>;
  void set_change_callback(ChangeCallback cb) { on_change_ = std::move(cb); }

private:
  void build_semantic_tree() override;
  void sync_host_semantics() override;
  detail::ComboPopup popup(const Element& elem) const;

  std::string placeholder_;
  std::vector<Option> options_;
  std::string selected_value_;
  int selected_index_ = -1;
  int hover_index_ = -1;
  bool open_ = false;
  interaction::ListDrag drag_;
  float scroll_offset_ = 0;
  ChangeCallback on_change_;
};

} // namespace gUIkits

#endif // GUIKITS_DROPDOWN_WIDGET_H
