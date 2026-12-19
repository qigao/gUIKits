#include <infographic/renderer/plot_scene_emitter.h>
#include "scene_geometry.h"
#include <charts/ui/scene_types.h>
#include <infographic/ir/scene_ir.h>

#include <cstddef>
#include <string>

namespace flex::modules::infographic {

namespace {

inline flex::Color to_plot_color(const ColorRGBA& c) noexcept {
    return flex::Color{c.r, c.g, c.b, c.a};
}

void apply_fill(flex::Shape* shape, const PaintSpec& spec) {
    if (const auto* solid = std::get_if<SolidFill>(&spec)) {
        shape->set_fill(to_plot_color(solid->color));
        return;
    }
    if (const auto* lg = std::get_if<LinearGradientFill>(&spec)) {
        flex::LinearGradient grad{lg->x0, lg->y0, lg->x1, lg->y1};
        for (const GradientStop& stop : lg->stops) {
            grad.add_stop(stop.offset, to_plot_color(stop.color));
        }
        shape->set_fill(grad);
        return;
    }
    if (const auto* rg = std::get_if<RadialGradientFill>(&spec)) {
        flex::RadialGradient grad{rg->cx, rg->cy, rg->radius};
        for (const GradientStop& stop : rg->stops) {
            grad.add_stop(stop.offset, to_plot_color(stop.color));
        }
        shape->set_fill(grad);
        return;
    }
}

void apply_stroke(flex::Shape* shape, const std::optional<StrokeSpec>& stroke) {
    if (!stroke || stroke->width <= 0.0f) return;
    shape->set_stroke(to_plot_color(stroke->color), stroke->width);
}

struct PlotSceneEmitter {
    flex::ArenaAllocator& arena;

    explicit PlotSceneEmitter(flex::PlotScene& instance)
        : arena(*instance.object_allocator()) {}

    flex::Group* create_abs_group(float x, float y, float w, float h) {
        auto* g = flex::Group::create(arena);
        g->set_layout_size(w, h);
        g->set_position(x, y);
        return g;
    }

    flex::Shape* create_rect_shape(const SceneRect& r) {
        auto* sh = arena.create<flex::Shape>();
        const float r0 = r.radii[0];
        const bool uniform = r.radii[1] == r0 && r.radii[2] == r0 && r.radii[3] == r0;
        if (uniform) {
            sh->set_rect(r.width, r.height, r0);
        } else {
            sh->set_path(geometry::rounded_rect_d(r.width, r.height, r.radii),
                         r.width, r.height, 0.0f, 0.0f);
        }
        sh->set_position(r.x, r.y);
        if (!std::holds_alternative<std::monostate>(r.fill)) {
            apply_fill(sh, r.fill);
        }
        apply_stroke(sh, r.stroke);
        if (r.shadow && r.shadow->color.a > 0.0f) {
            sh->set_shadow(flex::Shadow{
                r.shadow->offset_x,
                r.shadow->offset_y,
                r.shadow->blur_radius,
                to_plot_color(r.shadow->color)
            });
        }
        return sh;
    }

    flex::Shape* create_path_shape(const ScenePath& p) {
        auto* sh = arena.create<flex::Shape>();
        sh->set_path(geometry::serialize_path_d(p.path, p.marker_end));
        if (!std::holds_alternative<std::monostate>(p.fill)) {
            apply_fill(sh, p.fill);
        }
        apply_stroke(sh, p.stroke);
        return sh;
    }

    flex::Text* create_line_text(const std::string& content, float x, float y,
                                 const TextStyle& st, const ColorRGBA& col,
                                 SceneTextAlign align)
    {
        auto* txt = arena.create<flex::Text>();
        txt->set_content(content);
        txt->set_font_size(st.font_size);
        txt->set_font_weight(st.bold ? flex::FontWeight::Bold : flex::FontWeight::Normal);
        txt->set_color(to_plot_color(col));

        flex::TextAlign text_align = flex::TextAlign::Left;
        if (align == SceneTextAlign::Center)     text_align = flex::TextAlign::Center;
        else if (align == SceneTextAlign::Right) text_align = flex::TextAlign::Right;
        txt->set_text_align(text_align);

        // Text nodes anchor on their bounding box; Top keeps the supplied y as the top edge,
        // and TextAlign handles the horizontal alignment inside the measured text box.
        txt->set_position(x, y);
        txt->set_anchor(flex::Anchor::Top);
        return txt;
    }

    flex::Svg* create_embedded_svg(const EmbeddedSvgFragment& sub) {
        auto* svg_node = arena.create<flex::Svg>();
        svg_node->set_data(sub.raw_svg);
        svg_node->set_width(sub.width);
        svg_node->set_height(sub.height);
        svg_node->set_position(sub.x, sub.y);
        return svg_node;
    }
};

} // namespace

flex::Group* emit_scene_to_plot_scene(const InfographicSceneIR& ir,
                                      flex::PlotScene& instance)
{
    PlotSceneEmitter emitter(instance);

    flex::Group* root = emitter.create_abs_group(0.0f, 0.0f, ir.width, ir.height);
    SceneRect bg_rect{};
    bg_rect.width  = ir.width;
    bg_rect.height = ir.height;
    bg_rect.fill   = SolidFill{ir.background};
    if (ir.background.a > 0) root->add_child(emitter.create_rect_shape(bg_rect));

    for (const SceneNode& node : ir.nodes) {
        if (const auto* r = std::get_if<SceneRect>(&node)) {
            root->add_child(emitter.create_rect_shape(*r));
        } else if (const auto* p = std::get_if<ScenePath>(&node)) {
            root->add_child(emitter.create_path_shape(*p));
        } else if (const auto* t = std::get_if<SceneText>(&node)) {
            for (std::size_t i = 0; i < t->block.lines.size(); ++i) {
                const std::string& line = t->block.lines[i];
                if (line.empty()) continue;
                const float line_y = t->y + static_cast<float>(i) * t->block.line_height;
                root->add_child(emitter.create_line_text(
                    line, t->x, line_y, t->style, t->color, t->align));
            }
        } else if (const auto* sub = std::get_if<EmbeddedSvgFragment>(&node)) {
            root->add_child(emitter.create_embedded_svg(*sub));
        }
    }

    for (const HitRegion& hr : ir.hit_regions) {
        if (hr.width <= 0.0f || hr.height <= 0.0f) continue;
        flex::Group* hit_box = emitter.create_abs_group(hr.x, hr.y, hr.width, hr.height);

        SceneRect focus_ring{};
        focus_ring.width  = hr.width;
        focus_ring.height = hr.height;
        focus_ring.radii  = {8.0f, 8.0f, 8.0f, 8.0f};
        focus_ring.fill = SolidFill{{0, 0, 0, 0}};
        focus_ring.stroke = StrokeSpec{ColorRGBA{0.23f, 0.51f, 0.96f, 0.0f}, 2.0f};
        flex::Shape* ring_shape = emitter.create_rect_shape(focus_ring);
        hit_box->add_child(ring_shape);

        hit_box->on_hover_enter([ring_shape](flex::PointerEvent&) {
            ring_shape->set_stroke(flex::Color(0.23f, 0.51f, 0.96f, 0.85f), 2.0f);
        });
        hit_box->on_hover_leave([ring_shape](flex::PointerEvent&) {
            ring_shape->set_stroke(flex::Color(0.23f, 0.51f, 0.96f, 0.0f), 2.0f);
        });
        root->add_child(hit_box);
    }

    return root;
}

} // namespace flex::modules::infographic
