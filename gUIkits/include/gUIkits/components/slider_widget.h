/*
 * gUIkits - SliderWidget
 *
 * Slider control exposing stable widget-owned Element parts.
 */

#ifndef GUIKITS_SLIDER_WIDGET_H
#define GUIKITS_SLIDER_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <gUIkits/group.h>
#include <gUIkits/shapes.h>
#include <functional>

namespace gUIkits {

/**
 * SliderWidget - Slider with a styleable child parts
 *
 * Structure:
 *   slider (host)
 *   |-- track
 *   |-- fill
 *   |-- thumb
 *   `-- value
 *
 * Style the parts directly. Motion comes from the native style program.
 */
class GUIKITS_API SliderWidget : public Widget {
public:
    explicit SliderWidget(float min = 0.0f, float max = 100.0f,
                          float value = 50.0f, float step = 0.0f);

    // Widget interface
    void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
    bool handle_event(const Event& event, Element& elem) override;
    bool needs_frame_update(const Element&) const override { return false; }
    const char* type_name() const override { return "SliderWidget"; }
    void project_disabled(bool value) override { if (is_disabled() != value) set_disabled(value); }
    bool wants_mouse_capture() const override { return is_dragging_; }
    void sync_host_semantics_for_layout(Element& elem) override;

    Element* track_element() { return track_; }
    Element* fill_element() { return fill_; }
    Element* thumb_element() { return thumb_; }
    Element* value_element() { return value_label_; }
    const Element* track_element() const { return track_; }
    const Element* fill_element() const { return fill_; }
    const Element* thumb_element() const { return thumb_; }
    const Element* value_element() const { return value_label_; }

    // Value access
    float value() const { return value_; }
    void set_value(float value);
    // Project a new model value without emitting a change event.
    void reset_value(float value);

    float min() const { return min_; }
    void set_min(float min);

    float max() const { return max_; }
    void set_max(float max);

    float step() const { return step_; }
    void set_step(float step) { step_ = step; }

    bool is_disabled() const { return disabled_; }
    void set_disabled(bool disabled);

    // Callback
    using ChangeCallback = std::function<void(float value)>;
    void set_change_callback(ChangeCallback callback) { change_callback_ = std::move(callback); }

private:
    void build_semantic_tree() override;
    void update_part_geometry(const Element& elem);
    void sync_host_semantics() override;

    void update_value_from_position(float x, float y, const Element& elem);
    void update_value_position();
    void invalidate_parts();
    float snap_to_step(float value);

    Element* track_ = nullptr;
    Element* fill_ = nullptr;
    Element* thumb_ = nullptr;
    Element* value_label_ = nullptr;

    // State
    float min_ = 0.0f;
    float max_ = 100.0f;
    float value_ = 50.0f;
    float step_ = 0.0f;

    bool disabled_ = false;
    bool is_dragging_ = false;

    float value_position_ = 0.5f;

    // Callback
    ChangeCallback change_callback_;
};

} // namespace gUIkits

#endif // GUIKITS_SLIDER_WIDGET_H
