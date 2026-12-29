/*
 * gUIkits - RadioWidget
 *
 * Radio button with styleable circle, dot and label parts.
 */

#ifndef GUIKITS_RADIO_WIDGET_H
#define GUIKITS_RADIO_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <string>
#include <functional>

namespace gUIkits {

/** The host owns circle, dot and label. The checked state selects the
 *  circle background. The dot defaults to half the circle diameter.
 */
class GUIKITS_API RadioWidget : public Widget {
public:
    explicit RadioWidget(const std::string& label = "",
                         const std::string& value = "",
                         const std::string& group = "",
                         bool checked = false);

    // Widget interface
    void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
    bool handle_event(const Event& event, Element& elem) override;
    bool measure_intrinsic_size(const Element& elem, float available_width,
                                float available_height, float& out_width,
                                float& out_height) const override;
    bool needs_frame_update(const Element&) const override { return false; }
    const char* type_name() const override { return "RadioWidget"; }

    bool paints_host_box() const override { return true; }
    bool paints_part_box(std::string_view part_name) const override;
    bool emit_part_render_commands(const Element& host, const Element& part,
                                   std::string_view part_name,
                                   RenderCommandList& commands) override;
    void sync_host_semantics_for_layout(Element& elem) override;
    void project_disabled(bool value) override { set_disabled(value); }

    // State access
    bool is_checked() const { return checked_; }
    void set_checked(bool checked);
    // Project a selection without reporting a user change.
    void reset_checked(bool checked);

    const std::string& label() const { return label_; }
    void set_label(const std::string& label);

    const std::string& value() const { return value_; }
    void set_value(const std::string& value) {
        value_ = value;
        dirty_ = true;
        sync_host_semantics();
    }

    const std::string& group() const { return group_; }
    void set_group(const std::string& group) {
        group_ = group;
        dirty_ = true;
        sync_host_semantics();
    }

    bool is_disabled() const { return disabled_; }
    void set_disabled(bool disabled);

    // Callback
    using ChangeCallback = std::function<void(const std::string& value, const std::string& group)>;
    void set_change_callback(ChangeCallback callback) { change_callback_ = std::move(callback); }

private:
    void sync_host_semantics() override;
    void build_semantic_tree() override;

    Element* circle_ = nullptr;
    Element* dot_ = nullptr;
    Element* label_element_ = nullptr;

    // State
    bool checked_ = false;
    std::string label_;
    std::string value_;
    std::string group_;
    bool disabled_ = false;

    // Callback
    ChangeCallback change_callback_;
};

} // namespace gUIkits

#endif // GUIKITS_RADIO_WIDGET_H
