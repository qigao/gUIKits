#include "gChart/zrender/painter_svg.h"
#include "gChart/zrender/shapes.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <locale>
#include <sstream>

namespace gChart::zr {

namespace {

std::string escapeXml(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (char ch : in) {
        switch (ch) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&apos;"; break;
            default: out.push_back(ch); break;
        }
    }
    return out;
}

std::string svgColor(const Color& c) {
    auto byte = [](float v) {
        return static_cast<unsigned>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
    };
    char buf[64];
    if (c.a >= 0.999f) {
        std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", byte(c.r), byte(c.g), byte(c.b));
    } else {
        std::snprintf(buf, sizeof(buf), "rgba(%u,%u,%u,%.3f)",
                      byte(c.r), byte(c.g), byte(c.b), static_cast<double>(std::clamp(c.a, 0.0f, 1.0f)));
    }
    return buf;
}

std::string paintAttr(const Paint& p, float alpha, std::ostringstream& defs, int& gradId) {
    if (p.type == Paint::Type::None) return "none";
    if (p.type == Paint::Type::Solid) {
        Color c = p.color;
        c.a *= alpha;
        return svgColor(c);
    }
    if (p.type == Paint::Type::Linear && !p.linear.stops.empty()) {
        const std::string id = "ec-lg-" + std::to_string(gradId++);
        defs << "    <linearGradient id=\"" << id << "\" x1=\"" << (p.linear.x1 * 100.0f)
             << "%\" y1=\"" << (p.linear.y1 * 100.0f) << "%\" x2=\"" << (p.linear.x2 * 100.0f)
             << "%\" y2=\"" << (p.linear.y2 * 100.0f) << "%\">\n";
        for (const auto& s : p.linear.stops) {
            Color c = s.color;
            const float stopAlpha = std::clamp(c.a * alpha, 0.0f, 1.0f);
            c.a = 1.0f;
            defs << "      <stop offset=\"" << (s.offset * 100.0f) << "%\" stop-color=\""
                 << svgColor(c) << "\" stop-opacity=\"" << stopAlpha << "\"/>\n";
        }
        defs << "    </linearGradient>\n";
        return "url(#" + id + ")";
    }
    if (p.type == Paint::Type::Radial && !p.radial.stops.empty()) {
        const std::string id = "ec-rg-" + std::to_string(gradId++);
        defs << "    <radialGradient id=\"" << id << "\" cx=\"" << (p.radial.cx * 100.0f)
             << "%\" cy=\"" << (p.radial.cy * 100.0f) << "%\" r=\"" << (p.radial.radius * 100.0f) << "%\">\n";
        for (const auto& s : p.radial.stops) {
            Color c = s.color;
            const float stopAlpha = std::clamp(c.a * alpha, 0.0f, 1.0f);
            c.a = 1.0f;
            defs << "      <stop offset=\"" << (s.offset * 100.0f) << "%\" stop-color=\""
                 << svgColor(c) << "\" stop-opacity=\"" << stopAlpha << "\"/>\n";
        }
        defs << "    </radialGradient>\n";
        return "url(#" + id + ")";
    }
    return "none";
}

} // namespace

std::string paintToSvg(const Storage& storage,
                       float width,
                       float height,
                       std::optional<Color> backgroundColor) {
    std::ostringstream defs;
    defs.imbue(std::locale::classic());
    std::ostringstream body;
    body.imbue(std::locale::classic());
    int gradId = 0;

    if (backgroundColor && backgroundColor->a > 0.0f) {
        body << "  <rect x=\"0\" y=\"0\" width=\"" << width << "\" height=\"" << height
             << "\" fill=\"" << svgColor(*backgroundColor) << "\"/>\n";
    }

    const auto& list = storage.getDisplayList();
    for (const Displayable* item : list) {
        if (!item || item->invisible || item->ignore) continue;
        const Style style = item->resolvedStyle();
        const float alpha = std::clamp(item->getWorldOpacity() * style.opacity, 0.0f, 1.0f);
        if (alpha <= 0.001f) continue;

        const Matrix2D m = item->getWorldTransform();
        std::string tf;
        if (!m.isIdentity()) {
            std::ostringstream ts;
            ts.imbue(std::locale::classic());
            ts << " transform=\"matrix(" << m.a << " " << m.b << " " << m.c
               << " " << m.d << " " << m.e << " " << m.f << ")\"";
            tf = ts.str();
        }

        const std::string fillStr = style.hasFill() ? paintAttr(style.fill, alpha, defs, gradId) : "none";
        const std::string strokeStr = style.hasStroke() ? paintAttr(style.stroke, alpha, defs, gradId) : "none";

        std::string strokeAttrs = " fill=\"" + fillStr + "\"";
        if (style.shadowBlur > 0.1f && style.shadowColor.a > 0.001f) {
            const std::string shId = "ec-sh-" + std::to_string(gradId++);
            Color sc = style.shadowColor;
            const float scAlpha = std::clamp(sc.a * alpha, 0.0f, 1.0f);
            sc.a = 1.0f;
            defs << "    <filter id=\"" << shId << "\" x=\"-20%\" y=\"-20%\" width=\"140%\" height=\"140%\">\n"
                 << "      <feDropShadow dx=\"" << style.shadowOffsetX << "\" dy=\"" << style.shadowOffsetY
                 << "\" stdDeviation=\"" << (style.shadowBlur * 0.5f) << "\" flood-color=\""
                 << svgColor(sc) << "\" flood-opacity=\"" << scAlpha << "\"/>\n"
                 << "    </filter>\n";
            strokeAttrs += " filter=\"url(#" + shId + ")\"";
        }
        if (strokeStr != "none") {
            std::ostringstream ss;
            ss.imbue(std::locale::classic());
            ss << " stroke=\"" << strokeStr << "\" stroke-width=\"" << style.lineWidth << "\"";
            if (!style.lineDash.empty()) {
                ss << " stroke-dasharray=\"";
                for (std::size_t i = 0; i < style.lineDash.size(); ++i) {
                    if (i) ss << ",";
                    ss << style.lineDash[i];
                }
                ss << "\"";
            }
            strokeAttrs += ss.str();
        }

        auto& out = body;

        switch (item->type()) {
            case ElementType::Rect: {
                const auto& r = static_cast<const Rect&>(*item);
                if (r.hasPerCornerRadius()) {
                    out << "  <path d=\"" << r.buildSvgPath() << "\"" << strokeAttrs << tf << "/>\n";
                } else {
                    const auto b = r.getBoundingRect();
                    out << "  <rect x=\"" << b.x << "\" y=\"" << b.y
                        << "\" width=\"" << b.width << "\" height=\"" << b.height << "\"";
                    if (r.r[0] > 0.0f) out << " rx=\"" << r.r[0] << "\" ry=\"" << r.r[0] << "\"";
                    out << strokeAttrs << tf << "/>\n";
                }
                break;
            }
            case ElementType::Circle: {
                const auto& c = static_cast<const Circle&>(*item);
                out << "  <circle cx=\"" << c.cx << "\" cy=\"" << c.cy << "\" r=\"" << c.r << "\""
                    << strokeAttrs << tf << "/>\n";
                break;
            }
            case ElementType::Ellipse: {
                const auto& e = static_cast<const Ellipse&>(*item);
                out << "  <ellipse cx=\"" << e.cx << "\" cy=\"" << e.cy
                    << "\" rx=\"" << e.rx << "\" ry=\"" << e.ry << "\""
                    << strokeAttrs << tf << "/>\n";
                break;
            }
            case ElementType::Line: {
                const auto& l = static_cast<const Line&>(*item);
                out << "  <line x1=\"" << l.x1 << "\" y1=\"" << l.y1
                    << "\" x2=\"" << l.x2 << "\" y2=\"" << l.y2 << "\""
                    << strokeAttrs << tf << "/>\n";
                break;
            }
            case ElementType::Sector:
            case ElementType::Ring:
            case ElementType::Arc:
            case ElementType::Polyline:
            case ElementType::Polygon:
            case ElementType::BezierCurve:
            case ElementType::Path: {
                std::string d;
                if (item->type() == ElementType::Sector) d = static_cast<const Sector&>(*item).buildSvgPath();
                else if (item->type() == ElementType::Ring) d = static_cast<const Ring&>(*item).buildSvgPath();
                else if (item->type() == ElementType::Arc) d = static_cast<const Arc&>(*item).buildSvgPath();
                else if (item->type() == ElementType::Polyline) d = static_cast<const Polyline&>(*item).buildSvgPath();
                else if (item->type() == ElementType::Polygon) d = static_cast<const Polygon&>(*item).buildSvgPath();
                else if (item->type() == ElementType::BezierCurve) d = static_cast<const BezierCurve&>(*item).buildSvgPath();
                else d = static_cast<const Path&>(*item).d;
                if (!d.empty()) {
                    out << "  <path d=\"" << d << "\"" << strokeAttrs << tf << "/>\n";
                }
                break;
            }
            case ElementType::Text: {
                const auto& t = static_cast<const Text&>(*item);
                if (!t.text.empty()) {
                    Color col = style.hasTextFill ? style.textFill
                                                  : (style.fill.type == Paint::Type::Solid ? style.fill.color : style.textFill);
                    col.a *= alpha;
                    const char* anchor = style.textAlign == TextAlign::Center ? "middle"
                                       : (style.textAlign == TextAlign::Right ? "end" : "start");
                    const Vec2 tl = t.resolvedTopLeft();
                    const float baselineY = tl.y + style.fontSize * 0.85f;
                    const float textX = style.textAlign == TextAlign::Center ? t.tx
                                      : (style.textAlign == TextAlign::Right ? t.tx : tl.x);
                    out << "  <text x=\"" << textX << "\" y=\"" << baselineY
                        << "\" font-family=\"" << escapeXml(style.fontFamily)
                        << "\" font-size=\"" << style.fontSize << "\""
                        << (style.fontBold ? " font-weight=\"bold\"" : "")
                        << " text-anchor=\"" << anchor << "\""
                        << " fill=\"" << svgColor(col) << "\"" << tf << ">"
                        << escapeXml(t.text) << "</text>\n";
                }
                break;
            }
            case ElementType::Image: {
                const auto& im = static_cast<const Image&>(*item);
                out << "  <image href=\"" << escapeXml(im.src)
                    << "\" x=\"" << im.ix << "\" y=\"" << im.iy
                    << "\" width=\"" << im.width << "\" height=\"" << im.height << "\"" << tf << "/>\n";
                break;
            }
            case ElementType::RasterSurface:
            case ElementType::Group:
                break;
        }
    }

    std::ostringstream finalOut;
    finalOut.imbue(std::locale::classic());
    finalOut << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << width
             << "\" height=\"" << height << "\" viewBox=\"0 0 " << width << " " << height << "\">\n";
    const std::string defsStr = defs.str();
    if (!defsStr.empty()) {
        finalOut << "  <defs>\n" << defsStr << "  </defs>\n";
    }
    finalOut << body.str();
    finalOut << "</svg>\n";
    return finalOut.str();
}

} // namespace gChart::zr
