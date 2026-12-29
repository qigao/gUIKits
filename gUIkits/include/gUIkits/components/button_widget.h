/*
 * gUIkits - ButtonWidget
 *
 * Button using Group/Shape composition system.
 */

#ifndef GUIKITS_BUTTON_WIDGET_H
#define GUIKITS_BUTTON_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <gUIkits/motion/timeline.h>
#include <gUIkits/group.h>
#include <gUIkits/render_command.h>
#include <gUIkits/shapes.h>
#include <cstdint>
#include <string>
#include <vector>

namespace gUIkits {

/**
 * ButtonWidget owns ripple-layer, label, spinner and icon parts.
 * Use the host's background, color, font-size and border properties.
 * Set width/height and color on the icon to override its 24px square.
 *
 * Style hover and active transforms on the host. A motion-progress
 * transition on ripple-layer enables press feedback at the pointer.
 */
class GUIKITS_API ButtonWidget : public Widget {
public:
    enum class Variant {
        Default,
        Secondary,
        Outline,
        Ghost,
        Destructive,
    };

    enum class Size {
        Small,
        Default,
        Large,
        Icon,
    };

    explicit ButtonWidget(const std::string& text = "");

    // Widget interface
    void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
    bool handle_event(const Event& event, Element& elem) override;
    bool wants_mouse_capture() const override { return pressed_; }
    void update(float delta_ms, Element& elem) override;
    bool needs_frame_update(const Element& elem) const override;
    bool measure_intrinsic_size(const Element& elem, float available_width,
                                float available_height, float& out_width,
                                float& out_height) const override;
    const char* type_name() const override { return "ButtonWidget"; }
    void project_disabled(bool value) override { if (is_disabled() != value) set_disabled(value); }
    void project_text(const std::string& value) override { if (text() != value) set_text(value); }
    bool keyboard_activatable() const override { return !is_disabled() && !is_loading(); }
    bool paints_host_box() const override { return true; }
    bool paints_part_box(std::string_view part_name) const override;
    bool emit_part_render_commands(const Element& host, const Element& part,
                                   std::string_view part_name,
                                   RenderCommandList& commands) override;
    void sync_host_semantics_for_layout(Element& elem) override;

    Element* icon_element() { return icon_element_; }
    const Element* icon_element() const { return icon_element_; }
    Element* label_element() { return label_element_; }
    Element* ripple_layer_element() { return ripple_layer_; }
    Element* spinner_element() { return spinner_element_; }
    const Element* label_element() const { return label_element_; }
    const Element* ripple_layer_element() const { return ripple_layer_; }
    const Element* spinner_element() const { return spinner_element_; }

    // Text access
    const std::string& text() const { return text_; }
    void set_text(const std::string& text) { text_ = text; sync_host_semantics(); invalidate_render_cache(); }

    // A stroked 24-unit SVG path. Give icon-only controls an aria-label.
    const std::string& icon_path() const { return icon_path_; }
    void set_icon_path(const std::string& path);

    // State control
    bool is_disabled() const { return disabled_; }
    void set_disabled(bool disabled) { disabled_ = disabled; sync_host_semantics(); invalidate_render_cache(); }

    bool is_loading() const { return loading_; }
    void set_loading(bool loading) { loading_ = loading; sync_host_semantics(); invalidate_render_cache(); }

    Variant variant() const { return variant_; }
    void set_variant(Variant variant) { variant_ = variant; sync_host_semantics(); invalidate_render_cache(); }

    Size size() const { return size_; }
    void set_size(Size size) { size_ = size; sync_host_semantics(); invalidate_render_cache(); }

private:
    void build_semantic_tree() override;
    void sync_host_semantics() override;
    void update_part_geometry(const Element& elem);
    Color foreground(const Element& elem, const Element* part) const;
    float icon_size() const;
    void rebuild_shapes(const Element& elem);
    void update_shapes(const Element& elem);
    void render_ripples(RenderCommandList& commands, const Transform& local_transform, float opacity, const Element& elem);
    bool render_cache_matches(const Element& elem,
                              const gUIkits::graphics::RendererCapabilities& caps) const;
    void update_render_cache_key(const Element& elem,
                                 const gUIkits::graphics::RendererCapabilities& caps);
    void invalidate_render_cache();

    // Ripple effect
    struct Ripple {
        float x, y;
        float max_radius;
        motion::Transition timing;
    };

    // Visual composition
    Group root_;
    RectShape* background_ = nullptr;
    std::vector<TextShape*> text_shapes_;
    std::vector<LineShape*> text_decoration_shapes_;
    PathShape* spinner_ = nullptr;

    Element* icon_element_ = nullptr;
    Element* label_element_ = nullptr;
    Element* ripple_layer_ = nullptr;
    Element* spinner_element_ = nullptr;

    // State
    std::string text_;
    std::string icon_path_;
    bool pressed_ = false;
    bool disabled_ = false;
    bool loading_ = false;
    Variant variant_ = Variant::Default;
    Size size_ = Size::Default;

    // Ripples
    std::vector<Ripple> ripples_;

    // Cached dimensions
    float cached_width_ = 0;
    float cached_height_ = 0;

    bool render_cache_valid_ = false;
    bool cached_path_drawing_ = false;
    bool cached_hover_state_ = false;
    bool cached_active_state_ = false;
    bool cached_focus_state_ = false;
    bool cached_disabled_state_ = false;
    bool cached_loading_state_ = false;
    uint64_t cached_style_signature_ = 0;
    uint64_t cached_text_style_signature_ = 0;
    int cached_variant_ = 0;
    int cached_size_ = 0;
    float cached_render_width_ = 0.0f;
    float cached_render_height_ = 0.0f;
    float cached_opacity_ = 1.0f;
    float cached_font_size_ = 0.0f;
    float cached_letter_spacing_ = 0.0f;
    float cached_word_spacing_ = 0.0f;
    float cached_text_indent_ = 0.0f;
    float cached_tab_size_ = 8.0f;
    float cached_border_radius_ = 0.0f;
    Color cached_background_color_;
    Color cached_text_color_;
    Color cached_border_color_;
    int cached_font_weight_ = 0;
    int cached_font_style_ = 0;
    int cached_text_align_ = 0;
    int cached_text_transform_ = 0;
    int cached_direction_ = 0;
    std::string cached_text_;
    std::string cached_font_family_;
    float cached_icon_size_ = 0.0f;
    Color cached_icon_color_;
    uint8_t cached_declarations_ = 0;
    float cached_border_width_ = 0.0f;
    bool cached_semantic_ = false;
    std::vector<RenderCommand> render_cache_;
};

} // namespace gUIkits

#endif // GUIKITS_BUTTON_WIDGET_H
