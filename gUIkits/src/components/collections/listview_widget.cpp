#include <gUIkits/components/listview_widget.h>
#include <string_view>
#include <unordered_map>

namespace gUIkits {

void ListViewWidget::begin_reorder(const std::vector<Item>& next) {
  auto* host = host_element();
  if (!host || dragging_ || view_height_ <= 0 || items_.size() != next.size()) {
    reorder_.finish();
    return;
  }
  // Retain positions for just the current viewport. Label-only updates leave
  // the current trajectory alone, even during a high-frequency refresh.
  const int first = int(scroll_y_ / item_h_);
  const int end = std::min(int(items_.size()), int(std::ceil((scroll_y_ + view_height_) / item_h_)));
  if (first >= end || std::equal(items_.begin() + first, items_.begin() + end,
      next.begin() + first, [](const Item& a, const Item& b) { return a.id == b.id; })) return;

  hover_index_ = -1;
  std::unordered_map<std::string_view, float> previous;
  for (int i = first; i < end; ++i) {
    if (items_[i].id.empty() || !previous.emplace(items_[i].id, row_y(i)).second) {
      reorder_.finish();
      return;
    }
  }
  // Don't animate a data replacement or bring invisible items into the clip.
  reorder_.finish();
  first_moving_ = first;
  offsets_.clear();
  bool moved = false;
  for (int i = first; i < end; ++i) {
    const auto it = previous.find(next[i].id);
    if (it == previous.end()) return;
    const float delta = it->second - row_y(i);
    offsets_.push_back(delta);
    if (delta != 0) moved = true;
    previous.erase(it);
  }
  if (moved) reorder_.start(host);
}

void ListViewWidget::update(float delta_ms, Element& elem) {
  if (const int row = hover_delay_.advance(delta_ms); row >= 0) set_hover(row);
  if (!reorder_.advance(elem)) return;
  const float top = std::max(0.f, first_moving_ * item_h_ - scroll_y_);
  const float end = std::min(view_height_, (first_moving_ + offsets_.size()) * item_h_ - scroll_y_);
  repaint(0, top, view_width_, end - top);
}

} // namespace gUIkits
