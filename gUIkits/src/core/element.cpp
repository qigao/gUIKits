/*
 * gUIkits - Element Implementation
 */

#include <gUIkits/detail/motion_effects.h>
#include <gUIkits/motion/layout.h>
#include <gUIkits/core/element.h>
#include <gUIkits/core/box.h>
#include "gUIkits/render_command.h"
#include "gUIkits/renderer.h"
#include <graphics/cmeta_types.h>
#include <cctype>
#include <cstdlib>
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

void emit_element_render_commands(Element& elem, RenderCommandList& commands,
                                  const gUIkits::graphics::Transform& parent_transform) {
  if (!elem.is_visible()) return;

  using gUIkits::graphics::operator*;
  const gUIkits::graphics::Transform local_transform =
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

Element* Element::create(gUIkits::tree::ArenaAllocator& arena, Symbol tag, const std::string& id) {
  auto* elem = arena.create<Element>(tag);
  if (!id.empty()) {
    elem->set_element_id(id);
  }
  return elem;
}

Element* Element::create(gUIkits::tree::ArenaAllocator& arena, const std::string& tag, const std::string& id) {
  return create(arena, Symbol(tag), id);
}

void Element::add_class(Symbol cls) {
  const bool source_added = symbol_only_classes_.insert(cls).second;
  const bool selector_added = classes_.insert(cls).second;
  if (source_added || selector_added) {
    mark_selector_scope_dirty();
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
  mark_selector_scope_dirty();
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
  mark_selector_scope_dirty();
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
  mark_selector_scope_dirty();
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
  mark_selector_scope_dirty();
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
    mark_selector_scope_dirty();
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
  mark_selector_scope_dirty();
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
  mark_selector_scope_dirty();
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

void Element::mark_selector_scope_dirty() {
  mark_style_dirty();
  // Box already propagates a recomputed style through its descendants.
  // Only relational selectors can make this mutation affect another branch.
  const auto scope = owner_box_ ? owner_box_->style_engine_.selector_scope() : SelectorScope::Siblings;
  if (scope == SelectorScope::Subtree || !parent_elem())
    return;
  auto* scope_root = parent_elem();
  if (scope == SelectorScope::Tree)
    while (scope_root->parent_elem())
      scope_root = scope_root->parent_elem();
  scope_root->mark_style_dirty();
}

void Element::mark_tree_structure_dirty() {
  mark_style_dirty();
  if (owner_box_) {
    owner_box_->notify_utility_tree_changed();
  }
}

void Element::set_element_id(const std::string& id) {
  if (element_id_text() == id) return;
  const std::string old_id = element_id_text();
  Node::set_id(id);
  id_ = id.empty() ? Symbol{} : Symbol(id);
  if (owner_box_) {
    owner_box_->reindex_element_id(this, old_id, id);
  }
  mark_selector_scope_dirty();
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
  static const Symbol motion_layout("data-motion-layout");
  if (name == motion_layout) {
    set_layout_motion(value == "position" ? LayoutMotion::Position :
                      value == "bounds" ? LayoutMotion::Bounds : LayoutMotion::None);
  }
  attributes_[name] = value;
  static const Symbol motion_key("data-motion-key");
  if (name == motion_key) mark_layout_dirty();
  mark_selector_scope_dirty();
}

void Element::remove_attribute(Symbol name) {
  static const Symbol class_name("class");
  if (name == class_name) {
    set_classes("");
    return;
  }
  if (attributes_.erase(name) > 0) {
    static const Symbol motion_layout("data-motion-layout");
    if (name == motion_layout) set_layout_motion(LayoutMotion::None);
    static const Symbol motion_key("data-motion-key");
    if (name == motion_key) mark_layout_dirty();
    mark_selector_scope_dirty();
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
  mark_dirty(gUIkits::layout::DirtyFlags::Content);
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
  mark_dirty(gUIkits::layout::DirtyFlags::Content);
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
    mark_selector_scope_dirty();
    return;
  }

  if (native_paint_ && state == Symbol("hover")) {
    // The admitted native effect is paint-only and non-inherited. Reuse
    // Box's existing style computation without invalidating layout.
    mark_dirty(gUIkits::layout::DirtyFlags::Content);
    if (owner_box_) owner_box_->notify_dirty_style();
    mark_paint_dirty();
  }
  if (widget && widget->state_affects_paint(state)) {
    mark_paint_dirty();
  }
}

void Element::set_text(const std::string& text) {
  if (text_content_ == text) return;
  const bool replacing = !text_content_.empty() && !text.empty();
  text_content_ = text;
  if (replacing) {
    static const Symbol motion_text("data-motion-text");
    motion::trigger(*this, motion_text);
  }
  mark_layout_dirty();
}

// ============================================================================
// 脏标记（冒泡到 Box）
// ============================================================================

void Element::mark_style_dirty() {
  mark_dirty(gUIkits::layout::DirtyFlags::Content | gUIkits::layout::DirtyFlags::Layout | gUIkits::layout::DirtyFlags::Visual);
  if (owner_box_) {
    owner_box_->notify_dirty_style();
    owner_box_->notify_dirty_layout();
    owner_box_->notify_dirty_paint();
  }
}

void Element::set_motion_input(std::optional<float> progress) {
  if (progress && !std::isfinite(*progress)) progress.reset();
  if (progress) *progress = std::clamp(*progress, 0.f, 1.f);
  if (motion_input_ == progress) return;
  motion_input_ = progress;
  mark_paint_dirty();
}

void Element::set_layout_motion(LayoutMotion mode, float duration_ms) {
  if (mode == LayoutMotion::None || !(duration_ms > 0) || !std::isfinite(duration_ms)) {
    if (!layout_track_) return;
    layout_track_.reset();
  } else {
    if (layout_track_ && layout_track_->mode == mode && layout_track_->default_duration == duration_ms)
      return;
    layout_track_ = std::make_unique<LayoutTrack>(LayoutTrack{mode, duration_ms});
  }
  mark_layout_dirty();
}

void Element::LayoutTrack::begin(Bounds initial, float now, const ComputedStyle& style) {
  static const Symbol duration_var("--layout-duration"), easing_var("--layout-easing");
  duration = default_duration;
  const auto raw = style.get_variable(duration_var);
  if (!raw.empty()) {
    char* unit = nullptr;
    const float number = std::strtof(raw.c_str(), &unit);
    const std::string_view suffix(unit);
    const float ms = suffix == "s" ? number * 1000 : number;
    if (unit != raw.c_str() && (suffix == "s" || suffix == "ms") &&
        std::isfinite(ms) && ms >= 0 && ms <= 60000)
      duration = ms;
  }
  curve = easing::get(style.get_variable(easing_var, "ease-out-cubic"));
  from = initial;
  start = now;
  running = duration > 0;
}

Element::LayoutTrack::Bounds Element::LayoutTrack::sample(float now) const {
  if (!running || now >= start + duration) return target;
  const float t = curve(std::clamp((now - start) / duration, 0.0f, 1.0f));
  return motion::SharedElement<Bounds>{from, target}.sample(t);
}

// Use parent-local geometry. Scrolling and ancestor transforms are applied
// separately so a child does not animate its parent's displacement twice.
float Element::commit_layout_motion(float now, bool reduced) {
  auto& track = *layout_track_;
  const LayoutTrack::Bounds next{x(), y(), width(), height()};
  const Element* root = this;
  while (root->parent_elem()) root = root->parent_elem();
  if (root != owner_box_->root() || !(next.w > 0 && next.h > 0) ||
      !std::isfinite(next.x) || !std::isfinite(next.y) ||
      !std::isfinite(next.w) || !std::isfinite(next.h) || !is_effectively_visible()) {
    track.measured = track.running = false;
    return 0;
  }
  if (reduced || !track.measured) {
    track.target = next;
    track.measured = true;
    track.running = false;
    return 0;
  }
  const bool resize = track.mode == LayoutMotion::Bounds &&
                      (track.target.w != next.w || track.target.h != next.h);
  if (track.target.x != next.x || track.target.y != next.y || resize) {
    // Input can change the target between display frames. Reuse the same
    // presented instant as a shared-key handoff in the surrounding scene.
    track.begin(track.sample(owner_box_->last_positioned_ms_), now, style_);
    mark_paint_dirty();
  }
  track.target = next;
  if (now >= track.start + track.duration) track.running = false;
  return track.running ? track.start + track.duration : 0;
}

Element::LayoutTransform Element::layout_transform() const {
  if (!layout_track_ || !layout_track_->running || !owner_box_ ||
      owner_box_->media_environment().prefers_reduced_motion) return {};
  const auto& track = *layout_track_;
  const float now = owner_box_->time();
  if (now >= track.start + track.duration) return {};
  const auto current = track.sample(now);
  LayoutTransform result;
  result.x = current.x - track.target.x;
  result.y = current.y - track.target.y;
  if (track.mode == LayoutMotion::Bounds) {
    result.scale_x = current.w / track.target.w;
    result.scale_y = current.h / track.target.h;
  }
  return result;
}

void Element::mark_layout_dirty() {
  mark_dirty(gUIkits::layout::DirtyFlags::Layout | gUIkits::layout::DirtyFlags::Bounds);
  if (owner_box_) {
    owner_box_->notify_dirty_layout();
    owner_box_->notify_dirty_paint();  // Layout changes require repaint
  }
}

void Element::mark_paint_dirty() {
  mark_dirty(gUIkits::layout::DirtyFlags::Visual);
  if (owner_box_) {
    owner_box_->notify_dirty_paint();
  }
}

void Element::emit_render_commands(RenderCommandList& commands) {
  emit_element_render_commands(*this, commands, gUIkits::graphics::make_identity());
}

void Element::render(gUIkits::graphics::Renderer& renderer) {
  Renderer wrapped_renderer(&renderer);
  RenderCommandList commands(wrapped_renderer.capabilities());
  emit_render_commands(commands);
  commands.replay(wrapped_renderer);
}

} // namespace gUIkits
