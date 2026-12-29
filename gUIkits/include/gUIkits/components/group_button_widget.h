/*
 * gUIkits - GroupButtonWidget
 *
 * Example widget using the new Group/Shape composition system.
 * Demonstrates how widgets can be built from basic shapes.
 */

#ifndef GUIKITS_GROUP_BUTTON_WIDGET_H
#define GUIKITS_GROUP_BUTTON_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <gUIkits/group.h>
#include <gUIkits/shapes.h>
#include <functional>
#include <string>

namespace gUIkits {

/**
 * GroupButtonWidget - Button built using Group/Shape composition
 *
 * Structure:
 *   Group (root)
 *   ├── RectShape (background)
 *   └── TextShape (label)
 *
 * All internal positions are relative to the button's origin.
 * Moving the button moves all children automatically.
 */
class GUIKITS_API GroupButtonWidget : public Widget {
public:
    GroupButtonWidget();

    // Widget interface
    void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
    bool handle_event(const Event& event, Element& elem) override;
    const char* type_name() const override { return "GroupButtonWidget"; }

    // Button API
    const std::string& label() const { return label_; }
    void set_label(const std::string& label);

    using ClickCallback = std::function<void()>;
    void set_click_callback(ClickCallback cb) { on_click_ = std::move(cb); }

    // State
    bool is_hovered() const { return hovered_; }
    bool is_pressed() const { return pressed_; }

private:
    void rebuild_shapes(float width, float height);
    void update_colors();
    void sync_host_semantics() override;

    // Visual composition
    Group root_;
    RectShape* background_ = nullptr;
    TextShape* text_ = nullptr;

    // State
    std::string label_ = "Button";
    bool hovered_ = false;
    bool pressed_ = false;
    ClickCallback on_click_;

    // Cached dimensions
    float cached_width_ = 0;
    float cached_height_ = 0;
};

} // namespace gUIkits

#endif // GUIKITS_GROUP_BUTTON_WIDGET_H
