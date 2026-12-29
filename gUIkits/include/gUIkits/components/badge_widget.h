/*
 * gUIkits - BadgeWidget
 *
 * Small label/count indicator - 使用 RenderCommandList 渲染
 */

#ifndef GUIKITS_BADGE_WIDGET_H
#define GUIKITS_BADGE_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <gUIkits/render_command.h>
#include <string>

namespace gUIkits {

// Notification badge. The host owns the fill, border, radius and label color.
class GUIKITS_API BadgeWidget : public Widget {
public:
  explicit BadgeWidget(const std::string& text = "");

  void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
  bool handle_event(const Event& event, Element& elem) override;
  bool needs_frame_update(const Element& elem) const override {
    (void)elem;
    return false;
  }
  bool state_affects_paint(Symbol state) const override {
    (void)state;
    return false;
  }
  const char* type_name() const override { return "BadgeWidget"; }
  void project_text(const std::string& value) override { if (text() != value) set_text(value); }
  bool paints_host_box() const override { return true; }
  bool is_inert() const override { return !visible_; }

  // Badge content
  const std::string& text() const { return text_; }
  void set_text(const std::string& text) { count_ = 0; text_ = text; changed(); }

  // Numeric value (convenience)
  void set_count(int count);
  int count() const { return count_; }

  // Dot mode (no text, just colored dot)
  bool is_dot() const { return dot_; }
  void set_dot(bool dot) { dot_ = dot; changed(); }

  // Visibility
  void show() { visible_ = true; changed(); }
  void hide() { visible_ = false; changed(); }
  bool is_visible() const { return visible_; }

private:
  void changed();
  void sync_host_semantics() override;
  void render_background(RenderCommandList& commands, const Element& elem);
  void render_text(RenderCommandList& commands, const Element& elem);

  std::string text_;
  int count_ = 0;
  bool dot_ = false;
  bool visible_ = true;
};

} // namespace gUIkits

#endif // GUIKITS_BADGE_WIDGET_H
