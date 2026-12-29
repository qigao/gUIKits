#include <gUIkits/components/command_bar_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/components/button_widget.h>
#include <gUIkits/detail/css_render_transform.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace gUIkits {
namespace {
constexpr float grip = 12, handle = 6;

int advance(int index, int direction, int count) {
  if (index < 0) return direction > 0 ? 0 : count - 1;
  return (index + direction + count) % count;
}
}

CommandBarWidget::CommandBarWidget(std::shared_ptr<DesktopCommands> commands, std::vector<Item> items)
    : CommandBarWidget(std::move(commands), Kind::Toolbar, {{"", std::move(items)}}) {}

CommandBarWidget::CommandBarWidget(std::shared_ptr<DesktopCommands> commands, Kind kind,
                                   std::vector<Band> bands)
    : bands_(std::move(bands)), kind_(kind), commands_(std::move(commands)) {
  if (!commands_) throw std::invalid_argument("CommandBarWidget requires a command table");
  subscription_ = commands_->observe([this](const std::string& id, bool label_changed) {
    changed(id, label_changed);
  });
}

const char* MenuBarWidget::type_name() const { return "MenuBarWidget"; }
const char* ReBarWidget::type_name() const { return "ReBarWidget"; }

void CommandBarWidget::sync_host_semantics() {
  set_host_attribute("role", kind_ == Kind::MenuBar ? "menubar" : "toolbar");
  if (uses_children()) {
    auto* host = host_element();
    if (host && !host->attribute("aria-orientation"))
      set_host_attribute("aria-orientation", "horizontal");
    return;
  }
  set_host_attribute("aria-orientation", "horizontal");
  set_host_boolean_attribute("aria-expanded", has_overlay());
}

void CommandBarWidget::invalidate_layout() {
  hit_layout_.reset();
  if (auto* host = host_element()) host->mark_layout_dirty();
}

void CommandBarWidget::sync_host_semantics_for_layout(Element&) {
  hit_layout_.reset();
  sync_host_semantics();
}

void CommandBarWidget::changed(const std::string& id, bool label_changed) {
  auto* host = host_element();
  if (!host) return;
  if (uses_children()) {
    if (!host->owner_box_) return;
    auto* child = host->owner_box_->get_by_id(id);
    if (!child) return;
    for (auto* parent = child->parent_elem(); parent; parent = parent->parent_elem()) {
      if (parent != host) continue;
      if (auto* button = child->widget_as<ButtonWidget>()) {
        const auto* command = commands_->find(id);
        if (command && button->is_disabled() == command->enabled) button->set_disabled(!command->enabled);
      }
      break;
    }
    return;
  }
  int index = 0;
  bool button = false, menu = false;
  for (const auto& band : bands_) {
    for (const auto& item : band.items) {
      if (item.command == id) button = true;
      if (index == open_ && std::find(item.menu.begin(), item.menu.end(), id) != item.menu.end())
        menu = true;
      ++index;
    }
  }
  if (button && label_changed) invalidate_layout();
  if (menu || (button && has_overlay())) {
    refresh_popup(*host, hit_layout(*host).slots[open_]);
    host->mark_paint_dirty();
  } else if (button && !label_changed) {
    const auto& geometry = hit_layout(*host);
    for (const auto& slot : geometry.slots)
      if (slot.item->command == id) repaint(slot.x, 0, slot.width, host->height());
  }
}

bool CommandBarWidget::insert_band(Band band) {
  if (band.id.empty() || band.items.empty() || !std::isfinite(band.width) || band.width < 0)
    return false;
  for (const auto& other : bands_) if (other.id == band.id) return false;
  bands_.push_back(std::move(band));
  invalidate_layout();
  return true;
}

bool CommandBarWidget::reorder(size_t from, size_t to) {
  if (from >= bands_.size() || to >= bands_.size() || from == to) return false;
  reset();
  auto band = std::move(bands_[from]);
  bands_.erase(bands_.begin() + from);
  bands_.insert(bands_.begin() + to, std::move(band));
  hit_layout_.reset();
  repaint();
  return true;
}

bool ReBarWidget::dock_band(size_t index, ReBarWidget& destination) {
  if (index >= bands_.size() || &destination.commands() != &commands() ||
      !destination.add_band(bands_[index])) return false;
  reset();
  bands_.erase(bands_.begin() + index);
  invalidate_layout();
  return true;
}

bool CommandBarWidget::resize(size_t index, float width) {
  if (index >= bands_.size() || !std::isfinite(width) || width < 0 || bands_[index].width == width)
    return false;
  bands_[index].width = width;
  invalidate_layout();
  return true;
}

const std::string& CommandBarWidget::label(const Item& item) const {
  if (item.command.empty()) return item.label;
  const auto* cmd = commands_->find(item.command);
  return cmd ? cmd->label : item.command;
}

bool CommandBarWidget::enabled(const Item& item) const {
  if (!item.menu.empty()) return true;
  const auto* cmd = commands_->find(item.command);
  return cmd && cmd->enabled;
}

CommandBarWidget::Layout CommandBarWidget::layout(const Element& elem) const {
  Layout result;
  float x = 0;
  for (const auto& band : bands_) {
    const float start = x;
    if (kind_ == Kind::ReBar) x += grip;
    for (const auto& item : band.items) {
      const float w = item.command.empty() && item.menu.empty() ? 9.f :
                      20.f + approximate_text_width(&elem.computed_style(), label(item));
      result.slots.push_back({&item, x, w});
      x += w;
    }
    if (kind_ == Kind::ReBar) x = std::max(x + handle, start + band.width);
    result.spans.push_back({start, x});
  }
  result.width = x;
  return result;
}

const CommandBarWidget::Layout& CommandBarWidget::hit_layout(const Element& elem) {
  if (!hit_layout_) hit_layout_ = layout(elem);
  return *hit_layout_;
}

bool CommandBarWidget::measure_intrinsic_size(const Element& elem, float, float, float& w, float& h) const {
  if (uses_children()) return false;
  w = layout(elem).width;
  h = 32;
  return true;
}

void CommandBarWidget::emit_render_commands(const Element& elem, RenderCommandList& out) {
  if (uses_children()) return;
  const auto& style = elem.computed_style();
  const auto hot = style.get_variable_color("--command-hover", {.4f, .55f, .8f, .24f});
  const auto active = style.get_variable_color("--command-active", {.2f, .5f, .85f, .42f});
  const auto line = style.get_variable_color("--command-divider", {.55f, .55f, .55f, 1});
  const auto& geometry = hit_layout(elem);
  const float h = elem.height();
  if (h <= 0 || elem.width() <= 0) return;
  out.save();
  out.clip_rect(0, 0, elem.width(), h);
  auto divider = [&](float x) {
    out.draw_rect(x, h * .2f, 1, h * .6f, 0, Paint::solid(line), Paint::none(), 0);
  };
  if (kind_ == Kind::ReBar) {
    for (const auto& span : geometry.spans) {
      divider(span.left + 4);
      divider(span.left + 7);
      divider(span.right - 3);
    }
  }
  int index = 0;
  for (const auto& slot : geometry.slots) {
    const auto& item = *slot.item;
    const int i = index++;
    if (slot.x >= elem.width()) break;
    if (item.command.empty() && item.menu.empty()) {
      divider(slot.x + 4);
      continue;
    }
    const auto* cmd = commands_->find(item.command);
    const bool down = (cmd && cmd->checked) || open_ == i || pressed_ == i;
    const bool focused = elem.is_focus_visible() && cursor_ == i;
    const bool live = enabled(item) && !elem.has_state("disabled");
    out.save();
    out.clip_rect(slot.x, 0, slot.width, h);
    if (down || focused || (live && hover_ == i)) {
      auto fill = down ? active : hot;
      if (!down && !focused) fill.a *= highlight_.value();
      out.draw_rect(slot.x + 1, 1, slot.width - 2, std::max(0.f, h - 2), 3,
                    Paint::solid(fill), Paint::none(), 0);
    }
    emit_segmented_text_line(out, &style, label(item), slot.x + 10, (h - style.font_size) / 2,
                             live ? style.text_color : line);
    out.restore();
  }
  out.restore();
}

void CommandBarWidget::update(float ms, Element& elem) {
  popup_.update(ms, elem);
  if (!highlight_.advance(elem) || hover_ < 0) return;
  const auto& slots = hit_layout(elem).slots;
  if (hover_ >= int(slots.size())) return;
  const auto& slot = slots[hover_];
  repaint(slot.x, 0, slot.width, elem.height());
}

void CommandBarWidget::emit_overlay_commands(const Element& elem, RenderCommandList& out) {
  if (!has_overlay()) return;
  refresh_popup(elem, hit_layout(elem).slots[open_]);
  popup_.emit_overlay_commands(elem, out);
}

void CommandBarWidget::refresh_popup(const Element& elem, const Slot& slot) {
  auto& items = popup_.items();
  items.clear();
  for (const auto& id : slot.item->menu) {
    if (id.empty()) {
      popup_.add_separator();
      continue;
    }
    const auto* cmd = commands_->find(id);
    items.push_back({id, cmd ? cmd->label : id, cmd ? cmd->shortcut.display : "",
                     cmd && cmd->enabled, false, cmd && cmd->checked, {}, {}});
  }
  popup_.highlight(popup_.highlighted());
  const auto anchor = detail::css_render_rect_bounds(&elem, slot.x, 0, slot.width, elem.height());
  float x = anchor.x, y = anchor.y + anchor.height;
  if (auto* box = elem.owner_box_) {
    float w, h;
    popup_.measure_intrinsic_size(elem, 0, 0, w, h);
    x = std::clamp(x, 0.f, std::max(0.f, box->viewport_width() - w));
    if (y + h > box->viewport_height()) y = std::max(0.f, anchor.y - h);
  }
  popup_.place(elem, x, y);
}

void CommandBarWidget::open(Element& elem, const Slot& slot, int index, int step) {
  cursor_ = open_ = index;
  highlight_.finish();
  popup_.show_at(0, 0, &elem);
  refresh_popup(elem, slot);
  sync_host_semantics();
  if (step) navigate_popup(step);
  elem.mark_paint_dirty();
}

void CommandBarWidget::close() {
  if (!has_overlay()) return;
  open_ = -1;
  popup_.hide();
  sync_host_semantics();
  if (auto* host = host_element()) host->mark_paint_dirty();
}

void CommandBarWidget::reset() {
  close();
  highlight_.finish();
  hover_ = pressed_ = cursor_ = drag_ = -1;
  resizing_ = false;
}

void CommandBarWidget::navigate_popup(int step) {
  const int count = int(popup_.items().size());
  int i = popup_.highlighted();
  for (int n = 0; n < count; ++n) {
    i = advance(i, step, count);
    const auto& item = popup_.items()[i];
    if (!item.separator && item.enabled) {
      if (popup_.highlight(i)) repaint();
      return;
    }
  }
}

void CommandBarWidget::invoke_popup(int i) {
  if (i < 0 || i >= int(popup_.items().size())) return;
  const auto& item = popup_.items()[i];
  if (item.separator || !item.enabled) return;
  const auto id = item.id;
  close();
  commands_->invoke(id);
}

bool CommandBarWidget::wants_mouse_capture() const {
  return pressed_ >= 0 || drag_ >= 0 || has_overlay();
}

bool CommandBarWidget::key_down(const Event& event, Element& elem, const Layout& g) {
  const auto key = event.key;
  const int count = int(g.slots.size());
  if (key == KeyCode::Escape && wants_mouse_capture()) {
    reset();
    repaint();
    return true;
  }
  if (key == KeyCode::Tab) { close(); return false; }
  if (event.mods & (int(KeyMod::Alt) | int(KeyMod::Control) | int(KeyMod::Super))) return false;
  if (key == KeyCode::Left || key == KeyCode::Right || key == KeyCode::Home || key == KeyCode::End) {
    const int step = key == KeyCode::Left || key == KeyCode::End ? -1 : 1;
    int i = key == KeyCode::Home || key == KeyCode::End ? -1 : cursor_;
    for (int n = 0; n < count; ++n) {
      i = advance(i, step, count);
      const auto& slot = g.slots[i];
      if (!enabled(*slot.item)) continue;
      if (i != cursor_) {
        cursor_ = i;
        if (has_overlay() && !slot.item->menu.empty()) open(elem, slot, i, 1);
        else { close(); repaint(); }
      }
      break;
    }
    return true;
  }
  const bool enter = key == KeyCode::Enter || key == KeyCode::KeypadEnter || key == KeyCode::Space;
  const bool arrow = key == KeyCode::Down || key == KeyCode::Up;
  if (!arrow && !enter) return false;
  if (enter && event.repeat) return true;
  const int step = key == KeyCode::Up ? -1 : 1;
  if (has_overlay()) {
    if (arrow) navigate_popup(step);
    else invoke_popup(popup_.highlighted());
    return true;
  }
  if (cursor_ < 0) {
    for (int i = 0; i < count; ++i) {
      if (enabled(*g.slots[i].item)) { cursor_ = i; break; }
    }
  }
  if (cursor_ < 0) return false;
  const auto& slot = g.slots[cursor_];
  if (!slot.item->menu.empty()) open(elem, slot, cursor_, step);
  else if (enter) commands_->invoke(slot.item->command);
  else return false;
  return true;
}

bool CommandBarWidget::navigate_children(const Event& event, Element& elem) {
  if (event.type != EventType::KeyDown || event.mods || elem.has_state("disabled") || !elem.owner_box_)
    return false;
  auto* focused = elem.owner_box_->focused_element();
  if (!focused || !focused->widget_as<ButtonWidget>()) return false;
  const auto* orientation = elem.attribute("aria-orientation");
  const bool vertical = orientation && *orientation == "vertical";
  const auto previous = vertical ? KeyCode::Up : KeyCode::Left;
  const auto next = vertical ? KeyCode::Down : KeyCode::Right;
  const auto key = event.key;
  if (key != previous && key != next && key != KeyCode::Home && key != KeyCode::End &&
      !(kind_ == Kind::MenuBar && key == KeyCode::Down)) return false;

  std::vector<Element*> buttons;
  auto collect = [&](auto& self, Element& parent) -> void {
    parent.for_each_child([&](Element* child) {
      if (!child->is_visible() || child->has_attribute("hidden") || child->has_state("disabled")) return;
      if (auto* button = child->widget_as<ButtonWidget>()) {
        const auto* command = commands_->find(child->element_id_text());
        if (command && command->enabled && !button->is_disabled()) buttons.push_back(child);
      } else if (!child->widget) {
        const auto* role = child->attribute("role");
        if (kind_ == Kind::MenuBar && role && *role == "group") return;
        self(self, *child);
      }
    });
  };
  collect(collect, elem);
  const auto current = std::find(buttons.begin(), buttons.end(), focused);
  if (current == buttons.end()) return false;
  if (kind_ == Kind::MenuBar && key == KeyCode::Down) {
    if (!event.repeat) commands_->invoke(focused->element_id_text());
    return true;
  }
  const int index = key == KeyCode::Home || key == KeyCode::End ? -1 : int(current - buttons.begin());
  const int step = key == previous || key == KeyCode::End ? -1 : 1;
  elem.owner_box_->set_focus(buttons[advance(index, step, int(buttons.size()))]);
  return true;
}

bool CommandBarWidget::handle_event(const Event& event, Element& elem) {
  if (uses_children()) return navigate_children(event, elem);
  if (event.type == EventType::FocusOut || elem.has_state("disabled")) {
    const bool dirty = wants_mouse_capture() || hover_ >= 0 || cursor_ >= 0;
    reset();
    if (dirty) repaint();
    return false;
  }
  if (event.type == EventType::MouseLeave) {
    if (hover_ >= 0) { highlight_.finish(); hover_ = -1; repaint(); }
    return false;
  }
  const auto& g = hit_layout(elem);
  if (event.type == EventType::KeyDown) return key_down(event, elem, g);
  if (event.type == EventType::FocusIn) {
    for (int i = 0; i < int(g.slots.size()); ++i)
      if (enabled(*g.slots[i].item)) { cursor_ = i; break; }
    return false;
  }
  const bool down = event.type == EventType::MouseDown && event.button == MouseButton::Left;
  const bool up = event.type == EventType::MouseUp && event.button == MouseButton::Left;
  const bool move = event.type == EventType::MouseMove;
  if (!up && !down && !move) return false;
  const auto p = detail::css_render_to_local(&elem, graphics::Vec2(event.x, event.y));
  const bool inside = p.x >= 0 && p.x < elem.width() && p.y >= 0 && p.y < elem.height();
  if (drag_ >= 0) {
    if (resizing_ && (move || up)) resize(drag_, std::max(0.f, start_width_ + p.x - start_x_));
    if (up) {
      const int from = std::exchange(drag_, -1);
      if (!resizing_ && inside) {
        for (int j = 0; j < int(g.spans.size()); ++j) {
          if (p.x < g.spans[j].right || j + 1 == int(g.spans.size())) {
            reorder(from, j);
            break;
          }
        }
      }
      resizing_ = false;
    }
    return true;
  }
  int hit = -1;
  if (inside) {
    for (int i = 0; i < int(g.slots.size()); ++i) {
      const auto& slot = g.slots[i];
      if (p.x >= slot.x && p.x < slot.x + slot.width && enabled(*slot.item)) { hit = i; break; }
    }
  }
  if (has_overlay()) {
    const int row = popup_.item_at(event.x, event.y);
    if (move) {
      if (hit >= 0 && hit != open_ && !g.slots[hit].item->menu.empty())
        open(elem, g.slots[hit], hit, 0);
      else if (popup_.highlight(row)) elem.mark_paint_dirty();
    } else if (down && row < 0) {
      const int old = open_;
      close();
      if (hit >= 0 && hit != old && !g.slots[hit].item->menu.empty())
        open(elem, g.slots[hit], hit, 0);
    } else if (up && row >= 0) invoke_popup(row);
    return true;
  }
  if (move) {
    if (hover_ != hit) {
      hover_ = hit;
      if (hit >= 0 && enabled(*g.slots[hit].item)) highlight_.start(&elem);
      else highlight_.finish();
      repaint();
    }
    return pressed_ >= 0;
  }
  if (down && inside && kind_ == Kind::ReBar) {
    for (int i = 0; i < int(g.spans.size()); ++i) {
      const auto span = g.spans[i];
      if (p.x < span.left || p.x >= span.right) continue;
      if (p.x < span.left + grip || p.x >= span.right - handle) {
        drag_ = i;
        resizing_ = p.x >= span.right - handle;
        start_x_ = p.x;
        start_width_ = span.right - span.left;
        return true;
      }
    }
  }
  if (down && hit >= 0) {
    cursor_ = hit;
    if (!g.slots[hit].item->menu.empty()) open(elem, g.slots[hit], hit, 0);
    else { pressed_ = hit; repaint(); }
    return true;
  }
  if (up && pressed_ >= 0) {
    const int pressed = std::exchange(pressed_, -1);
    repaint();
    if (pressed == hit) commands_->invoke(g.slots[hit].item->command);
    return true;
  }
  return false;
}

} // namespace gUIkits
