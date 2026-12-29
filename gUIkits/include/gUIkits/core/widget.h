/*
 * gUIkits - Widget Base Class
 *
 * 所有交互式 UI 组件的基类
 */

#ifndef GUIKITS_WIDGET_H
#define GUIKITS_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/event.h>
#include <gUIkits/types.h>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
#include <cstdint>

namespace gUIkits {

// 前向声明
class GUIKITS_API Element;
struct GUIKITS_API ComputedStyle;
struct Event;
class GUIKITS_API RenderCommandList;
struct GUIKITS_API UiNodeDefinition;

// Opt-in projections. Programmatic writes do not synthesize user input.
class CheckedValueWidget {
public:
  virtual ~CheckedValueWidget() = default;
  virtual bool is_checked() const = 0;
  virtual void set_checked(bool value) = 0;
};

class SelectedValueWidget {
public:
  virtual ~SelectedValueWidget() = default;
  virtual std::string selection() const = 0;
  virtual void select_value(const std::string& value) = 0;
};

// One Box-owned, linked Widget part declaration. Names are stable per
// mounted Widget, not global DOM IDs. Only semantic attributes are supported;
// compiled handlers, executable callbacks and arbitrary styles are excluded.
struct WidgetSemanticPart {
  std::string name;
  std::string tag;
  std::vector<std::pair<std::string, std::string>> attributes;
};

/**
 * Widget - 所有 UI 组件的基类
 *
 * 设计原则：
 * 1. Widget 拥有自己的状态（不污染 Element）
 * 2. Widget 知道如何渲染自己
 * 3. Widget 知道如何响应事件
 * 4. Widget 通过 ComputedStyle 读取样式
 */
class GUIKITS_API Widget {
public:
  using ChangeObserverId = std::uint64_t;
  using ChangeObserver = std::function<void(const std::string&)>;

  ChangeObserverId add_change_observer(ChangeObserver observer);
  bool remove_change_observer(ChangeObserverId id);

  virtual ~Widget() = default;

  virtual void project_text(const std::string&) {}
  virtual void project_disabled(bool) {}
  // A widget can keep painting during an exit without accepting new pointer
  // hits or tab focus. The host's own inert attribute remains app-controlled.
  virtual bool is_inert() const { return false; }
  virtual bool keyboard_activatable() const { return false; }
  virtual bool placeholder_shown() const { return false; }
  virtual bool supports_raster_tint() const { return false; }
  virtual void attach_document_children(const UiNodeDefinition&, const std::vector<Element*>&) {}
  // Inspection is synchronous. The visitor must not be stored by a component.
  virtual void visit_page_references(const std::function<void(const Element*)>&) const {}
  virtual bool has_page_change_callback() const { return false; }

  void bind_host_element(Element* elem);

  /**
   * 发射 Widget 绘制命令。
   *
   * Widget 只描述绘制意图，不直接触达后端 renderer。
   */
  virtual void emit_render_commands(const Element& elem,
                                    RenderCommandList& commands) = 0;

  /**
   * 发射 Overlay 绘制命令（在所有元素之后渲染，用于 dropdown、popup 等）。
   */
  virtual void emit_overlay_commands(const Element& elem,
                                     RenderCommandList& commands) {
    (void)elem;
    (void)commands;
  }

  /**
   * 检查是否有 overlay 需要渲染
   */
  virtual bool has_overlay() const { return false; }

  /**
   * 处理事件
   *
   * @return true 如果事件被消费（停止传播）
   */
  virtual bool handle_event(const Event& event, Element& elem) {
    return false;  // 默认不消费
  }

  virtual std::optional<UiActivatedItem> activated_item(const Element&, const Event&) const {
    return std::nullopt;
  }

  /**
   * 更新动画/定时器（每帧调用）
   *
   * @param delta_ms 距离上一帧的时间（毫秒）
   */
  virtual void update(float delta_ms, Element& elem) {
    // 默认不做任何事
  }

  /**
   * 是否需要参与逐帧 update。
   *
   * 默认保持旧行为；确定没有动画、计时器或拖拽状态的 widget 可以返回 false。
   */
  virtual bool needs_frame_update(const Element& elem) const {
    (void)elem;
    return true;
  }

  // Optional, normalized presentation position for data-motion-source.
  // Sampling must not mutate the widget or dispatch a script event.
  virtual std::optional<float> motion_progress() const { return std::nullopt; }

  /**
   * 宿主 pseudo-state 是否会改变 widget 自身绘制。
   *
   * CSS selector 依赖由 StyleEngine 处理；这个钩子只描述 widget 内部
   * 是否直接读取该 state 来改变绘制结果。
   */
  virtual bool state_affects_paint(Symbol state) const {
    (void)state;
    return true;
  }

  /**
   * 在 layout 之后同步宿主语义。
   *
   * 某些 widget 的 host attribute / pseudo-state 依赖已决议的尺寸、
   * 内容范围或滚动能力，不能只在 bind/render 时同步。
   */
  virtual void sync_host_semantics_for_layout(Element& elem) {
    (void)elem;
    sync_host_semantics();
  }

  /**
   * 获取 Widget 类型名（用于调试）
   */
  virtual const char* type_name() const = 0;

  /**
   * Does this widget want to capture all mouse events?
   *
   * When true, mouse events are routed to this widget first,
   * regardless of hit-testing. Used for overlay widgets like
   * dropdowns, modals, and popups.
   *
   * @return true if the widget should capture mouse events
   */
  virtual bool wants_mouse_capture() const { return false; }

  /**
   * Does this widget want to receive text input / IME?
   */
  virtual bool wants_text_input() const { return false; }

  /**
   * Whether the widget renders the host box chrome itself.
   *
   * Widgets that consume CSS box tokens internally can opt out of the generic
   * element background/border pass to avoid duplicate host-box paints.
   */
  virtual bool paints_host_box() const { return false; }

  /**
   * Complex stable parts may keep their identity in the Element tree while
   * delegating atomic leaf drawing (glyphs, carets, selection fragments) to
   * the owning widget.
   */
  // Optional LINKED semantic-part reconciliation, performed only by Box at
  // its safe owner boundary, never inside layout/event/frame callbacks.
  // A zero revision or empty default implementation opts out.
  virtual std::uint64_t dynamic_parts_revision() const { return 0; }
  virtual std::vector<WidgetSemanticPart> desired_dynamic_parts() const {
    return {};
  }
  virtual bool paints_part_box(std::string_view part_name) const {
    (void)part_name;
    return false;
  }
  virtual bool emit_part_render_commands(const Element& host,
                                         const Element& part,
                                         std::string_view part_name,
                                         RenderCommandList& commands) {
    (void)host;
    (void)part;
    (void)part_name;
    (void)commands;
    return false;
  }

  void set_semantic_tree_rendering(bool active) {
    semantic_tree_rendering_ = active;
  }

  /**
   * Get the current caret rectangle in local coordinates.
   * Used for positioning the IME candidate window.
   */
  virtual void get_caret_rect(const Element& elem, float& x, float& y, float& w, float& h) const {}

  // Optional border-box height for an auto-sized container. Resolve before
  // measuring children so percentage heights follow the presented bounds.
  virtual std::optional<float> preferred_auto_height(const Element&) const {
    return std::nullopt;
  }

  /**
   * 返回 widget 叶子的固有内容尺寸（不含 host padding/border/margin）。
   *
   * layout 主链会在 auto width / auto height 时消费它，避免把渲染 bounds
   * 当作布局事实源。
   *
   * @return true 表示成功提供尺寸
   */
  virtual bool measure_intrinsic_size(const Element& elem, float available_width,
                                      float available_height, float& out_width,
                                      float& out_height) const {
    (void)elem;
    (void)available_width;
    (void)available_height;
    (void)out_width;
    (void)out_height;
    return false;
  }

protected:
  // Widget-managed geometry for drag, resize and virtualized rows.
  static void position_absolute(Element& element, float left, float top);
  static void set_fixed_width(Element& element, float width);
  static void set_fixed_height(Element& element, float height);
  static Element make_overlay_element(ComputedStyle style);

  Element* host_element();
  const Element* host_element() const;
  Element* create_part(const char* tag, const char* name);
  Element* part(const char* name);
  const Element* part(const char* name) const;
  void set_host_attribute(const char* name, const std::string& value);
  void clear_host_attribute(const char* name);
  void set_host_presence_attribute(const char* name, bool enabled);
  void set_host_boolean_attribute(const char* name, bool enabled);
  void set_host_state(const char* state, bool active);
  void set_host_data_state(const char* active_value, const char* inactive_value,
                           bool active);
  void emit_host_change(const std::string& value);
  void emit_host_submit(const std::string& value = {});
  virtual void sync_host_semantics() {}
  virtual void build_semantic_tree() {}
  bool is_semantic_tree_rendering() const { return semantic_tree_rendering_; }

  // Widget 内部脏标记（避免每帧重新渲染）
  bool dirty_ = true;

private:
  friend class Box;
  std::uint64_t last_semantic_part_revision_ = 0;
  Element* host_element_ = nullptr;
  bool semantic_tree_rendering_ = false;
  std::unordered_map<Symbol, Element*, SymbolHash> parts_;
  ChangeObserverId next_change_observer_id_ = 1;
  std::vector<std::pair<ChangeObserverId, ChangeObserver>> change_observers_;
};

} // namespace gUIkits

#endif // GUIKITS_WIDGET_H
