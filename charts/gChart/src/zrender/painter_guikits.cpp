#include "gChart/zrender/painter_guikits.h"
#include "gChart/zrender/shapes.h"

#include <graphics/svg_path_format.h>

#include <algorithm>
#include <cmath>

namespace gChart::zr {

namespace {

Paint applyOpacity(const Paint& paint, float opacity) {
    if (opacity >= 0.999f || paint.type == Paint::Type::None) return paint;
    Paint out = paint;
    if (out.type == Paint::Type::Solid) {
        out.color.a *= opacity;
    } else if (out.type == Paint::Type::Linear) {
        for (auto& s : out.linear.stops) s.color.a *= opacity;
    } else if (out.type == Paint::Type::Radial) {
        for (auto& s : out.radial.stops) s.color.a *= opacity;
    }
    return out;
}

void emitDashedLine(gUIkits::RenderCommandList& commands,
                    float x1, float y1, float x2, float y2,
                    const Paint& stroke, float lineWidth,
                    const std::vector<float>& dash) {
    if (dash.empty()) {
        commands.draw_line(x1, y1, x2, y2, stroke, lineWidth);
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
            commands.draw_line(x1 + ux * pos, y1 + uy * pos,
                               x1 + ux * next, y1 + uy * next,
                               stroke, lineWidth);
        }
        pos = next;
        draw = !draw;
        ++idx;
    }
}

} // namespace

void paintToGuiKits(const Storage& storage,
                    gUIkits::RenderCommandList& commands,
                    float width,
                    float height,
                    std::optional<Color> backgroundColor) {
    if (backgroundColor && backgroundColor->a > 0.0f) {
        commands.draw_rect(0.0f, 0.0f, width, height, 0.0f,
                           Paint::solid(*backgroundColor), Paint::none(), 0.0f);
    }

    const auto& list = storage.getDisplayList();
    for (const Displayable* item : list) {
        if (!item || item->invisible || item->ignore) continue;

        const Style style = item->resolvedStyle();
        const float worldAlpha = std::clamp(item->getWorldOpacity() * style.opacity, 0.0f, 1.0f);
        if (worldAlpha <= 0.001f) continue;

        const Matrix2D world = item->getWorldTransform();
        const auto clip = item->getWorldClipRect();
        const bool needState = !world.isIdentity() || clip.has_value();

        if (needState) {
            commands.save();
            if (clip) {
                commands.clip_rect(clip->x, clip->y, clip->width, clip->height);
            }
            if (!world.isIdentity()) {
                if (world.isTranslationOnly()) {
                    commands.translate(world.e, world.f);
                } else {
                    commands.set_transform(world.toStunTransform());
                }
            }
        }

        const Paint fill = style.hasFill() ? applyOpacity(style.fill, worldAlpha) : Paint::none();
        const Paint stroke = style.hasStroke() ? applyOpacity(style.stroke, worldAlpha) : Paint::none();

        switch (item->type()) {
            case ElementType::Rect: {
                const auto& r = static_cast<const Rect&>(*item);
                if (r.hasPerCornerRadius()) {
                    const std::string d = r.buildSvgPath();
                    if (!d.empty()) {
                        if (fill.type != Paint::Type::None) commands.fill_path(d, fill);
                        if (stroke.type != Paint::Type::None) commands.stroke_path(d, stroke, style.lineWidth);
                    }
                } else {
                    const float x0 = r.width >= 0.0f ? r.rx : r.rx + r.width;
                    const float y0 = r.height >= 0.0f ? r.ry : r.ry + r.height;
                    const float w = std::abs(r.width);
                    const float h = std::abs(r.height);
                    if (w > 0.0f && h > 0.0f) {
                        if (style.shadowBlur > 0.1f && style.shadowColor.a > 0.001f) {
                            Color sc = style.shadowColor;
                            sc.a *= worldAlpha * 0.6f;
                            commands.draw_rect(x0 + style.shadowOffsetX, y0 + style.shadowOffsetY,
                                               w, h, r.r[0], Paint::solid(sc), Paint::none(), 0.0f);
                        }
                        commands.draw_rect(x0, y0, w, h, r.r[0], fill, stroke, style.lineWidth);
                    }
                }
                break;
            }
            case ElementType::Circle: {
                const auto& c = static_cast<const Circle&>(*item);
                if (c.r > 0.0f) {
                    commands.draw_circle(c.cx, c.cy, c.r, fill, stroke, style.lineWidth);
                }
                break;
            }
            case ElementType::Ellipse: {
                const auto& e = static_cast<const Ellipse&>(*item);
                if (e.rx > 0.0f && e.ry > 0.0f) {
                    commands.draw_ellipse(e.cx, e.cy, e.rx, e.ry, fill, stroke, style.lineWidth);
                }
                break;
            }
            case ElementType::Sector: {
                const auto& s = static_cast<const Sector&>(*item);
                const std::string d = s.buildSvgPath();
                if (!d.empty()) {
                    if (fill.type != Paint::Type::None) commands.fill_path(d, fill);
                    if (stroke.type != Paint::Type::None) commands.stroke_path(d, stroke, style.lineWidth);
                }
                break;
            }
            case ElementType::Ring: {
                const auto& r = static_cast<const Ring&>(*item);
                const std::string d = r.buildSvgPath();
                if (!d.empty()) {
                    if (fill.type != Paint::Type::None) commands.fill_path(d, fill);
                    if (stroke.type != Paint::Type::None) commands.stroke_path(d, stroke, style.lineWidth);
                }
                break;
            }
            case ElementType::Arc: {
                const auto& a = static_cast<const Arc&>(*item);
                const std::string d = a.buildSvgPath();
                if (!d.empty() && stroke.type != Paint::Type::None) {
                    commands.stroke_path(d, stroke, style.lineWidth);
                }
                break;
            }
            case ElementType::Line: {
                const auto& l = static_cast<const Line&>(*item);
                if (stroke.type != Paint::Type::None) {
                    emitDashedLine(commands, l.x1, l.y1, l.x2, l.y2, stroke, style.lineWidth, style.lineDash);
                }
                break;
            }
            case ElementType::Polyline: {
                const auto& pl = static_cast<const Polyline&>(*item);
                if (fill.type != Paint::Type::None) {
                    const std::string d = pl.buildSvgPath();
                    if (!d.empty()) commands.fill_path(d, fill);
                }
                if (stroke.type != Paint::Type::None) {
                    if (!style.lineDash.empty() && pl.points.size() >= 2) {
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
                                    commands.draw_line(a.x + ux * pos, a.y + uy * pos,
                                                       a.x + ux * (pos + step), a.y + uy * (pos + step),
                                                       stroke, style.lineWidth);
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
                    } else {
                        const std::string d = pl.buildSvgPath();
                        if (!d.empty()) commands.stroke_path(d, stroke, style.lineWidth);
                    }
                }
                break;
            }
            case ElementType::Polygon: {
                const auto& pg = static_cast<const Polygon&>(*item);
                const std::string d = pg.buildSvgPath();
                if (!d.empty()) {
                    if (fill.type != Paint::Type::None) commands.fill_path(d, fill);
                    if (stroke.type != Paint::Type::None) commands.stroke_path(d, stroke, style.lineWidth);
                }
                break;
            }
            case ElementType::BezierCurve: {
                const auto& b = static_cast<const BezierCurve&>(*item);
                const std::string d = b.buildSvgPath();
                if (!d.empty() && stroke.type != Paint::Type::None) {
                    commands.stroke_path(d, stroke, style.lineWidth);
                }
                break;
            }
            case ElementType::Path: {
                const auto& p = static_cast<const Path&>(*item);
                if (!p.d.empty()) {
                    if (fill.type != Paint::Type::None) commands.fill_path(p.d, fill);
                    if (stroke.type != Paint::Type::None) commands.stroke_path(p.d, stroke, style.lineWidth);
                }
                break;
            }
            case ElementType::Text: {
                const auto& t = static_cast<const Text&>(*item);
                if (!t.text.empty()) {
                    const Vec2 tl = t.resolvedTopLeft();
                    Color col = style.hasTextFill ? style.textFill
                                                  : (style.fill.type == Paint::Type::Solid ? style.fill.color : style.textFill);
                    col.a *= worldAlpha;
                    commands.draw_text(t.text, tl.x, tl.y, style.fontFamily,
                                       style.fontSize, style.fontBold, col);
                }
                break;
            }
            case ElementType::Image: {
                const auto& im = static_cast<const Image&>(*item);
                if (!im.src.empty() && im.width > 0.0f && im.height > 0.0f) {
                    commands.draw_image(im.src, im.ix, im.iy, im.width, im.height);
                    if (stroke.type != Paint::Type::None) {
                        commands.draw_rect(im.ix, im.iy, im.width, im.height, 0.0f,
                                           Paint::none(), stroke, style.lineWidth);
                    }
                }
                break;
            }
            case ElementType::RasterSurface:
            case ElementType::Group:
                break;
        }

        if (needState) {
            commands.restore();
        }
    }
}

} // namespace gChart::zr
