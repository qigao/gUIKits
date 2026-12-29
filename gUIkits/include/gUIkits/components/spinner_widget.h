/*
 * gUIkits - SpinnerWidget
 *
 * Animated loading indicator using RenderCommandList.
 */

#ifndef GUIKITS_SPINNER_WIDGET_H
#define GUIKITS_SPINNER_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <gUIkits/group.h>
#include <gUIkits/shapes.h>

namespace gUIkits {

class GUIKITS_API RenderCommandList;

// The native motion-progress track drives all three renderers.
class GUIKITS_API SpinnerWidget : public Widget {
public:
  enum class Variant { Ring, Dots, Bars };

  explicit SpinnerWidget(Variant variant = Variant::Ring);

  void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
  bool needs_frame_update(const Element&) const override { return false; }
  const char* type_name() const override { return "SpinnerWidget"; }

  // Control
  void start() {
    if (spinning_) return;
    spinning_ = true;
    sync_host_semantics();
    dirty_ = true;
  }
  void stop() {
    if (!spinning_) return;
    spinning_ = false;
    sync_host_semantics();
    dirty_ = true;
  }
  bool is_spinning() const { return spinning_; }

  // Variant
  Variant variant() const { return variant_; }
  void set_variant(Variant v) {
    variant_ = v;
    sync_host_semantics();
    dirty_ = true;
  }

private:
  void render_ring(RenderCommandList& commands, const Element& elem);
  void render_dots(RenderCommandList& commands, const Element& elem);
  void render_bars(RenderCommandList& commands, const Element& elem);
  void build_semantic_tree() override;
  void sync_host_semantics() override;

  Variant variant_ = Variant::Ring;
  bool spinning_ = true;
};

} // namespace gUIkits

#endif // GUIKITS_SPINNER_WIDGET_H
