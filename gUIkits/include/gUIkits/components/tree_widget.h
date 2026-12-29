/*
 * gUIkits - TreeWidget
 *
 * Tree view - 使用 RenderCommandList 渲染
 */

#ifndef GUIKITS_TREE_WIDGET_H
#define GUIKITS_TREE_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <gUIkits/detail/widget_transition.h>
#include <string>
#include <vector>
#include <functional>
#include <memory>

namespace gUIkits {

class GUIKITS_API RenderCommandList;

struct TreeNode {
  std::string id;
  std::string label;
  bool expanded = false;
  std::vector<std::shared_ptr<TreeNode>> children;
  TreeNode* parent = nullptr;
};

class GUIKITS_API TreeWidget : public Widget {
public:
  TreeWidget();
  bool paints_host_box() const override { return true; }

  void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
  bool handle_event(const Event& event, Element& elem) override;
  bool needs_frame_update(const Element&) const override { return disclosure_.active(); }
  void update(float, Element&) override;
  const char* type_name() const override { return "TreeWidget"; }

  std::shared_ptr<TreeNode> add_node(const std::string& id, const std::string& label, TreeNode* parent = nullptr);
  void remove_node(const std::string& id);
  void clear();

  TreeNode* selected_node() const { return selected_; }
  void set_selected(const std::string& id);
  void expand(const std::string& id);
  void collapse(const std::string& id);
  void toggle(const std::string& id);

  using SelectCallback = std::function<void(TreeNode* node)>;
  void set_select_callback(SelectCallback cb) { on_select_ = std::move(cb); }

private:
  void build_semantic_tree() override;
  float row_height() const;
  float indent() const;
  void sync_host_semantics() override;
  void set_expanded(TreeNode*, bool expanded);
  void render_node(RenderCommandList& commands, const Element& elem, TreeNode* node, float& y, int depth);
  TreeNode* find_node(const std::string& id, TreeNode* root = nullptr);
  TreeNode* hit_test(float y, TreeNode* root, float& current_y, int depth);

  std::vector<std::shared_ptr<TreeNode>> roots_;
  TreeNode* selected_ = nullptr;
  TreeNode* hover_ = nullptr;
  TreeNode* changing_ = nullptr;
  detail::WidgetTransition disclosure_;
  float scroll_y_ = 0;
  SelectCallback on_select_;
};

} // namespace gUIkits

#endif // GUIKITS_TREE_WIDGET_H
