/*
 * gUIkits - Mode B Fluent Declarative View & Keyed Reconciler
 *
 * GPUI-style declarative C++ view builders reconciled directly onto gUIkits::Box
 * and gUIkits::Element via UiKeyedRepeater. No second UI tree is created.
 */

#pragma once

#include <gUIkits/export.h>

#include <gUIkits/keyed_repeater.h>
#include <gUIkits/native_canvas_widget.h>
#include <gUIkits/style_property.h>
#include <gUIkits/virtual_window.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gUIkits {

class GUIKITS_API Box;
class GUIKITS_API Element;

namespace view {

enum class ViewKind {
  Element,
  Label,
  Button,
  Input,
  TextArea,
  Checkbox,
  Switch,
  Slider,
  Progress,
  Dropdown,
  Select,
  Tabs,
  Badge,
  Divider,
  Canvas,
};

struct GUIKITS_API ViewOption {
  std::string label;
  std::string value;
  bool disabled = false;

  bool operator==(const ViewOption &other) const noexcept {
    return label == other.label && value == other.value && disabled == other.disabled;
  }
  bool operator!=(const ViewOption &other) const noexcept { return !(*this == other); }
};

/// Declarative value-type description of one UI node and its children.
/// Reconciled onto live Box-owned Elements by ViewReconciler.
struct ViewNode {
  ViewKind kind = ViewKind::Element;
  std::string tag = "div";
  std::string key_value;
  std::string id_value;
  std::optional<std::string> class_list;
  std::optional<std::string> utility_list;
  std::optional<std::string> text_value;
  std::optional<std::string> placeholder_value;
  std::optional<std::string> string_value;
  std::optional<bool> checked_value;
  std::optional<bool> disabled_value;
  std::optional<bool> readonly_value;
  std::optional<bool> password_value;
  std::optional<bool> loading_value;
  std::optional<bool> indeterminate_value;
  std::optional<bool> focusable_value;
  std::optional<bool> visible_value;
  std::optional<int> tab_index_value;
  std::optional<int> selected_index_value;
  std::optional<float> number_val;
  std::optional<float> min_value;
  std::optional<float> max_value;
  std::optional<float> step_value;
  std::vector<ViewOption> options_list;
  std::unordered_map<std::string, std::string> attributes;
  std::unordered_map<std::string, std::string> custom_properties;
  std::unordered_map<RegisteredStylePropertyId, double> style_numbers;
  std::function<void()> click_handler;
  std::function<void(float, float)> scroll_handler;
  std::function<void(const std::string &)> change_handler;
  std::function<void(bool)> toggle_handler;
  std::function<void(float)> number_change_handler;
  std::function<void(const std::string &)> submit_handler;
  std::optional<NativeCanvasWidget::Callbacks> canvas_callbacks;
  std::vector<ViewNode> child_nodes;

  // ========== Fluent Modifiers (lvalue & rvalue chaining) ==========

  ViewNode &key(std::string value) & { key_value = std::move(value); return *this; }
  ViewNode &&key(std::string value) && { key_value = std::move(value); return std::move(*this); }

  ViewNode &id(std::string value) & { id_value = std::move(value); return *this; }
  ViewNode &&id(std::string value) && { id_value = std::move(value); return std::move(*this); }

  ViewNode &classes(std::string value) & { class_list = std::move(value); return *this; }
  ViewNode &&classes(std::string value) && { class_list = std::move(value); return std::move(*this); }

  ViewNode &class_if(const std::string &cls, bool condition) & {
    if (condition && !cls.empty()) {
      if (class_list && !class_list->empty()) {
        class_list->push_back(' ');
        class_list->append(cls);
      } else {
        class_list = cls;
      }
    }
    return *this;
  }
  ViewNode &&class_if(const std::string &cls, bool condition) && {
    class_if(cls, condition);
    return std::move(*this);
  }

  ViewNode &utilities(std::string value) & { utility_list = std::move(value); return *this; }
  ViewNode &&utilities(std::string value) && { utility_list = std::move(value); return std::move(*this); }

  ViewNode &tw(std::string value) & { return utilities(std::move(value)); }
  ViewNode &&tw(std::string value) && { return std::move(*this).utilities(std::move(value)); }

  ViewNode &text(std::string value) & { text_value = std::move(value); return *this; }
  ViewNode &&text(std::string value) && { text_value = std::move(value); return std::move(*this); }

  ViewNode &value(std::string v) & { string_value = std::move(v); return *this; }
  ViewNode &&value(std::string v) && { string_value = std::move(v); return std::move(*this); }

  ViewNode &placeholder(std::string v) & { placeholder_value = std::move(v); return *this; }
  ViewNode &&placeholder(std::string v) && { placeholder_value = std::move(v); return std::move(*this); }

  ViewNode &checked(bool v) & { checked_value = v; return *this; }
  ViewNode &&checked(bool v) && { checked_value = v; return std::move(*this); }

  ViewNode &disabled(bool v) & { disabled_value = v; return *this; }
  ViewNode &&disabled(bool v) && { disabled_value = v; return std::move(*this); }

  ViewNode &readonly(bool v) & { readonly_value = v; return *this; }
  ViewNode &&readonly(bool v) && { readonly_value = v; return std::move(*this); }

  ViewNode &password(bool v) & { password_value = v; return *this; }
  ViewNode &&password(bool v) && { password_value = v; return std::move(*this); }

  ViewNode &loading(bool v) & { loading_value = v; return *this; }
  ViewNode &&loading(bool v) && { loading_value = v; return std::move(*this); }

  ViewNode &indeterminate(bool v) & { indeterminate_value = v; return *this; }
  ViewNode &&indeterminate(bool v) && { indeterminate_value = v; return std::move(*this); }

  ViewNode &focusable(bool v) & { focusable_value = v; return *this; }
  ViewNode &&focusable(bool v) && { focusable_value = v; return std::move(*this); }

  ViewNode &visible(bool v) & { visible_value = v; return *this; }
  ViewNode &&visible(bool v) && { visible_value = v; return std::move(*this); }

  ViewNode &tab_index(int v) & { tab_index_value = v; return *this; }
  ViewNode &&tab_index(int v) && { tab_index_value = v; return std::move(*this); }

  ViewNode &selected_index(int v) & { selected_index_value = v; return *this; }
  ViewNode &&selected_index(int v) && { selected_index_value = v; return std::move(*this); }

  ViewNode &number_value(float v) & { number_val = v; return *this; }
  ViewNode &&number_value(float v) && { number_val = v; return std::move(*this); }

  ViewNode &range(float min_v, float max_v, float step_v = 0.0f) & {
    min_value = min_v;
    max_value = max_v;
    step_value = step_v;
    return *this;
  }
  ViewNode &&range(float min_v, float max_v, float step_v = 0.0f) && {
    min_value = min_v;
    max_value = max_v;
    step_value = step_v;
    return std::move(*this);
  }

  ViewNode &option(std::string label, std::string val = "", bool is_disabled = false) & {
    std::string effective = val.empty() ? label : std::move(val);
    options_list.push_back({std::move(label), std::move(effective), is_disabled});
    return *this;
  }
  ViewNode &&option(std::string label, std::string val = "", bool is_disabled = false) && {
    std::string effective = val.empty() ? label : std::move(val);
    options_list.push_back({std::move(label), std::move(effective), is_disabled});
    return std::move(*this);
  }

  ViewNode &tab(std::string id, std::string label, bool is_disabled = false) & {
    options_list.push_back({std::move(label), std::move(id), is_disabled});
    return *this;
  }
  ViewNode &&tab(std::string id, std::string label, bool is_disabled = false) && {
    options_list.push_back({std::move(label), std::move(id), is_disabled});
    return std::move(*this);
  }

  ViewNode &attr(std::string name, std::string val = "") & {
    attributes[std::move(name)] = std::move(val);
    return *this;
  }
  ViewNode &&attr(std::string name, std::string val = "") && {
    attributes[std::move(name)] = std::move(val);
    return std::move(*this);
  }

  ViewNode &var(std::string name, std::string val) & {
    if (name.rfind("--", 0) != 0) name = "--" + name;
    custom_properties[std::move(name)] = std::move(val);
    return *this;
  }
  ViewNode &&var(std::string name, std::string val) && {
    if (name.rfind("--", 0) != 0) name = "--" + name;
    custom_properties[std::move(name)] = std::move(val);
    return std::move(*this);
  }

  ViewNode &style_number(RegisteredStylePropertyId prop, double val) & {
    style_numbers[prop] = val;
    return *this;
  }
  ViewNode &&style_number(RegisteredStylePropertyId prop, double val) && {
    style_numbers[prop] = val;
    return std::move(*this);
  }

  ViewNode &on_click(std::function<void()> cb) & {
    click_handler = std::move(cb);
    return *this;
  }
  ViewNode &&on_click(std::function<void()> cb) && {
    click_handler = std::move(cb);
    return std::move(*this);
  }

  ViewNode &on_scroll(std::function<void(float, float)> cb) & {
    scroll_handler = std::move(cb);
    return *this;
  }
  ViewNode &&on_scroll(std::function<void(float, float)> cb) && {
    scroll_handler = std::move(cb);
    return std::move(*this);
  }

  ViewNode &on_change(std::function<void(const std::string &)> cb) & {
    change_handler = std::move(cb);
    return *this;
  }
  ViewNode &&on_change(std::function<void(const std::string &)> cb) && {
    change_handler = std::move(cb);
    return std::move(*this);
  }

  ViewNode &on_toggle(std::function<void(bool)> cb) & {
    toggle_handler = std::move(cb);
    return *this;
  }
  ViewNode &&on_toggle(std::function<void(bool)> cb) && {
    toggle_handler = std::move(cb);
    return std::move(*this);
  }

  ViewNode &on_number_change(std::function<void(float)> cb) & {
    number_change_handler = std::move(cb);
    return *this;
  }
  ViewNode &&on_number_change(std::function<void(float)> cb) && {
    number_change_handler = std::move(cb);
    return std::move(*this);
  }

  ViewNode &on_submit(std::function<void(const std::string &)> cb) & {
    submit_handler = std::move(cb);
    return *this;
  }
  ViewNode &&on_submit(std::function<void(const std::string &)> cb) && {
    submit_handler = std::move(cb);
    return std::move(*this);
  }

  ViewNode &child(ViewNode node) & {
    child_nodes.push_back(std::move(node));
    return *this;
  }
  ViewNode &&child(ViewNode node) && {
    child_nodes.push_back(std::move(node));
    return std::move(*this);
  }

  ViewNode &children(std::vector<ViewNode> nodes) & {
    child_nodes.reserve(child_nodes.size() + nodes.size());
    for (auto &n : nodes) child_nodes.push_back(std::move(n));
    return *this;
  }
  ViewNode &&children(std::vector<ViewNode> nodes) && {
    child_nodes.reserve(child_nodes.size() + nodes.size());
    for (auto &n : nodes) child_nodes.push_back(std::move(n));
    return std::move(*this);
  }

  template <typename Fn>
  ViewNode &when(bool condition, Fn &&fn) & {
    if (condition) child_nodes.push_back(fn());
    return *this;
  }
  template <typename Fn>
  ViewNode &&when(bool condition, Fn &&fn) && {
    if (condition) child_nodes.push_back(fn());
    return std::move(*this);
  }

  template <typename Range, typename Fn>
  ViewNode &each(const Range &range, Fn &&fn) & {
    for (const auto &item : range) {
      child_nodes.push_back(fn(item));
    }
    return *this;
  }
  template <typename Range, typename Fn>
  ViewNode &&each(const Range &range, Fn &&fn) && {
    for (const auto &item : range) {
      child_nodes.push_back(fn(item));
    }
    return std::move(*this);
  }
};

// ========== Declarative Builder Factories ==========

inline ViewNode element(std::string tag) {
  ViewNode node;
  node.kind = ViewKind::Element;
  node.tag = std::move(tag);
  return node;
}

inline ViewNode div() { return element("div"); }
inline ViewNode span() { return element("span"); }
inline ViewNode main_view() { return element("main"); }
inline ViewNode section() { return element("section"); }
inline ViewNode header() { return element("header"); }
inline ViewNode footer() { return element("footer"); }
inline ViewNode nav() { return element("nav"); }
inline ViewNode aside() { return element("aside"); }
inline ViewNode paragraph(std::string text = {}) {
  auto n = element("p");
  if (!text.empty()) n.text(std::move(text));
  return n;
}
inline ViewNode ul() { return element("ul"); }
inline ViewNode li() { return element("li"); }
inline ViewNode pressable(std::string tag = "div") {
  return element(std::move(tag)).focusable(true).attr("role", "button");
}

inline ViewNode label(std::string text = {}) {
  ViewNode node;
  node.kind = ViewKind::Label;
  node.tag = "label";
  node.text_value = std::move(text);
  return node;
}

inline ViewNode button(std::string text = {}) {
  ViewNode node;
  node.kind = ViewKind::Button;
  node.tag = "button";
  node.text_value = std::move(text);
  return node;
}

inline ViewNode input() {
  ViewNode node;
  node.kind = ViewKind::Input;
  node.tag = "input";
  return node;
}

inline ViewNode textarea() {
  ViewNode node;
  node.kind = ViewKind::TextArea;
  node.tag = "textarea";
  return node;
}

inline ViewNode checkbox(std::string text = {}, bool is_checked = false) {
  ViewNode node;
  node.kind = ViewKind::Checkbox;
  node.tag = "checkbox";
  node.text_value = std::move(text);
  node.checked_value = is_checked;
  return node;
}

inline ViewNode toggle(std::string text = {}, bool is_checked = false) {
  ViewNode node;
  node.kind = ViewKind::Switch;
  node.tag = "switch";
  node.text_value = std::move(text);
  node.checked_value = is_checked;
  return node;
}

inline ViewNode slider(float min_v = 0.0f, float max_v = 100.0f,
                       float val = 50.0f, float step_v = 0.0f) {
  ViewNode node;
  node.kind = ViewKind::Slider;
  node.tag = "slider";
  node.min_value = min_v;
  node.max_value = max_v;
  node.number_val = val;
  node.step_value = step_v;
  return node;
}

inline ViewNode progress(float val = 0.0f, bool is_indeterminate = false) {
  ViewNode node;
  node.kind = ViewKind::Progress;
  node.tag = "progress";
  node.number_val = val;
  node.indeterminate_value = is_indeterminate;
  return node;
}

inline ViewNode dropdown(std::string placeholder = "Select...") {
  ViewNode node;
  node.kind = ViewKind::Dropdown;
  node.tag = "dropdown";
  node.placeholder_value = std::move(placeholder);
  return node;
}

inline ViewNode select(std::vector<std::string> options = {}, int selected_idx = -1) {
  ViewNode node;
  node.kind = ViewKind::Select;
  node.tag = "select";
  for (auto &opt : options) {
    std::string copy = opt;
    node.options_list.push_back({std::move(opt), std::move(copy), false});
  }
  node.selected_index_value = selected_idx;
  return node;
}

inline ViewNode tabs() {
  ViewNode node;
  node.kind = ViewKind::Tabs;
  node.tag = "tabs";
  return node;
}

inline ViewNode badge(std::string text = {}) {
  ViewNode node;
  node.kind = ViewKind::Badge;
  node.tag = "badge";
  node.text_value = std::move(text);
  return node;
}

inline ViewNode divider() {
  ViewNode node;
  node.kind = ViewKind::Divider;
  node.tag = "divider";
  return node;
}

inline ViewNode canvas(NativeCanvasWidget::Callbacks callbacks,
                       std::string tag = "canvas") {
  ViewNode node;
  node.kind = ViewKind::Canvas;
  node.tag = std::move(tag);
  node.canvas_callbacks = std::move(callbacks);
  return node;
}

struct VirtualListConfig {
  float item_height = 40.0f;
  float gap = 0.0f;
  std::size_t overscan = 3;
  float scroll_y = 0.0f;
  float viewport_height = 0.0f;
};

/// Declarative virtualized list container for 10k-100k+ rows in Mode B.
///
/// Renders only the visible window plus overscan inside a recycled slot pool
/// (`__vslot_0 .. __vslot_(W-1)`) flanked by leading/trailing CSS spacers so
/// Box element count stays O(viewport_height / item_height) regardless of list size.
template <typename Range, typename Fn>
ViewNode virtual_list(std::string key, const Range &items,
                      const VirtualListConfig &config, Fn &&render_row) {
  const VirtualWindowSlice slice = compute_virtual_window(
      {items.size(), config.item_height, config.gap, config.viewport_height,
       config.scroll_y, config.overscan});

  auto window = div().key("__vwindow").classes("guikits-virtual-window");
  if (config.gap > 0.0f) {
    window.var("guikits-virtual-gap", std::to_string(config.gap) + "px");
  }
  for (std::size_t i = slice.first_index; i < slice.end_index; ++i) {
    ViewNode row = render_row(items[i], i);
    row.key("__vslot_" + std::to_string(i - slice.first_index));
    window.child(std::move(row));
  }

  return div()
      .key(std::move(key))
      .child(div()
                 .key("__vtop")
                 .classes("guikits-virtual-spacer")
                 .var("guikits-virtual-height",
                      std::to_string(slice.top_spacer_height) + "px"))
      .child(std::move(window))
      .child(div()
                 .key("__vbottom")
                 .classes("guikits-virtual-spacer")
                 .var("guikits-virtual-height",
                      std::to_string(slice.bottom_spacer_height) + "px"));
}

// ========== Keyed Reconciler ==========

struct ViewReconcileLimits {
  std::size_t max_nodes = 10000;
  std::size_t max_depth = 128;
  std::size_t key_capacity_per_container = UiKeyedRepeater::kDefaultKeyCapacity;
};

struct ViewReconcileStats {
  Element *root = nullptr;
  std::size_t created = 0;
  std::size_t reused = 0;
  std::size_t updated = 0;
  std::size_t retired = 0;
  std::size_t moved = 0;
};

/// Reconciles declarative ViewNode trees onto a single gUIkits::Box.
///
/// Keyed Elements and Widgets are reused across re-renders via UiKeyedRepeater,
/// preserving focus, IME/caret state, scroll offsets, and transitions.
class GUIKITS_API ViewReconciler final {
public:
  /// Reconciles a root ViewNode directly onto `box` (calling box.set_root).
  explicit ViewReconciler(Box &box, ViewReconcileLimits limits = {});

  /// Reconciles children inside an existing Box-owned host Element (hybrid Mode A + B).
  ViewReconciler(Box &box, Element &host, ViewReconcileLimits limits = {});

  ~ViewReconciler() noexcept;

  ViewReconciler(const ViewReconciler &) = delete;
  ViewReconciler &operator=(const ViewReconciler &) = delete;

  /// Reconciles a single root ViewNode. In host-mounted mode, mounts it as the
  /// sole keyed child of the host element; in root mode, mounts it as Box root.
  ViewReconcileStats reconcile(const ViewNode &root);

  /// Reconciles a list of ViewNodes directly into the host element (host mode)
  /// or into the current reconciled root element (root mode, after initial mount).
  ViewReconcileStats reconcile_children(const std::vector<ViewNode> &children);

  Element *root() const noexcept;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/// Reactive Mode B mount host with deferred, coalesced reconciliation.
///
/// Event handlers mutate application state and call `mark_dirty()` instead of
/// reconciling synchronously while an event is still unwinding through the
/// clicked widget. Call `flush_if_dirty()` inside `before_frame` (or after
/// `dispatch_event` in tests) to reconcile safely in one pass per frame.
class GUIKITS_API ViewMount final {
public:
  ViewMount(Box &box, std::function<ViewNode()> render,
            ViewReconcileLimits limits = {});
  ViewMount(Box &box, Element &host, std::function<ViewNode()> render,
            ViewReconcileLimits limits = {});

  ~ViewMount() noexcept = default;

  ViewMount(const ViewMount &) = delete;
  ViewMount &operator=(const ViewMount &) = delete;

  void mark_dirty();
  bool is_dirty() const noexcept { return dirty_; }

  ViewReconcileStats render_now();
  std::optional<ViewReconcileStats> flush_if_dirty();

  const ViewReconcileStats &last_stats() const noexcept { return last_stats_; }
  std::uint64_t render_count() const noexcept { return render_count_; }
  Element *root() const noexcept { return reconciler_.root(); }
  ViewReconciler &reconciler() noexcept { return reconciler_; }
  const ViewReconciler &reconciler() const noexcept { return reconciler_; }

private:
  Box &box_;
  ViewReconciler reconciler_;
  std::function<ViewNode()> render_;
  bool dirty_ = true;
  ViewReconcileStats last_stats_{};
  std::uint64_t render_count_ = 0;
};

} // namespace view
} // namespace gUIkits
