/*
 * gUIkits - ColorPickerWidget
 *
 * Color picker - 使用 RenderCommandList 渲染
 */

#ifndef GUIKITS_COLORPICKER_WIDGET_H
#define GUIKITS_COLORPICKER_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <gUIkits/group.h>
#include <gUIkits/render_command.h>
#include <gUIkits/shapes.h>
#include <gUIkits/types.h>
#include <functional>

namespace gUIkits {

class GUIKITS_API ColorPickerWidget : public Widget {
public:
  ColorPickerWidget();

  void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
  bool handle_event(const Event& event, Element& elem) override;
  void update(float delta_ms, Element& elem) override;
  const char* type_name() const override { return "ColorPickerWidget"; }
  bool paints_host_box() const override { return true; }
  bool wants_mouse_capture() const override { return dragging_gradient_ || dragging_hue_; }

  Color color() const { return color_; }
  void set_color(const Color& c);

  float hue() const { return hue_; }
  float saturation() const { return sat_; }
  float value() const { return val_; }
  void set_hsv(float h, float s, float v);

  using ChangeCallback = std::function<void(const Color& color)>;
  void set_change_callback(ChangeCallback cb) { on_change_ = std::move(cb); }

private:
  void render_gradient(RenderCommandList& commands, const Element& elem);
  void render_hue_bar(RenderCommandList& commands, const Element& elem);
  void render_preview(RenderCommandList& commands, const Element& elem);
  void render_cursor(RenderCommandList& commands, const Element& elem);

  void hsv_to_rgb(float h, float s, float v, float& r, float& g, float& b);
  void rgb_to_hsv(float r, float g, float b, float& h, float& s, float& v);

  Color color_{1.0f, 0.0f, 0.0f, 1.0f};
  float hue_ = 0;
  float sat_ = 1.0f;
  float val_ = 1.0f;
  bool dragging_gradient_ = false;
  bool dragging_hue_ = false;
  ChangeCallback on_change_;
};

} // namespace gUIkits

#endif // GUIKITS_COLORPICKER_WIDGET_H
