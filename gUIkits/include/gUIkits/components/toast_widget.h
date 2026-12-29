/*
 * gUIkits - ToastWidget
 *
 * Auto-dismissing notification - 使用 RenderCommandList 渲染
 */

#ifndef GUIKITS_TOAST_WIDGET_H
#define GUIKITS_TOAST_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <gUIkits/text_value_widget.h>
#include <gUIkits/render_command.h>
#include <gUIkits/types.h>
#include <string>
#include <functional>

namespace gUIkits {

// Live notification. The icon, action and close parts move with the host.
class GUIKITS_API ToastWidget : public Widget, public TextValueWidget {
public:
  enum class Type { Default, Success, Error, Warning, Info };

  explicit ToastWidget(const std::string& message = "", Type type = Type::Default);

  bool paints_host_box() const override { return true; }
  bool is_inert() const override { return !visible_; }
  void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
  bool handle_event(const Event& event, Element& elem) override;
  void update(float delta_ms, Element& elem) override;
  bool needs_frame_update(const Element&) const override { return visible_; }
  bool wants_mouse_capture() const override { return pressed_; }

  // A nonempty binding opens the toast. Dismissal writes back an empty value.
  const std::string& text_value() const override { return value_; }
  void set_text_value(const std::string& value) override;
  TextValueObserverId add_edit_observer(EditObserver observer) override {
    return add_change_observer(std::move(observer));
  }
  bool remove_edit_observer(TextValueObserverId id) override { return remove_change_observer(id); }
  void set_action(std::string label) { action_ = std::move(label); dirty_ = true; }
  bool measure_intrinsic_size(const Element& elem, float available_width,
                              float available_height, float& out_width,
                              float& out_height) const override;
  const char* type_name() const override { return "ToastWidget"; }

  // Content
  const std::string& message() const { return message_; }
  void set_message(const std::string& msg) {
    message_ = msg;
    if (visible_) value_ = msg;
    dirty_ = true;
  }

  // Toast type
  Type toast_type() const { return type_; }
  void set_type(Type t) { type_ = t; dirty_ = true; }

  // Visibility
  void show();
  void hide();
  bool is_visible() const { return visible_; }

  // Duration (0 = no auto-dismiss)
  void set_duration(float ms);
  float duration() const { return duration_; }

  // Callbacks
  using DismissCallback = std::function<void()>;
  void set_dismiss_callback(DismissCallback cb) { on_dismiss_ = std::move(cb); }

private:
  void build_semantic_tree() override;
  void sync_host_semantics() override;
  void close(bool notify);
  void activate();
  float action_width(const Element&) const;
  float close_width() const;
  void render_background(RenderCommandList& commands, const Element& elem);
  void render_icon(RenderCommandList& commands, const Element& elem);
  void render_text(RenderCommandList& commands, const Element& elem);
  void render_close_button(RenderCommandList& commands, const Element& elem);
  Color get_type_color() const;

  std::string message_, value_, action_, key_;
  bool pressed_ = false;
  float start_x_ = 0, start_y_ = 0, drag_x_ = 0;
  Type type_ = Type::Default;
  bool visible_ = false;
  float duration_ = 3000.0f;
  float timer_ = 0;
  DismissCallback on_dismiss_;
};

} // namespace gUIkits

#endif // GUIKITS_TOAST_WIDGET_H
