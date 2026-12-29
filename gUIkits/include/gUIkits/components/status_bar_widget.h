#pragma once

#include <gUIkits/export.h>

#include <gUIkits/components/desktop_control.h>
#include <gUIkits/components/label_widget.h>

namespace gUIkits {

// An actionable label. Pointer and keyboard activation share the host click
// callback, without the default face, padding or animations of a push button.
class StatusItemWidget : public LabelWidget {
public:
  using LabelWidget::LabelWidget;
  const char* type_name() const override { return "StatusItemWidget"; }
  bool keyboard_activatable() const override { return true; }
};

class GUIKITS_API StatusBarWidget final : public DesktopControl {
public:
  // Child controls use normal CSS layout, including groups and inline editors.
  struct ChildControls {};
  StatusBarWidget() = default;
  explicit StatusBarWidget(ChildControls) : children_(true) {}

  struct Field {
    std::string id;
    std::string text;
    float width = 0; // Zero shares the remaining width equally.
  };

  bool add_field(Field field);
  bool set_text(const std::string& id, std::string text);
  const std::vector<Field>& fields() const { return fields_; }

  const char* type_name() const override { return "StatusBarWidget"; }
  bool measure_intrinsic_size(const Element&, float, float, float&, float&) const override;
  bool handle_event(const Event&, Element&) override;
  void emit_render_commands(const Element&, RenderCommandList&) override;

private:
  void sync_host_semantics() override;
  float flexible_width(float available) const;
  bool children_ = false;
  std::vector<Field> fields_;
};

} // namespace gUIkits
