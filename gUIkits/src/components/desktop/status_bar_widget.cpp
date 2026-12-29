#include <gUIkits/components/status_bar_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_layout.h>
#include <algorithm>
#include <cmath>

namespace gUIkits {

bool StatusBarWidget::add_field(Field field) {
  if (children_ || field.id.empty() || !std::isfinite(field.width) || field.width < 0) return false;
  for (const auto& current : fields_) if (current.id == field.id) return false;
  fields_.push_back(std::move(field));
  if (auto* host = host_element()) host->mark_layout_dirty();
  return true;
}

float StatusBarWidget::flexible_width(float available) const {
  int count = 0;
  for (const auto& field : fields_) {
    available -= field.width;
    if (!field.width) ++count;
  }
  return count ? std::max(0.f, available) / count : 0.f;
}

bool StatusBarWidget::set_text(const std::string& id, std::string text) {
  const auto* host = host_element();
  const float flex = host ? flexible_width(host->width()) : 0;
  float x = 0;
  for (auto& field : fields_) {
    const float width = field.width ? field.width : flex;
    if (field.id == id) {
      if (field.text == text) return false;
      field.text = std::move(text);
      if (host && width > 0 && x < host->width())
        repaint(x, 0, std::min(width, host->width() - x), host->height());
      return true;
    }
    x += width;
  }
  return false;
}

void StatusBarWidget::sync_host_semantics() {
  if (auto* host = host_element()) host->focusable = false;
  set_host_attribute("role", "status");
  // Avoid announcing the caret position on every keystroke. Individual
  // live messages can opt in independently in a composed bar.
  set_host_attribute("aria-live", children_ ? "off" : "polite");
}

bool StatusBarWidget::measure_intrinsic_size(const Element&, float, float,
                                              float& w, float& h) const {
  if (children_) return false;
  w = 0;
  for (const auto& field : fields_) w += field.width ? field.width : 96;
  h = 24;
  return true;
}

bool StatusBarWidget::handle_event(const Event& event, Element& elem) {
  if (!children_ || event.type != EventType::KeyDown || event.mods || !elem.owner_box_) return false;
  const auto key = event.key;
  if (key != KeyCode::Left && key != KeyCode::Right && key != KeyCode::Home && key != KeyCode::End)
    return false;
  auto* current = elem.owner_box_->focused_element();
  if (!current || !current->widget_as<StatusItemWidget>()) return false;

  std::vector<Element*> items;
  auto collect = [&](auto& self, Element& parent) -> void {
    parent.for_each_child([&](Element* child) {
      if (!child->is_visible() || child->has_attribute("hidden") || child->has_state("disabled")) return;
      if (child->widget_as<StatusItemWidget>() && child->focusable) items.push_back(child);
      else if (!child->widget) self(self, *child);
    });
  };
  collect(collect, elem);
  const auto it = std::find(items.begin(), items.end(), current);
  if (it == items.end()) return false;
  size_t index = it - items.begin();
  if (key == KeyCode::Home) index = 0;
  else if (key == KeyCode::End) index = items.size() - 1;
  else if (key == KeyCode::Right) index = (index + 1) % items.size();
  else index = index ? index - 1 : items.size() - 1;
  elem.owner_box_->set_focus(items[index]);
  return true;
}

void StatusBarWidget::emit_render_commands(const Element& elem, RenderCommandList& out) {
  if (children_) return;
  const auto& style = elem.computed_style();
  const auto border = style.get_variable_color("--status-divider", {0.7f, 0.7f, 0.7f, 1});
  const float h = elem.height(), flex = flexible_width(elem.width());
  float x = 0;
  for (const auto& field : fields_) {
    if (x >= elem.width() || h <= 0) break;
    const float width = std::min(field.width ? field.width : flex, elem.width() - x);
    if (width <= 0) continue;
    out.save();
    out.clip_rect(x, 0, width, h);
    if (x > 0) out.draw_rect(x, h * .2f, 1, h * .6f, 0,
                             Paint::solid(border), Paint::none(), 0);
    emit_segmented_text_line(out, &style, field.text, x + 7, h / 2 + style.font_size * .35f,
                             style.text_color);
    out.restore();
    x += width;
  }
}

} // namespace gUIkits
