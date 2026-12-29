#include "flowchart_layout.h"
#include "flowchart_renderer.h"
#include "flowchart/flowchart_parser_wrapper.h"
#include "flowchart_curve.h"
#include "flowchart/flowchart_ast.h"
#include <map>
#include <vector>
#include <string>
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <iostream>
#include <queue>
#include <deque>
#include <unordered_map>
#include <stdexcept>
#include <charconv>
#include <cmath>
#include <locale>
#include <string_view>
#include <iterator>
#include <limits>
#include <mustache.h>
#include "flowchart_template.h"
namespace mermaid {
namespace flowchart {

namespace {
struct EdgeStyle {
    std::string stroke;
    double width = -1.0;
};

static std::string trim_style(const char* text) {
    const std::string value = text ? text : "";
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    return value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}

static bool supported_stroke(const std::string& value) {
    if (value.empty()) return false;
    if (value.front() == '#') {
        const auto n = value.size() - 1;
        if (n != 3 && n != 4 && n != 6 && n != 8) return false;
        return std::all_of(value.begin() + 1, value.end(), [](unsigned char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        });
    }
    std::string lower = value;
    for (char& c : lower) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        else if (c < 'a' || c > 'z') return false;
    }
    // CSS named-color vocabulary, plus SVG paint and inherited-color keywords.
    // Functions/URLs/custom properties are outside this initial render profile.
    static constexpr std::string_view names[] = {
        "aliceblue", "antiquewhite", "aqua", "aquamarine", "azure", "beige",
        "bisque", "black", "blanchedalmond", "blue", "blueviolet", "brown",
        "burlywood", "cadetblue", "chartreuse", "chocolate", "coral", "cornflowerblue",
        "cornsilk", "crimson", "currentcolor", "cyan", "darkblue", "darkcyan",
        "darkgoldenrod", "darkgray", "darkgreen", "darkgrey", "darkkhaki", "darkmagenta",
        "darkolivegreen", "darkorange", "darkorchid", "darkred", "darksalmon", "darkseagreen",
        "darkslateblue", "darkslategray", "darkslategrey", "darkturquoise", "darkviolet", "deeppink",
        "deepskyblue", "dimgray", "dimgrey", "dodgerblue", "firebrick", "floralwhite",
        "forestgreen", "fuchsia", "gainsboro", "ghostwhite", "gold", "goldenrod",
        "gray", "green", "greenyellow", "grey", "honeydew", "hotpink",
        "indianred", "indigo", "ivory", "khaki", "lavender", "lavenderblush",
        "lawngreen", "lemonchiffon", "lightblue", "lightcoral", "lightcyan", "lightgoldenrodyellow",
        "lightgray", "lightgreen", "lightgrey", "lightpink", "lightsalmon", "lightseagreen",
        "lightskyblue", "lightslategray", "lightslategrey", "lightsteelblue", "lightyellow", "lime",
        "limegreen", "linen", "magenta", "maroon", "mediumaquamarine", "mediumblue",
        "mediumorchid", "mediumpurple", "mediumseagreen", "mediumslateblue", "mediumspringgreen", "mediumturquoise",
        "mediumvioletred", "midnightblue", "mintcream", "mistyrose", "moccasin", "navajowhite",
        "navy", "none", "oldlace", "olive", "olivedrab", "orange",
        "orangered", "orchid", "palegoldenrod", "palegreen", "paleturquoise", "palevioletred",
        "papayawhip", "peachpuff", "peru", "pink", "plum", "powderblue",
        "purple", "rebeccapurple", "red", "rosybrown", "royalblue", "saddlebrown",
        "salmon", "sandybrown", "seagreen", "seashell", "sienna", "silver",
        "skyblue", "slateblue", "slategray", "slategrey", "snow", "springgreen",
        "steelblue", "tan", "teal", "thistle", "tomato", "transparent",
        "turquoise", "violet", "wheat", "white", "whitesmoke", "yellow",
        "yellowgreen",
    };
    return std::binary_search(std::begin(names), std::end(names), std::string_view(lower));
}

static void apply_style(EdgeStyle& result, const FlowchartStyle* style) {
    for (; style; style = style->next) {
        const auto key = trim_style(style->key);
        const auto value = trim_style(style->value);
        if (key == "stroke") {
            if (!supported_stroke(value))
                throw std::invalid_argument("flowchart: unsupported stroke color");
            result.stroke = value;
        } else if (key == "stroke-width") {
            std::string number = value;
            if (number.size() >= 2 && number.substr(number.size() - 2) == "px")
                number.resize(number.size() - 2);
            std::istringstream stream(number);
            stream.imbue(std::locale::classic());
            double width;
            if (!(stream >> width) || !std::isfinite(width) || width < 0)
                throw std::invalid_argument("flowchart: invalid stroke width");
            stream >> std::ws;
            if (!stream.eof())
                throw std::invalid_argument("flowchart: unsupported stroke width unit");
            result.width = width;
        } else if (key != "fill" || value != "none") {
            throw std::invalid_argument("flowchart: unsupported linkStyle property");
        }
    }
}

static std::vector<EdgeStyle> resolve_edge_styles(const FlowchartDiagram* diagram) {
    std::size_t count = 0;
    for (auto* edge = diagram->edges; edge; edge = edge->next) ++count;
    const FlowchartStyle* defaults = nullptr;
    std::vector<const FlowchartStyle*> indexed(count, nullptr);
    for (auto* rule = diagram->link_styles; rule; rule = rule->next) {
        const auto index = trim_style(rule->index);
        if (index == "default") {
            defaults = rule->styles;
        } else {
            std::size_t ordinal = 0;
            const auto parsed = std::from_chars(index.data(), index.data() + index.size(), ordinal);
            if (parsed.ec != std::errc{} || parsed.ptr != index.data() + index.size() || ordinal >= count)
                throw std::invalid_argument("flowchart: linkStyle index outside declared edges");
            // Mermaid 11.12.0 replaces a previous indexed rule as a whole;
            // it then overlays the final indexed rule on the final default.
            indexed[ordinal] = rule->styles;
        }
    }
    EdgeStyle base;
    apply_style(base, defaults);
    std::vector<EdgeStyle> result(count, base);
    for (std::size_t i = 0; i < count; ++i) apply_style(result[i], indexed[i]);
    return result;
}

static void set_edge_style(RenderedEdge& edge, const FlowchartEdge* parsed, std::size_t ordinal,
                           const std::vector<EdgeStyle>& styles) {
    edge.declaration_index = ordinal;
    const auto* id = flowchart_edge_get_id(parsed);
    const auto* selected = flowchart_edge_get_curve(parsed);
    if (selected && (!*selected || !curve::supported(selected)))
        throw std::invalid_argument("flowchart: unsupported named curve");
    edge.id = id ? id : "";
    edge.curve = selected ? selected : "";
    edge.stroke = styles.at(ordinal).stroke;
    edge.stroke_width = styles.at(ordinal).width;
}
} // namespace

class FlowchartRenderer::Impl {
public:
    LayoutSnapshot layout(const FlowchartDiagram* diagram, double node_gap, double layer_gap) {
        if (!diagram || !diagram->nodes) return {};
        const auto styles = resolve_edge_styles(diagram);
        if (diagram->layout_mode == FC_LAYOUT_LEGACY) {
            return layout_legacy(diagram, styles);
        }
        return layout_professional(diagram, styles, node_gap, layer_gap);
    }

private:
    LayoutSnapshot layout_legacy(const FlowchartDiagram* diagram, const std::vector<EdgeStyle>& styles) {
        LayoutSnapshot snapshot;
        std::map<std::string, FlowchartNode*> node_registry;
        std::vector<FlowchartNode*> all_nodes;

        for (auto* n = diagram->nodes; n; n = n->next) {
            node_registry[n->id] = n;
            all_nodes.push_back(n);
        }

        std::map<std::string, int> levels;
        std::queue<std::string> q;
        std::map<std::string, std::vector<std::string>> adj;
        std::map<std::string, int> in_degree;
        
        for (auto* n : all_nodes) in_degree[n->id] = 0;
        for (auto* e = diagram->edges; e; e = e->next) {
            adj[e->from].push_back(e->to);
            in_degree[e->to]++;
        }

        for (auto* n : all_nodes) {
            if (in_degree[n->id] == 0) {
                q.push(n->id);
                levels[n->id] = 0;
            }
        }

        if (q.empty() && !all_nodes.empty()) {
            q.push(all_nodes[0]->id);
            levels[all_nodes[0]->id] = 0;
        }

        int max_level = 0;
        while (!q.empty()) {
            std::string u = q.front();
            q.pop();

            for (const auto& v : adj[u]) {
                if (levels.find(v) == levels.end()) {
                    levels[v] = levels[u] + 1;
                    max_level = std::max(max_level, levels[v]);
                    q.push(v);
                }
            }
        }

        for (auto* n : all_nodes) {
            if (levels.find(n->id) == levels.end()) levels[n->id] = 0;
        }

        std::vector<std::vector<std::string>> layer_groups(max_level + 1);
        for (auto const& [id, level] : levels) {
            layer_groups[level].push_back(id);
        }

        const float NODE_WIDTH = 130.0f;
        const float NODE_HEIGHT = 60.0f;
        const float HORIZ_GAP = 70.0f;
        const float VERT_GAP = 110.0f;

        std::map<std::string, std::pair<float, float>> coords;

        for (int l = 0; l <= max_level; ++l) {
            if (layer_groups[l].empty()) continue;
            float total_w = (float)layer_groups[l].size() * NODE_WIDTH + (float)(layer_groups[l].size() - 1) * HORIZ_GAP;
            float start_x = -total_w / 2.0f;

            for (size_t i = 0; i < layer_groups[l].size(); ++i) {
                std::string id = layer_groups[l][i];
                float x = start_x + (float)i * (NODE_WIDTH + HORIZ_GAP);
                float y = (float)l * (NODE_HEIGHT + VERT_GAP);
                coords[id] = {x, y};

                RenderedNode rn;
                rn.id = id;
                rn.text = node_registry[id]->label ? node_registry[id]->label : id;
                rn.x = (double)x;
                rn.y = (double)y;
                rn.width = (double)NODE_WIDTH;
                rn.height = (double)NODE_HEIGHT;
                rn.shape = node_registry[id]->shape;
                snapshot.nodes.push_back(rn);
            }
        }

        std::size_t ordinal = 0;
        for (auto* e = diagram->edges; e; e = e->next, ++ordinal) {
            if (coords.count(e->from) && coords.count(e->to)) {
                RenderedEdge re;
                set_edge_style(re, e, ordinal, styles);
                re.source_id = e->from;
                re.target_id = e->to;
                re.label = e->label ? e->label : "";
                auto start = coords[e->from];
                auto end = coords[e->to];
                re.points.push_back({(double)start.first + NODE_WIDTH/2, (double)start.second + NODE_HEIGHT});
                re.points.push_back({(double)end.first + NODE_WIDTH/2, (double)end.second});
                snapshot.edges.push_back(re);
            }
        }

        return snapshot;
    }

    LayoutSnapshot layout_professional(const FlowchartDiagram* diagram, const std::vector<EdgeStyle>& styles,
                                       double node_gap, double layer_gap) {
        LayoutSnapshot snapshot;
        std::vector<FlowchartNode*> nodes;
        std::unordered_map<std::string, size_t> index_of;

        for (auto* n = diagram->nodes; n; n = n->next) {
            index_of[n->id] = nodes.size();
            nodes.push_back(n);
        }

        const double DEFAULT_W = 130.0;
        const double DEFAULT_H = 60.0;

        const size_t ncount = nodes.size();
        std::vector<double> widths(ncount, DEFAULT_W);
        std::vector<double> heights(ncount, DEFAULT_H);

        for (size_t i = 0; i < ncount; ++i) {
            if (nodes[i]->layout_width > 0) widths[i] = nodes[i]->layout_width;
            if (nodes[i]->layout_height > 0) heights[i] = nodes[i]->layout_height;
        }

        // Per-chart AST and direction policy are isolated in this adapter.
        const auto placement =
            place_flowchart_nodes(diagram, nodes, index_of, widths, heights, node_gap, layer_gap);
        std::vector<std::pair<double, double>> coords(ncount);
        for (size_t i = 0; i < ncount; ++i)
            coords[i] = {placement.nodes[i].x, placement.nodes[i].y};

        for (size_t i = 0; i < ncount; ++i) {
            RenderedNode rn;
            rn.id = nodes[i]->id;
            rn.text = nodes[i]->label ? nodes[i]->label : nodes[i]->id;
            rn.x = coords[i].first;
            rn.y = coords[i].second;
            rn.width = widths[i];
            rn.height = heights[i];
            rn.shape = nodes[i]->shape;
            snapshot.nodes.push_back(rn);
        }

        // Explicit route mode is handled by the Mermaid-owned native adapter.
        // No arbitrary straight-line fallback is allowed on solver failure.
        const auto paths = route_flowchart_edges(diagram, index_of, placement);
        size_t i = 0;
        for (auto* edge = diagram->edges; edge; edge = edge->next, ++i) {
            RenderedEdge re;
            set_edge_style(re, edge, i, styles);
            re.source_id = edge->from;
            re.target_id = edge->to;
            re.label = edge->label ? edge->label : "";
            for (const auto& p : paths.edges[i].points)
                re.points.push_back({p.x, p.y});
            snapshot.edges.push_back(std::move(re));
        }
        return snapshot;
    }
};

FlowchartRenderer::FlowchartRenderer() : pimpl(std::make_unique<Impl>()) {}
FlowchartRenderer::~FlowchartRenderer() = default;

LayoutSnapshot FlowchartRenderer::layout(const FlowchartDiagram* diagram) {
    return layout(diagram, 70.0, 110.0);
}

LayoutSnapshot FlowchartRenderer::layout(const FlowchartDiagram* diagram, double node_gap, double layer_gap) {
    if (!std::isfinite(node_gap) || !std::isfinite(layer_gap) || node_gap < 0 || layer_gap < 0)
        throw std::invalid_argument("flowchart: spacing must be finite and nonnegative");
    return pimpl->layout(diagram, node_gap, layer_gap);
}

Point RenderedEdge::midpoint() const {
    if (points.empty()) return {};
    double length = 0.0;
    for (std::size_t i = 1; i < points.size(); ++i)
        length += std::hypot(points[i].x - points[i - 1].x, points[i].y - points[i - 1].y);

    double remaining = length / 2.0;
    for (std::size_t i = 1; i < points.size(); ++i) {
        const auto& a = points[i - 1];
        const auto& b = points[i];
        const double segment = std::hypot(b.x - a.x, b.y - a.y);
        if (segment > 0.0 && segment >= remaining) {
            const double t = remaining / segment;
            return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
        }
        remaining -= segment;
    }
    return points.front();
}

// --- Mustache Rendering Logic ---

namespace {



enum class ProxyType { Root, NodesList, EdgesList, Node, Edge, Value };

struct MustacheProxy {
    ProxyType type;
    const LayoutSnapshot* snapshot;
    size_t index = 0;
    double ox = 0;
    double oy = 0;
    mutable std::string val_str; 
};

struct ProviderPool {
    std::vector<std::unique_ptr<MustacheProxy>> storage;
    std::vector<std::vector<curve::Command>> paths;
    MustacheProxy* create(ProxyType t, const LayoutSnapshot* s, size_t i = 0, double x = 0, double y = 0) {
        storage.push_back(std::make_unique<MustacheProxy>(MustacheProxy{t, s, i, x, y}));
        return storage.back().get();
    }
};

static std::string format_double(double v) {
    std::stringstream ss;
    ss.imbue(std::locale::classic());
    ss << std::fixed << std::setprecision(2);
    ss << v;
    std::string s = ss.str();
    s.erase(s.find_last_not_of('0') + 1, std::string::npos);
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}

static std::string format_number(double width) {
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << std::setprecision(std::numeric_limits<double>::max_digits10) << width;
    return stream.str();
}

static void* get_root(void* data) {
    return static_cast<ProviderPool*>(data)->storage[0].get();
}

static void* get_child_by_name(void* node, const char* name, size_t size, void* data) {
    if (!node) return nullptr;
    auto* proxy = static_cast<const MustacheProxy*>(node);
    auto* pool = static_cast<ProviderPool*>(data);
    const auto& opt = proxy->snapshot->options;
    std::string key(name, size);

    auto create_val = [&](const std::string& v) {
        auto* p = pool->create(ProxyType::Value, proxy->snapshot);
        p->val_str = v;
        return (void*)p;
    };

    if (proxy->type == ProxyType::Root) {
        if (key == "width") return create_val(format_double(proxy->snapshot->total_width));
        if (key == "height") return create_val(format_double(proxy->snapshot->total_height));
        if (key == "background_color") return create_val(opt.background_color);
        if (key == "line_color") return create_val(opt.line_color);
        if (key == "line_width") return create_val(format_double(opt.line_width));
        if (key == "primary_color") return create_val(opt.primary_color);
        if (key == "primary_color_alt") return create_val(opt.primary_color);
        if (key == "text_color") return create_val(opt.text_color);
        if (key == "font_family") return create_val(opt.font_family);
        if (key == "font_size") return create_val(format_double(opt.font_size));
        if (key == "nodes") return pool->create(ProxyType::NodesList, proxy->snapshot, 0, proxy->ox, proxy->oy);
        if (key == "edges") return pool->create(ProxyType::EdgesList, proxy->snapshot, 0, proxy->ox, proxy->oy);
    } else if (proxy->type == ProxyType::Node) {
        const auto& n = proxy->snapshot->nodes[proxy->index];
        if (key == "id") return create_val(n.id);
        if (key == "label") return create_val(n.text);
        if (key == "rect_x") return create_val(format_double(n.x + proxy->ox));
        if (key == "rect_y") return create_val(format_double(n.y + proxy->oy));
        if (key == "x") return create_val(format_double(n.x + proxy->ox + n.width / 2));
        if (key == "y") return create_val(format_double(n.y + proxy->oy + n.height / 2));
        if (key == "width") return create_val(format_double(n.width));
        if (key == "height") return create_val(format_double(n.height));
        
        bool is_diamond = (n.shape == FC_SHAPE_RHOMBUS || n.shape == FC_SHAPE_DIAMOND || n.shape == FC_SHAPE_HEXAGON);
        bool is_circle = (n.shape == FC_SHAPE_CIRCLE || n.shape == FC_SHAPE_DOUBLECIRCLE || n.shape == FC_SHAPE_ROUND);

        double text_offset = is_diamond ? 4.0 : 1.0;
        if (key == "text_y_node") return create_val(format_double(n.y + proxy->oy + n.height / 2 + text_offset));
        
        if (key == "shape_diamond") return is_diamond ? (void*)node : nullptr;
        if (key == "shape_circle") return is_circle ? (void*)node : nullptr;
        if (key == "shape_rect") return (!is_diamond && !is_circle) ? (void*)node : nullptr;
        
        if (key == "points_str" && is_diamond) {
            double cx = n.x + proxy->ox + n.width / 2;
            double cy = n.y + proxy->oy + n.height / 2;
            std::stringstream ss;
            ss << format_double(cx) << "," << format_double(n.y + proxy->oy) << " "
               << format_double(n.x + proxy->ox + n.width) << "," << format_double(cy) << " "
               << format_double(cx) << "," << format_double(n.y + proxy->oy + n.height) << " "
               << format_double(n.x + proxy->ox) << "," << format_double(cy);
            return create_val(ss.str());
        }
        if (key == "radius") return create_val(format_double(std::min(n.width, n.height) / 2));
    } else if (proxy->type == ProxyType::Edge) {
        const auto& e = proxy->snapshot->edges[proxy->index];
        if (key == "edge_id") return create_val(e.id);
        if (key == "edge_curve") return create_val(e.curve);
        if (key == "edge_index") return create_val(std::to_string(e.declaration_index));
        if (key == "edge_marker_id") return create_val("arrowhead-" + std::to_string(proxy->index));
        if (key == "edge_line_color") return create_val(e.stroke.empty() ? opt.line_color : e.stroke);
        if (key == "edge_line_width") return create_val(format_number(e.stroke_width < 0 ? opt.line_width : e.stroke_width));
        if (key == "path_d") {
            std::stringstream ss;
            for (const auto& c : pool->paths.at(proxy->index)) {
                ss << c.kind;
                for (std::size_t i = 0; i < c.size(); ++i) {
                    ss << format_number(c.points[i].x + proxy->ox) << ' '
                       << format_number(c.points[i].y + proxy->oy) << ' ';
                }
            }
            return create_val(ss.str());
        }
        if (key == "label") return create_val(e.label);
        if (key == "has_label") return !e.label.empty() ? (void*)node : nullptr;
        if (e.points.size() >= 2) {
            const auto mid = e.midpoint();
            const double mx = mid.x + proxy->ox;
            const double my = mid.y + proxy->oy;
            double visualCols = 0.0;
            for (std::size_t bi = 0; bi < e.label.size();) {
                const unsigned char ch = static_cast<unsigned char>(e.label[bi]);
                if (ch < 0x80) { visualCols += 1.0; bi += 1; }
                else if ((ch & 0xE0) == 0xC0) { visualCols += 1.0; bi += 2; }
                else if ((ch & 0xF0) == 0xE0) { visualCols += 1.85; bi += 3; }
                else { visualCols += 1.85; bi += 4; }
            }
            const double rectW = visualCols * 8.0 + 12.0;
            if (key == "label_x") return create_val(format_double(mx));
            if (key == "label_y") return create_val(format_double(my));
            if (key == "label_rect_w") return create_val(format_double(rectW));
            if (key == "label_rect_h") return create_val("20");
            if (key == "label_rect_x") return create_val(format_double(mx - rectW / 2.0));
            if (key == "label_rect_y") return create_val(format_double(my - 10.0));
        }
    }

    return nullptr;
}

static void* get_child_by_index(void* node, unsigned index, void* data) {
    if (!node) return nullptr;
    auto* proxy = static_cast<MustacheProxy*>(node);
    auto* pool = static_cast<ProviderPool*>(data);

    if (proxy->type == ProxyType::NodesList && index < proxy->snapshot->nodes.size()) {
        return pool->create(ProxyType::Node, proxy->snapshot, index, proxy->ox, proxy->oy);
    }
    if (proxy->type == ProxyType::EdgesList && index < proxy->snapshot->edges.size()) {
        return pool->create(ProxyType::Edge, proxy->snapshot, index, proxy->ox, proxy->oy);
    }
    if ((proxy->type == ProxyType::Node || proxy->type == ProxyType::Edge) && index == 0) {
        return node;
    }
    return nullptr;
}

static int dump(void* node, int (*out)(const char*, size_t, void*), void* rdata, void*) {
    if (!node) return 0;
    auto* proxy = static_cast<MustacheProxy*>(node);
    if (proxy->type != ProxyType::Value) return out("1", 1, rdata);
    return out(proxy->val_str.c_str(), proxy->val_str.length(), rdata);
}

static int out_verbatim(const char *output, size_t size, void *data) {
    if (!output || size == 0) return 0;
    static_cast<std::stringstream*>(data)->write(output, size);
    return 0;
}

static int out_escaped(const char *output, size_t size, void *data) {
    if (!output || size == 0) return 0;
    auto* ss = static_cast<std::stringstream*>(data);
    for (size_t i = 0; i < size; i++) {
        switch (output[i]) {
            case '<': *ss << "&lt;"; break;
            case '>': *ss << "&gt;"; break;
            case '&': *ss << "&amp;"; break;
            case '\"': *ss << "&quot;"; break;
            case '\'': *ss << "&apos;"; break;
            default: ss->put(output[i]);
        }
    }
    return 0;
}

} // anon namespace

std::string FlowchartRenderer::to_svg(const LayoutSnapshot& snapshot) {
    double min_x = 0, min_y = 0, max_x = 0, max_y = 0;
    bool has_nodes = !snapshot.nodes.empty();
    bool first = true;
    for (const auto& node : snapshot.nodes) {
        if (first) {
            min_x = node.x; min_y = node.y;
            max_x = node.x + node.width; max_y = node.y + node.height;
            first = false;
        } else {
            min_x = std::min(min_x, node.x);
            min_y = std::min(min_y, node.y);
            max_x = std::max(max_x, node.x + node.width);
            max_y = std::max(max_y, node.y + node.height);
        }
    }

    // Include cubic controls as a conservative bound for curve overshoot.
    ProviderPool pool;
    for (const auto& edge : snapshot.edges) {
        auto commands = curve::interpolate(edge.points, edge.curve);
        if (!edge.curve.empty() && edge.curve != "linear")
            curve::check_obstacles(commands, snapshot.nodes);
        for (const auto& c : commands) for (std::size_t i = 0; i < c.size(); ++i) {
            const auto p = c.points[i];
            min_x = std::min(min_x, p.x); min_y = std::min(min_y, p.y);
            max_x = std::max(max_x, p.x); max_y = std::max(max_y, p.y);
        }
        pool.paths.push_back(std::move(commands));
    }

    LayoutSnapshot mutable_snapshot = snapshot;
    if (mutable_snapshot.total_width <= 0) {
        mutable_snapshot.total_width = (has_nodes || !snapshot.edges.empty()) ? (max_x - min_x + 100) : 200;
    }
    if (mutable_snapshot.total_height <= 0) {
        mutable_snapshot.total_height = (has_nodes || !snapshot.edges.empty()) ? (max_y - min_y + 100) : 200;
    }
    
    double offset_x = -min_x + 50;
    double offset_y = -min_y + 50;

    if (!std::isfinite(mutable_snapshot.total_width) || !std::isfinite(mutable_snapshot.total_height) ||
        !std::isfinite(offset_x) || !std::isfinite(offset_y))
        throw std::invalid_argument("flowchart: nonfinite SVG extent");
    for (const auto& path : pool.paths) for (const auto& c : path)
        for (std::size_t i = 0; i < c.size(); ++i)
            if (!std::isfinite(c.points[i].x + offset_x) || !std::isfinite(c.points[i].y + offset_y))
                throw std::invalid_argument("flowchart: curve translation overflow");

    pool.create(ProxyType::Root, &mutable_snapshot, 0, offset_x, offset_y);

    MUSTACHE_RENDERER renderer = { out_verbatim, out_escaped };
    MUSTACHE_DATAPROVIDER provider = { dump, get_root, get_child_by_name, get_child_by_index, nullptr };
    
    std::stringstream ss;
    const char* tpl_str = get_svg_template();
    MUSTACHE_TEMPLATE* t = mustache_compile(tpl_str, strlen(tpl_str), nullptr, nullptr, 0);
    if (!t) throw std::runtime_error("Failed to compile the flowchart SVG template");
    const int process_result = mustache_process(t, &renderer, &ss, &provider, &pool);
    mustache_release(t);
    if (process_result != 0) throw std::runtime_error("Failed to render the flowchart SVG template");

    return ss.str();
}

} // namespace flowchart
} // namespace mermaid
