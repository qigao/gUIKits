/*
 * gUIkits - TooltipWidget
 *
 * Hover information popup - 使用 RenderCommandList 渲染
 */

#ifndef GUIKITS_TOOLTIP_WIDGET_H
#define GUIKITS_TOOLTIP_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <gUIkits/render_command.h>
#include <string>

namespace gUIkits {

// Passive overlay with an optional anchor. The arrow part controls the pointer.
class GUIKITS_API TooltipWidget : public Widget {
public:
  enum class Position { Top, Bottom, Left, Right };

  explicit TooltipWidget(const std::string& text = "");

  bool paints_host_box() const override { return true; }
  bool is_inert() const override { return true; }
  void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
  bool handle_event(const Event& event, Element& elem) override;
  void update(float delta_ms, Element& elem) override;
  bool measure_intrinsic_size(const Element& elem, float available_width,
                              float available_height, float& out_width,
                              float& out_height) const override;
  const char* type_name() const override { return "TooltipWidget"; }

  // Content
  const std::string& text() const { return text_; }
  void set_text(const std::string& text) { text_ = text; dirty_ = true; }

  // Visibility control
  void show();
  void hide();
  void set_delay(float ms);
  float delay() const { return delay_; }
  bool is_visible() const { return visible_; }

  // Position
  Position position() const { return position_; }
  Position resolved_side() const { return anchor_.empty() ? position_ : side_; }
  void set_anchor(const std::string& id) { anchor_ = id; dirty_ = true; }
  const std::string& anchor() const { return anchor_; }
  void set_position(Position pos) { position_ = pos; dirty_ = true; }

private:
  void build_semantic_tree() override;
  void sync_host_semantics() override;
  bool place(const Element& elem);
  void render_background(RenderCommandList& commands, const Element& elem);
  void render_text(RenderCommandList& commands, const Element& elem);
  void render_arrow(RenderCommandList& commands, const Element& elem, Color fill);

  std::string text_, anchor_;
  Position side_ = Position::Top;
  float offset_x_ = 0, offset_y_ = 0, arrow_x_ = 0, arrow_y_ = 0;
  Position position_ = Position::Top;
  bool host_text_ = false;
  bool visible_ = false;
  bool target_visible_ = false;
  float delay_timer_ = 0;
  float delay_ = 500;
  bool pending_ = false;
};

} // namespace gUIkits

#endif // GUIKITS_TOOLTIP_WIDGET_H
