#include <gUIkits/components/virtual_tree_widget.h>
#include <gUIkits/core/element.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_layout.h>
#include <algorithm>
#include <cmath>
#include <limits>

namespace gUIkits {
namespace {
constexpr float indent = 16;
}

bool VirtualTreeWidget::set_nodes(std::vector<Node> nodes) {
  if (nodes.size() > size_t(std::numeric_limits<int>::max())) return false;
  // Frequent refreshes often change only text. Retain the index and scroll offset.
  const bool same_structure = nodes.size() == nodes_.size() &&
      std::equal(nodes.begin(), nodes.end(), nodes_.begin(), [](const Node& a, const Node& b) {
        return a.id == b.id && a.depth == b.depth && a.expanded == b.expanded;
      });
  if (same_structure) {
    for (int i = 0; i < int(nodes.size()); ++i) {
      if (nodes_[i].label == nodes[i].label) continue;
      nodes_[i].label = std::move(nodes[i].label);
      paint_node(i);
    }
    return true;
  }
  std::unordered_map<std::string, int> indices;
  std::vector<int> parents, path;
  for (int i = 0; i < int(nodes.size()); ++i) {
    const auto& n = nodes[i];
    if (n.depth < 0 || n.depth > int(path.size()) || n.id.empty() ||
        !indices.emplace(n.id, i).second) return false;
    path.resize(n.depth);
    parents.push_back(path.empty() ? -1 : path.back());
    path.push_back(i);
  }
  const auto id = selection();
  nodes_ = std::move(nodes);
  parents_ = std::move(parents);
  indices_ = std::move(indices);
  selected_ = index_of(id);
  rebuild();
  return true;
}

bool VirtualTreeWidget::set_label(const std::string& id, std::string label) {
  const int i = index_of(id);
  if (i < 0 || nodes_[i].label == label) return false;
  nodes_[i].label = std::move(label);
  paint_node(i);
  return true;
}

int VirtualTreeWidget::index_of(const std::string& id) const {
  auto it = indices_.find(id);
  return it == indices_.end() ? -1 : it->second;
}

bool VirtualTreeWidget::branch(int i) const {
  return i >= 0 && i + 1 < int(nodes_.size()) && parents_[i + 1] == i;
}

float VirtualTreeWidget::limit(float h) const {
  return std::max(0.f, visible_count() * height_ - h);
}

void VirtualTreeWidget::rebuild() {
  disclosure_.finish();
  changing_ = -1;
  rows_.clear();
  row_of_.assign(nodes_.size(), -1);
  for (int i = 0; i < int(nodes_.size()); ++i) {
    const int parent = parents_[i];
    if (parent >= 0 && (row_of_[parent] < 0 || !nodes_[parent].expanded)) continue;
    row_of_[i] = visible_count();
    rows_.push_back(i);
  }
  while (selected_ >= 0 && row_of_[selected_] < 0) selected_ = parents_[selected_];
  hovered_ = -1;
  if (auto* host = host_element()) scroll_ = std::min(scroll_, limit(host->height()));
  sync_host_semantics();
  repaint();
}

bool VirtualTreeWidget::set_expanded(const std::string& id, bool expanded) {
  const int i = index_of(id);
  if (!branch(i) || nodes_[i].expanded == expanded) return false;
  const float from = i == changing_ ? disclosure_.value() : float(nodes_[i].expanded);
  nodes_[i].expanded = expanded;
  rebuild();
  const auto* host = host_element();
  const float y = row_of_[i] * height_ - scroll_;
  if (host && row_of_[i] >= 0 && y < host->height() && y + height_ > 0) {
    changing_ = i;
    disclosure_.start(host, from, float(expanded));
  }
  return true;
}

void VirtualTreeWidget::update(float, Element& elem) {
  if (!disclosure_.active()) return;
  const float y = row_of_[changing_] * height_ - scroll_;
  const float x = 4 + indent * nodes_[changing_].depth;
  if (y >= elem.height() || y + height_ <= 0 || x >= elem.width()) {
    disclosure_.finish();
    return;
  }
  if (disclosure_.advance(elem)) {
    const float top = std::max(y, 0.f);
    repaint(x, top, std::min(indent, elem.width() - x), std::min(y + height_, elem.height()) - top);
  }
}

bool VirtualTreeWidget::set_row_height(float height) {
  if (!std::isfinite(height) || height < 1 || height == height_) return false;
  height_ = height;
  if (auto* host = host_element()) host->mark_layout_dirty();
  return true;
}

void VirtualTreeWidget::set_row_painter(RowPainter painter) {
  painter_ = std::move(painter);
  repaint();
}

void VirtualTreeWidget::invalidate_row(const std::string& id) { paint_node(index_of(id)); }

void VirtualTreeWidget::paint_node(int i) {
  const auto* host = host_element();
  if (i < 0 || !host || row_of_[i] < 0) return;
  const float y = row_of_[i] * height_ - scroll_;
  const float top = std::max(0.f, y), bottom = std::min(host->height(), y + height_);
  if (bottom > top) repaint(0, top, host->width(), bottom - top);
}

std::string VirtualTreeWidget::selection() const {
  return selected_ < 0 ? std::string{} : nodes_[selected_].id;
}

void VirtualTreeWidget::select_value(const std::string& id) {
  const int i = index_of(id);
  if (i < 0 && !id.empty()) return;
  if (i >= 0 && row_of_[i] < 0) {
    for (int p = parents_[i]; p >= 0; p = parents_[p]) nodes_[p].expanded = true;
    rebuild();
  }
  choose(i, false);
}

void VirtualTreeWidget::choose(int i, bool user) {
  const int previous = selected_;
  selected_ = i;
  const float old = scroll_;
  const auto* host = host_element();
  reveal_pending_ = i >= 0 && (!host || host->height() <= 0);
  if (i >= 0 && !reveal_pending_) reveal(host->height());
  if (scroll_ != old) {
    hovered_ = -1;
    repaint();
  } else if (previous != i) {
    paint_node(previous);
    paint_node(i);
  }
  if (previous != i) {
    sync_host_semantics();
    if (user) emit_host_change(selection());
  }
}

void VirtualTreeWidget::reveal(float view_height) {
  const float top = row_of_[selected_] * height_;
  if (top < scroll_ || view_height < height_) scroll_ = top;
  else if (top + height_ > scroll_ + view_height) scroll_ = top + height_ - view_height;
}

void VirtualTreeWidget::toggle(int i) {
  const int old = selected_;
  set_expanded(nodes_[i].id, !nodes_[i].expanded);
  if (old != selected_) emit_host_change(selection());
}

void VirtualTreeWidget::sync_host_semantics() {
  set_host_attribute("role", "tree");
  set_host_attribute("data-selected", selection());
  set_host_attribute("data-visible-count", std::to_string(visible_count()));
}

void VirtualTreeWidget::sync_host_semantics_for_layout(Element& elem) {
  scroll_ = std::min(scroll_, limit(elem.height()));
  if (reveal_pending_ && selected_ >= 0 && elem.height() > 0) {
    reveal(elem.height());
    reveal_pending_ = false;
  }
}

bool VirtualTreeWidget::measure_intrinsic_size(const Element&, float, float,
                                                float& w, float& h) const {
  w = 200;
  h = 8 * height_;
  return true;
}

void VirtualTreeWidget::emit_render_commands(const Element& elem, RenderCommandList& out) {
  if (elem.width() <= 0 || elem.height() <= 0) return;
  const auto& style = elem.computed_style();
  const auto selected = style.get_variable_color("--tree-selected", {.2f, .47f, .9f, .25f});
  const auto hover = style.get_variable_color("--tree-hover", {.5f, .5f, .5f, .15f});
  const int first = int(scroll_ / height_);
  for (int r = first; r < visible_count(); ++r) {
    const float y = r * height_ - scroll_;
    if (y >= elem.height()) break;
    const int i = rows_[r];
    const auto& n = nodes_[i];
    const float x = 4 + indent * n.depth;
    const float baseline = y + height_ / 2 + style.font_size * .35f;
    out.save();
    const float top = std::max(0.f, y);
    out.clip_rect(0, top, elem.width(), std::min(elem.height(), y + height_) - top);
    if (i == selected_ || i == hovered_)
      out.draw_rect(0, y, elem.width(), height_, 0, Paint::solid(i == selected_ ? selected : hover),
                    Paint::none(), 0);
    if (branch(i)) {
      const float open = i == changing_ ? disclosure_.value() : float(n.expanded);
      const float cy = y + height_ / 2;
      const float radius = std::min(4.f, height_ * .3f);
      const auto ink = Paint::solid(style.text_color);
      out.draw_rect(x + 6 - radius, cy - .75f, 2 * radius, 1.5f, .5f, ink, Paint::none(), 0);
      const float stem = radius * (1 - open);
      if (stem > 0)
        out.draw_rect(x + 5.25f, cy - stem, 1.5f, 2 * stem, .5f, ink, Paint::none(), 0);
    }
    if (x + indent < elem.width()) {
      Row row{n, x + indent, y, elem.width() - x - indent, height_, i == selected_, i == hovered_};
      if (painter_) painter_(elem, out, row);
      else emit_segmented_text_line(out, &style, n.label, row.x, baseline, style.text_color);
    }
    out.restore();
  }
}

bool VirtualTreeWidget::handle_event(const Event& event, Element& elem) {
  if (elem.has_state("disabled") || rows_.empty()) return false;
  if (event.type == EventType::KeyDown) {
    if (event.mods & (int(KeyMod::Control) | int(KeyMod::Alt) | int(KeyMod::Super))) return false;
    const int r = selected_ >= 0 ? row_of_[selected_] : -1;
    const int page = std::max(1, int(elem.height() / height_));
    switch (event.key) {
    case KeyCode::Home: choose(rows_.front(), true); break;
    case KeyCode::End: choose(rows_.back(), true); break;
    case KeyCode::Up: choose(rows_[std::max(0, r - 1)], true); break;
    case KeyCode::Down: choose(rows_[std::min(visible_count() - 1, r + 1)], true); break;
    case KeyCode::PageUp: choose(rows_[std::max(0, r - page)], true); break;
    case KeyCode::PageDown: choose(rows_[std::min(visible_count() - 1, r + page)], true); break;
    case KeyCode::Left:
      if (branch(selected_) && nodes_[selected_].expanded) toggle(selected_);
      else if (selected_ >= 0 && parents_[selected_] >= 0) choose(parents_[selected_], true);
      break;
    case KeyCode::Right:
      if (branch(selected_)) {
        if (nodes_[selected_].expanded) choose(selected_ + 1, true);
        else toggle(selected_);
      }
      break;
    case KeyCode::Enter:
      if (selected_ < 0) return false;
      if (!event.repeat) {
        if (activate_) activate_(selection());
        else if (branch(selected_)) toggle(selected_);
        else emit_host_submit(selection());
      }
      break;
    default: return false;
    }
    return true;
  }
  const auto p = detail::css_render_to_local(&elem, graphics::Vec2(event.x, event.y));
  const bool inside = p.x >= 0 && p.x < elem.width() && p.y >= 0 && p.y < elem.height();
  if (inside && event.type == EventType::MouseWheel && std::isfinite(event.delta_y)) {
    const float next = std::clamp(scroll_ - event.delta_y * height_, 0.f, limit(elem.height()));
    if (next != scroll_) {
      scroll_ = next;
      hovered_ = -1;
      repaint();
    }
    return true;
  }
  const int r = inside ? int((p.y + scroll_) / height_) : -1;
  const int i = r >= 0 && r < visible_count() ? rows_[r] : -1;
  if (event.type == EventType::MouseMove || event.type == EventType::MouseLeave) {
    const int next = event.type == EventType::MouseLeave ? -1 : i;
    if (next != hovered_) {
      paint_node(hovered_);
      hovered_ = next;
      paint_node(hovered_);
    }
  }
  if (event.type != EventType::MouseDown || event.button != MouseButton::Left || i < 0) return false;
  const float offset = p.x - (4 + indent * nodes_[i].depth);
  if (branch(i) && offset >= 0 && offset < indent) toggle(i);
  else choose(i, true);
  return true;
}

} // namespace gUIkits
