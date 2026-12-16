/*
 * gUIkits - Element Implementation
 */

#include "gUIkits/element.h"
#include "gUIkits/box.h"
#include "gUIkits/render_command.h"
#include "gUIkits/renderer.h"
#include <graphics/cmeta_types.h>
#include <cctype>
#include <cmath>
#include <stdexcept>

namespace gUIkits {

namespace {

std::unordered_set<std::string> split_class_tokens(
    std::string_view class_list) {
  std::unordered_set<std::string> tokens;
  size_t cursor = 0;
  while (cursor < class_list.size()) {
    while (cursor < class_list.size() &&
           std::isspace(static_cast<unsigned char>(class_list[cursor]))) {
      ++cursor;
    }
    const size_t start = cursor;
    while (cursor < class_list.size() &&
           !std::isspace(static_cast<unsigned char>(class_list[cursor]))) {
      ++cursor;
    }
    if (start != cursor) {
      tokens.emplace(class_list.substr(start, cursor - start));
    }
  }
  return tokens;
}

void mark_selector_scope_dirty(Element* elem) {
  if (!elem) {
    return;
  }
  elem->mark_style_dirty();
  if (auto* parent = elem->parent_elem()) {
    parent->mark_style_dirty();
  }
}

void emit_element_render_commands(Element& elem, RenderCommandList& commands,
                                  const stun::graphics::Transform& parent_transform) {
  if (!elem.is_visible()) return;

  using stun::graphics::operator*;
  const stun::graphics::Transform local_transform =
      parent_transform * elem.local_transform();

  commands.save();
  commands.set_transform(local_transform);

  if (elem.opacity() < 1.0f) {
    commands.set_global_alpha(elem.opacity());
  }

  if (elem.clip() && elem.layout_width() > 0 && elem.layout_height() > 0) {
    commands.clip_rect(0, 0, elem.layout_width(), elem.layout_height());
  }

  for (auto* child : elem.children()) {
    if (child) {
      emit_element_render_commands(*static_cast<Element*>(child), commands,
                                   local_transform);
    }
  }

  commands.restore();
}

} // namespace

Element* Element::create(stun::tree::ArenaAllocator& arena, Symbol tag, const std::string& id) {
  auto* elem = arena.create<Element>(tag);
  if (!id.empty()) {
    elem->set_element_id(id);
  }
  return elem;
}

Element* Element::create(stun::tree::ArenaAllocator& arena, const std::string& tag, const std::string& id) {
  auto* elem = arena.create<Element>(Symbol(tag));
  elem->tag_str_ = tag;  // Store the tag string
  if (!id.empty()) {
    elem->set_element_id(id);
  }
  return elem;
}

void Element::add_class(Symbol cls) {
  const bool source_added = symbol_only_classes_.insert(cls).second;
  const bool selector_added = classes_.insert(cls).second;
  if (source_added || selector_added) {
    mark_selector_scope_dirty(this);
    if (owner_box_) {
      owner_box_->notify_utility_tree_changed();
    }
  }
}

void Element::add_class(const char* cls) {
  if (cls) {
    add_class(std::string(cls));
  }
}

void Element::add_class(const std::string& cls) {
  if (cls.empty() || !class_names_.insert(cls).second) {
    return;
  }
  classes_.insert(Symbol(cls));
  sync_class_attribute();
  mark_selector_scope_dirty(this);
  if (owner_box_) {
    owner_box_->notify_utility_tree_changed();
  }
}

void Element::add_classes(std::string_view class_list) {
  bool changed = false;
  size_t cursor = 0;
  while (cursor < class_list.size()) {
    while (cursor < class_list.size() &&
           std::isspace(static_cast<unsigned char>(class_list[cursor]))) {
      ++cursor;
    }
    const size_t start = cursor;
    while (cursor < class_list.size() &&
           !std::isspace(static_cast<unsigned char>(class_list[cursor]))) {
      ++cursor;
    }
    if (start != cursor) {
      std::string token(class_list.substr(start, cursor - start));
      if (class_names_.insert(token).second) {
        classes_.insert(Symbol(token));
        changed = true;
      }
    }
  }
  if (!changed) {
    return;
  }
  sync_class_attribute();
  mark_selector_scope_dirty(this);
  if (owner_box_) {
    owner_box_->notify_utility_tree_changed();
  }
}

void Element::set_classes(std::string_view class_list) {
  auto next_names = split_class_tokens(class_list);
  if (next_names == class_names_) {
    return;
  }

  class_names_ = std::move(next_names);
  for (auto it = utility_names_.begin(); it != utility_names_.end();) {
    if (class_names_.count(*it) == 0) {
      it = utility_names_.erase(it);
    } else {
      ++it;
    }
  }
  classes_ = symbol_only_classes_;
  for (const auto& name : class_names_) {
    classes_.insert(Symbol(name));
  }
  sync_class_attribute();
  mark_selector_scope_dirty(this);
  if (owner_box_) {
    owner_box_->notify_utility_tree_changed();
  }
}

void Element::toggle_class(const std::string& cls, bool enabled) {
  if (enabled) {
    add_class(cls);
  } else {
    remove_class(cls);
  }
}

bool Element::replace_class(const std::string& old_class,
                            const std::string& new_class) {
  if (old_class.empty() || new_class.empty() ||
      class_names_.count(old_class) == 0) {
    return false;
  }
  const bool replaces_utility = utility_names_.count(old_class) > 0;
  if (replaces_utility && owner_box_) {
    owner_box_->validate_utility_token(new_class);
  }
  auto next_names = class_names_;
  next_names.erase(old_class);
  next_names.insert(new_class);
  if (next_names == class_names_) {
    return false;
  }
  class_names_ = std::move(next_names);
  if (replaces_utility) {
    utility_names_.erase(old_class);
    utility_names_.insert(new_class);
  }
  classes_ = symbol_only_classes_;
  for (const auto& name : class_names_) {
    classes_.insert(Symbol(name));
  }
  sync_class_attribute();
  mark_selector_scope_dirty(this);
  if (owner_box_) {
    owner_box_->notify_utility_tree_changed();
  }
  return true;
}

void Element::remove_class(Symbol cls) {
  const bool source_removed = symbol_only_classes_.erase(cls) > 0;
  const auto previous_name_count = class_names_.size();
  for (auto it = class_names_.begin(); it != class_names_.end();) {
    if (Symbol(*it) == cls) {
      utility_names_.erase(*it);
      it = class_names_.erase(it);
    } else {
      ++it;
    }
  }
  const bool named_source_removed = class_names_.size() != previous_name_count;
  const bool selector_removed = classes_.erase(cls) > 0;
  if (source_removed || named_source_removed || selector_removed) {
    sync_class_attribute();
    mark_selector_scope_dirty(this);
    if (owner_box_) {
      owner_box_->notify_utility_tree_changed();
    }
  }
}

void Element::remove_class(const char* cls) {
  if (cls) {
    remove_class(std::string(cls));
  }
}

void Element::remove_class(const std::string& cls) {
  if (cls.empty() || class_names_.erase(cls) == 0) {
    return;
  }
  utility_names_.erase(cls);

  const Symbol symbol(cls);
  const bool has_named_source = std::any_of(
      class_names_.begin(), class_names_.end(),
      [symbol](const std::string& name) { return Symbol(name) == symbol; });
  if (!has_named_source && symbol_only_classes_.count(symbol) == 0) {
    classes_.erase(symbol);
  }
  sync_class_attribute();
  mark_selector_scope_dirty(this);
  if (owner_box_) {
    owner_box_->notify_utility_tree_changed();
  }
}

void Element::add_utility(const std::string& utility) {
  if (utility.empty()) {
    throw std::invalid_argument("utility token must not be empty");
  }
  if (owner_box_) {
    owner_box_->validate_utility_token(utility);
  }
  const bool requirement_added = utility_names_.insert(utility).second;
  const bool class_existed = class_names_.count(utility) > 0;
  add_class(utility);
  if (requirement_added && class_existed && owner_box_) {
    owner_box_->notify_utility_tree_changed();
  }
}

void Element::add_utilities(std::string_view utility_list) {
  const auto tokens = split_class_tokens(utility_list);
  for (const auto& token : tokens) {
    if (owner_box_) {
      owner_box_->validate_utility_token(token);
    }
  }
  for (const auto& token : tokens) {
    add_utility(token);
  }
}

void Element::set_utilities(std::string_view utility_list) {
  auto next = split_class_tokens(utility_list);
  for (const auto& token : next) {
    if (owner_box_) {
      owner_box_->validate_utility_token(token);
    }
  }
  if (next == utility_names_) {
    return;
  }

  for (const auto& token : utility_names_) {
    class_names_.erase(token);
  }
  for (const auto& token : next) {
    class_names_.insert(token);
  }
  utility_names_ = std::move(next);
  classes_ = symbol_only_classes_;
  for (const auto& name : class_names_) {
    classes_.insert(Symbol(name));
  }
  sync_class_attribute();
  mark_selector_scope_dirty(this);
  if (owner_box_) {
    owner_box_->notify_utility_tree_changed();
  }
}

void Element::toggle_utility(const std::string& utility, bool enabled) {
  if (enabled) {
    add_utility(utility);
  } else {
    remove_utility(utility);
  }
}

void Element::remove_utility(const std::string& utility) {
  if (utility_names_.erase(utility) == 0) {
    return;
  }
  remove_class(utility);
}

void Element::sync_class_attribute() {
  std::vector<std::string> ordered(class_names_.begin(), class_names_.end());
  std::sort(ordered.begin(), ordered.end());
  class_attribute_.clear();
  for (const auto& name : ordered) {
    if (!class_attribute_.empty()) {
      class_attribute_.push_back(' ');
    }
    class_attribute_ += name;
  }
}

void Element::mark_tree_structure_dirty() {
  mark_style_dirty();
  if (owner_box_) {
    owner_box_->notify_utility_tree_changed();
  }
}

void Element::set_element_id(const std::string& id) {
  if (id_str_ == id) {
    return;
  }

  const std::string old_id = id_str_;
  id_ = Symbol(id);
  id_str_ = id;
  set_id(id);
  if (owner_box_) {
    owner_box_->reindex_element_id(this, old_id, id);
  }
}

void Element::set_attribute(Symbol name, const std::string& value) {
  static const Symbol class_name("class");
  if (name == class_name) {
    set_classes(value);
    return;
  }
  auto it = attributes_.find(name);
  if (it != attributes_.end() && it->second == value) {
    return;
  }
  attributes_[name] = value;
  mark_selector_scope_dirty(this);
}

void Element::remove_attribute(Symbol name) {
  static const Symbol class_name("class");
  if (name == class_name) {
    set_classes("");
    return;
  }
  if (attributes_.erase(name) > 0) {
    mark_selector_scope_dirty(this);
  }
}

bool Element::has_attribute(Symbol name) const {
  static const Symbol class_name("class");
  return name == class_name ? !class_names_.empty()
                            : attributes_.count(name) > 0;
}

const std::string* Element::attribute(Symbol name) const {
  static const Symbol class_name("class");
  if (name == class_name) {
    return class_names_.empty() ? nullptr : &class_attribute_;
  }
  auto it = attributes_.find(name);
  return it != attributes_.end() ? &it->second : nullptr;
}

void Element::set_custom_property(const std::string& name,
                                  const std::string& value) {
  if (name.size() < 3 || name[0] != '-' || name[1] != '-') {
    throw std::invalid_argument("CSS custom property names must start with --");
  }
  const Symbol symbol(name);
  auto it = custom_properties_.find(symbol);
  if (it != custom_properties_.end() && it->second == value) {
    return;
  }
  custom_properties_[symbol] = value;
  mark_style_dirty();
}

void Element::remove_custom_property(const std::string& name) {
  if (custom_properties_.erase(Symbol(name)) > 0) {
    mark_style_dirty();
  }
}

const std::string* Element::custom_property(const std::string& name) const {
  auto it = custom_properties_.find(Symbol(name));
  return it != custom_properties_.end() ? &it->second : nullptr;
}

bool Element::set_registered_style_number(
    const RegisteredStyleProperty& property, double source) {
  float value = 0.0f;
  if (!property.write ||
      !detail::style_property_number_from_double(property, source, value)) {
    return false;
  }
  const auto found = registered_style_numbers_.find(property.id);
  if (found != registered_style_numbers_.end() && found->second == value) {
    return true;
  }
  registered_style_numbers_[property.id] = value;
  mark_dirty(stun::layout::DirtyFlags::Content);
  if (owner_box_) {
    owner_box_->notify_dirty_style();
  }
  detail::mark_style_property_dirty(*this, property);
  return true;
}

bool Element::remove_registered_style_number(
    RegisteredStylePropertyId property_id) {
  const auto* property = detail::style_property_descriptor(property_id);
  if (!property || registered_style_numbers_.erase(property_id) == 0) {
    return false;
  }
  mark_dirty(stun::layout::DirtyFlags::Content);
  if (owner_box_) {
    owner_box_->notify_dirty_style();
  }
  detail::mark_style_property_dirty(*this, *property);
  return true;
}

const float* Element::registered_style_number(
    RegisteredStylePropertyId property) const noexcept {
  const auto found = registered_style_numbers_.find(property);
  return found != registered_style_numbers_.end() ? &found->second : nullptr;
}

void Element::set_state(Symbol state, bool active) {
  bool changed = false;
  if (active) {
    changed = pseudo_states_.insert(state).second;
  } else {
    changed = pseudo_states_.erase(state) > 0;
  }
  if (!changed) {
    return;
  }

  if (owner_box_ && owner_box_->style_state_affects_selectors(state)) {
      mark_selector_scope_dirty(this);
    return;
  }

  if (native_paint_ && state == Symbol("hover")) {
    // The admitted native effect is paint-only and non-inherited. Reuse
    // Box's existing style computation without invalidating layout.
    mark_dirty(stun::layout::DirtyFlags::Content);
    if (owner_box_) owner_box_->notify_dirty_style();
    mark_paint_dirty();
  }
  if (widget && widget->state_affects_paint(state)) {
    mark_paint_dirty();
  }
}

void Element::set_text(const std::string& text) {
  if (text_content_ == text) return;
  text_content_ = text;
  mark_layout_dirty();
}

// ============================================================================
// 脏标记（冒泡到 Box）
// ============================================================================

void Element::mark_style_dirty() {
  mark_dirty(stun::layout::DirtyFlags::Content | stun::layout::DirtyFlags::Layout | stun::layout::DirtyFlags::Visual);
  if (owner_box_) {
    owner_box_->notify_dirty_style();
    owner_box_->notify_dirty_layout();
    owner_box_->notify_dirty_paint();
  }
}

void Element::mark_layout_dirty() {
  mark_dirty(stun::layout::DirtyFlags::Layout | stun::layout::DirtyFlags::Bounds);
  if (owner_box_) {
    owner_box_->notify_dirty_layout();
    owner_box_->notify_dirty_paint();  // Layout changes require repaint
  }
}

void Element::mark_paint_dirty() {
  mark_dirty(stun::layout::DirtyFlags::Visual);
  if (owner_box_) {
    owner_box_->notify_dirty_paint();
  }
}

void Element::emit_render_commands(RenderCommandList& commands) {
  emit_element_render_commands(*this, commands, stun::graphics::make_identity());
}

void Element::render(stun::graphics::Renderer& renderer) {
  Renderer wrapped_renderer(&renderer);
  RenderCommandList commands(wrapped_renderer.capabilities());
  emit_render_commands(commands);
  commands.replay(wrapped_renderer);
}

} // namespace gUIkits
