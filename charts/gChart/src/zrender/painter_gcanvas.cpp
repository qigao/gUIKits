#include "gChart/zrender/painter_gcanvas.h"
#include "gChart/zrender/shapes.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace gChart::zr {

namespace {

::gcanvas::color toGCanvasColor(const Color& c, float alpha) {
    return ::gcanvas::color(
        std::clamp(c.r, 0.0f, 1.0f),
        std::clamp(c.g, 0.0f, 1.0f),
        std::clamp(c.b, 0.0f, 1.0f),
        std::clamp(c.a * alpha, 0.0f, 1.0f));
}

::gcanvas::Transform toGCanvasTransform(const Matrix2D& m) {
    return ::gcanvas::Transform{m.a, m.b, m.c, m.d, m.e, m.f};
}

::gcanvas::Paint toGCanvasPaint(const Paint& paint, float alpha, const BoundingRect& bounds) {
    if (paint.type == Paint::Type::None) return ::gcanvas::Paint::none();
    if (paint.type == Paint::Type::Solid) {
        return ::gcanvas::Paint::solid(toGCanvasColor(paint.color, alpha));
    }
    const float bx = bounds.x;
    const float by = bounds.y;
    const float bw = bounds.width > 1e-3f ? bounds.width : 100.0f;
    const float bh = bounds.height > 1e-3f ? bounds.height : 100.0f;
    if (paint.type == Paint::Type::Linear) {
        std::vector<::gcanvas::ColorStop> stops;
        stops.reserve(paint.linear.stops.size());
        for (const auto& s : paint.linear.stops) {
            stops.push_back({s.offset, toGCanvasColor(s.color, alpha)});
        }
        return ::gcanvas::Paint::linear_gradient(
            bx + paint.linear.x1 * bw, by + paint.linear.y1 * bh,
            bx + paint.linear.x2 * bw, by + paint.linear.y2 * bh,
            std::move(stops));
    }
    if (paint.type == Paint::Type::Radial) {
        std::vector<::gcanvas::ColorStop> stops;
        stops.reserve(paint.radial.stops.size());
        for (const auto& s : paint.radial.stops) {
            stops.push_back({s.offset, toGCanvasColor(s.color, alpha)});
        }
        const float maxDim = (std::max)(bw, bh);
        return ::gcanvas::Paint::radial_gradient(
            bx + paint.radial.cx * bw, by + paint.radial.cy * bh,
            0.0f, (std::max)(1.0f, paint.radial.radius * maxDim),
            std::move(stops));
    }
    return ::gcanvas::Paint::none();
}

void drawDashedSegment(::gcanvas::Context& ctx,
                       float x1, float y1, float x2, float y2,
                       const ::gcanvas::Paint& stroke, float lineWidth,
                       const std::vector<float>& dash,
                       const ::gcanvas::Transform& tf) {
    ::gcanvas::Path path;
    if (dash.empty()) {
        path.move_to(x1, y1).line_to(x2, y2);
        ctx.stroke_path(path, stroke, lineWidth, tf);
        return;
    }
    const float dx = x2 - x1;
    const float dy = y2 - y1;
    const float total = std::hypot(dx, dy);
    if (total <= 1e-4f) return;
    const float ux = dx / total;
    const float uy = dy / total;
    float pos = 0.0f;
    std::size_t idx = 0;
    bool draw = true;
    while (pos < total) {
        const float seg = (std::max)(1.0f, dash[idx % dash.size()]);
        const float next = (std::min)(total, pos + seg);
        if (draw) {
            path.move_to(x1 + ux * pos, y1 + uy * pos)
                .line_to(x1 + ux * next, y1 + uy * next);
        }
        pos = next;
        draw = !draw;
        ++idx;
    }
    if (!path.empty()) {
        ctx.stroke_path(path, stroke, lineWidth, tf);
    }
}

} // namespace

void paintToGCanvas(const Storage& storage,
                    ::gcanvas::Context& context,
                    float width,
                    float height,
                    std::optional<Color> backgroundColor,
                    GCanvasRasterCache* rasterCache) {
    if (rasterCache && rasterCache->context != &context) {
        rasterCache->context = &context;
        rasterCache->slots.clear();
    }
    std::size_t rasterSlotIndex = 0;
    if (backgroundColor && backgroundColor->a > 0.0f) {
        context.set_fill_color(toGCanvasColor(*backgroundColor, 1.0f));
        context.fill_rect(0.0f, 0.0f, width, height);
    }

    const auto& list = storage.getDisplayList();
    bool hasRasterZBuffer = false;
    for (const Displayable* item : list) {
        if (item && !item->invisible && !item->ignore && item->type() == ElementType::RasterSurface) {
            hasRasterZBuffer = true;
            break;
        }
    }
    for (const Displayable* item : list) {
        if (!item || item->invisible || item->ignore) continue;
        if (hasRasterZBuffer && item->zbufBacked) continue;

        const Style style = item->resolvedStyle();
        const float worldAlpha = std::clamp(item->getWorldOpacity() * style.opacity, 0.0f, 1.0f);
        if (worldAlpha <= 0.001f) continue;

        const Matrix2D world = item->getWorldTransform();
        const ::gcanvas::Transform tf = toGCanvasTransform(world);
        const auto clip = item->getWorldClipRect();
        if (clip) {
            context.set_rect_mask(clip->x, clip->y, clip->width, clip->height);
        }

        const bool hasFill = style.hasFill();
        const bool hasStroke = style.hasStroke();
        const BoundingRect localBounds = item->getBoundingRect();
        const ::gcanvas::Paint fillPaint = hasFill ? toGCanvasPaint(style.fill, worldAlpha, localBounds) : ::gcanvas::Paint::none();
        const ::gcanvas::Paint strokePaint = hasStroke ? toGCanvasPaint(style.stroke, worldAlpha, localBounds) : ::gcanvas::Paint::none();

        switch (item->type()) {
            case ElementType::Rect: {
                const auto& r = static_cast<const Rect&>(*item);
                const float x0 = r.width >= 0.0f ? r.rx : r.rx + r.width;
                const float y0 = r.height >= 0.0f ? r.ry : r.ry + r.height;
                const float w = std::abs(r.width);
                const float h = std::abs(r.height);
                if (w > 0.0f && h > 0.0f) {
                    if (style.shadowBlur > 0.1f && style.shadowColor.a > 0.001f) {
                        context.set_fill_color(toGCanvasColor(style.shadowColor, worldAlpha * 0.6f));
                        context.fill_rect(x0 + world.e + style.shadowOffsetX,
                                          y0 + world.f + style.shadowOffsetY, w, h);
                    }
                    const bool directSolid = world.isTranslationOnly() &&
                        (!hasFill || style.fill.type == Paint::Type::Solid) &&
                        (!hasStroke || style.stroke.type == Paint::Type::Solid);
                    if (directSolid) {
                        const float dx = x0 + world.e;
                        const float dy = y0 + world.f;
                        if (hasFill) {
                            context.set_fill_color(toGCanvasColor(style.fill.color, worldAlpha));
                            if (r.r[0] > 0.0f || r.r[1] > 0.0f || r.r[2] > 0.0f || r.r[3] > 0.0f) {
                                context.fill_rounded_rect(dx, dy, w, h, r.r[0], r.r[1], r.r[2], r.r[3]);
                            } else {
                                context.fill_rect(dx, dy, w, h);
                            }
                        }
                        if (hasStroke) {
                            context.set_stroke_color(toGCanvasColor(style.stroke.color, worldAlpha));
                            context.set_line_width(style.lineWidth);
                            if (r.r[0] > 0.0f || r.r[1] > 0.0f || r.r[2] > 0.0f || r.r[3] > 0.0f) {
                                context.stroke_rounded_rect(dx, dy, w, h, r.r[0], r.r[1], r.r[2], r.r[3]);
                            } else {
                                context.stroke_rect(dx, dy, w, h);
                            }
                        }
                    } else {
                        const auto path = ::gcanvas::Path::from_svg(r.buildSvgPath());
                        if (!path.empty()) {
                            if (hasFill) context.fill_path(path, fillPaint, tf);
                            if (hasStroke) context.stroke_path(path, strokePaint, style.lineWidth, tf);
                        }
                    }
                }
                break;
            }
            case ElementType::Circle: {
                const auto& c = static_cast<const Circle&>(*item);
                if (c.r > 0.0f) {
                    const bool directSolid = world.isTranslationOnly() &&
                        (!hasFill || style.fill.type == Paint::Type::Solid) &&
                        (!hasStroke || style.stroke.type == Paint::Type::Solid);
                    if (directSolid) {
                        if (hasFill) {
                            context.set_fill_color(toGCanvasColor(style.fill.color, worldAlpha));
                            context.fill_circle(c.cx + world.e, c.cy + world.f, c.r);
                        }
                        if (hasStroke) {
                            context.set_stroke_color(toGCanvasColor(style.stroke.color, worldAlpha));
                            context.set_line_width(style.lineWidth);
                            context.stroke_circle(c.cx + world.e, c.cy + world.f, c.r);
                        }
                    } else {
                        ::gcanvas::Path path;
                        path.ellipse(c.cx, c.cy, c.r, c.r);
                        if (hasFill) context.fill_path(path, fillPaint, tf);
                        if (hasStroke) context.stroke_path(path, strokePaint, style.lineWidth, tf);
                    }
                }
                break;
            }
            case ElementType::Ellipse: {
                const auto& e = static_cast<const Ellipse&>(*item);
                if (e.rx > 0.0f && e.ry > 0.0f) {
                    const bool directSolid = world.isTranslationOnly() &&
                        (!hasFill || style.fill.type == Paint::Type::Solid) &&
                        (!hasStroke || style.stroke.type == Paint::Type::Solid);
                    if (directSolid) {
                        if (hasFill) {
                            context.set_fill_color(toGCanvasColor(style.fill.color, worldAlpha));
                            context.fill_ellipse(e.cx + world.e, e.cy + world.f, e.rx, e.ry);
                        }
                        if (hasStroke) {
                            context.set_stroke_color(toGCanvasColor(style.stroke.color, worldAlpha));
                            context.set_line_width(style.lineWidth);
                            context.stroke_ellipse(e.cx + world.e, e.cy + world.f, e.rx, e.ry);
                        }
                    } else {
                        ::gcanvas::Path path;
                        path.ellipse(e.cx, e.cy, e.rx, e.ry);
                        if (hasFill) context.fill_path(path, fillPaint, tf);
                        if (hasStroke) context.stroke_path(path, strokePaint, style.lineWidth, tf);
                    }
                }
                break;
            }
            case ElementType::Line: {
                const auto& l = static_cast<const Line&>(*item);
                if (hasStroke) {
                    drawDashedSegment(context, l.x1, l.y1, l.x2, l.y2,
                                      strokePaint, style.lineWidth, style.lineDash, tf);
                }
                break;
            }
            case ElementType::Polyline: {
                const auto& pl = static_cast<const Polyline&>(*item);
                if (hasFill) {
                    const std::string d = pl.buildSvgPath();
                    if (!d.empty()) {
                        const auto path = ::gcanvas::Path::from_svg(d);
                        if (!path.empty()) context.fill_path(path, fillPaint, tf);
                    }
                }
                if (hasStroke) {
                    if (!style.lineDash.empty() && pl.points.size() >= 2) {
                        ::gcanvas::Path dashed;
                        std::size_t dashIdx = 0;
                        float dashRem = (std::max)(1.0f, style.lineDash[0]);
                        bool drawOn = true;
                        for (std::size_t i = 0; i + 1 < pl.points.size(); ++i) {
                            const Vec2 a = pl.points[i];
                            const Vec2 b = pl.points[i + 1];
                            const float dx = b.x - a.x;
                            const float dy = b.y - a.y;
                            const float segLen = std::hypot(dx, dy);
                            if (segLen <= 1e-4f) continue;
                            const float ux = dx / segLen;
                            const float uy = dy / segLen;
                            float pos = 0.0f;
                            while (pos < segLen - 1e-4f) {
                                const float step = (std::min)(dashRem, segLen - pos);
                                if (drawOn) {
                                    dashed.move_to(a.x + ux * pos, a.y + uy * pos)
                                          .line_to(a.x + ux * (pos + step), a.y + uy * (pos + step));
                                }
                                pos += step;
                                dashRem -= step;
                                if (dashRem <= 1e-4f) {
                                    drawOn = !drawOn;
                                    dashIdx = (dashIdx + 1) % style.lineDash.size();
                                    dashRem = (std::max)(1.0f, style.lineDash[dashIdx]);
                                }
                            }
                        }
                        if (!dashed.empty()) context.stroke_path(dashed, strokePaint, style.lineWidth, tf);
                    } else {
                        const std::string d = pl.buildSvgPath();
                        if (!d.empty()) {
                            const auto path = ::gcanvas::Path::from_svg(d);
                            if (!path.empty()) context.stroke_path(path, strokePaint, style.lineWidth, tf);
                        }
                    }
                }
                break;
            }
            case ElementType::Sector:
            case ElementType::Ring:
            case ElementType::Arc:
            case ElementType::Polygon:
            case ElementType::BezierCurve:
            case ElementType::Path: {
                std::string d;
                if (item->type() == ElementType::Sector) d = static_cast<const Sector&>(*item).buildSvgPath();
                else if (item->type() == ElementType::Ring) d = static_cast<const Ring&>(*item).buildSvgPath();
                else if (item->type() == ElementType::Arc) d = static_cast<const Arc&>(*item).buildSvgPath();
                else if (item->type() == ElementType::Polygon) d = static_cast<const Polygon&>(*item).buildSvgPath();
                else if (item->type() == ElementType::BezierCurve) d = static_cast<const BezierCurve&>(*item).buildSvgPath();
                else d = static_cast<const Path&>(*item).d;

                if (!d.empty()) {
                    const auto path = ::gcanvas::Path::from_svg(d);
                    if (!path.empty()) {
                        if (hasFill) context.fill_path(path, fillPaint, tf);
                        if (hasStroke) context.stroke_path(path, strokePaint, style.lineWidth, tf);
                    }
                }
                break;
            }
            case ElementType::Text: {
                const auto& t = static_cast<const Text&>(*item);
                if (!t.text.empty()) {
                    const Vec2 tl = t.resolvedTopLeft();
                    Color col = style.hasTextFill ? style.textFill
                                                  : (style.fill.type == Paint::Type::Solid ? style.fill.color : style.textFill);
                    context.set_fill_color(toGCanvasColor(col, worldAlpha));
                    context.set_font_size((std::max)(1, static_cast<int>(std::lround(style.fontSize))));
                    context.draw_text(tl.x, tl.y + style.fontSize, t.text, tf);
                }
                break;
            }
            case ElementType::Image: {
                const auto& im = static_cast<const Image&>(*item);
                if (hasStroke && im.width > 0.0f && im.height > 0.0f) {
                    context.set_stroke_color(toGCanvasColor(style.stroke.color, worldAlpha));
                    context.set_line_width(style.lineWidth);
                    context.stroke_rect(im.ix + world.e, im.iy + world.f, im.width, im.height);
                }
                break;
            }
            case ElementType::RasterSurface: {
                const auto& rs = static_cast<const RasterSurface&>(*item);
                if (rs.pixelWidth > 0 && rs.pixelHeight > 0 &&
                    rs.rgba.size() == static_cast<std::size_t>(rs.pixelWidth) *
                                      static_cast<std::size_t>(rs.pixelHeight) * 4U) {
                    ::gcanvas::Image* cached = nullptr;
                    if (rasterCache) {
                        if (rasterSlotIndex < rasterCache->slots.size()) {
                            ::gcanvas::Image* candidate = rasterCache->slots[rasterSlotIndex];
                            if (candidate && candidate->get_width() == rs.pixelWidth &&
                                candidate->get_height() == rs.pixelHeight &&
                                candidate->get_channels() == 4) {
                                candidate->update_data(rs.rgba.data(), rs.rgba.size());
                                cached = candidate;
                            }
                        }
                    }
                    if (!cached) {
                        ::gcanvas::ImageConfig cfg;
                        cfg.mipmaps = false;
                        cfg.imagefiltering = ::gcanvas::LINEAR;
                        cached = &context.create_image(rs.pixelWidth, rs.pixelHeight, 4,
                                                       rs.rgba.data(), rs.rgba.size(), cfg);
                        if (rasterCache) {
                            if (rasterSlotIndex >= rasterCache->slots.size()) {
                                rasterCache->slots.resize(rasterSlotIndex + 1, nullptr);
                            }
                            rasterCache->slots[rasterSlotIndex] = cached;
                        }
                    }
                    ++rasterSlotIndex;
                    context.draw_image(rs.rx + world.e, rs.ry + world.f, rs.width, rs.height, *cached);
                }
                break;
            }
            case ElementType::Group:
                break;
        }

        if (clip) {
            context.remove_rect_mask();
        }
    }
}

} // namespace gChart::zr
