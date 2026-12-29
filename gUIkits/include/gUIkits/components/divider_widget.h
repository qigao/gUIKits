#ifndef GUIKITS_DIVIDER_WIDGET_H
#define GUIKITS_DIVIDER_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <string>

namespace gUIkits {

class GUIKITS_API RenderCommandList;

class GUIKITS_API DividerWidget : public Widget {
public:
  enum class Orientation { Horizontal, Vertical };

  explicit DividerWidget(Orientation orientation = Orientation::Horizontal);

  void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
  bool handle_event(const Event& event, Element& elem) override;
  bool needs_frame_update(const Element&) const override { return false; }
  const char* type_name() const override { return "DividerWidget"; }

  // Orientation
  Orientation orientation() const { return orientation_; }
  void set_orientation(Orientation o);
  const std::string& label() const { return label_; }
  void set_label(const std::string& label);

private:
  void build_semantic_tree() override;
  void sync_host_semantics() override;
  Orientation orientation_ = Orientation::Horizontal;
  std::string label_;
};

} // namespace gUIkits

#endif // GUIKITS_DIVIDER_WIDGET_H
