/*
 * gUIkits - AccordionWidget Implementation
 */

#include <gUIkits/components/accordion_widget.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include "components/common/part_transition.h"
#include <gUIkits/text_layout.h>
#include <algorithm>
#include <cmath>
#include <graphics/svg_path_format.h>

namespace gUIkits {

AccordionWidget::AccordionWidget() = default;

void AccordionWidget::build_semantic_tree() {
  detail::virtual_part(create_part("accordion-panel", "panel"));
  for (const char* name : {"header", "arrow", "divider"})
    detail::virtual_part(create_part("accordion-part", name));
}

void AccordionWidget::sync_host_semantics() {
  size_t count = 0;
  const Section* open = nullptr;
  for (const auto& section : sections_) {
    if (!section.expanded) continue;
    ++count;
    open = &section;
  }
  set_host_attribute("data-orientation", "vertical");
  set_host_attribute("aria-orientation", "vertical");
  set_host_attribute("data-state", sections_.empty() ? "empty" : count ? "open" : "closed");
  set_host_boolean_attribute("aria-expanded", count > 0);
  set_host_attribute("data-expanded-count", std::to_string(count));
  if (count == 1 && !open->id.empty()) set_host_attribute("data-expanded-id", open->id);
  else clear_host_attribute("data-expanded-id");
}

void AccordionWidget::changed() {
  sync_host_semantics();
  if (auto* host = host_element()) {
    host->mark_paint_dirty();
    if (host->owner_box_ && needs_frame_update(*host)) host->owner_box_->request_animation_frame();
  }
}

void AccordionWidget::add_section(const std::string& title, const std::string& id, float content_height) {
  sections_.push_back({title, id, false, std::max(0.f, content_height)});
  reveals_.emplace_back();
  changed();
}

void AccordionWidget::remove_section(const std::string& id) {
  for (size_t i = 0; i < sections_.size(); ++i) {
    if (sections_[i].id != id) continue;
    sections_.erase(sections_.begin() + i);
    reveals_.erase(reveals_.begin() + i);
    changed();
    return;
  }
}

void AccordionWidget::clear_sections() {
  sections_.clear();
  reveals_.clear();
  changed();
}

void AccordionWidget::set_expanded(const std::string& id, bool expanded) {
  const auto found = std::find_if(sections_.begin(), sections_.end(),
                                  [&](const Section& s) { return s.id == id; });
  if (found == sections_.end()) return;
  const auto timing = detail::part_transition(part("panel"));
  for (size_t i = 0; i < sections_.size(); ++i) {
    auto& section = sections_[i];
    const bool target = &section == &*found ? expanded : section.expanded && (!expanded || allow_multiple_);
    if (section.expanded == target) continue;
    section.expanded = target;
    auto& reveal = reveals_[i];
    reveal.from = reveal.value;
    reveal.timing = timing;
    if (!host_element() || detail::part_progress(*host_element(), timing) == 1)
      reveal.value = target ? 1.f : 0.f;
  }
  changed();
  if (on_change_) on_change_(id, expanded);
}

void AccordionWidget::expand(const std::string& id) { set_expanded(id, true); }
void AccordionWidget::collapse(const std::string& id) { set_expanded(id, false); }
void AccordionWidget::toggle(const std::string& id) { set_expanded(id, !is_expanded(id)); }

bool AccordionWidget::is_expanded(const std::string& id) const {
  for (const auto& s : sections_) if (s.id == id) return s.expanded;
  return false;
}

float AccordionWidget::panel_height(size_t i) const {
  return detail::part_height(part("panel"), sections_[i].content_height) * reveals_[i].value;
}

void AccordionWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
  const auto* header = part("header");
  const auto* divider = part("divider");
  const float height = detail::part_height(header, 44);
  const auto bg = detail::part_fill(header, Color::White);
  const auto ink = detail::part_ink(header, detail::control_ink(elem.computed_style(), Color::Black));
  const auto line = detail::part_ink(divider, {.90f, .91f, .92f, 1});
  const float stroke = detail::part_height(divider, 1);
  const auto panel = detail::part_fill(part("panel"), {.98f, .98f, .98f, 1});
  float y = 0;
  commands.save();
  commands.clip_rect(0, 0, elem.width(), elem.height());
  for (size_t i = 0; i < sections_.size() && y < elem.height(); ++i) {
    const auto& section = sections_[i];
    if (height > 0) {
      commands.draw_rect(0, y, elem.width(), height, detail::part_radius(header, 0),
                         Paint::solid(bg), Paint::none(), 0);
      if (stroke > 0) {
        if (commands.capabilities().path_drawing) {
          char path[128];
          graphics::format_svg_path(path, sizeof(path), "M 0 %.4g L %.4g %.4g", y + height, elem.width(), y + height);
          commands.stroke_path(path, Paint::solid(line), stroke);
        } else commands.draw_line(0, y + height, elem.width(), y + height, Paint::solid(line), stroke);
      }
      render_arrow(commands, 16, y + height / 2, section.expanded);
      emit_text_block(commands, layout_text_block(&elem.computed_style(), section.title, 40, y,
                      std::max(0.f, elem.width() - 52), height, ink, TextVerticalAlign::Middle));
      y += height;
    }
    const float visible = panel_height(i);
    if (visible > 0) commands.draw_rect(0, y, elem.width(), visible, 0, Paint::solid(panel), Paint::none(), 0);
    y += visible;
  }
  commands.restore();
}

void AccordionWidget::render_arrow(RenderCommandList& commands, float x, float y, bool expanded) {
  char path[128];

  if (expanded) {
    gUIkits::graphics::format_svg_path(path, sizeof(path), "M %.4g %.4g L %.4g %.4g L %.4g %.4g",
             x - 4, y - 2, x, y + 3, x + 4, y - 2);
  } else {
    gUIkits::graphics::format_svg_path(path, sizeof(path), "M %.4g %.4g L %.4g %.4g L %.4g %.4g",
             x - 2, y - 4, x + 3, y, x - 2, y + 4);
  }

  if (commands.capabilities().path_drawing) {
    commands.stroke_path(path, Paint::solid(detail::part_ink(part("arrow"), {.39f, .39f, .39f, 1})), 2);
  }
}

bool AccordionWidget::handle_event(const Event& event, Element& elem) {
  if (event.type != EventType::MouseDown || event.button != MouseButton::Left || elem.has_state("disabled"))
    return false;
  const auto p = detail::css_render_to_local(&elem, graphics::Vec2(event.x, event.y));
  if (p.x < 0 || p.x >= elem.width() || p.y < 0 || p.y >= elem.height()) return false;
  const float height = detail::part_height(part("header"), 44);
  float y = 0;
  for (size_t i = 0; i < sections_.size(); ++i) {
    if (p.y >= y && p.y < y + height) {
      const auto id = sections_[i].id;
      toggle(id);
      emit_host_change(id);
      return true;
    }
    y += height + panel_height(i);
  }
  return false;
}

bool AccordionWidget::needs_frame_update(const Element&) const {
  for (size_t i = 0; i < sections_.size(); ++i)
    if (reveals_[i].value != float(sections_[i].expanded)) return true;
  return false;
}

void AccordionWidget::update(float, Element& elem) {
  bool repaint = false;
  for (size_t i = 0; i < sections_.size(); ++i) {
    auto& reveal = reveals_[i];
    const float target = sections_[i].expanded ? 1.f : 0.f;
    if (reveal.value == target) continue;
    const float t = detail::part_progress(elem, reveal.timing);
    const float value = t == 1 ? target : reveal.from + (target - reveal.from) * t;
    repaint |= value != reveal.value;
    reveal.value = value;
  }
  if (repaint) elem.mark_paint_dirty();
  if (elem.owner_box_ && needs_frame_update(elem)) elem.owner_box_->request_animation_frame();
}

} // namespace gUIkits
