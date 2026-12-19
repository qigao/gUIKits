#include "scene_geometry.h"
#include <infographic/ir/scene_ir.h>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>

namespace flex::modules::infographic {

namespace {

std::string xml_escape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
            case '&':  out += "&amp;";  break;
            case '<':  out += "&lt;";   break;
            case '>':  out += "&gt;";   break;
            case '"':  out += "&quot;"; break;
            case '\'': out += "&apos;"; break;
            default:   out.push_back(c); break;
        }
    }
    return out;
}

std::string svg_rgba(const ColorRGBA& c) {
    const int r = std::clamp(static_cast<int>(std::lround(c.r * 255.0f)), 0, 255);
    const int g = std::clamp(static_cast<int>(std::lround(c.g * 255.0f)), 0, 255);
    const int b = std::clamp(static_cast<int>(std::lround(c.b * 255.0f)), 0, 255);
    std::ostringstream os;
    if (c.a >= 0.999f) {
        os << "rgb(" << r << ',' << g << ',' << b << ')';
    } else {
        os << "rgba(" << r << ',' << g << ',' << b << ','
           << std::fixed << std::setprecision(3) << std::clamp(c.a, 0.0f, 1.0f) << ')';
    }
    return os.str();
}

} // namespace

std::string emit_scene_to_svg(const InfographicSceneIR& scene) {
    std::ostringstream defs;
    std::ostringstream body;
    uint32_t def_id = 1;

    auto resolve_fill_attr = [&](const PaintSpec& fill) -> std::string {
        if (const auto* s = std::get_if<SolidFill>(&fill)) {
            return svg_rgba(s->color);
        }
        if (const auto* lg = std::get_if<LinearGradientFill>(&fill)) {
            const std::string gid = "ig_lg_" + std::to_string(def_id++);
            defs << "<linearGradient id=\"" << gid << "\" gradientUnits=\"userSpaceOnUse\" "
                 << "x1=\"" << lg->x0 << "\" y1=\"" << lg->y0 << "\" "
                 << "x2=\"" << lg->x1 << "\" y2=\"" << lg->y1 << "\">";
            for (const GradientStop& st : lg->stops) {
                defs << "<stop offset=\"" << (st.offset * 100.0f) << "%\" stop-color=\""
                     << svg_rgba(st.color) << "\"/>";
            }
            defs << "</linearGradient>";
            return "url(#" + gid + ")";
        }
        if (const auto* rg = std::get_if<RadialGradientFill>(&fill)) {
            const std::string gid = "ig_rg_" + std::to_string(def_id++);
            defs << "<radialGradient id=\"" << gid << "\" gradientUnits=\"userSpaceOnUse\" "
                 << "cx=\"" << rg->cx << "\" cy=\"" << rg->cy << "\" r=\"" << rg->radius << "\">";
            for (const GradientStop& st : rg->stops) {
                defs << "<stop offset=\"" << (st.offset * 100.0f) << "%\" stop-color=\""
                     << svg_rgba(st.color) << "\"/>";
            }
            defs << "</radialGradient>";
            return "url(#" + gid + ")";
        }
        return "none";
    };

    body << "<rect x=\"0\" y=\"0\" width=\"" << scene.width << "\" height=\"" << scene.height
         << "\" fill=\"" << svg_rgba(scene.background) << "\"/>\n";

    for (const SceneNode& node : scene.nodes) {
        if (const auto* r = std::get_if<SceneRect>(&node)) {
            std::string filter_attr;
            if (r->shadow && r->shadow->color.a > 0.001f) {
                const std::string fid = "ig_sh_" + std::to_string(def_id++);
                defs << "<filter id=\"" << fid << "\" x=\"-20%\" y=\"-20%\" width=\"140%\" height=\"140%\">"
                     << "<feDropShadow dx=\"" << r->shadow->offset_x << "\" dy=\"" << r->shadow->offset_y
                     << "\" stdDeviation=\"" << (r->shadow->blur_radius * 0.5f)
                     << "\" flood-color=\"" << svg_rgba(r->shadow->color) << "\"/></filter>";
                filter_attr = " filter=\"url(#" + fid + ")\"";
            }
            body << "<rect x=\"" << r->x << "\" y=\"" << r->y
                 << "\" width=\"" << r->width << "\" height=\"" << r->height
                 << "\" rx=\"" << r->radii[0] << "\" fill=\"" << resolve_fill_attr(r->fill) << "\"";
            if (r->stroke && r->stroke->width > 0.0f) {
                body << " stroke=\"" << svg_rgba(r->stroke->color)
                     << "\" stroke-width=\"" << r->stroke->width << "\"";
            }
            body << filter_attr << "/>\n";
        } else if (const auto* p = std::get_if<ScenePath>(&node)) {
            body << "<path d=\"" << geometry::serialize_path_d(p->path, p->marker_end)
                 << "\" fill=\"" << resolve_fill_attr(p->fill) << "\"";
            if (p->stroke && p->stroke->width > 0.0f) {
                body << " stroke=\"" << svg_rgba(p->stroke->color)
                     << "\" stroke-width=\"" << p->stroke->width
                     << "\" stroke-linecap=\"round\" stroke-linejoin=\"round\"";
            }
            body << "/>\n";
        } else if (const auto* t = std::get_if<SceneText>(&node)) {
            const char* anchor = (t->align == SceneTextAlign::Center) ? "middle"
                               : (t->align == SceneTextAlign::Right)  ? "end" : "start";
            body << "<text fill=\"" << svg_rgba(t->color)
                 << "\" font-family=\"system-ui, -apple-system, sans-serif\" font-size=\""
                 << t->style.font_size << "\" font-weight=\""
                 << (t->style.bold ? "600" : "400") << "\" text-anchor=\"" << anchor << "\">";
            for (std::size_t i = 0; i < t->block.lines.size(); ++i) {
                const float baseline_y = t->y + static_cast<float>(i) * t->block.line_height + t->style.font_size;
                body << "<tspan x=\"" << t->x << "\" y=\"" << baseline_y << "\">"
                     << xml_escape(t->block.lines[i]) << "</tspan>";
            }
            body << "</text>\n";
        } else if (const auto* sub = std::get_if<EmbeddedSvgFragment>(&node)) {
            body << "<g transform=\"translate(" << sub->x << "," << sub->y << ")\">"
                 << sub->raw_svg << "</g>\n";
        }
    }

    std::ostringstream out;
    out << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << scene.width
        << "\" height=\"" << scene.height << "\" viewBox=\"0 0 "
        << scene.width << ' ' << scene.height << "\">\n";
    const std::string defs_str = defs.str();
    if (!defs_str.empty()) {
        out << "<defs>" << defs_str << "</defs>\n";
    }
    out << body.str() << "</svg>\n";
    return out.str();
}

} // namespace flex::modules::infographic
