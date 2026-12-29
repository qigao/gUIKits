#ifndef GUIKITS_STEPPER_WIDGET_H
#define GUIKITS_STEPPER_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <functional>

namespace gUIkits {

// A spinbutton with decrement, value and increment parts.
class GUIKITS_API StepperWidget : public Widget {
public:
    explicit StepperWidget(int value = 0, int min_value = 0, int max_value = 100, int step = 1);

    // Widget interface
    void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
    bool handle_event(const Event& event, Element& elem) override;
    bool needs_frame_update(const Element&) const override { return false; }
    void sync_host_semantics_for_layout(Element& elem) override;
    const char* type_name() const override { return "StepperWidget"; }

    // Value access
    int value() const { return value_; }
    void set_value(int v);

    int min_value() const { return min_value_; }
    void set_min_value(int v);

    int max_value() const { return max_value_; }
    void set_max_value(int v);

    int step() const { return step_; }
    void set_step(int s) { step_ = s > 0 ? s : 1; }

    // Callback
    using ChangeCallback = std::function<void(int value)>;
    void set_change_callback(ChangeCallback cb) { callback_ = std::move(cb); }

private:
    void build_semantic_tree() override;
    void sync_host_semantics() override;
    void sync_buttons();

    int value_;
    int min_value_;
    int max_value_;
    int step_;
    int hovered_button_ = -1;  // -1: none, 0: minus, 1: plus

    ChangeCallback callback_;
};

} // namespace gUIkits

#endif
