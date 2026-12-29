#include <gUIkits/components/registry.h>
#include "dotgraph/guikits_dotgraph.h"

#include "dotgraph/dotgraph_parser_wrapper.h"
#include "guikits_dotgraph_validation.h"
#include <charts/ui/dotgraph_frame.h>
#include <gUIkits/ui_document.h>
#include <gUIkits/core/widget_registry.h>

#include <charts/ui/scene_types.h>
#include <graphics/svg_path_format.h>
#include <gUIkits/core/box.h>
#include "gUIkits/computed_style.h"
#include <gUIkits/core/element.h>
#include "gUIkits/render_command.h"
#include <gUIkits/core/widget.h>
#include <gUIkits/components/label_widget.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <limits>
#include <locale>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dotgraph {
namespace {

constexpr float kGraphMargin = 24.0f;
constexpr float kDefaultStrokeWidth = 1.5f;
constexpr float kArrowLength = 9.0f;
constexpr float kArrowHalfAngleRadians = 0.52f;
constexpr float kEdgeLabelPadding = 12.0f;
constexpr float kEdgeLabelHeightPadding = 6.0f;

struct ViewTransform {
    float scale = 1.0f;
    float offset_x = 0.0f;
    float offset_y = 0.0f;

    Point map(const Point& point) const {
        return {point.x * scale + offset_x, point.y * scale + offset_y};
    }
};

struct ContentBounds {
    double min_x = 0.0;
    double min_y = 0.0;
    double max_x = 0.0;
    double max_y = 0.0;
    bool has_content = false;

    void include(double x, double y) {
        if (!std::isfinite(x) || !std::isfinite(y)) return;
        if (!has_content) {
            min_x = max_x = x;
            min_y = max_y = y;
            has_content = true;
            return;
        }
        min_x = std::min(min_x, x);
        min_y = std::min(min_y, y);
        max_x = std::max(max_x, x);
        max_y = std::max(max_y, y);
    }

    void include_box(double x, double y, double width, double height) {
        include(x, y);
        include(x + width, y + height);
    }
};

// All DOT geometry/paint is projected into the immutable typed UiDocument
// before any Box ownership; no live Element setters or hidden second tree.
gUIkits::UiNodePresentation dot_bounds(float x, float y, float w, float h,
                                     bool absolute = true) {
    gUIkits::UiNodePresentation p;
    p.has_bounds = true;
    p.absolute = absolute;
    p.relative = !absolute;
    p.x = x;
    p.y = y;
    p.width = w;
    p.height = h;
    return p;
}

void set_border(gUIkits::UiNodePresentation& p,
                const gUIkits::graphics::Color& color, float width,
                gUIkits::BorderStyle style) {
    p.border_color = color;
    p.border_width = width;
    p.border_style = style;
}

gUIkits::BorderStyle resolve_border_style(const std::string& style) {
    if (style.find("dashed") != std::string::npos) {
        return gUIkits::BorderStyle::Dashed;
    }
    if (style.find("dotted") != std::string::npos) {
        return gUIkits::BorderStyle::Dotted;
    }
    if (style.find("bold") != std::string::npos) {
        return gUIkits::BorderStyle::Solid;
    }
    return gUIkits::BorderStyle::Solid;
}

float parse_finite_float(const std::unordered_map<std::string, std::string>& values,
                         const char* key, float fallback) {
    const auto it = values.find(key);
    if (it == values.end()) return fallback;
    std::istringstream input(it->second);
    input.imbue(std::locale::classic());
    float value = 0.0f;
    if (!(input >> value) || !(input >> std::ws).eof() || !std::isfinite(value)) {
        return fallback;
    }
    return value;
}

gUIkits::graphics::Color parse_dot_color(const std::string& value,
                            const gUIkits::graphics::Color& fallback) {
    if (!value.empty() && value.front() == '#') {
        return gUIkits::graphics::Color::from_hex(value.c_str());
    }
    static const std::unordered_map<std::string, gUIkits::graphics::Color> named = {
        {"black", gUIkits::graphics::Color::Black},
        {"white", gUIkits::graphics::Color::White},
        {"red", gUIkits::graphics::Color::Red},
        {"green", gUIkits::graphics::Color::Green},
        {"blue", gUIkits::graphics::Color::Blue},
        {"yellow", gUIkits::graphics::Color::Yellow},
        {"gray", gUIkits::graphics::Color(0.5f, 0.5f, 0.5f)},
        {"grey", gUIkits::graphics::Color(0.5f, 0.5f, 0.5f)},
        {"transparent", gUIkits::graphics::Color::Transparent},
    };
    std::string normalized = value;
    std::transform(normalized.begin(), normalized.end(), normalized.begin(),
                   [](unsigned char ch) {
                       return static_cast<char>(std::tolower(ch));
                   });
    const auto it = named.find(normalized);
    return it == named.end() ? fallback : it->second;
}

std::string css_color(const gUIkits::graphics::Color& color) {
    const auto channel = [](float value) {
        return static_cast<int>(std::lround(std::clamp(value, 0.0f, 1.0f) *
                                            255.0f));
    };
    std::ostringstream result;
    result.imbue(std::locale::classic());
    result << "rgba(" << channel(color.r) << ", " << channel(color.g) << ", "
           << channel(color.b) << ", " << std::clamp(color.a, 0.0f, 1.0f)
           << ')';
    return result.str();
}

const char* shape_name(DotGraphShape shape) {
    switch (shape) {
    case DG_SHAPE_BOX: return "box";
    case DG_SHAPE_CIRCLE: return "circle";
    case DG_SHAPE_DIAMOND: return "diamond";
    case DG_SHAPE_DOUBLECIRCLE: return "doublecircle";
    case DG_SHAPE_TRIANGLE: return "triangle";
    case DG_SHAPE_HEXAGON: return "hexagon";
    case DG_SHAPE_RECORD: return "record";
    case DG_SHAPE_PLAINTEXT: return "plaintext";
    case DG_SHAPE_PARALLELOGRAM: return "parallelogram";
    case DG_SHAPE_CYLINDER: return "cylinder";
    case DG_SHAPE_NOTE: return "note";
    case DG_SHAPE_COMPONENT: return "component";
    case DG_SHAPE_FOLDER: return "folder";
    case DG_SHAPE_ELLIPSE:
    default: return "ellipse";
    }
}

std::string element_id(const char* prefix, const std::string& source) {
    std::ostringstream result;
    result << prefix;
    for (unsigned char ch : source) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9') || ch == '-') {
            result << static_cast<char>(ch);
        } else {
            result << '_' << std::hex << std::setw(2) << std::setfill('0')
                   << static_cast<unsigned int>(ch) << '_' << std::dec;
        }
    }
    return result.str();
}

std::string path_number(float value) {
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream.setf(std::ios::fixed, std::ios::floatfield);
    stream.precision(3);
    stream << value;
    std::string result = stream.str();
    while (result.size() > 1 && result.back() == '0') result.pop_back();
    if (!result.empty() && result.back() == '.') result.pop_back();
    return result;
}

std::string polygon_path(const std::vector<Point>& points) {
    if (points.empty()) return {};
    std::ostringstream path;
    path << "M " << path_number(static_cast<float>(points.front().x)) << ' '
         << path_number(static_cast<float>(points.front().y));
    for (size_t i = 1; i < points.size(); ++i) {
        path << " L " << path_number(static_cast<float>(points[i].x)) << ' '
             << path_number(static_cast<float>(points[i].y));
    }
    path << " Z";
    return path.str();
}

class DotNodeWidget final : public gUIkits::Widget {
public:
    DotNodeWidget(DotGraphShape shape, std::size_t fields) : shape_(shape), fields_(fields) {}

    void emit_render_commands(const gUIkits::Element& element,
                              gUIkits::RenderCommandList& commands) override {
        const auto& style = element.computed_style();
        const float width = element.width();
        const float height = element.height();
        if (width <= 0.0f || height <= 0.0f) return;

        const auto fill = gUIkits::Paint::solid(style.background_color);
        const auto stroke = gUIkits::Paint::solid(style.border_color);
        const float stroke_width = *std::max_element(
            std::begin(style.border_width), std::end(style.border_width));

        if (shape_ == DG_SHAPE_PLAINTEXT) return;
        if (shape_ == DG_SHAPE_BOX || shape_ == DG_SHAPE_RECORD) {
            commands.draw_rect(0.0f, 0.0f, width, height,
                               style.border_radius[0], fill, stroke,
                               stroke_width);
            for (std::size_t i = 1; i < fields_; ++i) {
                const float x = width * i / fields_;
                commands.draw_line(x, 0, x, height, stroke, stroke_width);
            }
            return;
        }
        if (shape_ == DG_SHAPE_CIRCLE || shape_ == DG_SHAPE_DOUBLECIRCLE) {
            const float radius = std::min(width, height) * 0.5f;
            commands.draw_circle(width * 0.5f, height * 0.5f, radius, fill,
                                 stroke, stroke_width);
            if (shape_ == DG_SHAPE_DOUBLECIRCLE && radius > 4.0f) {
                commands.draw_circle(width * 0.5f, height * 0.5f, radius - 4.0f,
                                     gUIkits::Paint::none(), stroke, stroke_width);
            }
            return;
        }
        if (shape_ == DG_SHAPE_ELLIPSE) {
            commands.draw_ellipse(width * 0.5f, height * 0.5f, width * 0.5f,
                                  height * 0.5f, fill, stroke, stroke_width);
            return;
        }

        const float fold = (std::min)(width, height) * 0.23f;
        if (shape_ == DG_SHAPE_CYLINDER) {
            char path[256];
            using gUIkits::graphics::format_svg_path;
            format_svg_path(path, sizeof(path),
                "M 0 %.3f A %.3f %.3f 0 0 1 %.3f %.3f V %.3f A %.3f %.3f 0 0 1 0 %.3f Z",
                fold, width / 2, fold, width, fold, height - fold, width / 2, fold, height - fold);
            commands.fill_path(path, fill);
            commands.stroke_path(path, stroke, stroke_width);
            commands.draw_ellipse(width / 2, fold, width / 2, fold, gUIkits::Paint::none(), stroke, stroke_width);
            return;
        }
        if (shape_ == DG_SHAPE_COMPONENT) {
            const float tab = width * 0.14f;
            commands.draw_rect(tab / 2, 0, width - tab / 2, height, 0, fill, stroke, stroke_width);
            for (const float y : {height * 0.2f, height * 0.6f})
                commands.draw_rect(0, y, tab, height * 0.2f, 0, fill, stroke, stroke_width);
            return;
        }
        if (shape_ == DG_SHAPE_FOLDER) {
            // Split folder into two convex primitives (tab trapezoid + body rect) so every polygon is convex.
            const std::string tab = polygon_path(
                {{0.0, 0.0}, {width * 0.42, 0.0}, {width * 0.52, fold}, {0.0, fold}});
            commands.fill_path(tab, fill);
            commands.stroke_path(tab, stroke, stroke_width);
            commands.draw_rect(0.0f, fold, width, std::max(0.0f, height - fold), 0.0f,
                               fill, stroke, stroke_width);
            return;
        }
        std::vector<Point> points;
        switch (shape_) {
        case DG_SHAPE_DIAMOND:
            points = {{width * 0.5, 0.0}, {width, height * 0.5},
                      {width * 0.5, height}, {0.0, height * 0.5}};
            break;
        case DG_SHAPE_TRIANGLE:
            points = {{width * 0.5, 0.0}, {width, height}, {0.0, height}};
            break;
        case DG_SHAPE_PARALLELOGRAM:
            points = {{fold, 0}, {width, 0}, {width - fold, height}, {0, height}};
            break;
        case DG_SHAPE_NOTE:
            points = {{0, 0}, {width - fold, 0}, {width, fold}, {width, height}, {0, height}};
            break;
        default:
            points = {{width * 0.25, 0.0}, {width * 0.75, 0.0},
                      {width, height * 0.5}, {width * 0.75, height},
                      {width * 0.25, height}, {0.0, height * 0.5}};
            break;
        }
        const std::string path = polygon_path(points);
        commands.fill_path(path, fill);
        commands.stroke_path(path, stroke, stroke_width);
        if (shape_ == DG_SHAPE_NOTE) {
            commands.draw_line(width - fold, 0, width - fold, fold, stroke, stroke_width);
            commands.draw_line(width - fold, fold, width, fold, stroke, stroke_width);
        }
    }

    bool needs_frame_update(const gUIkits::Element&) const override { return false; }
    bool state_affects_paint(gUIkits::Symbol) const override { return false; }
    bool paints_host_box() const override { return true; }
    const char* type_name() const override { return "DotNodeWidget"; }

private:
    DotGraphShape shape_;
    std::size_t fields_;
};

class DotEdgeWidget final : public gUIkits::Widget {
public:
    DotEdgeWidget(std::vector<Point> points, bool directed)
        : points_(std::move(points)), directed_(directed) {}

    void emit_render_commands(const gUIkits::Element& element,
                              gUIkits::RenderCommandList& commands) override {
        if (points_.size() < 2) return;
        const auto& style = element.computed_style();
        const float stroke_width = std::max(
            *std::max_element(std::begin(style.border_width),
                              std::end(style.border_width)),
            0.5f);
        const auto stroke = gUIkits::Paint::solid(style.border_color);

        std::ostringstream path;
        path << "M " << path_number(static_cast<float>(points_[0].x)) << ' '
             << path_number(static_cast<float>(points_[0].y));
        for (size_t i = 1; i < points_.size(); ++i) {
            path << " L " << path_number(static_cast<float>(points_[i].x)) << ' '
                 << path_number(static_cast<float>(points_[i].y));
        }
        commands.stroke_path(path.str(), stroke, stroke_width);

        if (!directed_) return;
        const Point tip = points_.back();
        size_t previous = points_.size() - 1;
        double dx = 0.0;
        double dy = 0.0;
        while (previous > 0) {
            --previous;
            dx = tip.x - points_[previous].x;
            dy = tip.y - points_[previous].y;
            if (dx * dx + dy * dy > 0.0001) break;
        }
        if (dx * dx + dy * dy <= 0.0001) return;
        const double angle = std::atan2(dy, dx);
        const Point left{
            tip.x - kArrowLength * std::cos(angle - kArrowHalfAngleRadians),
            tip.y - kArrowLength * std::sin(angle - kArrowHalfAngleRadians)};
        const Point right{
            tip.x - kArrowLength * std::cos(angle + kArrowHalfAngleRadians),
            tip.y - kArrowLength * std::sin(angle + kArrowHalfAngleRadians)};
        const std::string arrow = polygon_path({tip, left, right});
        commands.fill_path(arrow, stroke);
    }

    bool needs_frame_update(const gUIkits::Element&) const override { return false; }
    bool state_affects_paint(gUIkits::Symbol) const override { return false; }
    bool paints_host_box() const override { return true; }
    const char* type_name() const override { return "DotEdgeWidget"; }

private:
    std::vector<Point> points_;
    bool directed_ = false;
};

ContentBounds snapshot_bounds(const LayoutSnapshot& snapshot) {
    ContentBounds bounds;
    for (const auto& node : snapshot.nodes) {
        bounds.include_box(node.x, node.y, node.width, node.height);
    }
    for (const auto& cluster : snapshot.clusters) {
        bounds.include_box(cluster.x, cluster.y, cluster.width, cluster.height);
    }
    for (const auto& edge : snapshot.edges) {
        for (const auto& point : edge.points) bounds.include(point.x, point.y);
    }
    return bounds;
}

ViewTransform make_view_transform(const LayoutSnapshot& snapshot,
                                  const GuiKitsDotGraphOptions& options) {
    const ContentBounds bounds = snapshot_bounds(snapshot);
    if (!bounds.has_content) {
        return {1.0f, kGraphMargin, kGraphMargin};
    }
    const double content_width = std::max(bounds.max_x - bounds.min_x, 1.0);
    const double content_height = std::max(bounds.max_y - bounds.min_y, 1.0);
    const double natural_width = content_width + kGraphMargin * 2.0;
    const double natural_height = content_height + kGraphMargin * 2.0;
    const float scale = static_cast<float>(std::min(
        options.width / natural_width, options.height / natural_height));
    const float drawn_width = static_cast<float>(natural_width) * scale;
    const float drawn_height = static_cast<float>(natural_height) * scale;
    return {
        scale,
        (options.width - drawn_width) * 0.5f +
            static_cast<float>(kGraphMargin - bounds.min_x) * scale,
        (options.height - drawn_height) * 0.5f +
            static_cast<float>(kGraphMargin - bounds.min_y) * scale,
    };
}

gUIkits::UiNodeDefinition make_label_definition(
    const char* tag, const std::string& text, float x, float y,
    float width, float height, const std::string& font_family,
    float font_size, const gUIkits::graphics::Color& color) {
    gUIkits::UiNodeDefinition result;
    result.tag = tag;
    result.properties["class"] = "dot-label " + std::string(tag);
    result.properties["attr.data-slot"] = std::string(tag);
    result.properties["utility"] = std::string("absolute text-center");
    result.properties["text"] = text;
    result.properties["var.vertical-align"] = std::string("middle");
    // Preserve the native DOT label's CSS customization hook as well as its
    // typed font color; downstream theme rules may inspect this variable.
    result.properties["var.dot-label-color"] = css_color(color);
    auto p = dot_bounds(x, y, width, height);
    p.font_family = font_family;
    p.font_size = font_size;
    p.text_color = color;
    p.text_align = gUIkits::TextAlign::Center;
    p.z_index = 1;
    result.presentation = std::move(p);
    return result;
}

struct DotEdgePrepared {
    std::vector<Point> points;
    bool directed = false;
};

struct DotWidgetCatalog {
    struct Node {
        DotGraphShape shape;
        std::size_t fields;
    };
    std::unordered_map<std::string, Node> nodes;
    std::unordered_map<std::string, DotEdgePrepared> edges;
};

void require_registered(gUIkits::WidgetRegistryError error) {
    if (error) {
        throw std::logic_error("DOT native UI registry: " + error.message);
    }
}

gUIkits::WidgetRegistry dotgraph_registry(
    const std::shared_ptr<const DotWidgetCatalog>& catalog) {
    auto registry = gUIkits::components::standard_registry();
    require_registered(registry.register_element(
        "dotgraph", gUIkits::UiContentModel::Children));
    require_registered(registry.register_element(
        "dot-cluster", gUIkits::UiContentModel::Children));
    for (const auto* tag : {
             "dot-cluster-label", "dot-edge-label", "dot-node-label"}) {
        require_registered(registry.register_widget(
            tag, [](const gUIkits::UiNodeDefinition& node) {
                const auto text = node.properties.find("text");
                return std::make_unique<gUIkits::LabelWidget>(
                    text == node.properties.end() ? std::string{} : std::get<std::string>(text->second));
            }, gUIkits::UiContentModel::Text));
    }
    require_registered(registry.register_widget(
        "dot-node", [catalog](const gUIkits::UiNodeDefinition &node) {
            auto found = catalog->nodes.find(node.native_widget_key);
            if (found == catalog->nodes.end()) {
                throw std::invalid_argument("DOT native node shape missing");
            }
            return std::make_unique<DotNodeWidget>(found->second.shape, found->second.fields);
        }, gUIkits::UiContentModel::Children));
    require_registered(registry.register_widget(
        "dot-edge", [catalog](const gUIkits::UiNodeDefinition &node) {
            auto found = catalog->edges.find(node.native_widget_key);
            if (found == catalog->edges.end()) {
                throw std::invalid_argument("DOT native edge path missing");
            }
            return std::make_unique<DotEdgeWidget>(
                found->second.points, found->second.directed);
        }, gUIkits::UiContentModel::Children));
    return registry;
}

} // namespace

gUIkits::Element* create_guikits_dotgraph(
    gUIkits::Box& box, const LayoutSnapshot& snapshot,
    const GuiKitsDotGraphOptions& options) {
    detail::validate_options(options);
    const ViewTransform transform = make_view_transform(snapshot, options);
    auto definition = charts::ui::dotgraph_frame_definition();
    auto& root = definition.root;
    auto root_style = dot_bounds(0.0f, 0.0f, options.width, options.height, false);
    root_style.clipped = true;
    if (const auto background = snapshot.graph_extra.find("bgcolor");
        background != snapshot.graph_extra.end()) {
        root.properties["attr.data-dot-bgcolor"] = background->second;
        root.properties["var.dot-background"] = background->second;
        root_style.background_color = parse_dot_color(
            background->second, gUIkits::graphics::Color::White);
    }
    root.presentation = std::move(root_style);

    // Registry factories receive only immutable native identifiers and
    // precomputed shapes/edge paths. Multiple graph instances never share
    // mutable layout/Widget maps or a second Element ownership tree.
    auto catalog = std::make_shared<DotWidgetCatalog>();
    root.children.reserve(snapshot.clusters.size() + snapshot.edges.size() +
                          snapshot.nodes.size());

    for (const auto& cluster : snapshot.clusters) {
        const Point top_left = transform.map({cluster.x, cluster.y});
        const float width = static_cast<float>(cluster.width) * transform.scale;
        const float height = static_cast<float>(cluster.height) * transform.scale;
        gUIkits::UiNodeDefinition element;
        element.tag = "dot-cluster";
        element.id = element_id("cluster-", cluster.id);
        element.properties["class"] = std::string("dot-cluster");
        element.properties["utility"] = std::string("absolute");
        element.properties["attr.data-slot"] = std::string("dotgraph-cluster");
        element.properties["attr.data-cluster-id"] = cluster.id;
        element.properties["attr.data-dot-color"] = cluster.color;
        element.properties["attr.data-dot-style"] = cluster.style;
        element.properties["var.dot-stroke"] = cluster.color;
        auto p = dot_bounds(
            static_cast<float>(top_left.x), static_cast<float>(top_left.y),
            width, height);
        p.background_color = gUIkits::graphics::Color::Transparent;
        set_border(p,
                   parse_dot_color(cluster.color,
                                   gUIkits::graphics::Color(0.61f, 0.64f, 0.69f)),
                   kDefaultStrokeWidth, resolve_border_style(cluster.style));
        p.z_index = 0;
        element.presentation = std::move(p);
        if (!cluster.label.empty()) {
            const float label_height = options.font_size * transform.scale + 4.0f;
            const float label_inset = 8.0f * transform.scale;
            auto label = make_label_definition(
                "dot-cluster-label", cluster.label, label_inset, 3.0f * transform.scale,
                std::max(0.0f, width - 2.0f * label_inset),
                label_height, options.font_family,
                options.font_size * transform.scale,
                parse_dot_color(
                    cluster.extra.count("label_fontcolor")
                        ? cluster.extra.at("label_fontcolor")
                        : std::string("#374151"),
                    gUIkits::graphics::Color(0.22f, 0.25f, 0.32f)));
            label.properties["utility"] = std::string("absolute text-left");
            label.presentation->text_align = gUIkits::TextAlign::Left;
            element.children.push_back(std::move(label));
        }
        root.children.push_back(std::move(element));
    }

    std::size_t edge_index = 0;
    for (const auto& edge : snapshot.edges) {
        if (edge.points.size() < 2) continue;
        // Bound the geometry before copying it into the native widget.
        if (edge.points.size() > 16384) {
            throw std::invalid_argument("DOT native edge has too many points");
        }
        std::vector<Point> mapped;
        mapped.reserve(edge.points.size());
        ContentBounds bounds;
        for (const auto& point : edge.points) {
            Point output = transform.map(point);
            if (!std::isfinite(output.x) || !std::isfinite(output.y)) {
                throw std::invalid_argument("DOT edge point is nonfinite");
            }
            mapped.push_back(output);
            bounds.include(output.x, output.y);
        }
        const float pen_width = std::max(
            parse_finite_float(edge.extra, "penwidth", kDefaultStrokeWidth) *
                transform.scale, 0.5f);
        const float padding = std::max(kArrowLength, pen_width * 2.0f);
        const float left = static_cast<float>(bounds.min_x) - padding;
        const float top = static_cast<float>(bounds.min_y) - padding;
        const float width = static_cast<float>(bounds.max_x - bounds.min_x) +
                            padding * 2.0f;
        const float height = static_cast<float>(bounds.max_y - bounds.min_y) +
                             padding * 2.0f;
        for (auto& point : mapped) {
            point.x -= left;
            point.y -= top;
        }
        const std::string key = "edge-" + std::to_string(edge_index++);
        catalog->edges.emplace(
            key, DotEdgePrepared{mapped, edge.directed});
        gUIkits::UiNodeDefinition element;
        element.tag = "dot-edge";
        element.native_widget_key = key;
        element.properties["class"] = std::string("dot-edge");
        element.properties["utility"] = std::string("absolute");
        element.properties["attr.data-slot"] = std::string("dotgraph-edge");
        element.properties["attr.data-from"] = edge.from;
        element.properties["attr.data-to"] = edge.to;
        element.properties["attr.data-directed"] =
            std::string(edge.directed ? "true" : "false");
        element.properties["attr.data-dot-color"] = edge.color;
        element.properties["attr.data-dot-style"] = edge.style;
        element.properties["var.dot-stroke"] = edge.color;
        auto p = dot_bounds(left, top, width, height);
        p.background_color = gUIkits::graphics::Color::Transparent;
        set_border(p, parse_dot_color(
                       edge.color, gUIkits::graphics::Color(0.29f, 0.33f, 0.39f)),
                   pen_width, gUIkits::BorderStyle::Solid);
        p.z_index = 1;
        p.opacity = std::clamp(
            parse_finite_float(edge.extra, "opacity", 1.0f), 0.0f, 1.0f);
        element.presentation = std::move(p);
        if (!edge.label.empty()) {
            Point label_center = mapped.front();
            double longest_segment = -1.0;
            bool horizontal = true;
            for (std::size_t i = 1; i < mapped.size(); ++i) {
                const auto& a = mapped[i - 1];
                const auto& b = mapped[i];
                const double length = std::hypot(b.x - a.x, b.y - a.y);
                if (length <= longest_segment) continue;
                longest_segment = length;
                label_center = {(a.x + b.x) / 2.0, (a.y + b.y) / 2.0};
                horizontal = std::abs(b.x - a.x) >= std::abs(b.y - a.y);
            }
            const float label_font_size = options.font_size * transform.scale;
            float visual_cols = 0.0f;
            for (std::size_t bi = 0; bi < edge.label.size();) {
                const unsigned char ch = static_cast<unsigned char>(edge.label[bi]);
                if (ch < 0x80) { visual_cols += 1.0f; bi += 1; }
                else if ((ch & 0xE0) == 0xC0) { visual_cols += 1.0f; bi += 2; }
                else if ((ch & 0xF0) == 0xE0) { visual_cols += 1.85f; bi += 3; }
                else { visual_cols += 1.85f; bi += 4; }
            }
            const float label_width = std::max(
                visual_cols * label_font_size * 0.6f + kEdgeLabelPadding,
                label_font_size);
            const float label_height = label_font_size + kEdgeLabelHeightPadding;
            const float label_x = static_cast<float>(label_center.x) +
                (horizontal ? -label_width * 0.5f : pen_width + 2.0f);
            const float label_y = static_cast<float>(label_center.y) -
                (horizontal ? label_height + pen_width + 1.0f : label_height * 0.5f);
            auto label = make_label_definition(
                "dot-edge-label", edge.label, label_x, label_y,
                label_width, label_height, options.font_family,
                label_font_size,
                parse_dot_color(
                    edge.extra.count("label_fontcolor")
                        ? edge.extra.at("label_fontcolor") : edge.color,
                    gUIkits::graphics::Color(0.29f, 0.33f, 0.39f)));
            label.presentation->background_color = gUIkits::graphics::Color::White;
            label.presentation->border_radius = 3.0f;
            element.children.push_back(std::move(label));
        }
        root.children.push_back(std::move(element));
    }

    std::size_t node_index = 0;
    for (const auto& node : snapshot.nodes) {
        const Point top_left = transform.map({node.x, node.y});
        const float width = static_cast<float>(node.width) * transform.scale;
        const float height = static_cast<float>(node.height) * transform.scale;
        const std::string key = "node-" + std::to_string(node_index++);
        std::vector<std::string> fields;
        if (node.shape == DG_SHAPE_RECORD) {
            std::size_t start = 0;
            std::size_t separator;
            do {
                separator = node.label.find('|', start);
                fields.push_back(node.label.substr(start, separator - start));
                start = separator + 1;
            } while (separator != std::string::npos);
        } else if (!node.label.empty()) {
            fields.push_back(node.label);
        }
        catalog->nodes.emplace(key, DotWidgetCatalog::Node{node.shape, fields.size()});
        gUIkits::UiNodeDefinition element;
        element.tag = "dot-node";
        element.id = element_id("node-", node.id);
        element.native_widget_key = key;
        element.properties["class"] =
            std::string("dot-node shape-") + shape_name(node.shape);
        element.properties["utility"] = std::string("absolute");
        element.properties["attr.data-slot"] = std::string("dotgraph-node");
        element.properties["attr.data-node-id"] = node.id;
        element.properties["attr.data-shape"] = std::string(shape_name(node.shape));
        element.properties["attr.data-dot-color"] = node.color;
        element.properties["attr.data-dot-fill"] = node.fillcolor;
        element.properties["attr.data-dot-font-color"] = node.fontcolor;
        element.properties["attr.data-dot-style"] = node.style;
        element.properties["var.dot-fill"] = node.fillcolor;
        element.properties["var.dot-stroke"] = node.color;
        element.properties["var.dot-text"] = node.fontcolor;
        auto p = dot_bounds(
            static_cast<float>(top_left.x), static_cast<float>(top_left.y),
            width, height);
        p.background_color = parse_dot_color(
            node.fillcolor, gUIkits::graphics::Color(0.91f, 0.91f, 1.0f));
        const float pen_width = std::max(
            parse_finite_float(node.extra, "penwidth", kDefaultStrokeWidth) *
                transform.scale, 0.5f);
        set_border(p, parse_dot_color(
                       node.color, gUIkits::graphics::Color(0.29f, 0.33f, 0.39f)),
                   pen_width, resolve_border_style(node.style));
        p.border_radius =
            (node.shape == DG_SHAPE_ELLIPSE || node.shape == DG_SHAPE_CIRCLE ||
             node.shape == DG_SHAPE_DOUBLECIRCLE)
                ? std::min(width, height) * 0.5f : 0.0f;
        p.opacity = std::clamp(
            parse_finite_float(node.extra, "opacity", 1.0f), 0.0f, 1.0f);
        p.z_index = 2;
        element.presentation = std::move(p);
        float label_x = 0, label_y = 0;
        switch (node.shape) {
        case DG_SHAPE_TRIANGLE: label_y = height * 0.36f; break;
        case DG_SHAPE_CYLINDER: label_y = height * 0.42f; break;
        case DG_SHAPE_FOLDER: label_y = height * 0.20f; break;
        case DG_SHAPE_COMPONENT: label_x = width * 0.14f; break;
        default: break;
        }
        for (std::size_t i = 0; i < fields.size(); ++i) {
            const float field_width = (width - label_x) / fields.size();
            auto label = make_label_definition(
                "dot-node-label", fields[i], label_x + i * field_width, label_y, field_width, height - label_y,
                options.font_family, options.font_size * transform.scale,
                parse_dot_color(node.fontcolor,
                                gUIkits::graphics::Color(0.12f, 0.16f, 0.22f)));
            label.properties["attr.aria-hidden"] = std::string("true");
            element.children.push_back(std::move(label));
        }
        root.children.push_back(std::move(element));
    }

    // Whole-tree validation (limits, ids, typed style) and all registered
    // Widget factories happen before a single Box ownership commit.
    auto compiled = gUIkits::compile_ui_definition(std::move(definition));
    if (!compiled) {
        throw std::invalid_argument(
            "DOT native UI definition rejected: " + compiled.error.message);
    }
    const auto registry = dotgraph_registry(catalog);
    gUIkits::UiMountOptions mount;
    mount.mode = gUIkits::UiMountMode::DetachedFragment;
    mount.id_policy = gUIkits::UiIdPolicy::Global; // preserve #node-B selectors
    mount.required_slots = {"dotgraph"};
    auto installed = gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry, mount);
    if (!installed) {
        throw std::invalid_argument(
            "DOT native UI assembly rejected: " + installed.error.message);
    }
    return installed.tree.root;
}


} // namespace dotgraph
