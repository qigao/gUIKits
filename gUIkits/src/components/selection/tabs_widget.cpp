/*
 * gUIkits - TabsWidget Implementation
 *
 * Tab navigation with integrated page management.
 */

#include <gUIkits/components/tabs_widget.h>
#include <gUIkits/ui_document.h>
#include <gUIkits/core/box.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/text_layout.h>
#include "components/common/part_style.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace gUIkits {

namespace {

constexpr const char* kPageStateAttribute = "data-state";
constexpr const char* kPageAriaHiddenAttribute = "aria-hidden";
constexpr int kPrevious = -2;
constexpr int kNext = -3;

void set_page_state(Element* page, bool active) {
  if (!page) {
    return;
  }

  page->set_attribute(kPageStateAttribute, active ? "active" : "inactive");
  page->set_attribute(kPageAriaHiddenAttribute, active ? "false" : "true");
  // Keep event dispatch and painting correct until CSS is recomputed.
  page->set_visible(active);
}

void release_page_state(Element* page) {
  if (!page) {
    return;
  }

  page->remove_attribute(kPageStateAttribute);
  page->remove_attribute(kPageAriaHiddenAttribute);
  page->set_visible(true);
}

std::vector<float> resolve_tab_widths(const std::vector<TabsWidget::Tab>& tabs,
                                      const ComputedStyle* style, float font_size,
                                      float available_width) {
  std::vector<float> widths;
  widths.reserve(tabs.size());
  if (tabs.empty()) {
    return widths;
  }

  float desired_total = 0.0f;
  ComputedStyle measure_style;
  if (style) measure_style = *style;
  measure_style.font_size = font_size;
  for (const auto& tab : tabs) {
    const float desired =
        approximate_segmented_text_width(&measure_style, tab.label) + 32.0f;
    widths.push_back(desired);
    desired_total += desired;
  }

  if (available_width <= 0.0f || desired_total <= available_width) {
    return widths;
  }

  const float even_width = available_width / static_cast<float>(tabs.size());
  for (auto& width : widths) {
    width = even_width;
  }
  return widths;
}

int header_hit(const TabsWidget::HeaderLayout& layout, float width, float x) {
  if (x < 0 || x >= width) return -1;
  if (x < layout.inset) return kPrevious;
  if (x >= width - layout.inset) return kNext;
  float right = layout.inset;
  for (size_t i = 0; i < layout.widths.size(); ++i) {
    right += layout.widths[i];
    if (x < right) return static_cast<int>(i);
  }
  return -1;
}

} // namespace

TabsWidget::TabsWidget(Variant variant) : variant_(variant) {}

bool TabsWidget::measure_intrinsic_size(const Element& elem, float available_width,
                                        float available_height, float& out_width,
                                        float& out_height) const {
  (void)available_height;
  const auto* style = &elem.computed_style();
  const float font_size =
      style && style->font_size > 0.0f ? style->font_size : 14.0f;
  const auto widths = resolve_tab_widths(tabs_, style, font_size, available_width);

  float total_width = 8.0f;
  for (float width : widths) {
    total_width += width;
  }
  if (widths.size() > 1) {
    total_width += 4.0f * static_cast<float>(widths.size() - 1);
  }

  if (variant_ != Variant::Underline && !widths.empty()) {
    out_width = std::max(44.0f, *std::max_element(widths.begin(), widths.end())) * widths.size();
    out_height = variant_ == Variant::Floating ? 64.0f : 44.0f;
    return true;
  }
  out_width = std::max(total_width, 140.0f);
  out_height = 36.0f;
  return true;
}

void TabsWidget::build_semantic_tree() {
  detail::virtual_part(create_part("tabs-indicator", "indicator"));
  for (const char* name : {"item", "selection", "highlight", "disabled"})
    detail::virtual_part(create_part("tabs-part", name));
}

void TabsWidget::sync_host_semantics() {
  set_host_attribute("role", "tablist");
  set_host_attribute("data-orientation", "horizontal");
  set_host_attribute("aria-orientation", "horizontal");
  const std::string active = active_id();
  if (active.empty()) {
    clear_host_attribute("data-active-id");
    clear_host_attribute("data-active-index");
    clear_host_attribute("aria-activedescendant");
    set_host_attribute("data-state", "empty");
  } else {
    set_host_attribute("data-state", "active");
    set_host_attribute("data-active-id", active);
    set_host_attribute("data-active-index", std::to_string(active_index_));
    set_host_attribute("aria-activedescendant", active);
  }
}

void TabsWidget::add_tab(const std::string& label, const std::string& id, Element* page, bool disabled,
                         std::string icon_path) {
  tabs_.push_back({label, id, page, disabled, std::move(icon_path)});
  if (tabs_.size() == 1) {
    active_index_ = 0;
  }
  update_page_visibility();
  dirty_ = true;
  sync_host_semantics();
}

void TabsWidget::remove_tab(const std::string& id) {
  auto it = std::find_if(tabs_.begin(), tabs_.end(),
    [&id](const Tab& t) { return t.id == id; });
  if (it != tabs_.end()) {
    const int removed_index = static_cast<int>(std::distance(tabs_.begin(), it));
    Element* removed_page = it->page;
    tabs_.erase(it);
    release_page_state(removed_page);
    if (tabs_.empty()) {
      slide_.finish();
      last_width_ = -1;
      active_index_ = -1;
    } else if (removed_index < active_index_) {
      --active_index_;
    } else if (active_index_ >= static_cast<int>(tabs_.size())) {
      active_index_ = tabs_.empty() ? -1 : static_cast<int>(tabs_.size()) - 1;
    }
    update_page_visibility();
    dirty_ = true;
    sync_host_semantics();
  }
}

void TabsWidget::clear_tabs() {
  for (const auto& tab : tabs_) {
    release_page_state(tab.page);
  }
  tabs_.clear();
  slide_.finish();
  last_width_ = -1;
  active_index_ = -1;
  hover_index_ = pressed_index_ = -1;
  dirty_ = true;
  sync_host_semantics();
}

void TabsWidget::set_tab_page(int index, Element* page) {
  if (index >= 0 && index < static_cast<int>(tabs_.size())) {
    if (tabs_[index].page != page) {
      release_page_state(tabs_[index].page);
    }
    tabs_[index].page = page;
    update_page_visibility();
  }
}

void TabsWidget::set_tab_page(const std::string& id, Element* page) {
  for (auto& tab : tabs_) {
    if (tab.id == id) {
      if (tab.page != page) {
        release_page_state(tab.page);
      }
      tab.page = page;
      update_page_visibility();
      return;
    }
  }
}

Element* TabsWidget::get_tab_page(int index) const {
  if (index >= 0 && index < static_cast<int>(tabs_.size())) {
    return tabs_[index].page;
  }
  return nullptr;
}

Element* TabsWidget::get_tab_page(const std::string& id) const {
  for (const auto& tab : tabs_) {
    if (tab.id == id) {
      return tab.page;
    }
  }
  return nullptr;
}

void TabsWidget::set_active_index(int index) {
  if (index >= 0 && index < static_cast<int>(tabs_.size()) && !tabs_[index].disabled) {
    if (index != active_index_) {
      active_index_ = index;
      update_page_visibility();
      dirty_ = true;
      sync_host_semantics();
      if (auto* host = host_element()) host->mark_paint_dirty();
    }
  }
}

const std::string& TabsWidget::active_id() const {
  static std::string empty;
  if (active_index_ >= 0 && active_index_ < static_cast<int>(tabs_.size())) {
    return tabs_[active_index_].id;
  }
  return empty;
}

void TabsWidget::set_active_id(const std::string& id) {
  for (size_t i = 0; i < tabs_.size(); i++) {
    if (tabs_[i].id == id && !tabs_[i].disabled) {
      set_active_index(static_cast<int>(i));
      return;
    }
  }
}

void TabsWidget::update_page_visibility() {
  for (size_t i = 0; i < tabs_.size(); i++) {
    set_page_state(tabs_[i].page, static_cast<int>(i) == active_index_);
  }
}

TabsWidget::HeaderLayout TabsWidget::header_layout(const Element& elem) const {
  HeaderLayout result;
  if (tabs_.empty()) return result;
  const float available = elem.width();
  auto& widths = result.widths;
  if (variant_ != Variant::Underline) {
    widths.assign(tabs_.size(), available / tabs_.size());
    return result;
  }

  // Pointer dispatch runs outside the box's normal text measurement scope.
  // Use the same cached font metrics when painting and picking a header.
  ScopedTextMeasurer metrics([](void* owner, const std::string& text, const std::string& font,
                                float size, bool bold, float& width) {
    return owner && static_cast<Box*>(owner)->measure_text_width(text, font, size, bold, width);
  }, elem.owner_box_);
  const auto& style = elem.computed_style();
  widths = resolve_tab_widths(tabs_, &style, style.font_size > 0 ? style.font_size : 14.0f, 0);
  if (available <= 0 || std::accumulate(widths.begin(), widths.end(), 0.f) <= available) return result;

  // Compress padding before splitting the strip. Derive the page from the
  // active index on every layout so resize, insertion and reorder need no
  // separate scroll position, and selecting a visible tab keeps it in place.
  const float minimum = std::min(40.f, elem.height());
  for (auto& width : widths) width = std::max(minimum, width - 16.f);
  if (widths.size() > 1 && std::accumulate(widths.begin(), widths.end(), 0.f) > available)
    result.inset = std::min(40.f, available * .25f);
  const float space = available - 2 * result.inset;
  size_t first = 0;
  while (first < widths.size()) {
    size_t end = first + 1;
    float used = std::min(space, widths[first]);
    while (end < widths.size() && used + widths[end] <= space) used += widths[end++];
    if (active_index_ < static_cast<int>(end)) {
      const float extra = (space - used) / static_cast<float>(end - first);
      for (size_t i = 0; i < widths.size(); ++i) {
        if (i < first) {
          widths[i] = 0;
          if (!tabs_[i].disabled) result.previous = static_cast<int>(i);
        } else if (i >= end) {
          widths[i] = 0;
          if (result.next == -1 && !tabs_[i].disabled) result.next = static_cast<int>(i);
        } else {
          widths[i] = std::min(space, widths[i]) + extra;
        }
      }
      break;
    }
    first = end;
  }
  return result;
}

std::vector<float> TabsWidget::header_widths(const Element& elem) const {
  return header_layout(elem).widths;
}

void TabsWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
  if (variant_ != Variant::Underline) {
    render_pills(commands, elem);
    return;
  }
  render_tabs(commands, elem);
  render_indicator(commands, elem);
}

void TabsWidget::render_pills(RenderCommandList& out, const Element& elem) {
  if (tabs_.empty() || elem.width() <= 0 || elem.height() <= 0) return;
  const auto& style = elem.computed_style();
  const bool floating = variant_ == Variant::Floating;
  const float width = elem.width() / tabs_.size(), height = elem.height();
  const float inset = std::min({floating ? 5.f : 4.f, width * .2f, height * .2f});
  const auto text = detail::part_ink(part("item"), detail::control_ink(style, {.35f, .4f, .48f, 1}));
  const auto active = detail::part_ink(part("selection"), style.text_color);
  const auto* indicator = part("indicator");
  const auto fill = detail::part_fill(indicator, {.9f, .94f, 1, 1});
  move_indicator(elem, active_index_ * width, width);
  const float radius = std::min({(height - 2 * inset) / 2, (width - 2 * inset) / 2,
                                 floating ? 28.f : 12.f});
  out.draw_rect(indicator_x_ + inset, inset, width - 2 * inset, height - 2 * inset, detail::part_radius(indicator, radius),
                Paint::solid(fill), elem.has_state("focus-visible") ? Paint::solid(active) : Paint::none(), 1.5f);
  for (int i = 0; i < static_cast<int>(tabs_.size()); ++i) {
    const auto& tab = tabs_[i];
    auto ink = i == active_index_ ? active : text;
    if (tab.disabled) {
      ink.a *= .45f;
      ink = detail::part_ink(part("disabled"), ink);
    }
    if (i == pressed_index_) ink.a *= .7f;
    const float left = i * width;
    out.save();
    out.clip_rect(left, 0, width, height);
    const float icon = tab.icon_path.empty() ? 0.f : std::min({24.f, width * .48f, height * .38f});
    const float stack = icon > 0 ? icon + 2.f : 0.f;
    if (icon > 0) {
      out.save();
      out.translate(left + (width - icon) / 2, (height - style.font_size - stack) / 2);
      out.scale(icon / 24, icon / 24);
      out.stroke_path(tab.icon_path, Paint::solid(ink), i == active_index_ ? 2.f : 1.7f);
      out.restore();
    }
    emit_text_block(out, layout_text_block(&style, tab.label, left, stack, width, height - stack,
                                           ink, TextVerticalAlign::Middle));
    out.restore();
  }
}

void TabsWidget::render_tabs(RenderCommandList& commands, const Element& elem) {
  if (elem.width() <= 0 || elem.height() <= 0) return;
  const auto* style = &elem.computed_style();

  const auto bg_color = detail::part_fill(&elem, {.96f, .96f, .96f, 1});
  const auto text_color = detail::part_ink(part("item"), detail::control_ink(*style, {.39f, .39f, .39f, 1}));
  const auto active_text = detail::part_ink(part("selection"), detail::control_ink(*style, Color::Black));
  const float line = detail::part_stroke(&elem, 0);
  commands.draw_rect(0, 0, elem.width(), elem.height(), detail::part_radius(&elem, 0),
                     Paint::solid(bg_color), line > 0 ? Paint::solid(style->border_color) : Paint::none(), line);

  const auto layout = header_layout(elem);
  const auto highlight = Paint::solid(detail::part_fill(part("highlight"), {.9f, .9f, .9f, 1}));
  if (layout.inset > 0) {
    auto arrow = [&](int key, float left, int target, float direction) {
      if (hover_index_ == key && target >= 0)
        commands.draw_rect(left, 0, layout.inset, elem.height(), 0, highlight, Paint::none(), 0);
      auto color = text_color;
      if (target < 0) color.a *= .35f;
      const auto pen = Paint::solid(color);
      const float cx = left + layout.inset / 2, cy = elem.height() / 2;
      const float r = std::min({5.f, layout.inset / 4, elem.height() / 4});
      const float dx = direction * r * .5f;
      commands.draw_line(cx - dx, cy - r, cx + dx, cy, pen, 2);
      commands.draw_line(cx + dx, cy, cx - dx, cy + r, pen, 2);
    };
    arrow(kPrevious, 0, layout.previous, -1);
    arrow(kNext, elem.width() - layout.inset, layout.next, 1);
    // A streaming append can introduce buttons without resizing the host.
    if (indicator_x_ < layout.inset || indicator_x_ + indicator_width_ > elem.width() - layout.inset)
      last_width_ = -1;
  }
  auto label_style = *style;
  label_style.white_space = WhiteSpace::NoWrap;
  label_style.text_overflow = TextOverflow::Ellipsis;
  float x = layout.inset;
  for (size_t i = 0; i < tabs_.size(); i++) {
    const auto& tab = tabs_[i];
    const float tab_width = layout.widths[i];
    if (tab_width <= 0) continue;

    if (static_cast<int>(i) == hover_index_ && static_cast<int>(i) != active_index_) {
      commands.draw_rect(x, 0, tab_width, elem.height(), 0, highlight, Paint::none(), 0);
    }

    Color tab_text_color;
    if (tab.disabled) {
      tab_text_color = detail::part_ink(part("disabled"), {.71f, .71f, .71f, 1});
    } else if (static_cast<int>(i) == active_index_) {
      tab_text_color = active_text;
    } else {
      tab_text_color = text_color;
    }

    commands.save();
    commands.clip_rect(x, 0, tab_width, elem.height());
    emit_text_block(commands, layout_text_block(&label_style, tab.label, x, 0, tab_width, elem.height(),
                                                tab_text_color, TextVerticalAlign::Middle));
    commands.restore();

    if (static_cast<int>(i) == active_index_) {
      move_indicator(elem, x, tab_width);
    }

    x += tab_width;
  }
}

void TabsWidget::render_indicator(RenderCommandList& commands, const Element& elem) {
  const auto* indicator = part("indicator");
  const float height = std::min(elem.height(), detail::part_height(indicator, 3));
  if (!tabs_.empty() && indicator_width_ > 0 && height > 0) {
    commands.draw_rect(indicator_x_, elem.height() - height, indicator_width_, height,
                       detail::part_radius(indicator, height / 2),
                       Paint::solid(detail::part_fill(indicator, {.23f, .51f, .96f, 1})), Paint::none(), 0);
  }
}

bool TabsWidget::handle_event(const Event& event, Element& elem) {
  if (elem.has_state("disabled")) return false;
  const auto activate = [&](int index) {
    if (tabs_[index].disabled) return;
    if (index == active_index_) {
      if (variant_ == Variant::Floating) emit_host_submit(tabs_[index].id);
      return;
    }
    set_active_index(index);
    elem.mark_layout_dirty();
    elem.mark_paint_dirty();
    const std::string selected = tabs_[index].id;
    if (on_change_) on_change_(index, selected);
    emit_host_change(selected);
  };

  if (event.type == EventType::KeyDown) {
    const auto count = static_cast<int>(tabs_.size());
    if (count == 0) return false;
    int index;
    int direction = 1;
    switch (event.key) {
      case KeyCode::Left: index = active_index_ - 1; direction = -1; break;
      case KeyCode::Right: index = active_index_ + 1; break;
      case KeyCode::Enter:
      case KeyCode::Space:
        if (variant_ != Variant::Floating) return false;
        activate(active_index_);
        return true;
      case KeyCode::Home: index = 0; break;
      case KeyCode::End: index = count - 1; direction = -1; break;
      default: return false;
    }
    for (int i = 0; i < count; ++i, index += direction) {
      if (index < 0) index = count - 1;
      if (index >= count) index = 0;
      if (!tabs_[index].disabled) {
        activate(index);
        return true;
      }
    }
    return false;
  }

  if (variant_ != Variant::Underline) {
    if (event.type == EventType::FocusOut || event.type == EventType::MouseLeave) {
      pressed_index_ = -1;
      elem.mark_paint_dirty();
      return false;
    }
    if (event.type != EventType::MouseDown && event.type != EventType::MouseUp) return false;
    if (event.button != MouseButton::Left || tabs_.empty() || elem.width() <= 0) return false;
    const auto pos = detail::css_render_to_local(&elem, graphics::Vec2(event.x, event.y));
    const bool inside = pos.x >= 0 && pos.y >= 0 && pos.x < elem.width() && pos.y < elem.height();
    const int index = inside ? std::min(int(tabs_.size()) - 1,
                                        int(pos.x * tabs_.size() / elem.width()))
                             : -1;
    const int pressed = pressed_index_;
    pressed_index_ = event.type == EventType::MouseDown ? index : -1;
    elem.mark_paint_dirty();
    if (event.type == EventType::MouseUp && index >= 0 && pressed == index) activate(index);
    return inside;
  }

  if (event.type != EventType::MouseDown && event.type != EventType::MouseMove &&
      event.type != EventType::MouseLeave) return false;
  if (event.type == EventType::MouseDown && event.button != MouseButton::Left) return false;
  int hit = -1;
  if (event.type != EventType::MouseLeave) {
    const auto pos = detail::css_render_to_local(&elem, graphics::Vec2(event.x, event.y));
    if (pos.y >= 0 && pos.y < elem.height()) {
      const auto layout = header_layout(elem);
      hit = header_hit(layout, elem.width(), pos.x);
      if (event.type == EventType::MouseDown) {
        const int target = hit == kPrevious ? layout.previous : hit == kNext ? layout.next : hit;
        if (target >= 0) activate(target);
        return hit != -1;
      }
    }
  }
  if (hit != hover_index_) {
    hover_index_ = hit;
    elem.mark_paint_dirty();
  }
  return false;
}

void TabsWidget::move_indicator(const Element& elem, float x, float width) {
  const bool resize = last_width_ != elem.width();
  last_width_ = elem.width();
  if (resize || (elem.owner_box_ && elem.owner_box_->media_environment().prefers_reduced_motion)) {
    slide_.finish();
    indicator_x_ = target_indicator_x_ = x;
    indicator_width_ = target_indicator_width_ = width;
  } else if (target_indicator_x_ != x || target_indicator_width_ != width) {
    from_x_ = indicator_x_;
    from_width_ = indicator_width_;
    target_indicator_x_ = x;
    target_indicator_width_ = width;
    if (from_x_ == x && from_width_ == width) slide_.finish();
    else slide_.start(&elem, 0, 1, part("indicator"));
    if (!slide_.active()) {
      indicator_x_ = x;
      indicator_width_ = width;
    }
  }
}

bool TabsWidget::needs_frame_update(const Element&) const {
  return !tabs_.empty() && slide_.active();
}

void TabsWidget::update(float, Element& elem) {
  if (!slide_.advance(elem)) return;
  const float t = slide_.value();
  indicator_x_ = t == 1 ? target_indicator_x_ : from_x_ + (target_indicator_x_ - from_x_) * t;
  indicator_width_ = t == 1 ? target_indicator_width_ : from_width_ + (target_indicator_width_ - from_width_) * t;
  elem.mark_paint_dirty();
}

void TabsWidget::attach_document_children(const UiNodeDefinition& definition,
                                          const std::vector<Element*>& built_children) {
  const auto read_string = [](const UiNodeDefinition &node, const char *key,
                              std::string fallback = {}) -> std::string {
    const auto it = node.properties.find(key);
    if (it == node.properties.end()) return fallback;
    const auto *s = std::get_if<std::string>(&it->second);
    return s ? *s : fallback;
  };
  const auto read_bool = [](const UiNodeDefinition &node, const char *key) -> bool {
    const auto it = node.properties.find(key);
    if (it == node.properties.end()) return false;
    const auto *b = std::get_if<bool>(&it->second);
    return b ? *b : false;
  };
  int child_active_index = -1;
  for (std::size_t i = 0; i < definition.children.size() && i < built_children.size(); ++i) {
    const auto &child_def = definition.children[i];
    std::string label = read_string(child_def, "title");
    if (label.empty()) label = read_string(child_def, "label");
    if (label.empty()) label = read_string(child_def, "text");
    if (label.empty()) label = "Tab " + std::to_string(i + 1);
    std::string tab_id = !child_def.id.empty()
                             ? child_def.id
                             : read_string(child_def, "value", "tab-" + std::to_string(i));
    const bool disabled = read_bool(child_def, "disabled");
    add_tab(label, tab_id, built_children[i], disabled, read_string(child_def, "icon-path"));
    if (read_bool(child_def, "active")) {
      child_active_index = static_cast<int>(i);
    }
  }
  const std::string active_id = read_string(definition, "active_id");
  if (!active_id.empty()) {
    set_active_id(active_id);
  } else if (const auto it = definition.properties.find("active_index");
             it != definition.properties.end()) {
    if (const auto *idx = std::get_if<float>(&it->second)) {
      set_active_index(static_cast<int>(*idx));
    }
  } else if (child_active_index >= 0) {
    set_active_index(child_active_index);
  }
}
} // namespace gUIkits
