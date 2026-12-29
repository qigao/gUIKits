/*
 * gUIkits - AvatarWidget Implementation
 */

#include <gUIkits/components/avatar_widget.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/core/element.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_layout.h>
#include "components/common/part_style.h"
#include <unicode.h>
#include <cctype>

namespace gUIkits {

namespace {

bool is_svg_source(const std::string& src) {
    if (src.size() < 4) return false;
    const size_t suffix_pos = src.size() - 4;
    const char c0 = static_cast<char>(std::tolower(static_cast<unsigned char>(src[suffix_pos + 0])));
    const char c1 = static_cast<char>(std::tolower(static_cast<unsigned char>(src[suffix_pos + 1])));
    const char c2 = static_cast<char>(std::tolower(static_cast<unsigned char>(src[suffix_pos + 2])));
    const char c3 = static_cast<char>(std::tolower(static_cast<unsigned char>(src[suffix_pos + 3])));
    return c0 == '.' && c1 == 's' && c2 == 'v' && c3 == 'g';
}

bool can_render_avatar_image(const gUIkits::graphics::RendererCapabilities& caps,
                             const std::string& image_url) {
    if (image_url.empty()) return false;
    if (is_svg_source(image_url)) {
        return caps.svg_images;
    }
    return caps.raster_images;
}

} // namespace

AvatarWidget::AvatarWidget(const std::string& name, const std::string& image_url)
    : name_(name), image_url_(image_url), initials_(get_initials()) {}

void AvatarWidget::set_name(const std::string& name) {
    name_ = name;
    initials_ = get_initials();
    sync_host_semantics();
}

void AvatarWidget::set_image_url(const std::string& url) {
    image_url_ = url;
    sync_host_semantics();
}

std::string AvatarWidget::get_initials() const {
    std::string initials;
    bool start = true;
    int words = 0;
    for (size_t i = 0; i < name_.size() && words < 2;) {
        const auto text = vstr_from_buf(name_.data() + i, name_.size() - i);
        size_t consumed = 0;
        vstr cluster{};
        if (unicode_grapheme_next(text, &consumed, &cluster) != SALTS_UNICODE_OK || !consumed)
            break;
        const auto first = static_cast<unsigned char>(name_[i]);
        if (first < 128 && std::isspace(first)) {
            start = true;
        } else if (start) {
            const auto offset = initials.size();
            initials.append(name_, i, consumed);
            if (first >= 'a' && first <= 'z')
                initials[offset] = static_cast<char>(first - 'a' + 'A');
            start = false;
            ++words;
        }
        i += consumed;
    }
    return initials;
}

void AvatarWidget::build_semantic_tree() {
    for (const char* name : {"face", "image", "initials", "status"})
        create_part("avatar-part", name);
}

void AvatarWidget::sync_host_semantics() {
    set_host_attribute("role", "img");

    set_host_attribute("aria-label", name_.empty() ? "Avatar" : name_);
    if (auto* host = host_element()) host->mark_paint_dirty();
    if (auto* text = part("initials")) text->set_text(initials_);

    if (!image_url_.empty()) {
        set_host_attribute("data-state", "image");
    } else if (!initials_.empty()) {
        set_host_attribute("data-state", "fallback");
    } else {
        set_host_attribute("data-state", "empty");
    }

    switch (status_) {
        case Status::Online:
            set_host_attribute("data-status", "online");
            break;
        case Status::Offline:
            set_host_attribute("data-status", "offline");
            break;
        case Status::Away:
            set_host_attribute("data-status", "away");
            break;
        case Status::Busy:
            set_host_attribute("data-status", "busy");
            break;
        case Status::None:
        default:
            clear_host_attribute("data-status");
            break;
    }

    switch (avatar_shape_) {
        case AvatarShape::Square:
            set_host_attribute("data-shape", "square");
            break;
        case AvatarShape::Rounded:
            set_host_attribute("data-shape", "rounded");
            break;
        case AvatarShape::Circle:
        default:
            set_host_attribute("data-shape", "circle");
            break;
    }
}

namespace {

float face_size(const Element& host, const Element* face) {
    const auto side = std::max(0.f, std::min(host.width(), host.height()));
    return std::min({side, detail::part_width(face, side), detail::part_height(face, side)});
}

float status_size(const Element* status, float side) {
    const auto width = detail::part_width(status, detail::part_height(status, 12));
    return std::min({side, width, detail::part_height(status, width)});
}

} // namespace

void AvatarWidget::sync_host_semantics_for_layout(Element& elem) {
    const auto side = face_size(elem, part("face"));
    const auto x = (elem.width() - side) / 2, y = (elem.height() - side) / 2;
    for (auto* layer : {part("face"), part("image"), part("initials")})
        detail::place_part(layer, x, y, side, side);
    auto* dot = part("status");
    const auto size = status_ == Status::None ? 0.f : status_size(dot, side);
    detail::place_part(dot, x + side - size, y + side - size, size, size);
}

bool AvatarWidget::paints_part_box(std::string_view name) const {
    return name == "face" || name == "image" || name == "initials" || name == "status";
}

void AvatarWidget::draw_layer(const Element& host, const Element* child, std::string_view name,
                              float size, RenderCommandList& out) const {
    if (size <= 0) return;
    const auto& s = host.computed_style();
    const auto* face = part("face");
    const float fallback = avatar_shape_ == AvatarShape::Circle ? size / 2 :
                           avatar_shape_ == AvatarShape::Rounded ? size * .15f : 0;
    const auto radius = std::min(size / 2, detail::part_radius(face, detail::control_radius(s, fallback)));
    const bool render_image = can_render_avatar_image(out.capabilities(), image_url_);
    const auto stroke = detail::part_stroke(face, detail::part_stroke(&host, 0));
    const auto border = detail::part_border(face, detail::part_border(&host, Color::White));
    if (name == "face") {
        const auto fill = detail::part_fill(face, detail::part_fill(&host, color_from_u8(229,231,235,255)));
        out.draw_rect(0, 0, size, size, radius, Paint::solid(fill),
                      !render_image && stroke > 0 ? Paint::solid(border) : Paint::none(),
                      render_image ? 0 : stroke);
    } else if (name == "image" && render_image) {
        out.save();
        if (radius > 0 && out.capabilities().rounded_clip)
            out.clip_rounded_rect(0, 0, size, size, radius);
        if (is_svg_source(image_url_)) out.draw_svg(image_url_, 0, 0, size, size);
        else out.draw_image(image_url_, 0, 0, size, size);
        out.restore();
        if (stroke > 0)
            out.draw_rect(0, 0, size, size, radius, Paint::none(), Paint::solid(border), stroke);
    } else if (name == "initials" && !render_image && !initials_.empty()) {
        const auto& text = child ? child->computed_style() : s;
        auto measure = text;
        measure.font_size = text.declares(ComputedStyle::FontSize) ? text.font_size :
                            s.declares(ComputedStyle::FontSize) ? s.font_size : size * .4f;
        if (measure.font_size <= 0) return;
        const auto ink = detail::part_ink(child, detail::control_ink(s, color_from_u8(107,114,128,255)));
        const float width = approximate_segmented_text_width(&measure, initials_);
        out.draw_text(initials_, (size - width) / 2, (size - measure.font_size) / 2,
                      text.font_family, measure.font_size, text.font_weight >= FontWeight::Bold, ink);
    } else if (name == "status" && status_ != Status::None) {
        const auto color = status_ == Status::Online ? color_from_u8(34,197,94,255) :
                           status_ == Status::Away ? color_from_u8(234,179,8,255) :
                           status_ == Status::Busy ? color_from_u8(239,68,68,255) :
                           color_from_u8(156,163,175,255);
        const float ring = detail::part_stroke(child, 2);
        out.draw_circle(size / 2, size / 2, size / 2, Paint::solid(detail::part_fill(child, color)),
                        ring > 0 ? Paint::solid(detail::part_border(child, Color::White)) : Paint::none(), ring);
    }
}

bool AvatarWidget::emit_part_render_commands(const Element& host, const Element& child,
                                             std::string_view name, RenderCommandList& out) {
    draw_layer(host, &child, name, child.width(), out);
    return true;
}

void AvatarWidget::emit_render_commands(const Element& elem, RenderCommandList& out) {
    if (is_semantic_tree_rendering() && part("face")) return;
    const auto side = face_size(elem, part("face"));
    for (const char* name : {"face", "image", "initials", "status"}) {
        const auto* child = part(name);
        const float size = std::string_view(name) == "status" ? status_size(child, side) : side;
        out.save();
        out.translate((elem.width() + side) / 2 - size, (elem.height() + side) / 2 - size);
        draw_layer(elem, child, name, size, out);
        out.restore();
    }
}

} // namespace gUIkits
