#include "gChart/core/echarts.h"
#include <gChart/zrender/shapes.h>
#include <gcanvas/path.hpp>
#include <infographic/ir/scene_ir.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>

namespace flex::modules::infographic {

namespace {

std::string json_escape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20U) out += ' ';
                else out.push_back(static_cast<char>(c));
                break;
        }
    }
    return out;
}

void write_palette_json(std::ostringstream& os, const Theme& theme) {
    os << "\"color\":[";
    if (!theme.palette.empty()) {
        for (std::size_t i = 0; i < theme.palette.size(); ++i) {
            if (i > 0) os << ',';
            os << '"' << json_escape(theme.palette[i]) << '"';
        }
    } else {
        os << "\"#3b82f6\",\"#8b5cf6\",\"#10b981\",\"#f59e0b\",\"#ef4444\",\"#06b6d4\"";
    }
    os << "],";
}

std::string resolve_geo_map_name(const UnifiedInfographic& model) {
    const std::string explicit_map = model.get_prop("map");
    if (!explicit_map.empty()) return explicit_map;
    switch (model.template_type) {
        case TemplateType::GeographicMapCountry:
            return model.get_prop("country", "china");
        case TemplateType::GeographicMapRegional:
        case TemplateType::GeographicDataByRegion:
            return model.get_prop("region", "world");
        case TemplateType::GeographicMapWorld:
        default:
            return "world";
    }
}

std::string build_echarts_option_json(const UnifiedInfographic& model,
                                      const TemplateDescriptor& desc,
                                      const Theme& theme)
{
    const bool is_dark = (theme.preset == "dark");
    const char* text_col = is_dark ? "#e5e7eb" : "#1f2937";
    const char* axis_col = is_dark ? "#4b5563" : "#d1d5db";

    std::ostringstream os;
    os << "{\"animation\":false,\"backgroundColor\":\"transparent\",";
    write_palette_json(os, theme);
    os << "\"textStyle\":{\"color\":\"" << text_col << "\"},";

    if (desc.layout == LayoutType::Pie) {
        os << "\"legend\":{\"bottom\":8,\"textStyle\":{\"color\":\"" << text_col << "\"}},";
        os << "\"series\":[{\"type\":\"pie\",";
        os << "\"radius\":" << (desc.is_donut ? "[\"44%\",\"70%\"]" : "[\"0%\",\"68%\"]") << ',';
        os << "\"center\":[\"50%\",\"46%\"],";
        os << "\"itemStyle\":{\"borderRadius\":" << (desc.is_donut ? 6 : 2) << "},";
        os << "\"label\":{\"show\":true,\"color\":\"" << text_col << "\"},";
        os << "\"data\":[";
        for (std::size_t i = 0; i < model.items.size(); ++i) {
            if (i > 0) os << ',';
            const DataItem& it = *model.items[i];
            os << "{\"name\":\"" << json_escape(it.label) << "\","
               << "\"value\":" << it.value.value_or(1.0) << '}';
        }
        os << "]}]}";
        return os.str();
    }

    if (desc.layout == LayoutType::GeoMap) {
        double min_v = std::numeric_limits<double>::infinity();
        double max_v = -std::numeric_limits<double>::infinity();
        for (const auto& it : model.items) {
            const double v = it->value.value_or(0.0);
            min_v = std::min(min_v, v);
            max_v = std::max(max_v, v);
        }
        if (!std::isfinite(min_v)) { min_v = 0.0; max_v = 100.0; }
        if (max_v <= min_v) max_v = min_v + 1.0;

        const std::string map_name = resolve_geo_map_name(model);
        os << "\"visualMap\":{\"min\":" << min_v << ",\"max\":" << max_v
           << ",\"left\":16,\"bottom\":16,\"textStyle\":{\"color\":\"" << text_col << "\"}},";
        os << "\"series\":[{\"type\":\"map\",\"map\":\"" << json_escape(map_name) << "\","
           << "\"roam\":false,\"data\":[";
        for (std::size_t i = 0; i < model.items.size(); ++i) {
            if (i > 0) os << ',';
            const DataItem& it = *model.items[i];
            os << "{\"name\":\"" << json_escape(it.label) << "\","
               << "\"value\":" << it.value.value_or(0.0) << '}';
        }
        os << "]}]}";
        return os.str();
    }

    const bool horizontal_bar = (desc.layout == LayoutType::Bar) &&
                                (desc.orientation == FlowOrientation::Horizontal ||
                                 model.template_type == TemplateType::ChartBarPlainText);
    const char* series_type = (desc.layout == LayoutType::Line) ? "line" : "bar";

    std::ostringstream cats;
    cats << '[';
    for (std::size_t i = 0; i < model.items.size(); ++i) {
        if (i > 0) cats << ',';
        cats << '"' << json_escape(model.items[i]->label) << '"';
    }
    cats << ']';

    os << "\"grid\":{\"left\":56,\"right\":28,\"top\":24,\"bottom\":44,\"containLabel\":true},";
    if (horizontal_bar) {
        os << "\"xAxis\":{\"type\":\"value\",\"splitLine\":{\"lineStyle\":{\"color\":\"" << axis_col << "\"}}},";
        os << "\"yAxis\":{\"type\":\"category\",\"inverse\":true,\"data\":" << cats.str() << "},";
    } else {
        os << "\"xAxis\":{\"type\":\"category\",\"data\":" << cats.str() << "},";
        os << "\"yAxis\":{\"type\":\"value\",\"splitLine\":{\"lineStyle\":{\"color\":\"" << axis_col << "\"}}},";
    }

    os << "\"series\":[{\"type\":\"" << series_type << "\",";
    if (desc.layout == LayoutType::Line) {
        os << "\"smooth\":true,\"symbolSize\":7,\"areaStyle\":{\"opacity\":0.14},";
    } else {
        os << "\"barMaxWidth\":42,\"itemStyle\":{\"borderRadius\":4},";
    }
    os << "\"data\":[";
    for (std::size_t i = 0; i < model.items.size(); ++i) {
        if (i > 0) os << ',';
        os << model.items[i]->value.value_or(0.0);
    }
    os << "]}]}";
    return os.str();
}

namespace zr = gChart::zr;

ColorRGBA scene_color(const zr::Color& c, float opacity) {
    return {c.r, c.g, c.b, c.a * opacity};
}

PaintSpec scene_paint(const zr::Paint& p, float opacity) {
    if (p.type == zr::Paint::Type::Solid) return SolidFill{scene_color(p.color, opacity)};
    if (p.type == zr::Paint::Type::Linear) {
        LinearGradientFill gradient{p.linear.x1, p.linear.y1, p.linear.x2, p.linear.y2};
        for (auto& stop : p.linear.stops)
            gradient.stops.push_back({stop.offset, scene_color(stop.color, opacity)});
        return gradient;
    }
    if (p.type == zr::Paint::Type::Radial) {
        RadialGradientFill gradient{p.radial.cx, p.radial.cy, p.radial.radius};
        for (auto& stop : p.radial.stops)
            gradient.stops.push_back({stop.offset, scene_color(stop.color, opacity)});
        return gradient;
    }
    return {};
}

gcanvas::Path shape_path(const zr::Displayable& shape) {
    using Type = zr::ElementType;
    gcanvas::Path path;
    switch (shape.type()) {
    case Type::Line: {
        const auto& l = static_cast<const zr::Line&>(shape);
        path.move_to(l.x1, l.y1).line_to(l.x2, l.y2);
        return path;
    }
    case Type::Circle: {
        const auto& c = static_cast<const zr::Circle&>(shape);
        path.ellipse(c.cx, c.cy, c.r, c.r);
        return path;
    }
    case Type::Ellipse: {
        const auto& e = static_cast<const zr::Ellipse&>(shape);
        path.ellipse(e.cx, e.cy, e.rx, e.ry);
        return path;
    }
    case Type::Rect: return gcanvas::Path::from_svg(static_cast<const zr::Rect&>(shape).buildSvgPath());
    case Type::Sector: return gcanvas::Path::from_svg(static_cast<const zr::Sector&>(shape).buildSvgPath());
    case Type::Ring: return gcanvas::Path::from_svg(static_cast<const zr::Ring&>(shape).buildSvgPath());
    case Type::Arc: return gcanvas::Path::from_svg(static_cast<const zr::Arc&>(shape).buildSvgPath());
    case Type::Polyline: return gcanvas::Path::from_svg(static_cast<const zr::Polyline&>(shape).buildSvgPath());
    case Type::Polygon: return gcanvas::Path::from_svg(static_cast<const zr::Polygon&>(shape).buildSvgPath());
    case Type::BezierCurve: return gcanvas::Path::from_svg(static_cast<const zr::BezierCurve&>(shape).buildSvgPath());
    case Type::Path: return gcanvas::Path::from_svg(static_cast<const zr::Path&>(shape).d);
    default: return path;
    }
}

bool lower_chart(InfographicSceneIR& scene, const zr::Storage& storage, float top,
                 const TextMeasurer& measurer) {
    bool has_geometry = false;
    for (const auto* item : storage.getDisplayList()) {
        if (!item || item->ignore || item->invisible) continue;
        const auto style = item->resolvedStyle();
        const float alpha = std::clamp(item->getWorldOpacity() * style.opacity, 0.f, 1.f);
        if (alpha <= 0) continue;
        auto world = item->getWorldTransform();
        world.f += top;
        if (item->type() == zr::ElementType::Text) {
            const auto& t = static_cast<const zr::Text&>(*item);
            auto origin = world.apply(t.tx, t.resolvedTopLeft().y);
            TextStyle font{style.fontSize, 1.2f, style.fontBold};
            const auto color = style.hasTextFill || style.fill.type != zr::Paint::Type::Solid
                ? style.textFill : style.fill.color;
            const auto align = style.textAlign == zr::TextAlign::Right ? SceneTextAlign::Right
                : style.textAlign == zr::TextAlign::Center ? SceneTextAlign::Center : SceneTextAlign::Left;
            scene.nodes.push_back(SceneText{origin.x, origin.y,
                measurer.layout_paragraph(t.text, font, scene.width), font, scene_color(color, alpha), align});
            continue;
        }
        if (item->type() == zr::ElementType::Image || item->type() == zr::ElementType::RasterSurface)
            return false;
        if (!style.hasFill() && !style.hasStroke()) continue;
        ScenePath node;
        const auto path = shape_path(*item);
        if (path.empty()) continue;
        for (const auto& cmd : path.commands()) {
            using Verb = gcanvas::Path::CommandType;
            const auto p = world.apply(cmd.values[0], cmd.values[1]);
            switch (cmd.type) {
            case Verb::MoveTo: node.path.move_to(p.x, p.y); break;
            case Verb::LineTo: node.path.line_to(p.x, p.y); break;
            case Verb::CubicTo: {
                const auto q = world.apply(cmd.values[2], cmd.values[3]);
                const auto r = world.apply(cmd.values[4], cmd.values[5]);
                node.path.cubic_to(p.x, p.y, q.x, q.y, r.x, r.y);
                break;
            }
            case Verb::Close: node.path.close(); break;
            }
        }
        if (style.hasFill()) node.fill = scene_paint(style.fill, alpha);
        if (style.hasStroke())
            node.stroke = StrokeSpec{scene_color(style.stroke.color, alpha), style.lineWidth};
        scene.nodes.push_back(std::move(node));
        has_geometry = true;
        if (item->ecData.dataIndex >= 0) {
            auto bounds = world.transformRect(item->getBoundingRect());
            scene.hit_regions.push_back({static_cast<std::size_t>(item->ecData.dataIndex),
                bounds.x, bounds.y, bounds.width, bounds.height, item->ecData.dataName,
                std::to_string(item->ecData.value)});
        }
    }
    return has_geometry;
}

} // namespace

InfographicSceneIR build_gchart_delegated_scene(const UnifiedInfographic& model,
                                                const TemplateDescriptor& desc,
                                                const Theme& theme,
                                                const TextMeasurer& measurer,
                                                float requested_width, bool show_title)
{
    InfographicSceneIR scene{};
    scene.width = std::max(requested_width, 360.0f);
    const bool is_dark = (theme.preset == "dark");
    scene.background = is_dark ? ColorRGBA{0.09f, 0.10f, 0.14f, 1.0f}
                               : ColorRGBA{0.98f, 0.99f, 1.00f, 1.0f};

    const float header_h = emit_scene_title_header(scene, model, theme, measurer, scene.width, show_title);
    const float chart_h  = (desc.layout == LayoutType::GeoMap) ? 460.0f : 380.0f;

    auto ec = gChart::init(scene.width, chart_h, is_dark ? "dark" : "default");
    gChart::RenderOptions ropts{};
    ropts.showTitle  = false;
    ropts.showLegend = (desc.layout == LayoutType::Pie);
    ropts.animate    = false;
    ec->setRenderOptions(ropts);

    const std::string opt_json = build_echarts_option_json(model, desc, theme);
    std::string parse_err;
    if (!ec->setOptionJson(opt_json, parse_err, /*notMerge=*/true)) {
        return build_proportional_scene(model, desc, theme, measurer, requested_width, show_title);
    }
    ec->finishAnimation();

    const auto header_count = scene.nodes.size();
    if (!lower_chart(scene, ec->preparedStorage(), header_h, measurer)) {
        scene.nodes.resize(header_count);
        scene.hit_regions.clear();
        scene.nodes.push_back(EmbeddedSvgFragment{0, header_h, scene.width, chart_h, ec->toSvg()});
    }

    scene.height = header_h + chart_h + 20.0f;
    return scene;
}

} // namespace flex::modules::infographic
