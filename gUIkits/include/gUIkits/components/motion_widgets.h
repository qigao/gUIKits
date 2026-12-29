#pragma once

#include <gUIkits/core/widget.h>
#include <gUIkits/export.h>

namespace gUIkits {

// Decorative feedback. Both controls sample the host CSS motion-progress
// track, so duration, replay and reduced motion share the Box timeline.
class GUIKITS_API PulseWidget final : public Widget {
public:
  explicit PulseWidget(int rings = 2);
  const char* type_name() const override { return "PulseWidget"; }
  bool needs_frame_update(const Element&) const override { return false; }
  void emit_render_commands(const Element&, RenderCommandList&) override;
private:
  int rings_;
};

class GUIKITS_API LevelMeterWidget final : public Widget {
public:
  explicit LevelMeterWidget(int bars = 5);
  const char* type_name() const override { return "LevelMeterWidget"; }
  bool needs_frame_update(const Element&) const override { return false; }
  void emit_render_commands(const Element&, RenderCommandList&) override;
private:
  int bars_;
};

// Normal layout owns the expanded positions and focus order. The last
// visible item paints on top. Collapse only changes presentation offsets.
class GUIKITS_API AnimatedStackWidget final : public Widget {
public:
  explicit AnimatedStackWidget(float step = 6, bool notifications = false);
  const char* type_name() const override { return notifications_ ? "NotificationStackWidget" : "AnimatedStackWidget"; }
  void sync_host_semantics_for_layout(Element&) override;
  bool needs_frame_update(const Element&) const override;
  void update(float, Element&) override;
  void emit_render_commands(const Element&, RenderCommandList&) override {}
private:
  void sync_host_semantics() override;
  float step_, sampled_ = -1;
  bool notifications_;
};

class GUIKITS_API AnimatedListWidget final : public Widget {
public:
  const char* type_name() const override { return "AnimatedListWidget"; }
  bool needs_frame_update(const Element&) const override { return false; }
  void sync_host_semantics_for_layout(Element&) override;
  void emit_render_commands(const Element&, RenderCommandList&) override {}
};

} // namespace gUIkits
