#include <infographic/ir/scene_ir.h>
#include "gcanvas/context.hpp"
#include "scene_geometry.h"
#include <gcanvas/paint.hpp>
#include <gcanvas/path.hpp>
#include <gcanvas/svg.hpp>
#include <stdexcept>
#include <algorithm>
#include <cmath>

namespace flex::modules::infographic {

namespace {

gcanvas::color native_color(ColorRGBA c) { return {c.r, c.g, c.b, c.a}; }

gcanvas::Paint native_paint(const PaintSpec& paint) {
    const auto stops = [](const auto& gradient) {
        std::vector<gcanvas::ColorStop> result;
        for (const auto& stop : gradient.stops)
            result.push_back({stop.offset, native_color(stop.color)});
        return result;
    };
    if (auto* c = std::get_if<SolidFill>(&paint))
        return gcanvas::Paint::solid(native_color(c->color));
    if (auto* g = std::get_if<LinearGradientFill>(&paint))
        return gcanvas::Paint::linear_gradient(g->x0, g->y0, g->x1, g->y1, stops(*g));
    if (auto* g = std::get_if<RadialGradientFill>(&paint))
        return gcanvas::Paint::radial_gradient(g->cx, g->cy, 0, g->radius, stops(*g));
    return gcanvas::Paint::none();
}

} // namespace

void render_scene_to_gcanvas(const InfographicSceneIR& scene,
                             gcanvas::Context& ctx,
                             gcanvas::Font& regular_font,
                             gcanvas::Font& bold_font,
                             SceneImageCache& cache)
{
    if (cache.owner && cache.owner != &ctx)
        throw std::invalid_argument("Scene images belong to another canvas");
    cache.owner = &ctx;
    ctx.set_fill_color({scene.background.r, scene.background.g,
                        scene.background.b, scene.background.a});
    ctx.fill_rect(0.0f, 0.0f, scene.width, scene.height);

    for (const SceneNode& node : scene.nodes) {
        if (const auto* r = std::get_if<SceneRect>(&node)) {
            if (r->shadow && r->shadow->color.a > 0.0f) {
                ctx.set_fill_color({r->shadow->color.r, r->shadow->color.g,
                                    r->shadow->color.b, r->shadow->color.a});
                ctx.draw_rounded_rect_shadow(
                    r->x + r->shadow->offset_x, r->y + r->shadow->offset_y,
                    r->width, r->height,
                    r->radii[0], r->radii[1], r->radii[2], r->radii[3],
                    r->shadow->blur_radius);
            }
            if (const auto* solid = std::get_if<SolidFill>(&r->fill)) {
                ctx.set_fill_color({solid->color.r, solid->color.g,
                                    solid->color.b, solid->color.a});
                ctx.fill_rounded_rect(r->x, r->y, r->width, r->height,
                                      r->radii[0], r->radii[1], r->radii[2], r->radii[3]);
            } else if (!std::holds_alternative<std::monostate>(r->fill)) {
                const auto path = gcanvas::Path::from_svg(
                    geometry::rounded_rect_d(r->width, r->height, r->radii));
                ctx.fill_path(path, native_paint(r->fill), gcanvas::Transform::translation(r->x, r->y));
            }
            if (r->stroke && r->stroke->width > 0.0f) {
                ctx.set_stroke_color({r->stroke->color.r, r->stroke->color.g,
                                      r->stroke->color.b, r->stroke->color.a});
                ctx.set_line_width(r->stroke->width);
                ctx.stroke_rounded_rect(r->x, r->y, r->width, r->height,
                                        r->radii[0], r->radii[1], r->radii[2], r->radii[3]);
            }
        } else if (const auto* p = std::get_if<ScenePath>(&node)) {
            if (p->path.cmds.empty()) continue;
            const auto path = gcanvas::Path::from_svg(geometry::serialize_path_d(p->path, p->marker_end));
            if (!std::holds_alternative<std::monostate>(p->fill))
                ctx.fill_path(path, native_paint(p->fill));
            if (p->stroke && p->stroke->width > 0)
                ctx.stroke_path(path, gcanvas::Paint::solid(native_color(p->stroke->color)),
                                p->stroke->width);
        } else if (const auto* sub = std::get_if<EmbeddedSvgFragment>(&node)) {
            const int w = static_cast<int>(std::ceil(sub->width));
            const int h = static_cast<int>(std::ceil(sub->height));
            const auto key = std::to_string(w) + "x" + std::to_string(h) + ":" + sub->raw_svg;
            auto image = cache.images.find(key);
            if (image == cache.images.end()) {
                auto svg = gcanvas::SvgDocument::load_data(sub->raw_svg);
                if (!svg) throw std::runtime_error("Invalid embedded chart SVG");
                const auto pixels = svg->rasterize(w, h);
                if (pixels.empty()) throw std::runtime_error("Cannot rasterize chart SVG");
                auto& texture = ctx.create_image(w, h, 4, pixels.rgba.data(), pixels.rgba.size());
                image = cache.images.emplace(key, &texture).first;
            }
            ctx.draw_image(sub->x, sub->y, sub->width, sub->height, *image->second);
        } else if (const auto* t = std::get_if<SceneText>(&node)) {
            gcanvas::Font& active_font = t->style.bold ? bold_font : regular_font;
            const int px_size = std::max(1, static_cast<int>(std::lround(t->style.font_size)));
            ctx.set_font(active_font);
            ctx.set_font_size(px_size);
            ctx.set_fill_color({t->color.r, t->color.g, t->color.b, t->color.a});

            for (std::size_t idx = 0; idx < t->block.lines.size(); ++idx) {
                const std::string& line = t->block.lines[idx];
                if (line.empty()) continue;
                float draw_x = t->x;
                if (t->align != SceneTextAlign::Left) {
                    const float lw = ctx.measure_text(line, active_font, px_size).get_x();
                    draw_x = (t->align == SceneTextAlign::Center) ? (t->x - lw * 0.5f) : (t->x - lw);
                }
                const float draw_y = t->y + static_cast<float>(idx) * t->block.line_height + t->style.font_size;
                ctx.draw_text(draw_x, draw_y, line);
            }
        }
    }
}

} // namespace flex::modules::infographic
