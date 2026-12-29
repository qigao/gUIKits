/*
 * gUIkits - ProgressBarWidget
 *
 * Progress bar exposing stable widget-owned Element parts.
 */

#ifndef GUIKITS_PROGRESSBAR_WIDGET_H
#define GUIKITS_PROGRESSBAR_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <gUIkits/render_command.h>

namespace gUIkits {

/**
 * ProgressBarWidget - Progress bar with a styleable child parts
 *
 * Structure:
 *   progressbar (host)
 *   |-- track
 *   `-- fill
 *
 * Style the parts directly. Motion comes from the native style program.
 */
class GUIKITS_API ProgressBarWidget : public Widget {
public:
    explicit ProgressBarWidget(float value = 0.0f, bool indeterminate = false);

    // Widget interface
    void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
    bool handle_event(const Event& event, Element& elem) override;
    bool needs_frame_update(const Element&) const override { return false; }
    const char* type_name() const override { return "ProgressBarWidget"; }
    bool paints_host_box() const override { return true; }
    void sync_host_semantics_for_layout(Element& elem) override;

    Element* track_element() { return track_; }
    Element* fill_element() { return fill_; }
    const Element* track_element() const { return track_; }
    const Element* fill_element() const { return fill_; }

    // Value access
    float value() const { return value_; }
    void set_value(float value);

    bool is_indeterminate() const { return indeterminate_; }
    void set_indeterminate(bool indeterminate);

private:
    void build_semantic_tree() override;
    void update_part_geometry(const Element& elem);
    void sync_host_semantics() override;
    void invalidate_render_cache();

    Element* track_ = nullptr;
    Element* fill_ = nullptr;

    // State
    float value_ = 0.0f;  // 0-100
    bool indeterminate_ = false;
};

} // namespace gUIkits

#endif // GUIKITS_PROGRESSBAR_WIDGET_H
