#pragma once

#include <gUIkits/export.h>

#include <gUIkits/components/desktop_control.h>
#include <gUIkits/detail/widget_transition.h>

namespace gUIkits {

class GUIKITS_API VirtualTreeWidget final : public DesktopControl, public SelectedValueWidget {
public:
  struct Node {
    std::string id, label;
    int depth = 0; // Preorder, roots at zero.
    bool expanded = false;
  };
  struct Row {
    const Node& node;
    float x, y, width, height; // Content after the disclosure button.
    bool selected, hovered;
  };
  using RowPainter = std::function<void(const Element&, RenderCommandList&, const Row&)>;

  // Invalid models leave the current tree intact.
  bool set_nodes(std::vector<Node> nodes);
  bool set_label(const std::string& id, std::string label);
  bool set_expanded(const std::string& id, bool expanded);
  bool set_row_height(float height);
  void set_row_painter(RowPainter painter);
  void invalidate_row(const std::string& id);
  void on_activate(std::function<void(const std::string&)> callback) { activate_ = std::move(callback); }

  std::string selection() const override;
  void select_value(const std::string& id) override;
  int visible_count() const { return static_cast<int>(rows_.size()); }
  float scroll_y() const { return scroll_; }
  const std::vector<Node>& nodes() const { return nodes_; }
  const char* type_name() const override { return "VirtualTreeWidget"; }
  bool measure_intrinsic_size(const Element&, float, float, float&, float&) const override;
  void sync_host_semantics_for_layout(Element&) override;
  void emit_render_commands(const Element&, RenderCommandList&) override;
  bool handle_event(const Event&, Element&) override;
  bool needs_frame_update(const Element&) const override { return disclosure_.active(); }
  void update(float, Element&) override;

private:
  void sync_host_semantics() override;
  void rebuild();
  int index_of(const std::string&) const;
  bool branch(int index) const;
  float limit(float height) const;
  void paint_node(int index);
  void choose(int index, bool user);
  void reveal(float height);
  void toggle(int index);

  std::vector<Node> nodes_;
  std::unordered_map<std::string, int> indices_;
  std::vector<int> parents_, rows_, row_of_;
  float height_ = 24, scroll_ = 0;
  int selected_ = -1, hovered_ = -1;
  int changing_ = -1;
  detail::WidgetTransition disclosure_;
  bool reveal_pending_ = false;
  RowPainter painter_;
  std::function<void(const std::string&)> activate_;
};

} // namespace gUIkits
