/*
 * gUIkits - SwitchWidget
 *
 * Toggle switch exposing stable widget-owned Element parts.
 */

#ifndef GUIKITS_SWITCH_WIDGET_H
#define GUIKITS_SWITCH_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <functional>
#include <string>

namespace gUIkits {

/**
 * SwitchWidget - Toggle switch with a styleable child parts
 *
 * Structure:
 *   switch (host)
 *   |-- track
 *   |-- thumb
 *   `-- label
 *
 * Style the parts directly. Motion comes from the native style program.
 */
class GUIKITS_API SwitchWidget : public Widget, public CheckedValueWidget {
public:
    explicit SwitchWidget(const std::string& label = "", bool checked = false);

    // Widget interface
    void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
    bool handle_event(const Event& event, Element& elem) override;
    bool measure_intrinsic_size(const Element& elem, float available_width,
                                float available_height, float& out_width,
                                float& out_height) const override;
    bool needs_frame_update(const Element&) const override { return false; }
    const char* type_name() const override { return "SwitchWidget"; }
    void project_disabled(bool value) override { if (is_disabled() != value) set_disabled(value); }
    bool paints_host_box() const override { return true; }
    void sync_host_semantics_for_layout(Element& elem) override;

    Element* track_element() { return track_; }
    Element* thumb_element() { return thumb_; }
    Element* label_element() { return label_element_; }
    const Element* track_element() const { return track_; }
    const Element* thumb_element() const { return thumb_; }
    const Element* label_element() const { return label_element_; }

    // State access
    bool is_checked() const override { return checked_; }
    void set_checked(bool checked) override;
    // Project model state without emitting a change event.
    void reset_checked(bool checked);

    const std::string& label() const { return label_; }
    void set_label(const std::string& label);

    bool is_disabled() const { return disabled_; }
    void set_disabled(bool disabled);

    // Callback
    using ChangeCallback = std::function<void(bool checked)>;
    void set_change_callback(ChangeCallback callback) { change_callback_ = std::move(callback); }

private:
    void build_semantic_tree() override;
    void sync_host_semantics() override;
    void update_part_geometry(const Element& elem);
    void invalidate_render_cache();

    Element* track_ = nullptr;
    Element* thumb_ = nullptr;
    Element* label_element_ = nullptr;

    // State
    bool checked_ = false;
    std::string label_;
    bool disabled_ = false;

    // Callback
    ChangeCallback change_callback_;
};

} // namespace gUIkits

#endif // GUIKITS_SWITCH_WIDGET_H
