/*
 * gUIkits - AccordionWidget Implementation
 */

#include <gUIkits/widgets/accordion_widget.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/element.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_layout.h>
#include <algorithm>
#include <cmath>
#include <graphics/svg_path_format.h>

namespace gUIkits {

AccordionWidget::AccordionWidget() {}

void AccordionWidget::add_section(const std::string& title, const std::string& id, float content_height) {
  sections_.push_back({title, id, false, content_height});
  animation_progress_.push_back(0.0f);
  dirty_ = true;

  set_host_attribute("data-orientation", "vertical");
  set_host_attribute("aria-orientation", "vertical");
  set_host_attribute("data-state", "closed");
  set_host_boolean_attribute("aria-expanded", false);
  set_host_attribute("data-expanded-count", "0");
  clear_host_attribute("data-expanded-id");
}

void AccordionWidget::remove_section(const std::string& id) {
  for (size_t i = 0; i < sections_.size(); i++) {
    if (sections_[i].id == id) {
      sections_.erase(sections_.begin() + i);
      animation_progress_.erase(animation_progress_.begin() + i);
      dirty_ = true;
      size_t expanded_count = 0;
      std::string expanded_id;
      for (const auto& section : sections_) {
        if (!section.expanded) {
          continue;
        }
        ++expanded_count;
        if (expanded_count == 1) {
          expanded_id = section.id;
        } else {
          expanded_id.clear();
        }
      }
      set_host_attribute("data-orientation", "vertical");
      set_host_attribute("aria-orientation", "vertical");
      if (sections_.empty()) {
        set_host_attribute("data-state", "empty");
      } else {
        set_host_attribute("data-state", expanded_count > 0 ? "open" : "closed");
      }
      set_host_boolean_attribute("aria-expanded", expanded_count > 0);
      set_host_attribute("data-expanded-count", std::to_string(expanded_count));
      if (expanded_count == 1 && !expanded_id.empty()) {
        set_host_attribute("data-expanded-id", expanded_id);
      } else {
        clear_host_attribute("data-expanded-id");
      }
      return;
    }
  }
}

void AccordionWidget::clear_sections() {
  sections_.clear();
  animation_progress_.clear();
  dirty_ = true;

  set_host_attribute("data-orientation", "vertical");
  set_host_attribute("aria-orientation", "vertical");
  set_host_attribute("data-state", "empty");
  set_host_boolean_attribute("aria-expanded", false);
  set_host_attribute("data-expanded-count", "0");
  clear_host_attribute("data-expanded-id");
}

void AccordionWidget::expand(const std::string& id) {
  for (size_t i = 0; i < sections_.size(); i++) {
    if (sections_[i].id == id) {
      if (!allow_multiple_) {
        for (auto& s : sections_) s.expanded = false;
      }
      sections_[i].expanded = true;
      dirty_ = true;
      size_t expanded_count = 0;
      std::string expanded_id;
      for (const auto& section : sections_) {
        if (!section.expanded) {
          continue;
        }
        ++expanded_count;
        if (expanded_count == 1) {
          expanded_id = section.id;
        } else {
          expanded_id.clear();
        }
      }
      set_host_attribute("data-orientation", "vertical");
      set_host_attribute("aria-orientation", "vertical");
      set_host_attribute("data-state", expanded_count > 0 ? "open" : "closed");
      set_host_boolean_attribute("aria-expanded", expanded_count > 0);
      set_host_attribute("data-expanded-count", std::to_string(expanded_count));
      if (expanded_count == 1 && !expanded_id.empty()) {
        set_host_attribute("data-expanded-id", expanded_id);
      } else {
        clear_host_attribute("data-expanded-id");
      }
      if (on_change_) on_change_(id, true);
      return;
    }
  }
}

void AccordionWidget::collapse(const std::string& id) {
  for (auto& s : sections_) {
    if (s.id == id) {
      s.expanded = false;
      dirty_ = true;
      size_t expanded_count = 0;
      std::string expanded_id;
      for (const auto& section : sections_) {
        if (!section.expanded) {
          continue;
        }
        ++expanded_count;
        if (expanded_count == 1) {
          expanded_id = section.id;
        } else {
          expanded_id.clear();
        }
      }
      set_host_attribute("data-orientation", "vertical");
      set_host_attribute("aria-orientation", "vertical");
      set_host_attribute("data-state", expanded_count > 0 ? "open" : "closed");
      set_host_boolean_attribute("aria-expanded", expanded_count > 0);
      set_host_attribute("data-expanded-count", std::to_string(expanded_count));
      if (expanded_count == 1 && !expanded_id.empty()) {
        set_host_attribute("data-expanded-id", expanded_id);
      } else {
        clear_host_attribute("data-expanded-id");
      }
      if (on_change_) on_change_(id, false);
      return;
    }
  }
}

void AccordionWidget::toggle(const std::string& id) {
  for (auto& s : sections_) {
    if (s.id == id) {
      if (s.expanded) collapse(id);
      else expand(id);
      return;
    }
  }
}

bool AccordionWidget::is_expanded(const std::string& id) const {
  for (const auto& s : sections_) {
    if (s.id == id) return s.expanded;
  }
  return false;
}

void AccordionWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
  size_t expanded_count = 0;
  std::string expanded_id;
  for (const auto& section : sections_) {
    if (!section.expanded) {
      continue;
    }
    ++expanded_count;
    if (expanded_count == 1) {
      expanded_id = section.id;
    } else {
      expanded_id.clear();
    }
  }
  set_host_attribute("data-orientation", "vertical");
  set_host_attribute("aria-orientation", "vertical");
  if (sections_.empty()) {
    set_host_attribute("data-state", "empty");
  } else {
    set_host_attribute("data-state", expanded_count > 0 ? "open" : "closed");
  }
  set_host_boolean_attribute("aria-expanded", expanded_count > 0);
  set_host_attribute("data-expanded-count", std::to_string(expanded_count));
  if (expanded_count == 1 && !expanded_id.empty()) {
    set_host_attribute("data-expanded-id", expanded_id);
  } else {
    clear_host_attribute("data-expanded-id");
  }

  float header_height = 44.0f;
  float y = 0;

  for (size_t i = 0; i < sections_.size(); i++) {
    render_section(commands, elem, sections_[i], y, i);
    y += header_height;
    if (animation_progress_[i] > 0) {
      y += sections_[i].content_height * animation_progress_[i];
    }
  }
}

void AccordionWidget::render_section(RenderCommandList& commands, const Element& elem, Section& section, float y, size_t idx) {
  auto* style = elem.computed_style;

  Color bg_color = {1.0f, 1.0f, 1.0f, 1.0f};
  Color border_color = {0.90f, 0.91f, 0.92f, 1.0f};
  Color text_color = {0.0f, 0.0f, 0.0f, 1.0f};
  float font_size = 14.0f;
  float header_height = 44.0f;
  if (style) {
    bg_color = style->get_variable_color("--accordion-bg", bg_color);
    border_color = style->get_variable_color("--accordion-border", border_color);
    text_color = style->get_variable_color("--accordion-text", text_color);
    font_size = style->font_size > 0 ? style->font_size : font_size;
  }

  float progress = animation_progress_[idx];

  commands.draw_rect(0, y, elem.width(), header_height, 0,
                     Paint::solid(bg_color), Paint::none(), 0);

  // Border line
  char path[128];
  gUIkits::graphics::format_svg_path(path, sizeof(path), "M 0 %.4g L %.4g %.4g",
                                  y + header_height, elem.width(), y + header_height);
  if (commands.capabilities().path_drawing) {
    commands.stroke_path(path, Paint::solid(border_color), 1);
  }

  render_arrow(commands, 16, y + header_height / 2, section.expanded);

  if (style) {
    const auto text_block = layout_text_block(
        style, section.title, 40.0f, y,
        std::max(0.0f, elem.width() - 52.0f), header_height, text_color,
        TextVerticalAlign::Middle);
    emit_text_block(commands, text_block);
  }

  if (progress > 0) {
    float content_y = y + header_height;
    float visible_height = section.content_height * progress;

    commands.draw_rect(0, content_y, elem.width(), visible_height, 0,
                       Paint::solid(Color{0.98f, 0.98f, 0.98f, 1.0f}),
                       Paint::none(), 0);
  }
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
    commands.stroke_path(path, Paint::solid(Color{0.39f, 0.39f, 0.39f, 1.0f}), 2);
  }
}

bool AccordionWidget::handle_event(const Event& event, Element& elem) {
  if (event.type != EventType::MouseDown) return false;

  float header_height = 44.0f;
  const gUIkits::graphics::Vec2 local_pos =
      detail::css_render_to_local(&elem, gUIkits::graphics::Vec2(event.x, event.y));
  float local_y = local_pos.y;
  float y = 0;

  for (size_t i = 0; i < sections_.size(); i++) {
    if (local_y >= y && local_y < y + header_height) {
      toggle(sections_[i].id);
      elem.mark_paint_dirty();
      return true;
    }
    y += header_height;
    if (animation_progress_[i] > 0) {
      y += sections_[i].content_height * animation_progress_[i];
    }
  }

  return false;
}

void AccordionWidget::update(float delta_ms, Element& elem) {
  bool changed = false;
  float speed = 6.0f * delta_ms / 1000.0f;

  for (size_t i = 0; i < sections_.size(); i++) {
    float target = sections_[i].expanded ? 1.0f : 0.0f;
    if (std::abs(animation_progress_[i] - target) > 0.01f) {
      animation_progress_[i] += (target - animation_progress_[i]) * speed;
      changed = true;
    } else {
      animation_progress_[i] = target;
    }
  }

  if (changed) {
    elem.mark_paint_dirty();
  }
}

} // namespace gUIkits
