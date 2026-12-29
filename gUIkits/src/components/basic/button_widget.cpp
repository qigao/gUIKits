/*
 * gUIkits - ButtonWidget Implementation
 */

#include "components/common/control_style.h"
#include "components/common/part_transition.h"
#include <gUIkits/core/presentation.h>
#include <gUIkits/components/button_widget.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_layout.h>
#include <algorithm>
#include <cmath>
#include <graphics/svg_path_format.h>

namespace gUIkits {

namespace {

// Semantic label rendering and the standalone shape path share one content box.
struct ButtonContent {
    float x, y, w, h;
    float icon_x = 0, icon_size = 0;
};

constexpr float icon_gap = 8.0f;

ButtonContent button_content(const Element& elem, float icon, bool label) {
    const auto& style = elem.computed_style();
    const auto& pad = style.padding;
    ButtonContent box{0, 0, elem.width(), elem.height()};
    if (pad[1] + pad[3] < box.w) {
        box.x += pad[3];
        box.w -= pad[1] + pad[3];
    }
    if (pad[0] + pad[2] < box.h) {
        box.y += pad[0];
        box.h -= pad[0] + pad[2];
    }
    if (icon > 0) {
        box.icon_size = std::max(0.f, std::min({box.w, box.h, icon}));
        box.icon_x = label ? box.x : box.x + (box.w - box.icon_size) / 2;
        if (label && box.icon_size > 0) {
            const float inset = std::min(box.w, box.icon_size + icon_gap);
            box.x += inset;
            box.w -= inset;
        }
    }
    return box;
}

struct ButtonPalette {
    Color background;
    Color background_hover;
    Color background_active;
    Color text;
    Color border;
    Color focus_border;
    float border_width = 0.0f;
};

struct ButtonMetrics {
    float radius = 8.0f;
    float font_size = 14.0f;
};

Color rgba_u8(unsigned char r, unsigned char g, unsigned char b, unsigned char a = 255) {
    return Color(r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f);
}

Color mix(const Color& lhs, const Color& rhs, float t) {
    return {
        lhs.r + (rhs.r - lhs.r) * t,
        lhs.g + (rhs.g - lhs.g) * t,
        lhs.b + (rhs.b - lhs.b) * t,
        lhs.a + (rhs.a - lhs.a) * t,
    };
}

ButtonPalette button_palette(ButtonWidget::Variant variant) {
    switch (variant) {
    case ButtonWidget::Variant::Secondary:
        return {
            rgba_u8(241, 245, 249),
            rgba_u8(226, 232, 240),
            rgba_u8(203, 213, 225),
            rgba_u8(15, 23, 42),
            rgba_u8(226, 232, 240),
            rgba_u8(59, 130, 246, 255),
            1.0f,
        };
    case ButtonWidget::Variant::Outline:
        return {
            rgba_u8(255, 255, 255, 0),
            rgba_u8(248, 250, 252),
            rgba_u8(226, 232, 240),
            rgba_u8(15, 23, 42),
            rgba_u8(203, 213, 225),
            rgba_u8(59, 130, 246, 255),
            1.0f,
        };
    case ButtonWidget::Variant::Ghost:
        return {
            rgba_u8(255, 255, 255, 0),
            rgba_u8(241, 245, 249),
            rgba_u8(226, 232, 240),
            rgba_u8(15, 23, 42),
            rgba_u8(255, 255, 255, 0),
            rgba_u8(59, 130, 246, 255),
            0.0f,
        };
    case ButtonWidget::Variant::Destructive:
        return {
            rgba_u8(220, 38, 38),
            rgba_u8(185, 28, 28),
            rgba_u8(153, 27, 27),
            rgba_u8(248, 250, 252),
            rgba_u8(220, 38, 38, 0),
            rgba_u8(248, 113, 113, 255),
            0.0f,
        };
    case ButtonWidget::Variant::Default:
    default:
        return {
            rgba_u8(15, 23, 42),
            rgba_u8(30, 41, 59),
            rgba_u8(2, 6, 23),
            rgba_u8(248, 250, 252),
            rgba_u8(15, 23, 42, 0),
            rgba_u8(96, 165, 250, 255),
            0.0f,
        };
    }
}

ButtonMetrics button_metrics(ButtonWidget::Size size) {
    switch (size) {
    case ButtonWidget::Size::Small:
        return {6.0f, 13.0f};
    case ButtonWidget::Size::Large:
        return {10.0f, 16.0f};
    case ButtonWidget::Size::Icon:
        return {8.0f, 14.0f};
    case ButtonWidget::Size::Default:
    default:
        return {8.0f, 14.0f};
    }
}

} // namespace

ButtonWidget::ButtonWidget(const std::string& text)
    : text_(text) {}

void ButtonWidget::set_icon_path(const std::string& path) {
    if (path == icon_path_) return;
    icon_path_ = path;
    cached_width_ = -1;
    if (auto* host = host_element()) host->mark_layout_dirty();
    invalidate_render_cache();
}

void ButtonWidget::build_semantic_tree() {
    ripple_layer_ = create_part("ripple-layer", "ripple-layer");
    icon_element_ = create_part("icon", "icon");
    label_element_ = create_part("label", "label");
    spinner_element_ = create_part("spinner", "spinner");
}

bool ButtonWidget::paints_part_box(std::string_view part_name) const {
    return part_name == "label" || part_name == "icon" || part_name == "ripple-layer" ||
           part_name == "spinner";
}

float ButtonWidget::icon_size() const {
    if (icon_path_.empty()) return 0;
    const auto height = detail::part_height(icon_element_, 24.0f);
    const auto width = detail::part_width(icon_element_, height);
    return std::min(width, detail::part_height(icon_element_, width));
}

Color ButtonWidget::foreground(const Element& elem, const Element* part) const {
    if (part && part->computed_style().declares(ComputedStyle::Foreground))
        return part->computed_style().text_color;
    const auto& style = elem.computed_style();
    if (style.declares(ComputedStyle::Foreground) || !(style.text_color == Color{0, 0, 0, 1}))
        return style.text_color;
    return button_palette(variant_).text;
}

bool ButtonWidget::emit_part_render_commands(
    const Element& host, const Element& part, std::string_view part_name,
    RenderCommandList& commands) {
    const auto* style = &host.computed_style();
    const auto& caps = commands.capabilities();
    const Transform transform{};
    if (part_name == "icon") {
        if (caps.path_drawing && !icon_path_.empty() && part.width() > 0) {
            const float scale = part.width() / 24.0f;
            commands.save();
            commands.set_transform(graphics::make_scale(scale, scale));
            commands.stroke_path(icon_path_, Paint::solid(foreground(host, &part)), 2.0f);
            commands.restore();
        }
        return true;
    }
    if (part_name == "label") {
        const std::string display = !host.text().empty() ? host.text() : text_;
        if (!display.empty() && !loading_ && !host.has_state("loading")) {
            ComputedStyle text_style = *style;
            if (!style->has_text_align && style->text_align == TextAlign::Left) {
                text_style.text_align = TextAlign::Center;
            }
            const auto metrics = button_metrics(size_);
            text_style.font_size = part.computed_style().declares(ComputedStyle::FontSize)
                ? part.computed_style().font_size : detail::control_font_size(*style, metrics.font_size);
            const Color color = foreground(host, &part);
            const auto box = button_content(host, icon_size(), true);
            auto block = layout_text_block(&text_style, display, box.x, box.y, box.w, box.h, color,
                                           TextVerticalAlign::Middle);
            commands.save();
            commands.set_transform(transform);
            emit_text_block(commands, block);
            commands.restore();
        }
        return true;
    }
    if (part_name == "ripple-layer") {
        render_ripples(commands, transform, style->opacity, host);
        return true;
    }
    if (part_name == "spinner") {
        if (loading_ || host.has_state("loading")) {
            const auto metrics = button_metrics(size_);
            const float font_size = detail::control_font_size(*style, metrics.font_size);
            const float radius = font_size * 0.6f;
            const float cx = host.width() * 0.5f;
            const float cy = host.height() * 0.5f;
            const float start = motion::progress(part) * 2.f * 3.14159f;
            const float end = start + 1.5f * 3.14159f;
            char path[256];
            gUIkits::graphics::format_svg_path(path, sizeof(path),
                           "M %.4g %.4g A %.4g %.4g 0 1 1 %.4g %.4g",
                           cx + radius * std::cos(start),
                           cy + radius * std::sin(start), radius, radius,
                           cx + radius * std::cos(end),
                           cy + radius * std::sin(end));
            const Color color = foreground(host, &part);
            commands.save();
            commands.set_transform(transform);
            if (commands.capabilities().path_drawing) {
              commands.stroke_path(path, Paint::solid(color), 2.0f);
            }
            commands.restore();
        }
        return true;
    }
    return false;
}

void ButtonWidget::update_part_geometry(const Element& elem) {
    for (Element* part : {ripple_layer_, label_element_, spinner_element_}) {
        if (part) part->set_layout_bounds(0.0f, 0.0f, elem.width(), elem.height());
    }
    if (icon_element_) {
        const auto box = button_content(elem, icon_size(), !elem.text().empty() || !text_.empty());
        icon_element_->set_layout_bounds(box.icon_x, box.y + (box.h - box.icon_size) / 2,
                                          box.icon_size, box.icon_size);
        icon_element_->set_visible(box.icon_size > 0 && !loading_ && !elem.has_state("loading"));
    }
    if (label_element_) {
        label_element_->set_visible(!loading_ && !elem.has_state("loading"));
    }
    if (spinner_element_) {
        spinner_element_->set_visible(loading_ || elem.has_state("loading"));
    }
    if (ripple_layer_) ripple_layer_->set_visible(!ripples_.empty());
}

void ButtonWidget::sync_host_semantics_for_layout(Element& elem) {
    sync_host_semantics();
    update_part_geometry(elem);
}

bool ButtonWidget::measure_intrinsic_size(const Element& elem, float available_width,
                                          float available_height, float& out_width,
                                          float& out_height) const {
    (void)available_width;
    (void)available_height;
    const auto metrics = button_metrics(size_);
    const auto* style = &elem.computed_style();
    const float font_size = label_element_ && label_element_->computed_style().declares(ComputedStyle::FontSize)
        ? label_element_->computed_style().font_size : detail::control_font_size(*style, metrics.font_size);
    const float icon = icon_size();
    if (size_ == Size::Icon || (icon > 0 && elem.text().empty() && text_.empty())) {
        const float side = std::max({font_size + 20.0f, 36.0f, icon + 12.f});
        out_width = side;
        out_height = side;
        return true;
    }

    float padding_x = 16.0f;
    float min_height = 36.0f;
    switch (size_) {
    case Size::Small:
        padding_x = 12.0f;
        min_height = 32.0f;
        break;
    case Size::Large:
        padding_x = 24.0f;
        min_height = 40.0f;
        break;
    case Size::Default:
    default:
        break;
    }

    ComputedStyle measure_style;
    if (style) {
        measure_style = *style;
    }
    measure_style.font_size = font_size;
    const std::string display_text = !elem.text().empty() ? elem.text() : text_;
    const float text_width = display_text.empty()
                                 ? font_size
                                 : approximate_segmented_text_width(&measure_style, display_text);
    out_width = std::max(text_width + padding_x * 2.0f + (icon > 0 ? icon + icon_gap : 0), min_height);
    out_height = std::max({font_size + 18.0f, min_height, icon + 12.f});
    return true;
}

void ButtonWidget::sync_host_semantics() {
    set_host_attribute("role", "button");
    set_host_boolean_attribute("aria-disabled", disabled_ || loading_);
    set_host_boolean_attribute("aria-busy", loading_);

    if (loading_) {
        set_host_attribute("data-state", "loading");
    } else if (disabled_) {
        set_host_attribute("data-state", "disabled");
    } else {
        set_host_attribute("data-state", "idle");
    }

    switch (variant_) {
    case Variant::Secondary:
        set_host_attribute("data-variant", "secondary");
        break;
    case Variant::Outline:
        set_host_attribute("data-variant", "outline");
        break;
    case Variant::Ghost:
        set_host_attribute("data-variant", "ghost");
        break;
    case Variant::Destructive:
        set_host_attribute("data-variant", "destructive");
        break;
    case Variant::Default:
    default:
        set_host_attribute("data-variant", "default");
        break;
    }

    switch (size_) {
    case Size::Small:
        set_host_attribute("data-size", "sm");
        break;
    case Size::Large:
        set_host_attribute("data-size", "lg");
        break;
    case Size::Icon:
        set_host_attribute("data-size", "icon");
        break;
    case Size::Default:
    default:
        set_host_attribute("data-size", "default");
        break;
    }
}

void ButtonWidget::rebuild_shapes(const Element& elem) {
    const auto* style = &elem.computed_style();

    const bool semantic = host_element() && is_semantic_tree_rendering();
    if (semantic && background_ && cached_semantic_ && elem.width() == cached_width_ &&
        elem.height() == cached_height_ && text_shapes_.empty()) {
        background_->set_radius(detail::control_radius(*style, button_metrics(size_).radius));
        return;
    }

    root_.clear();
    text_shapes_.clear();
    text_decoration_shapes_.clear();
    cached_width_ = elem.width();
    cached_height_ = elem.height();

    const auto metrics = button_metrics(size_);
    const float radius = detail::control_radius(*style, metrics.radius);

    // Background
    background_ =
        root_.add<RectShape>(0.0f, 0.0f, elem.width(), elem.height(), radius);

    if (semantic) return;

    // Text (centered)
    std::string display_text = !elem.text().empty() ? elem.text() : text_;
    if (!display_text.empty()) {
        const float font_size = detail::control_font_size(*style, metrics.font_size);
        ComputedStyle text_measure = *style;
        if (!style->has_text_align && style->text_align == TextAlign::Left) {
            text_measure.text_align = TextAlign::Center;
        }
        text_measure.font_size = font_size;
        const auto box = button_content(elem, icon_size(), true);
        const auto text_block = layout_text_block(
            &text_measure, display_text, box.x, box.y, box.w, box.h,
            style->text_color, TextVerticalAlign::Middle);

        for (const auto& line : text_block.lines) {
            auto* text_shape = root_.add<TextShape>(line.x, line.baseline_y, line.text);
            text_shape->set_font_family(text_block.font_family);
            text_shape->set_font_size(text_block.font_size);
            text_shape->set_bold(text_block.bold);
            text_shapes_.push_back(text_shape);

            if (text_block.overline && line.width > 0.0f) {
                auto* overline = root_.add<LineShape>(
                    line.x, line.baseline_y,
                    line.x + line.width, line.baseline_y,
                    text_block.decoration_thickness);
                text_decoration_shapes_.push_back(overline);
            }
            if (text_block.underline && line.width > 0.0f) {
                const float underline_y =
                    line.baseline_y + text_block.font_size + text_block.underline_offset;
                auto* underline = root_.add<LineShape>(
                    line.x, underline_y,
                    line.x + line.width, underline_y,
                    text_block.decoration_thickness);
                text_decoration_shapes_.push_back(underline);
            }
            if (text_block.line_through && line.width > 0.0f) {
                const float strike_y =
                    line.baseline_y + text_block.font_size * 0.5f +
                    text_block.line_through_offset;
                auto* strike = root_.add<LineShape>(
                    line.x, strike_y,
                    line.x + line.width, strike_y,
                    text_block.decoration_thickness);
                text_decoration_shapes_.push_back(strike);
            }
        }
    }
}

void ButtonWidget::update_shapes(const Element& elem) {
    if (!background_) return;

    const auto& style = elem.computed_style();

    const auto palette = button_palette(variant_);
    const bool is_loading_state = loading_ || elem.has_state("loading");
    const bool is_disabled_state = disabled_ || elem.has_state("disabled");
    Color bg_color = style.background_color;
    if (!detail::control_has_fill(style)) {
        bg_color = elem.has_state("active") ? palette.background_active
                 : elem.has_state("hover") ? palette.background_hover : palette.background;
    }
    Color text_color = foreground(elem, label_element_);
    const bool styled_border = detail::control_has_border_color(style);
    Color border_color = styled_border ? style.border_color
                         : elem.has_state("focus") ? palette.focus_border : palette.border;
    float border_width = detail::control_border_width(style);
    if (!style.declares(ComputedStyle::BorderWidth) && border_width == 0) {
        border_width = styled_border ? 1.0f : palette.border_width;
        if (elem.has_state("focus") && border_width == 0) border_width = 1.5f;
    }

    if (is_disabled_state || is_loading_state) {
        bg_color = mix(bg_color, Color{1.0f, 1.0f, 1.0f, bg_color.a}, 0.35f);
        text_color.a *= 0.65f;
        border_color.a *= 0.75f;
    }

    background_->set_fill(bg_color);
    if (border_width > 0.0f && border_color.a > 0.0f) {
        background_->set_stroke(border_color, border_width);
    } else {
        background_->set_stroke(Paint::none(), 0.0f);
    }

    // Text color and visibility
    for (auto* text_shape : text_shapes_) {
        if (!text_shape) {
            continue;
        }
        text_shape->set_color(text_color);
        text_shape->set_visible(!is_loading_state);
    }
    for (auto* line_shape : text_decoration_shapes_) {
        if (!line_shape) {
            continue;
        }
        const Color decoration_color = style.text_decoration.color.value_or(text_color);
        line_shape->set_stroke(decoration_color, line_shape->stroke_width());
        line_shape->set_visible(!is_loading_state);
    }
}

void ButtonWidget::render_ripples(RenderCommandList& commands, const Transform& local_transform, float opacity, const Element& elem) {
    const auto ink = detail::part_ink(ripple_layer_, color_from_u8(255, 255, 255, 128));
    if (ripples_.empty()) return;
    commands.save();
    commands.set_transform(local_transform);
    const float radius = elem.computed_style().border_radius[0];
    if (radius > 0 && commands.capabilities().rounded_clip)
        commands.clip_rounded_rect(0, 0, elem.width(), elem.height(), radius);
    else
        commands.clip_rect(0, 0, elem.width(), elem.height());
    for (const auto& ripple : ripples_) {
        const float t = detail::part_progress(elem, ripple.timing);
        Color c = ink;
        c.a *= (1.f - t) * opacity;
        commands.draw_circle(ripple.x, ripple.y, ripple.max_radius * t, Paint::solid(c), Paint::none(), 0);
    }
    commands.restore();
}

bool ButtonWidget::render_cache_matches(const Element& elem,
                                        const gUIkits::graphics::RendererCapabilities& caps) const {
    const auto& style = elem.computed_style();
    if (!render_cache_valid_) {
        return false;
    }
    if (loading_ || elem.has_state("loading") || !ripples_.empty()) {
        return false;
    }
    const std::string& elem_text = elem.text();
    const std::string& display_text = !elem_text.empty() ? elem_text : text_;
    return cached_text_ == display_text &&
           cached_semantic_ == (host_element() && is_semantic_tree_rendering()) &&
           cached_icon_size_ == icon_size() &&
           (icon_path_.empty() || cached_icon_color_ == foreground(elem, icon_element_)) &&
           cached_declarations_ == style.declarations &&
           cached_border_width_ == detail::control_border_width(style) &&
           cached_path_drawing_ == caps.path_drawing &&
           cached_hover_state_ == elem.has_state("hover") &&
           cached_active_state_ == elem.has_state("active") &&
           cached_focus_state_ == elem.has_state("focus") &&
           cached_disabled_state_ == (disabled_ || elem.has_state("disabled")) &&
           cached_loading_state_ == false &&
           cached_style_signature_ == style.variables_signature() &&
           cached_text_style_signature_ == style.text_style_signature() &&
           cached_variant_ == static_cast<int>(variant_) &&
           cached_size_ == static_cast<int>(size_) &&
           cached_render_width_ == elem.width() &&
           cached_render_height_ == elem.height() &&
           cached_opacity_ == style.opacity &&
           cached_font_size_ == style.font_size &&
           cached_letter_spacing_ == style.letter_spacing &&
           cached_word_spacing_ == style.word_spacing &&
           cached_text_indent_ == style.text_indent &&
           cached_tab_size_ == style.tab_size &&
           cached_border_radius_ == style.border_radius[0] &&
           cached_background_color_ == style.background_color &&
           cached_text_color_ == foreground(elem, label_element_) &&
           cached_border_color_ == style.border_color &&
           cached_font_weight_ == static_cast<int>(style.font_weight) &&
           cached_font_style_ == static_cast<int>(style.font_style) &&
           cached_text_align_ == static_cast<int>(style.text_align) &&
           cached_text_transform_ == static_cast<int>(style.text_transform) &&
           cached_direction_ == static_cast<int>(style.direction) &&
           cached_font_family_ == style.font_family;
}

void ButtonWidget::update_render_cache_key(const Element& elem,
                                           const gUIkits::graphics::RendererCapabilities& caps) {
    const auto& style = elem.computed_style();

    const std::string& elem_text = elem.text();
    cached_text_ = !elem_text.empty() ? elem_text : text_;
    cached_semantic_ = host_element() && is_semantic_tree_rendering();
    cached_icon_size_ = icon_size();
    cached_icon_color_ = foreground(elem, icon_element_);
    cached_declarations_ = style.declarations;
    cached_border_width_ = detail::control_border_width(style);
    cached_path_drawing_ = caps.path_drawing;
    cached_hover_state_ = elem.has_state("hover");
    cached_active_state_ = elem.has_state("active");
    cached_focus_state_ = elem.has_state("focus");
    cached_disabled_state_ = disabled_ || elem.has_state("disabled");
    cached_loading_state_ = false;
    cached_style_signature_ = style.variables_signature();
    cached_text_style_signature_ = style.text_style_signature();
    cached_variant_ = static_cast<int>(variant_);
    cached_size_ = static_cast<int>(size_);
    cached_render_width_ = elem.width();
    cached_render_height_ = elem.height();
    cached_opacity_ = style.opacity;
    cached_font_size_ = style.font_size;
    cached_letter_spacing_ = style.letter_spacing;
    cached_word_spacing_ = style.word_spacing;
    cached_text_indent_ = style.text_indent;
    cached_tab_size_ = style.tab_size;
    cached_border_radius_ = style.border_radius[0];
    cached_background_color_ = style.background_color;
    cached_text_color_ = foreground(elem, label_element_);
    cached_border_color_ = style.border_color;
    cached_font_weight_ = static_cast<int>(style.font_weight);
    cached_font_style_ = static_cast<int>(style.font_style);
    cached_text_align_ = static_cast<int>(style.text_align);
    cached_text_transform_ = static_cast<int>(style.text_transform);
    cached_direction_ = static_cast<int>(style.direction);
    cached_font_family_ = style.font_family;
    render_cache_valid_ = true;
}

void ButtonWidget::invalidate_render_cache() {
    render_cache_valid_ = false;
    dirty_ = true;
    if (auto* host = host_element()) {
        host->mark_paint_dirty();
    }
}

void ButtonWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
    const auto& style = elem.computed_style();
    sync_host_semantics();

    const auto& caps = commands.capabilities();
    if (render_cache_matches(elem, caps)) {
        commands.append_with_transform_prefix(render_cache_);
        dirty_ = false;
        return;
    }

    // Rebuild the host surface. Stable content layers are real child elements.
    rebuild_shapes(elem);

    // Update shape properties
    update_shapes(elem);
    const Transform local_transform{};
    float opacity = style.opacity;

    const bool is_loading_state = loading_ || elem.has_state("loading");
    const bool cacheable_static_frame =
        !is_loading_state && ripples_.empty();

    auto draw_surface = [&](RenderCommandList& out) {
        root_.draw(out, local_transform, opacity);
        if ((host_element() && is_semantic_tree_rendering()) || icon_path_.empty() ||
            is_loading_state || !caps.path_drawing) return;
        const auto box = button_content(elem, icon_size(), !elem.text().empty() || !text_.empty());
        if (box.icon_size <= 0) return;
        const float scale = box.icon_size / 24.f;
        auto ink = foreground(elem, icon_element_);
        if (disabled_ || elem.has_state("disabled")) ink.a *= 0.65f;
        ink.a *= opacity;
        out.save();
        out.set_transform(local_transform *
            graphics::make_translation(box.icon_x, box.y + (box.h - box.icon_size) / 2) *
            graphics::make_scale(scale, scale));
        out.stroke_path(icon_path_, Paint::solid(ink), 2.f);
        out.restore();
    };

    if (cacheable_static_frame) {
        RenderCommandList rebuilt(caps);
        draw_surface(rebuilt);
        render_cache_ = rebuilt.commands();
        update_render_cache_key(elem, caps);
        commands.append_with_transform_prefix(render_cache_);
        dirty_ = false;
        return;
    }

    draw_surface(commands);

    // Draw ripples (separate from group, as they're dynamic)
    if (!host_element() || !is_semantic_tree_rendering()) {
        render_ripples(commands, local_transform, opacity, elem);
    }

    // Draw loading spinner if needed
    if ((!host_element() || !is_semantic_tree_rendering()) && is_loading_state) {
        const Color spinner_color = foreground(elem, spinner_element_);
        float cx = elem.width() / 2;
        float cy = elem.height() / 2;
        const auto metrics = button_metrics(size_);
        const float font_size = detail::control_font_size(style, metrics.font_size);
        float r = font_size * 0.6f;

        // Draw arc using path
        char path[256];
        float start_rad = motion::progress(spinner_element_ ? *spinner_element_ : elem) * 2.f * 3.14159f;
        float end_rad = start_rad + 1.5f * 3.14159f;
        float x1 = cx + r * std::cos(start_rad);
        float y1 = cy + r * std::sin(start_rad);
        float x2 = cx + r * std::cos(end_rad);
        float y2 = cy + r * std::sin(end_rad);

        gUIkits::graphics::format_svg_path(path, sizeof(path), "M %.4g %.4g A %.4g %.4g 0 1 1 %.4g %.4g",
                 x1, y1, r, r, x2, y2);

        commands.save();
        commands.set_transform(local_transform);
        if (commands.capabilities().path_drawing) {
          commands.stroke_path(path, Paint::solid(spinner_color), 2.0f);
        }
        commands.restore();
    }

    dirty_ = false;
}

bool ButtonWidget::handle_event(const Event& event, Element& elem) {
    // Release even outside the hit box or when the click callback started loading.
    // EventDispatcher still checks the actual hit target before it sends a click.
    if (pressed_ && (event.type == EventType::MouseUp || event.type == EventType::FocusOut)) {
        pressed_ = false;
        elem.mark_paint_dirty();
        return false;
    }
    if (disabled_ || loading_ || elem.has_state("disabled") || elem.has_state("loading"))
        return false;
    if (event.type == EventType::MouseDown && event.button == MouseButton::Left) {
        pressed_ = true;
        const auto timing = detail::part_transition(ripple_layer_);
        if (timing.duration_ms > 0 && detail::part_progress(elem, timing) < 1) {
            const auto p = detail::css_render_to_local(&elem, graphics::Vec2(event.x, event.y));
            const float dx = std::max(std::abs(p.x), std::abs(elem.width() - p.x));
            const float dy = std::max(std::abs(p.y), std::abs(elem.height() - p.y));
            ripples_.push_back({p.x, p.y, std::hypot(dx, dy), timing});
            invalidate_render_cache();
            if (elem.owner_box_) elem.owner_box_->request_animation_frame();
        }
    }
    return false;
}

bool ButtonWidget::needs_frame_update(const Element&) const {
    return !ripples_.empty();
}

void ButtonWidget::update(float, Element& elem) {
    if (ripples_.empty()) return;
    ripples_.erase(std::remove_if(ripples_.begin(), ripples_.end(), [&](const Ripple& r) {
        return detail::part_progress(elem, r.timing) >= 1;
    }), ripples_.end());
    elem.mark_paint_dirty();
    if (elem.owner_box_ && !ripples_.empty()) elem.owner_box_->request_animation_frame();
}

} // namespace gUIkits
