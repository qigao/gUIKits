/*
 * gUIkits - TreeWidget Implementation
 */

#include <gUIkits/components/tree_widget.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include "components/common/part_style.h"
#include <gUIkits/text_layout.h>
#include <algorithm>
#include <graphics/svg_path_format.h>
#include <functional>

namespace gUIkits {

namespace {

struct TreeBridgeStats {
  size_t node_count = 0;
  size_t expanded_count = 0;
};

void accumulate_tree_stats(const std::vector<std::shared_ptr<TreeNode>>& nodes,
                           TreeBridgeStats& stats) {
  for (const auto& node : nodes) {
    if (!node) {
      continue;
    }
    ++stats.node_count;
    if (node->expanded) {
      ++stats.expanded_count;
    }
    accumulate_tree_stats(node->children, stats);
  }
}

bool subtree_contains(TreeNode* root, const TreeNode* target) {
  if (!root || !target) {
    return false;
  }
  if (root == target) {
    return true;
  }
  for (const auto& child : root->children) {
    if (subtree_contains(child.get(), target)) {
      return true;
    }
  }
  return false;
}

void sync_tree_host(Element* host,
                    const std::vector<std::shared_ptr<TreeNode>>& roots,
                    const TreeNode* selected) {
  if (!host) {
    return;
  }

  TreeBridgeStats stats;
  accumulate_tree_stats(roots, stats);
  const bool has_selection = selected != nullptr;

  host->set_attribute("role", "tree");
  host->set_attribute("data-state", stats.node_count == 0
                                        ? "empty"
                                        : has_selection ? "selected"
                                                        : stats.expanded_count > 0
                                                              ? "expanded"
                                                              : "idle");
  host->set_attribute("data-node-count", std::to_string(stats.node_count));
  host->set_attribute("data-expanded-count",
                      std::to_string(stats.expanded_count));
  host->set_attribute("data-selected-count", has_selection ? "1" : "0");
  host->set_attribute("aria-multiselectable", "false");

  if (has_selection) {
    host->set_attribute("data-selected-id", selected->id);
    host->set_attribute("aria-activedescendant", selected->id);
  } else {
    host->remove_attribute("data-selected-id");
    host->remove_attribute("aria-activedescendant");
  }

  host->set_state("selected", has_selection);
  host->set_state("open", stats.expanded_count > 0);
}

} // namespace

TreeWidget::TreeWidget() = default;

void TreeWidget::build_semantic_tree() {
  for (const char* name : {"row", "selection", "highlight", "arrow"})
    detail::virtual_part(create_part("tree-part", name));
}

void TreeWidget::sync_host_semantics() {
  sync_tree_host(host_element(), roots_, selected_);
}

float TreeWidget::row_height() const { return detail::part_height(part("row"), 32); }
float TreeWidget::indent() const { return detail::part_width(part("arrow"), 20); }

std::shared_ptr<TreeNode> TreeWidget::add_node(const std::string& id, const std::string& label, TreeNode* parent) {
  auto node = std::make_shared<TreeNode>();
  node->id = id;
  node->label = label;
  node->parent = parent;

  if (parent) {
    parent->children.push_back(node);
  } else {
    roots_.push_back(node);
  }
  dirty_ = true;
  sync_tree_host(host_element(), roots_, selected_);
  return node;
}

void TreeWidget::remove_node(const std::string& id) {
  auto remove_from = [&](std::vector<std::shared_ptr<TreeNode>>& nodes) -> bool {
    for (auto it = nodes.begin(); it != nodes.end(); ++it) {
      if ((*it)->id == id) {
        TreeNode* removed = it->get();
        if (subtree_contains(removed, changing_)) {
          changing_ = nullptr;
          disclosure_.finish();
        }
        if (subtree_contains(removed, selected_)) {
          selected_ = nullptr;
        }
        if (subtree_contains(removed, hover_)) {
          hover_ = nullptr;
        }
        nodes.erase(it);
        return true;
      }
    }
    return false;
  };

  if (remove_from(roots_)) {
    dirty_ = true;
    sync_tree_host(host_element(), roots_, selected_);
    return;
  }

  for (auto& root : roots_) {
    std::function<bool(TreeNode*)> search = [&](TreeNode* node) -> bool {
      if (remove_from(node->children)) return true;
      for (auto& child : node->children) {
        if (search(child.get())) return true;
      }
      return false;
    };
    if (search(root.get())) {
      dirty_ = true;
      sync_tree_host(host_element(), roots_, selected_);
      return;
    }
  }
}

void TreeWidget::clear() {
  disclosure_.finish();
  changing_ = nullptr;
  roots_.clear();
  scroll_y_ = 0;
  selected_ = nullptr;
  hover_ = nullptr;
  dirty_ = true;
  sync_tree_host(host_element(), roots_, selected_);
}

TreeNode* TreeWidget::find_node(const std::string& id, TreeNode* root) {
  if (!root) {
    for (auto& r : roots_) {
      if (r->id == id) return r.get();
      auto found = find_node(id, r.get());
      if (found) return found;
    }
    return nullptr;
  }

  for (auto& child : root->children) {
    if (child->id == id) return child.get();
    auto found = find_node(id, child.get());
    if (found) return found;
  }
  return nullptr;
}

void TreeWidget::set_selected(const std::string& id) {
  selected_ = find_node(id);
  dirty_ = true;
  sync_tree_host(host_element(), roots_, selected_);
}

void TreeWidget::expand(const std::string& id) {
  set_expanded(find_node(id), true);
}

void TreeWidget::collapse(const std::string& id) {
  set_expanded(find_node(id), false);
}

void TreeWidget::toggle(const std::string& id) {
  if (auto* node = find_node(id)) set_expanded(node, !node->expanded);
}

void TreeWidget::set_expanded(TreeNode* node, bool expanded) {
  if (!node || node->expanded == expanded) return;
  const float from = changing_ == node && disclosure_.active() ? disclosure_.value() : float(node->expanded);
  node->expanded = expanded;
  changing_ = node;
  disclosure_.start(node->children.empty() ? nullptr : host_element(), from, float(expanded), part("arrow"));
  dirty_ = true;
  sync_host_semantics();
  if (auto* host = host_element()) host->mark_paint_dirty();
}

void TreeWidget::update(float, Element& elem) {
  if (disclosure_.advance(elem)) elem.mark_paint_dirty();
}

void TreeWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
  const float line = detail::part_stroke(&elem, 0);
  commands.draw_rect(0, 0, elem.width(), elem.height(), detail::part_radius(&elem, 4),
                     Paint::solid(detail::part_fill(&elem, Color::White)),
                     line > 0 ? Paint::solid(elem.computed_style().border_color) : Paint::none(), line);
  if (row_height() <= 0) return;
  commands.save();
  commands.clip_rect(0, 0, elem.width(), elem.height());
  float y = -scroll_y_;
  for (auto& root : roots_) {
    render_node(commands, elem, root.get(), y, 0);
  }
  commands.restore();
}

void TreeWidget::render_node(RenderCommandList& commands, const Element& elem, TreeNode* node, float& y, int depth) {
  const float height = row_height();
  if (y >= elem.height()) return;
  if (y + height > 0) {
    const auto* style = &elem.computed_style();
    const auto* state = node == selected_ ? part("selection") : node == hover_ ? part("highlight") : nullptr;
    const auto ink = detail::part_ink(part("row"), detail::control_ink(*style, Color::Black));
    const auto text_color = detail::part_ink(state, ink);
    const float x = depth * indent() + 8;
    if (node == selected_ || node == hover_) {
      const Color fill = node == selected_ ? Color{.94f, .96f, 1, 1} : Color{.98f, .98f, .98f, 1};
      commands.draw_rect(0, y, elem.width(), height, detail::part_radius(state, 0),
                         Paint::solid(detail::part_fill(state, fill)), Paint::none(), 0);
    }
    if (!node->children.empty()) {
      float ax = x + 4, ay = y + height / 2;
      char path[128];
      const bool rotating = node == changing_ && disclosure_.active();
      if (rotating) {
        commands.save();
        commands.translate(ax, ay);
        commands.rotate(90 * disclosure_.value());
        ax = ay = 0;
      }
      if (node->expanded && !rotating) {
        gUIkits::graphics::format_svg_path(path, sizeof(path), "M %.4g %.4g L %.4g %.4g L %.4g %.4g",
                 ax - 4, ay - 2, ax, ay + 3, ax + 4, ay - 2);
      } else {
        gUIkits::graphics::format_svg_path(path, sizeof(path), "M %.4g %.4g L %.4g %.4g L %.4g %.4g",
                 ax - 2, ay - 4, ax + 3, ay, ax - 2, ay + 4);
      }
      if (commands.capabilities().path_drawing) {
        commands.stroke_path(path, Paint::solid(detail::part_ink(part("arrow"), {.39f, .39f, .39f, 1})), 1.5f);
      }
      if (rotating) commands.restore();
    }
    if (style) {
      const auto text_block = layout_text_block(
          style, node->label, x + 12.0f, y,
          std::max(0.0f, elem.width() - x - 20.0f), height, text_color,
          TextVerticalAlign::Middle);
      emit_text_block(commands, text_block);
    }
  }

  y += height;

  if (node->expanded) {
    for (auto& child : node->children) {
      render_node(commands, elem, child.get(), y, depth + 1);
    }
  }
}

TreeNode* TreeWidget::hit_test(float y, TreeNode* root, float& current_y, int depth) {
  const float height = row_height();
  if (y >= current_y && y < current_y + height) {
    return root;
  }
  current_y += height;

  if (root->expanded) {
    for (auto& child : root->children) {
      auto hit = hit_test(y, child.get(), current_y, depth + 1);
      if (hit) return hit;
    }
  }
  return nullptr;
}

bool TreeWidget::handle_event(const Event& event, Element& elem) {
  const gUIkits::graphics::Vec2 local_pos =
      detail::css_render_to_local(&elem, gUIkits::graphics::Vec2(event.x, event.y));
  const float height = row_height();
  const bool inside = local_pos.x >= 0 && local_pos.x < elem.width() &&
                      local_pos.y >= 0 && local_pos.y < elem.height();
  if (event.type == EventType::MouseLeave || !inside || height <= 0 || elem.has_state("disabled")) {
    if (hover_) { hover_ = nullptr; elem.mark_paint_dirty(); }
    return false;
  }
  float local_y = local_pos.y + scroll_y_;

  if (event.type == EventType::MouseDown && event.button == MouseButton::Left) {
    float current_y = 0;
    for (auto& root : roots_) {
      auto hit = hit_test(local_y, root.get(), current_y, 0);
      if (hit) {
        float local_x = local_pos.x;
        int depth = 0;
        for (auto p = hit->parent; p; p = p->parent) depth++;
        float arrow_x = depth * indent() + 8;

        if (!hit->children.empty() && local_x >= arrow_x && local_x < arrow_x + 16) {
          set_expanded(hit, !hit->expanded);
          return true;
        } else {
          selected_ = hit;
          const auto id = hit->id;
          if (on_select_) on_select_(hit);
          emit_host_change(id);
        }
        dirty_ = true;
        sync_tree_host(host_element(), roots_, selected_);
        elem.mark_paint_dirty();
        return true;
      }
    }
  }

  if (event.type == EventType::MouseMove) {
    float current_y = 0;
    TreeNode* new_hover = nullptr;
    for (auto& root : roots_) {
      new_hover = hit_test(local_y, root.get(), current_y, 0);
      if (new_hover) break;
    }
    if (new_hover != hover_) {
      hover_ = new_hover;
      elem.mark_paint_dirty();
    }
  }

  if (event.type == EventType::MouseWheel) {
    float total_height = 0;
    std::function<void(TreeNode*)> count = [&](TreeNode* n) {
      total_height += height;
      if (n->expanded) for (auto& c : n->children) count(c.get());
    };
    for (auto& r : roots_) count(r.get());

    float max_scroll = std::max(0.0f, total_height - elem.height());
    const float next = std::clamp(scroll_y_ - event.delta_y * 30, 0.0f, max_scroll);
    if (scroll_y_ != next) {
      scroll_y_ = next;
      elem.mark_paint_dirty();
    }
    return true;
  }

  return false;
}


} // namespace gUIkits
