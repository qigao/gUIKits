#include <gUIkits/components/popup_menu_widget.h>
#include <gUIkits/core/box.h>
#include <stdexcept>
#include <utility>

namespace gUIkits {

void PopupMenu::add(std::string title, std::string hint, Action action) {
  rows.push_back({std::to_string(rows.size()), std::move(title), std::move(hint)});
  actions.push_back(std::move(action));
}

void PopupMenu::command(std::string title, std::string hint, std::string id) {
  rows.push_back({std::move(id), std::move(title), std::move(hint)});
  actions.emplace_back();
}

void PopupMenu::submenu(std::string title, Builder build) {
  add(std::move(title), "\xe2\x96\xb8", {});
  branches.resize(rows.size());
  branches.back() = std::move(build);
}

PopupMenuWidget::PopupMenuWidget() {
  on_select([this](int index, const Item&) { activate(index); });
}

void PopupMenuWidget::sync_host_semantics() {
  set_host_attribute("role", "menu");
  const int selected = selected_index();
  set_host_attribute("aria-activedescendant", selected >= 0 ? items()[selected].id : "");
  set_host_boolean_attribute("aria-expanded", open_index_ >= 0);
}

PopupMenuWidget& PopupMenuWidget::root() {
  auto* menu = this;
  while (menu->parent_) menu = menu->parent_;
  return *menu;
}

void PopupMenuWidget::set_submenu(PopupMenuWidget& child) {
  if (&child == &root() || child.parent_ || child_)
    throw std::invalid_argument("Popup hosts must form a single chain");
  child_ = &child;
  child.parent_ = this;
}

void PopupMenuWidget::open(PopupMenu menu, Element& viewport, float x, float y, DesktopCommands* commands) {
  auto* focused = viewport.owner_box_->focused_element();
  if (focused != host_element()) origin_ = focused;
  viewport_ = &viewport;
  commands_ = commands;
  show(std::move(menu), x, y, true);
}

void PopupMenuWidget::show(PopupMenu menu, float x, float y, bool focus) {
  collapse();
  auto& host = *host_element();
  auto& viewport = *root().viewport_;
  const float available = std::max(1.f, viewport.height() - 8.f);
  const float height = std::min({max_height, available, float(menu.rows.size()) * row_height + 2.f});
  width_ = std::min(preferred_width, std::max(1.f, viewport.width() - 8.f));
  if (parent_ && x + width_ > viewport.width() - 4.f) x = parent_->x_ - width_ + 2.f;
  x_ = std::clamp(x, 4.f, std::max(4.f, viewport.width() - width_ - 4.f));
  y_ = std::clamp(y, 4.f, std::max(4.f, viewport.height() - height - 4.f));
  auto px = [&](const char* key, float value) { host.set_custom_property(key, std::to_string(value) + "px"); };
  px("--menu-x", x_);
  px("--menu-y", y_);
  px("--menu-width", width_);
  px("--menu-height", height);
  host.set_custom_property("--listview-item-height", std::to_string(row_height));
  actions_ = std::move(menu.actions);
  branches_ = std::move(menu.branches);
  clear();
  set_items(std::move(menu.rows));
  index_ = std::max(0, selected_index());
  if (presenting) presenting(items());
  host.toggle_class("hidden", false);
  set_host_presence_attribute("hidden", false);
  if (focus) host.owner_box_->set_focus(&host);
}

void PopupMenuWidget::collapse() {
  if (open_index_ < 0) return;
  open_index_ = -1;
  child_->close();
  sync_host_semantics();
  repaint();
  if (branch_closed) branch_closed();
}

void PopupMenuWidget::close() {
  auto* box = host_element()->owner_box_;
  bool restore = false;
  if (!parent_ && origin_) {
    for (auto* level = this; level; level = level->child_)
      if (box->focused_element() == level->host_element()) restore = true;
  }
  collapse();
  actions_.clear();
  branches_.clear();
  host_element()->toggle_class("hidden", true);
  set_host_presence_attribute("hidden", true);
  auto* origin = std::exchange(origin_, nullptr);
  if (restore) box->set_focus(origin->is_effectively_visible() ? origin : nullptr);
}

bool PopupMenuWidget::has_submenu(int index) const {
  return child_ && index >= 0 && index < int(branches_.size()) && branches_[index];
}

bool PopupMenuWidget::enabled(int index) const {
  if (index < 0 || index >= int(items().size())) return false;
  const auto* commands = commands_;
  const auto* cmd = commands ? commands->find(items()[index].id) : nullptr;
  return !cmd || cmd->enabled;
}

void PopupMenuWidget::select(int index) {
  if (index < 0 || index >= int(items().size())) return;
  if (open_index_ != index) collapse();
  index_ = index;
  for (int i = 0; i < int(items().size()); ++i) items()[i].selected = i == index;
  scroll_to_item(index);
  repaint();
}

void PopupMenuWidget::expand(int index, bool focus) {
  if (!has_submenu(index) || !enabled(index)) { collapse(); return; }
  if (open_index_ == index) {
    if (focus) host_element()->owner_box_->set_focus(child_->host_element());
    return;
  }
  collapse();
  auto menu = branches_[index]();
  if (menu.rows.empty()) return;
  open_index_ = index;
  child_->commands_ = commands_;
  child_->show(std::move(menu), x_ + width_ - 2.f, y_ + row_top(index), focus);
  sync_host_semantics();
  repaint();
}

void PopupMenuWidget::activate(int index) {
  if (!enabled(index)) return;
  index_ = index;
  if (has_submenu(index)) { expand(index, true); return; }
  auto& owner = root();
  const auto id = items()[index].id;
  auto action = index < int(actions_.size()) ? actions_[index] : PopupMenu::Action{};
  auto* commands = owner.commands_;
  owner.close();
  if (owner.dismissed) owner.dismissed();
  if (action) action();
  else if (commands) commands->invoke(id);
}

bool PopupMenuWidget::handle_event(const Event& event, Element& host) {
  if (event.type == EventType::KeyDown) {
    const auto key = event.key;
    if (key == KeyCode::Escape || (key == KeyCode::Left && parent_)) {
      if (parent_) {
        parent_->collapse();
        host.owner_box_->set_focus(parent_->host_element());
      } else {
        close();
        if (cancelled) cancelled();
      }
      return true;
    }
    if (key == KeyCode::Right) { expand(index_, true); return true; }
    if (key == KeyCode::Enter || key == KeyCode::KeypadEnter || key == KeyCode::Space) {
      if (!event.repeat) activate(index_);
      return true;
    }
    if (key == KeyCode::Down || key == KeyCode::Up || key == KeyCode::Home || key == KeyCode::End) {
      const int step = key == KeyCode::Down || key == KeyCode::Home ? 1 : -1;
      int i = key == KeyCode::Home ? -1 : key == KeyCode::End ? int(items().size()) : index_;
      for (i += step; i >= 0 && i < int(items().size()); i += step)
        if (enabled(i)) { select(i); break; }
      return true;
    }
  }
  if (event.type == EventType::MouseDown && event.button == MouseButton::Right && context_menu) {
    const auto point = detail::css_render_to_local(&host, {event.x, event.y});
    const int index = row_at(point.y);
    if (enabled(index)) {
      select(index);
      const auto item = items()[index];
      context_menu(item, event.x, event.y);
      return true;
    }
  }
  const int previous = hovered_row();
  const bool handled = ListViewWidget::handle_event(event, host);
  if (event.type == EventType::MouseMove && hovered_row() != previous && !wants_mouse_capture())
    expand(hovered_row(), false);
  if (event.type == EventType::MouseWheel || wants_mouse_capture()) collapse();
  return handled;
}

} // namespace gUIkits
