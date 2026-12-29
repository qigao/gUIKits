/*
 * gUIkits - TabsWidget
 *
 * Tab navigation with integrated page management.
 * Pages are automatically shown/hidden based on active tab.
 */

#ifndef GUIKITS_TABS_WIDGET_H
#define GUIKITS_TABS_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <gUIkits/detail/widget_transition.h>
#include <string>
#include <vector>
#include <functional>

namespace gUIkits {

// Forward declaration
class GUIKITS_API Element;
class GUIKITS_API RenderCommandList;

class GUIKITS_API TabsWidget : public Widget, public SelectedValueWidget {
public:
  enum class Variant { Underline, Segmented, Floating };

  struct Tab {
    std::string label;
    std::string id;
    // While associated, TabsWidget owns the page's data-state and aria-hidden.
    Element* page = nullptr;
    bool disabled = false;
    std::string icon_path;  // Optional stroke path in a 24 × 24 view box.
  };

  explicit TabsWidget(Variant variant = Variant::Underline);

  void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
  bool handle_event(const Event& event, Element& elem) override;
  void update(float delta_ms, Element& elem) override;
  bool needs_frame_update(const Element& elem) const override;
  bool measure_intrinsic_size(const Element& elem, float available_width,
                              float available_height, float& out_width,
                              float& out_height) const override;
  const char* type_name() const override { return "TabsWidget"; }
  std::string selection() const override { return active_id(); }
  void select_value(const std::string& value) override { set_active_id(value); }
  void attach_document_children(const UiNodeDefinition&, const std::vector<Element*>&) override;
  void visit_page_references(const std::function<void(const Element*)>& visit) const override {
    for (const auto& tab : tabs_) visit(tab.page);
  }
  bool has_page_change_callback() const override { return static_cast<bool>(on_change_); }
  bool paints_host_box() const override { return variant_ == Variant::Underline; }

  // Tab management
  void add_tab(const std::string& label, const std::string& id, Element* page = nullptr, bool disabled = false,
               std::string icon_path = {});
  void remove_tab(const std::string& id);
  void clear_tabs();
  const std::vector<Tab>& tabs() const { return tabs_; }

  // Visible headers start at inset. Off-page entries have zero width.
  // A positive inset reserves the two navigation buttons. Each target is
  // the nearest enabled tab beyond this page, or -1 at a boundary.
  struct HeaderLayout {
    std::vector<float> widths;
    float inset = 0;
    int previous = -1;
    int next = -1;
  };
  HeaderLayout header_layout(const Element& elem) const;
  std::vector<float> header_widths(const Element& elem) const;

  // Page management
  void set_tab_page(int index, Element* page);
  void set_tab_page(const std::string& id, Element* page);
  Element* get_tab_page(int index) const;
  Element* get_tab_page(const std::string& id) const;

  // Active tab
  int active_index() const { return active_index_; }
  void set_active_index(int index);
  const std::string& active_id() const;
  void set_active_id(const std::string& id);

  // Callback (still available for additional logic)
  using ChangeCallback = std::function<void(int index, const std::string& id)>;
  void set_change_callback(ChangeCallback cb) { on_change_ = std::move(cb); }

private:
  void build_semantic_tree() override;
  void sync_host_semantics() override;
  void render_tabs(RenderCommandList& commands, const Element& elem);
  void render_pills(RenderCommandList& commands, const Element& elem);
  void render_indicator(RenderCommandList& commands, const Element& elem);
  void update_page_visibility();

  Variant variant_;
  int pressed_index_ = -1;
  std::vector<Tab> tabs_;
  int active_index_ = 0;
  int hover_index_ = -1;
  void move_indicator(const Element& elem, float x, float width);
  detail::WidgetTransition slide_;
  float from_x_ = 0, from_width_ = 0;
  float last_width_ = -1;
  float indicator_x_ = 0;
  float indicator_width_ = 0;
  float target_indicator_x_ = 0;
  float target_indicator_width_ = 0;
  ChangeCallback on_change_;
};

} // namespace gUIkits

#endif // GUIKITS_TABS_WIDGET_H
