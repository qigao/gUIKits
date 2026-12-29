/*
 * gUIkits - DialogWidget
 *
 * Modal dialog with customizable buttons.
 */

#ifndef GUIKITS_DIALOG_WIDGET_H
#define GUIKITS_DIALOG_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <gUIkits/detail/widget_transition.h>
#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_layout.h>
#include <string>
#include <vector>
#include <functional>

namespace gUIkits {

class GUIKITS_API DialogWidget : public Widget {
public:
    enum class Type { Info, Confirm, Warning, Error, Custom };

    struct Button {
        std::string id;
        std::string label;
        bool primary = false;
    };

    DialogWidget(const std::string& title = "Dialog", Type type = Type::Info)
        : title_(title), type_(type) {
        setup_default_buttons();
    }

    bool needs_frame_update(const Element&) const override { return reveal_.active(); }
    void update(float, Element& elem) override {
        if (reveal_.advance(elem)) elem.mark_paint_dirty();
    }
    bool is_inert() const override { return !visible_; }
    void show() {
        if (visible_) return;
        visible_ = true;
        sync_host_semantics();
        reveal_.start(host_element());
        if (auto* host = host_element()) {
            host->mark_paint_dirty();
            if (auto* box = host->owner_box_) {
                auto* previous = box->focused_element();
                previous_focus_id_ = previous ? previous->element_id_text() : std::string{};
                box->set_focus(host);
                box->set_mouse_capture(host);
            }
        }
    }
    void hide() {
        if (!visible_) return;
        visible_ = false;
        reveal_.finish();
        hover_button_ = -1;
        sync_host_semantics();
        if (auto* host = host_element()) {
            host->mark_paint_dirty();
            if (auto* box = host->owner_box_) {
                box->release_mouse_capture(host);
                if (box->focused_element() == host) {
                    auto* previous = previous_focus_id_.empty() ? nullptr : box->get_by_id(previous_focus_id_);
                    box->set_focus(previous && previous->is_visible() && previous->focusable &&
                                   !previous->has_state("disabled") ? previous : nullptr);
                }
            }
        }
    }
    bool is_visible() const { return visible_; }

    void emit_render_commands(const Element& elem, RenderCommandList& commands) override {
        // Dialog renders as overlay
    }

    void emit_overlay_commands(const Element& elem, RenderCommandList& commands) override {
        if (!visible_) return;
        detail::OverlayFade fade(commands, reveal_);

        const auto* style = &elem.computed_style();
        float vp_w = elem.owner_box_ ? elem.owner_box_->get_viewport_width() : 800;
        float vp_h = elem.owner_box_ ? elem.owner_box_->get_viewport_height() : 600;

        // Dialog
        float w = width_ > 0 ? width_ : 400;
        float h = height_ > 0 ? height_ : 180;
        float x = (vp_w - w) / 2;
        float y = (vp_h - h) / 2;

        Color header_bg = type_color();
        commands.draw_rect(0, 0, vp_w, vp_h, 0,
                           Paint::solid({0, 0, 0, 0.4f}), Paint::none(), 0);
        commands.draw_rect(x + 4, y + 4, w, h, 8,
                           Paint::solid({0, 0, 0, 0.2f}), Paint::none(), 0);
        commands.draw_rect(x, y, w, h, 8, Paint::solid({1, 1, 1, 1}),
                           Paint::none(), 0);
        commands.draw_rect(x, y, w, 48, 0, Paint::solid(header_bg),
                           Paint::none(), 0);
        commands.draw_rect(x, y, 8, 8, 0, Paint::solid(header_bg),
                           Paint::none(), 0);
        commands.draw_rect(x + w - 8, y, 8, 8, 0, Paint::solid(header_bg),
                           Paint::none(), 0);

        // Title
        draw_inline_text(commands, style, title_, x + 16, y + 16, 16.0f, true,
                         {1, 1, 1, 1});

        // Close button
        draw_inline_text(commands, style, "✕", x + w - 28, y + 16, 16.0f, false,
                         {1, 1, 1, 0.8f});
        close_bounds_ = {x + w - 36, y + 8, 28, 32};

        // Content
        float content_y = y + 60;
        for (size_t start = 0; start < message_.size();) {
            const auto end = message_.find('\n', start);
            draw_inline_text(commands, style, message_.substr(start, end - start),
                             x + 16, content_y, 13.0f, false, {0.2f, 0.2f, 0.2f, 1});
            if (end == std::string::npos) break;
            start = end + 1;
            content_y += 24;
        }

        // Buttons
        float btn_y = y + h - 52;
        float btn_x = x + w - 16;
        button_bounds_.clear();

        for (int i = static_cast<int>(buttons_.size()) - 1; i >= 0; --i) {
            const auto& btn = buttons_[i];
            float btn_w = text_width(style, btn.label, 13.0f, true) + 24.0f;
            btn_x -= btn_w + 8;

            Color bg = btn.primary ? header_bg : Color{0.9f, 0.9f, 0.9f, 1};
            Color text_c = btn.primary ? Color{1, 1, 1, 1} : Color{0.2f, 0.2f, 0.2f, 1};

            if (hover_button_ == i) {
                bg.r *= 0.9f; bg.g *= 0.9f; bg.b *= 0.9f;
            }

            commands.draw_rect(btn_x, btn_y, btn_w, 36, 4,
                               Paint::solid(bg), Paint::none(), 0);
            draw_inline_text(commands, style, btn.label, btn_x + 12, btn_y + 11.5f, 13.0f,
                             true, text_c);

            button_bounds_.push_back({i, btn_x, btn_y, btn_w, 36});
        }

        dialog_bounds_ = {x, y, w, h};
    }

    bool has_overlay() const override { return visible_; }

    bool handle_event(const Event& event, Element& elem) override {
        if (!visible_) return false;

        if (event.type == EventType::MouseMove) {
            const int previous = hover_button_;
            hover_button_ = -1;
            for (const auto& b : button_bounds_) {
                if (hit(event.x, event.y, {b.x, b.y, b.w, b.h})) {
                    hover_button_ = b.idx;
                    break;
                }
            }
            if (previous != hover_button_) elem.mark_paint_dirty();
            return true;
        }

        if (event.type == EventType::MouseDown && event.button == MouseButton::Left) {
            // Close button
            if (hit(event.x, event.y, close_bounds_)) {
                hide();
                if (on_close_) on_close_();
                return true;
            }

            // Action buttons
            for (const auto& b : button_bounds_) {
                if (hit(event.x, event.y, {b.x, b.y, b.w, b.h})) {
                    const auto id = buttons_[b.idx].id;
                    hide();
                    if (on_action_) on_action_(id);
                    return true;
                }
            }

            // Click outside dialog closes it
            if (!hit(event.x, event.y, dialog_bounds_)) {
                hide();
                if (on_close_) on_close_();
            }

            return true;
        }

        if (event.type == EventType::KeyDown && event.key == KeyCode::Escape) {
            hide();
            if (on_close_) on_close_();
            return true;
        }
        if (event.type == EventType::KeyDown && event.key == KeyCode::Enter && !event.repeat) {
            for (const auto& button : buttons_) {
                if (!button.primary) continue;
                const auto id = button.id;
                hide();
                if (on_action_) on_action_(id);
                return true;
            }
        }

        return visible_;
    }

    bool wants_mouse_capture() const override { return visible_; }

    // API
    void set_title(const std::string& t) { title_ = t; sync_host_semantics(); }
    void set_message(const std::string& m) { message_ = m; }
    void set_size(float w, float h) { width_ = w; height_ = h; }
    void set_type(Type t) { type_ = t; setup_default_buttons(); sync_host_semantics(); }
    void set_alert_role(bool v) { alert_role_ = v; sync_host_semantics(); }

    void set_buttons(std::vector<Button> btns) { buttons_ = std::move(btns); }
    void add_button(const std::string& id, const std::string& label, bool primary = false) {
        buttons_.push_back({id, label, primary});
    }

    using ActionCallback = std::function<void(const std::string& button_id)>;
    using CloseCallback = std::function<void()>;
    void on_action(ActionCallback cb) { on_action_ = std::move(cb); }
    void on_close(CloseCallback cb) { on_close_ = std::move(cb); }

    const char* type_name() const override { return "DialogWidget"; }

private:
    struct Rect { float x, y, w, h; };
    struct BtnBounds { int idx; float x, y, w, h; };

    static ComputedStyle make_text_style(const ComputedStyle* base_style, float font_size,
                                         bool bold) {
        ComputedStyle style;
        if (base_style) {
            style = *base_style;
        }
        style.font_size = font_size;
        style.font_weight = bold ? FontWeight::Bold : FontWeight::Normal;
        return style;
    }

    static float text_width(const ComputedStyle* base_style, const std::string& text,
                            float font_size, bool bold) {
        const auto text_style = make_text_style(base_style, font_size, bold);
        return approximate_segmented_text_width(&text_style, text);
    }

    static float draw_inline_text(RenderCommandList& commands, const ComputedStyle* base_style,
                                  const std::string& text, float x, float baseline_y,
                                  float font_size, bool bold, const Color& color) {
        const auto text_style = make_text_style(base_style, font_size, bold);
        return emit_segmented_text_line(commands, &text_style, text, x,
                                                       baseline_y, color, bold);
    }

    bool hit(float px, float py, const Rect& r) const {
        return px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h;
    }

    Color type_color() const {
        switch (type_) {
            case Type::Confirm: return {0.3f, 0.5f, 0.9f, 1};
            case Type::Warning: return {0.9f, 0.7f, 0.2f, 1};
            case Type::Error:   return {0.85f, 0.25f, 0.25f, 1};
            default:            return {0.4f, 0.5f, 0.6f, 1};
        }
    }

    void setup_default_buttons() {
        buttons_.clear();
        switch (type_) {
            case Type::Confirm:
                buttons_ = {{"cancel", "Cancel", false}, {"ok", "OK", true}};
                break;
            case Type::Warning:
            case Type::Error:
                buttons_ = {{"ok", "OK", true}};
                break;
            default:
                buttons_ = {{"ok", "OK", true}};
                break;
        }
    }

    void sync_host_semantics() override {
        set_host_attribute("role", alert_role_ ? "alertdialog" : "dialog");
        set_host_attribute("data-state", visible_ ? "open" : "closed");
        set_host_boolean_attribute("aria-modal", visible_);
        set_host_boolean_attribute("aria-hidden", !visible_);
        if (!title_.empty()) {
            set_host_attribute("aria-label", title_);
        } else {
            clear_host_attribute("aria-label");
        }
    }

    std::string title_;
    std::string previous_focus_id_;
    std::string message_;
    Type type_;
    std::vector<Button> buttons_;
    float width_ = 0;
    float height_ = 0;
    detail::WidgetTransition reveal_;
    bool visible_ = false;

    Rect dialog_bounds_{};
    Rect close_bounds_{};
    std::vector<BtnBounds> button_bounds_;
    int hover_button_ = -1;
    bool alert_role_ = false;

    ActionCallback on_action_;
    CloseCallback on_close_;
};

} // namespace gUIkits

#endif
