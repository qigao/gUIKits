/*
 * gUIkits - Element (DOM Node)
 *
 * Element 继承 gUIkits::tree::Group，获得：
 * - 变换、脏标记、事件回调（来自 Node）
 * - 子节点管理、布局计算（来自 Group）
 *
 * Element 新增：
 * - CSS 类和伪状态
 * - ComputedStyle（内嵌）
 * - Widget 指针（可选）
 */

#ifndef GUIKITS_ELEMENT_H
#define GUIKITS_ELEMENT_H

#include <gUIkits/export.h>

#include <gUIkits/computed_style.h>
#include <gUIkits/style_property.h>
#include <gUIkits/core/widget.h>
#include <gUIkits/tree/group.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <optional>
#include <string_view>
#include <vector>

namespace gUIkits {

// Forward declaration
class GUIKITS_API Box;
class GUIKITS_API StyleEngine;
namespace detail { struct ElementStyleAccess; }
class GUIKITS_API BoxMutationHost;
class GUIKITS_API BoxPreparedMutation;
class GUIKITS_API RenderCommandList;
class GUIKITS_API UiDocumentInstantiator;
namespace tailwind { class NativeProgram; }

enum class ElementOwnership {
  Application,
  Widget,
};

/**
 * Element - 继承 gUIkits::tree::Group 的 DOM 节点
 *
 * 继承自 gUIkits::tree::Group：
 * - x_, y_, scale_x_, scale_y_, rotation_, opacity_, visible_ (来自 Node)
 * - dirty_flags_ (来自 Node)
 * - children_, layout 属性 (来自 Group)
 *
 * 新增属性：
 * - tag, id, classes, pseudo_states (CSS 选择器)
 * - computed_style (内嵌样式)
 * - widget (可选组件)
 */
class GUIKITS_API Element : public gUIkits::tree::Group {
public:
  // Arena 分配工厂
  static Element* create(gUIkits::tree::ArenaAllocator& arena, Symbol tag, const std::string& id = "");
  static Element* create(gUIkits::tree::ArenaAllocator& arena, const std::string& tag, const std::string& id = "");

  // 类型标识
  gUIkits::tree::NodeType type() const override { return gUIkits::tree::NodeType::Group; }
  const char* type_name() const override { return "Element"; }

  // ========== 身份 ==========
  Symbol tag_name() const { return tag_; }
  Symbol element_id() const { return id_; }
  // Full text is authoritative for indexing and for IDs with colliding symbols.
  const std::string& element_id_text() const noexcept { return Node::id(); }
  void set_element_id(const std::string& id);
  void set_element_id(const char* id) { set_element_id(std::string(id ? id : "")); }

  ElementOwnership ownership() const { return ownership_; }
  bool is_widget_owned() const { return ownership_ == ElementOwnership::Widget; }

  // ========== CSS 类操作 ==========
  void add_class(Symbol cls);
  void add_class(const char* cls);
  void add_class(const std::string& cls);
  void add_classes(std::string_view class_list);
  void set_classes(std::string_view class_list);
  void toggle_class(const std::string& cls, bool enabled);
  bool replace_class(const std::string& old_class,
                     const std::string& new_class);
  void remove_class(Symbol cls);
  void remove_class(const char* cls);
  void remove_class(const std::string& cls);
  bool has_class(Symbol cls) const { return classes_.count(cls) > 0; }
  const std::unordered_set<Symbol, SymbolHash>& classes() const { return classes_; }
  const std::unordered_set<std::string>& class_names() const {
    return class_names_;
  }
  void add_utility(const std::string& utility);
  void add_utilities(std::string_view utility_list);
  void set_utilities(std::string_view utility_list);
  void toggle_utility(const std::string& utility, bool enabled);
  void remove_utility(const std::string& utility);
  const std::unordered_set<std::string>& utility_names() const {
    return utility_names_;
  }

  // ========== Attributes ==========
  void set_attribute(Symbol name, const std::string& value = "");
  void set_attribute(const char* name, const std::string& value = "") {
    set_attribute(Symbol(name), value);
  }
  void set_attribute(const std::string& name, const std::string& value = "") {
    set_attribute(Symbol(name), value);
  }
  void remove_attribute(Symbol name);
  void remove_attribute(const char* name) { remove_attribute(Symbol(name)); }
  void remove_attribute(const std::string& name) { remove_attribute(Symbol(name)); }
  bool has_attribute(Symbol name) const;
  bool has_attribute(const char* name) const { return has_attribute(Symbol(name)); }
  bool has_attribute(const std::string& name) const { return has_attribute(Symbol(name)); }
  const std::string* attribute(Symbol name) const;
  const std::string* attribute(const char* name) const {
    return attribute(Symbol(name));
  }
  const std::string* attribute(const std::string& name) const {
    return attribute(Symbol(name));
  }

  // ========== Inline CSS custom properties ==========
  void set_custom_property(const std::string& name, const std::string& value);
  void remove_custom_property(const std::string& name);
  const std::string* custom_property(const std::string& name) const;
  const std::unordered_map<Symbol, std::string, SymbolHash>&
  custom_properties() const {
    return custom_properties_;
  }
  bool set_registered_style_number(const RegisteredStyleProperty& property,
                                   double source);
  bool remove_registered_style_number(RegisteredStylePropertyId property);
  const float* registered_style_number(
      RegisteredStylePropertyId property) const noexcept;
  const std::unordered_map<RegisteredStylePropertyId, float>&
  registered_style_numbers() const noexcept {
    return registered_style_numbers_;
  }
  const std::unordered_map<RegisteredStylePropertyId, Color>&
  registered_style_colors() const noexcept {
    return registered_style_colors_;
  }

  const tailwind::NativeProgram* native_paint_program() const noexcept {
    return native_paint_.get();
  }

  // ========== 伪状态操作 ==========
  void set_state(Symbol state, bool active = true);
  void set_state(const char* state, bool active = true) { set_state(Symbol(state), active); }
  bool has_state(Symbol state) const { return pseudo_states_.count(state) > 0; }

  void add_state(Symbol state) { set_state(state, true); }
  void remove_state(Symbol state) { set_state(state, false); }

  void set_hover(bool hover) { set_state("hover", hover); }
  void set_active(bool active) { set_state("active", active); }
  void set_focus(bool focus) { set_state("focus", focus); }
  void set_focus_visible(bool focus_visible) {
    set_state("focus-visible", focus_visible);
  }

  bool is_hover() const { return has_state("hover"); }
  bool is_active() const { return has_state("active"); }
  bool is_focus() const { return has_state("focus"); }
  bool is_focus_visible() const { return has_state("focus-visible"); }

  // ========== 内容操作 ==========
  void set_text(const std::string& text);
  const std::string& text() const { return text_content_; }

  // ========== 树操作 (委托给 Group) ==========
  void add_child(gUIkits::tree::Node::RawPtr child) {
    auto* elem = dynamic_cast<Element*>(child);
    if (is_widget_owned() || !elem || elem->is_widget_owned()) {
      return;
    }
    gUIkits::tree::Group::add_child(elem);
    elem->owner_box_ = owner_box_;
    mark_tree_structure_dirty();
  }

  template<typename T>
  void add_child(const std::shared_ptr<T>& child) {
    auto* elem = child ? dynamic_cast<Element*>(child.get()) : nullptr;
    if (is_widget_owned() || !elem || elem->is_widget_owned()) {
      return;
    }
    gUIkits::tree::Group::add_child(child);
    elem->owner_box_ = owner_box_;
    mark_tree_structure_dirty();
  }

  void insert_child(gUIkits::tree::Node::RawPtr child, size_t index) {
    auto* elem = dynamic_cast<Element*>(child);
    if (is_widget_owned() || !elem || elem->is_widget_owned()) {
      return;
    }
    gUIkits::tree::Group::insert_child(elem, index);
    elem->owner_box_ = owner_box_;
    mark_tree_structure_dirty();
  }

  template<typename T>
  void insert_child(const std::shared_ptr<T>& child, size_t index) {
    auto* elem = child ? dynamic_cast<Element*>(child.get()) : nullptr;
    if (is_widget_owned() || !elem || elem->is_widget_owned()) {
      return;
    }
    gUIkits::tree::Group::insert_child(child, index);
    elem->owner_box_ = owner_box_;
    mark_tree_structure_dirty();
  }

  void remove_child(gUIkits::tree::Node::RawPtr child) {
    auto* elem = dynamic_cast<Element*>(child);
    if (is_widget_owned() || !elem || elem->is_widget_owned()) {
      return;
    }
    gUIkits::tree::Group::remove_child(elem);
    mark_tree_structure_dirty();
  }

  void remove_child_at(size_t index) {
    auto* elem = index < children().size()
                     ? dynamic_cast<Element*>(children()[index])
                     : nullptr;
    if (is_widget_owned() || !elem || elem->is_widget_owned()) {
      return;
    }
    gUIkits::tree::Group::remove_child_at(index);
    mark_tree_structure_dirty();
  }

  void clear_children() {
    if (is_widget_owned()) {
      return;
    }
    const auto snapshot = children();
    for (auto* child : snapshot) {
      remove_child(child);
    }
  }

  void clear() { clear_children(); }

  /**
   * Atomically validates and replaces application-owned children.
   *
   * @complexity Expected O(n) time and O(n) temporary space.
   */
  void replace_children(const std::vector<Element*>& children) {
    if (is_widget_owned()) {
      throw std::invalid_argument(
          "widget-owned elements cannot replace their children");
    }
    std::unordered_set<Element*> unique;
    unique.reserve(children.size());
    std::vector<gUIkits::tree::Node::RawPtr> prepared;
    prepared.reserve(children.size());
    for (auto* child : children) {
      if (!child || child == this || child->is_widget_owned() ||
          (child->parent_elem() && child->parent_elem() != this) ||
          (child->owner_box_ && owner_box_ && child->owner_box_ != owner_box_) ||
          !unique.insert(child).second) {
        throw std::invalid_argument(
            "replacement children must be unique, detached or existing "
            "application elements of the same Box");
      }
      prepared.push_back(child);
    }

    // This operation preallocates all child storage while the old tree is
    // untouched, and commits only through no-throw pointer/container swaps.
    gUIkits::tree::Group::replace_children_prevalidated(prepared);
    for (auto* child : children) child->owner_box_ = owner_box_;
    mark_tree_structure_dirty();
  }

  Element* append(Element* child) {
    if (is_widget_owned() || !child) {
      return nullptr;
    }
    if (child->is_widget_owned()) {
      return child->parent_elem() == this ? child : nullptr;
    }
    add_child(child);
    child->owner_box_ = owner_box_;
    return child;
  }

  bool remove(Element* child) {
    if (is_widget_owned() || !child || child->is_widget_owned()) {
      return false;
    }
    const bool attached = child->parent_elem() == this;
    remove_child(child);
    return attached;
  }

  Element* parent_elem() const {
    return static_cast<Element*>(parent());
  }

  // 获取子元素数量
  size_t child_count() const { return children().size(); }

  // 获取第 i 个子元素（直接 static_cast，因为 append 只接受 Element*）
  Element* child_at(size_t i) const {
    return static_cast<Element*>(children()[i]);
  }

  // 遍历子元素（避免分配 vector）
  template<typename Fn>
  void for_each_child(Fn&& fn) const {
    for (auto* child : children()) {
      fn(static_cast<Element*>(child));
    }
  }

  // ========== 布局访问 ==========
  // 使用 Group 的 x(), y() 和 layout_width(), layout_height()
  float width() const { return layout_width(); }
  float height() const { return layout_height(); }

  void set_layout_bounds(float x, float y, float w, float h) {
    set_x(x);
    set_y(y);
    set_layout_size(w, h);
  }

  // Absolute position (sum of all parent positions)
  float absolute_x() const {
    float ax = x();
    for (gUIkits::tree::Node* p = parent(); p; p = p->parent()) {
      ax += p->x();
      if (auto* elem = dynamic_cast<Element*>(p)) {
        ax -= elem->scroll_x_;
      }
    }
    return ax;
  }

  float absolute_y() const {
    float ay = y();
    for (gUIkits::tree::Node* p = parent(); p; p = p->parent()) {
      ay += p->y();
      if (auto* elem = dynamic_cast<Element*>(p)) {
        ay -= elem->scroll_y_;
      }
    }
    return ay;
  }

  // ========== 滚动状态 ==========
  float scroll_x() const { return scroll_x_; }
  float scroll_y() const { return scroll_y_; }
  float max_scroll_x() const { return max_scroll_x_; }
  float max_scroll_y() const { return max_scroll_y_; }
  float scroll_content_width() const { return scroll_content_width_; }
  float scroll_content_height() const { return scroll_content_height_; }
  bool is_scroll_container() const { return scroll_container_; }
  bool can_scroll_x() const { return scroll_container_ && max_scroll_x_ > 0.0f; }
  bool can_scroll_y() const { return scroll_container_ && max_scroll_y_ > 0.0f; }

  void set_scroll_metrics(bool enabled, float content_width, float content_height,
                          float max_scroll_x, float max_scroll_y) {
    scroll_container_ = enabled;
    scroll_content_width_ = std::max(content_width, 0.0f);
    scroll_content_height_ = std::max(content_height, 0.0f);
    max_scroll_x_ = std::max(max_scroll_x, 0.0f);
    max_scroll_y_ = std::max(max_scroll_y, 0.0f);
    scroll_x_ = std::clamp(scroll_x_, 0.0f, max_scroll_x_);
    scroll_y_ = std::clamp(scroll_y_, 0.0f, max_scroll_y_);
  }

  bool set_scroll_offset(float x, float y) {
    const float next_x = std::clamp(x, 0.0f, max_scroll_x_);
    const float next_y = std::clamp(y, 0.0f, max_scroll_y_);
    if (std::fabs(next_x - scroll_x_) <= 0.001f &&
        std::fabs(next_y - scroll_y_) <= 0.001f) {
      return false;
    }
    scroll_x_ = next_x;
    scroll_y_ = next_y;
    // Offsets translate already laid-out content. Positioning still runs on
    // every update, and bindings or scroll handlers can request real layout.
    mark_paint_dirty();
    if (onscroll_) {
      onscroll_(scroll_x_, scroll_y_);
    }
    return true;
  }

  using ScrollCallback = std::function<void(float, float)>;
  void on_scroll(ScrollCallback cb) { onscroll_ = std::move(cb); }
  const ScrollCallback& scroll_callback() const { return onscroll_; }

  bool scroll_by(float dx, float dy) {
    return set_scroll_offset(scroll_x_ + dx, scroll_y_ + dy);
  }

  bool bounds_in_ancestor_content(const Element* ancestor, float& x, float& y,
                                  float& w, float& h) const {
    x = 0.0f;
    y = 0.0f;
    w = width();
    h = height();

    const Element* current = this;
    while (current && current != ancestor) {
      x += current->x();
      y += current->y();
      current = current->parent_elem();
    }
    return current == ancestor;
  }

  bool scroll_descendant_into_view(const Element* descendant,
                                   const float scroll_padding[4],
                                   const float scroll_margin[4]) {
    if (!descendant || descendant == this || !scroll_container_) {
      return false;
    }

    float target_x = 0.0f;
    float target_y = 0.0f;
    float target_w = 0.0f;
    float target_h = 0.0f;
    if (!descendant->bounds_in_ancestor_content(this, target_x, target_y, target_w,
                                                target_h)) {
      return false;
    }

    float next_scroll_x = scroll_x_;
    float next_scroll_y = scroll_y_;

    if (can_scroll_x()) {
      const float visible_left = scroll_x_ + std::max(scroll_padding[3], 0.0f);
      const float visible_right =
          scroll_x_ + width() - std::max(scroll_padding[1], 0.0f);
      const float target_left = target_x - std::max(scroll_margin[3], 0.0f);
      const float target_right = target_x + target_w + std::max(scroll_margin[1], 0.0f);
      const float visible_width = std::max(visible_right - visible_left, 0.0f);
      const float target_width = std::max(target_right - target_left, 0.0f);
      if (target_left < visible_left) {
        next_scroll_x = target_left - std::max(scroll_padding[3], 0.0f);
      } else if (target_width <= visible_width && target_right > visible_right) {
        next_scroll_x = target_right - width() + std::max(scroll_padding[1], 0.0f);
      }
    }

    if (can_scroll_y()) {
      const float visible_top = scroll_y_ + std::max(scroll_padding[0], 0.0f);
      const float visible_bottom =
          scroll_y_ + height() - std::max(scroll_padding[2], 0.0f);
      const float target_top = target_y - std::max(scroll_margin[0], 0.0f);
      const float target_bottom = target_y + target_h + std::max(scroll_margin[2], 0.0f);
      const float visible_height = std::max(visible_bottom - visible_top, 0.0f);
      const float target_height = std::max(target_bottom - target_top, 0.0f);
      if (target_top < visible_top) {
        next_scroll_y = target_top - std::max(scroll_padding[0], 0.0f);
      } else if (target_height <= visible_height && target_bottom > visible_bottom) {
        next_scroll_y = target_bottom - height() + std::max(scroll_padding[2], 0.0f);
      }
    }

    return set_scroll_offset(next_scroll_x, next_scroll_y);
  }

  // ========== 样式 ==========
  // Owned by the element. Style and layout updates may change its contents.
  const ComputedStyle& computed_style() const noexcept { return style_; }

  // ========== Widget ==========
  Widget* widget = nullptr;

  template <typename T> T* widget_as() { return dynamic_cast<T*>(widget); }
  template <typename T> const T* widget_as() const { return dynamic_cast<const T*>(widget); }

  // ========== 所有者 ==========
  Box* owner_box_ = nullptr;

  // ========== 焦点 ==========
  bool focusable = false;
  int tab_index = 0;

  using ClickCallback = std::function<void()>;
  void on_click(ClickCallback cb) { onclick_ = std::move(cb); }
  const ClickCallback& click_callback() const { return onclick_; }

  // ========== 脏标记（使用 Node 的 DirtyFlags，冒泡到 Box） ==========

  /**
   * 标记样式脏（会传播到布局和渲染）
   */
  void mark_style_dirty();

  /**
   * 标记布局脏
   */
  void mark_layout_dirty();

  /**
   * 标记渲染脏（不影响布局）
   */
  void mark_paint_dirty();

  enum class LayoutMotion { None, Position, Bounds };
  struct LayoutTransform {
    float x = 0, y = 0, scale_x = 1, scale_y = 1;
  };
  void set_layout_motion(LayoutMotion mode, float duration_ms = 200);
  LayoutTransform layout_transform() const;

  // Add a gesture displacement to the sampled CSS transform without reflow.
  // Optional external input for data-motion-source. Null restores the
  // widget's own progress. This never changes style or requests layout.
  void set_motion_input(std::optional<float> progress);
  std::optional<float> motion_input() const { return motion_input_; }

  void set_presentation_offset(float x, float y) {
    if (!std::isfinite(x) || !std::isfinite(y) ||
        (presentation_x_ == x && presentation_y_ == y)) return;
    presentation_x_ = x;
    presentation_y_ = y;
    mark_paint_dirty();
  }
  float presentation_x() const { return presentation_x_; }
  float presentation_y() const { return presentation_y_; }

  // ========== 可见性检查 ==========
  bool is_visible() const {
    if (!visible()) return false;
    return style_.display != Display::None &&
           style_.visibility == Visibility::Visible;
  }

  /// Returns true only when this element and every ancestor up to the root are visible
  /// (neither `display: none`, `visibility: hidden`, nor `[hidden]`).
  bool is_effectively_visible() const {
    for (const Element* current = this; current; current = current->parent_elem()) {
      if (!current->is_visible() || current->has_attribute("hidden")) {
        return false;
      }
    }
    return true;
  }

  // ========== Sticky layout base ==========
  bool has_sticky_base() const noexcept { return has_sticky_base_; }
  float sticky_base_x() const noexcept { return sticky_base_x_; }
  float sticky_base_y() const noexcept { return sticky_base_y_; }
  void set_sticky_base(float x, float y) noexcept {
    has_sticky_base_ = true;
    sticky_base_x_ = x;
    sticky_base_y_ = y;
  }
  void clear_sticky_base() noexcept { has_sticky_base_ = false; }

  // ========== 渲染 ==========
  void emit_render_commands(RenderCommandList& commands);
  void render(gUIkits::graphics::Renderer& renderer) override;

  Element() : Element(Symbol("div")) {}
  explicit Element(Symbol tag) : tag_(tag) {}

private:
  explicit Element(ComputedStyle style) : tag_(Symbol("div")), style_(std::move(style)) {}
  friend class StyleEngine;
  friend struct detail::ElementStyleAccess;
  using gUIkits::tree::Node::id;
  using gUIkits::tree::Node::set_id;
  friend class Box;
  friend class RenderManager;
  friend class BoxMutationHost;
  friend class BoxPreparedMutation;
  friend class UiDocumentInstantiator;
  friend class Widget;

  using gUIkits::tree::Group::add;

  void mark_tree_structure_dirty();
  void mark_selector_scope_dirty();
  void sync_class_attribute();

  // Restore a cleared recording flag without running new invalidation callbacks.
  void restore_visual_dirty_flag() noexcept {
    dirty_flags_ |= gUIkits::layout::DirtyFlags::Visual;
  }

  Element* append_widget_part(Element* child) {
    if (!child || !child->is_widget_owned()) {
      return nullptr;
    }
    gUIkits::tree::Group::add_child(child);
    child->owner_box_ = owner_box_;
    mark_tree_structure_dirty();
    return child;
  }

  ElementOwnership ownership_ = ElementOwnership::Application;
  const Symbol tag_;
  Symbol id_;
  ComputedStyle style_;
  std::unordered_set<Symbol, SymbolHash> classes_;
  std::unordered_set<Symbol, SymbolHash> symbol_only_classes_;
  std::unordered_set<std::string> class_names_;
  std::unordered_set<std::string> utility_names_;
  std::string class_attribute_;
  std::unordered_map<Symbol, std::string, SymbolHash> attributes_;
  std::unordered_map<Symbol, std::string, SymbolHash> custom_properties_;
  std::unordered_map<RegisteredStylePropertyId, float>
      registered_style_numbers_;
  std::unordered_map<RegisteredStylePropertyId, Color> registered_style_colors_;
  std::shared_ptr<const tailwind::NativeProgram> native_paint_;
  std::unordered_set<Symbol, SymbolHash> pseudo_states_;
  std::string text_content_;
  ClickCallback onclick_;
  ScrollCallback onscroll_;
  bool scroll_container_ = false;
  struct LayoutTrack {
    struct Bounds { float x, y, w, h; };
    LayoutMotion mode;
    float default_duration;
    float duration = 0, start = 0;
    float (*curve)(float) = nullptr;
    bool measured = false, running = false;
    Bounds from{}, target{};
    void begin(Bounds initial, float now, const ComputedStyle& style);
    Bounds sample(float now) const;
  };
  float commit_layout_motion(float now, bool reduced);
  std::unique_ptr<LayoutTrack> layout_track_;
  std::optional<float> motion_input_;
  float presentation_x_ = 0.0f, presentation_y_ = 0.0f;
  float scroll_x_ = 0.0f;
  float scroll_y_ = 0.0f;
  float max_scroll_x_ = 0.0f;
  float max_scroll_y_ = 0.0f;
  float scroll_content_width_ = 0.0f;
  float scroll_content_height_ = 0.0f;
  bool has_sticky_base_ = false;
  float sticky_base_x_ = 0.0f;
  float sticky_base_y_ = 0.0f;
};

} // namespace gUIkits

#endif // GUIKITS_ELEMENT_H
