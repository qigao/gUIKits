#include <infographic/ir/scene_ir.h>
#include "glayout/graph.h"
#include "glayout/tidy_tree.h"
#include <stdexcept>
#include "glayout/layered.h"

#include <algorithm>
#include <unordered_map>

namespace flex::modules::infographic {

namespace {

struct FlattenedItem {
    const DataItem* item = nullptr;
    std::string stable_id;
    WrappedTextBlock label_blk;
    WrappedTextBlock desc_blk;
};

void flatten_items_to_graph(const std::vector<std::unique_ptr<DataItem>>& list,
                            const std::size_t* parent_idx,
                            const TextMeasurer& measurer,
                            std::vector<FlattenedItem>& flat,
                            std::unordered_map<std::string, std::size_t>& id_map,
                            glayout::Graph& g)
{
    const TextStyle label_st{14.0f, 1.35f, true};
    const TextStyle desc_st{12.0f, 1.40f, false};
    constexpr float kMaxNodeTextW = 168.0f;
    constexpr float kPadX = 18.0f, kPadY = 14.0f;

    for (const auto& ptr : list) {
        if (!ptr) continue;
        const std::size_t cur_idx = flat.size();
        std::string sid = ptr->get_prop("id");
        if (sid.empty()) {
            sid = !ptr->label.empty() ? ptr->label : ("_node_" + std::to_string(cur_idx));
        }
        if (id_map.find(sid) != id_map.end()) {
            sid += "#" + std::to_string(cur_idx);
        }
        id_map[sid] = cur_idx;

        auto lbl = measurer.layout_paragraph(ptr->label, label_st, kMaxNodeTextW);
        WrappedTextBlock dsc{};
        if (ptr->desc && !ptr->desc->empty()) {
            dsc = measurer.layout_paragraph(*ptr->desc, desc_st, kMaxNodeTextW);
        }

        const double box_w = std::max<double>(120.0, std::max(lbl.max_line_width, dsc.max_line_width) + 2.0f * kPadX);
        const double box_h = std::max<double>(48.0, lbl.total_height + (dsc.lines.empty() ? 0.0f : (6.0f + dsc.total_height)) + 2.0f * kPadY);

        g.nodes.push_back(glayout::Node{sid, box_w, box_h});
        flat.push_back(FlattenedItem{ptr.get(), sid, std::move(lbl), std::move(dsc)});

        if (parent_idx != nullptr) {
            g.edges.push_back(glayout::Edge{*parent_idx, cur_idx});
        }
        if (!ptr->children.empty()) {
            flatten_items_to_graph(ptr->children, &cur_idx, measurer, flat, id_map, g);
        }
    }
}

void append_symbolic_edges(const std::vector<FlattenedItem>& flat,
                           const std::unordered_map<std::string, std::size_t>& id_map,
                           glayout::Graph& g)
{
    static constexpr const char* kEdgeProps[] = {"next", "to", "yes", "no"};
    for (std::size_t src = 0; src < flat.size(); ++src) {
        for (const char* key : kEdgeProps) {
            const std::string target_name = flat[src].item->get_prop(key);
            if (target_name.empty()) continue;
            if (auto it = id_map.find(target_name); it != id_map.end()) {
                g.edges.push_back(glayout::Edge{src, it->second});
            }
        }
    }
    if (g.edges.empty() && flat.size() > 1) {
        for (std::size_t i = 0; i + 1 < flat.size(); ++i) {
            g.edges.push_back(glayout::Edge{i, i + 1});
        }
    }
}

} // namespace

InfographicSceneIR build_glayout_topology_scene(const UnifiedInfographic& model,
                                                const TemplateDescriptor& desc,
                                                const Theme& theme,
                                                const TextMeasurer& measurer,
                                                float requested_width, bool show_title)
{
    glayout::Graph graph;
    std::vector<FlattenedItem> flat;
    std::unordered_map<std::string, std::size_t> id_map;
    flatten_items_to_graph(model.items, nullptr, measurer, flat, id_map, graph);
    const bool tree = desc.layout == LayoutType::Tree || desc.layout == LayoutType::BilateralTree;
    if (!tree) append_symbolic_edges(flat, id_map, graph);

    glayout::Options opt{};
    opt.direction = (desc.orientation == FlowOrientation::Horizontal ||
                     desc.orientation == FlowOrientation::LeftRight ||
                     model.template_type == TemplateType::FlowchartUserJourney)
                        ? glayout::Direction::LeftToRight
                        : glayout::Direction::TopToBottom;
    opt.node_gap  = 36.0;
    opt.layer_gap = 64.0;

    glayout::Layout solved;
    const bool horizontal = opt.direction == glayout::Direction::LeftToRight;
    if (tree) {
        glayout::Tree forest;
        for (const auto& n : graph.nodes)
            forest.nodes.push_back({n.id, horizontal ? n.height : n.width,
                                    horizontal ? n.width : n.height});
        for (const auto& e : graph.edges) forest.nodes[e.target].parent = e.source;
        glayout::TidyTreeLayout result;
        const auto status = glayout::layout_tidy_tree(forest, result);
        if (!status) throw std::invalid_argument("Infographic tree: " + status.message);
        solved.width = horizontal ? result.height : result.width;
        solved.height = horizontal ? result.width : result.height;
        for (const auto& n : result.nodes)
            solved.nodes.push_back({horizontal ? n.y : n.x, horizontal ? n.x : n.y,
                                    horizontal ? n.height : n.width, horizontal ? n.width : n.height});
    } else {
        const auto status = glayout::layout_layered(graph, solved, opt);
        if (!status) throw std::invalid_argument("Infographic graph: " + status.message);
    }

    InfographicSceneIR scene{};
    const bool is_dark = (theme.preset == "dark");
    scene.background = is_dark ? ColorRGBA{0.09f, 0.10f, 0.14f, 1.0f}
                               : ColorRGBA{0.98f, 0.99f, 1.00f, 1.0f};

    constexpr float kMargin = 32.0f;
    const float header_h = emit_scene_title_header(
        scene, model, theme, measurer,
        std::max(requested_width, static_cast<float>(solved.width) + 2.0f * kMargin), show_title);
    const float offset_x = std::max(kMargin, (scene.width - static_cast<float>(solved.width)) * 0.5f);
    const float offset_y = header_h + 12.0f;

    for (const glayout::Edge& e : graph.edges) {
        const glayout::PlacedNode& s = solved.nodes[e.source];
        const glayout::PlacedNode& t = solved.nodes[e.target];
        ScenePath edge_node{};
        const float sx = offset_x + static_cast<float>(s.x + s.width * (horizontal ? 1 : 0.5));
        const float sy = offset_y + static_cast<float>(s.y + s.height * (horizontal ? 0.5 : 1));
        const float tx = offset_x + static_cast<float>(t.x + t.width * (horizontal ? 0 : 0.5));
        const float ty = offset_y + static_cast<float>(t.y + t.height * (horizontal ? 0.5 : 0));
        edge_node.path.move_to(sx, sy);
        if (desc.connector == ConnectorStyle::StraightLine)
            edge_node.path.line_to(tx, ty);
        else if (horizontal)
            edge_node.path.cubic_to((sx + tx) / 2, sy, (sx + tx) / 2, ty, tx, ty);
        else
            edge_node.path.cubic_to(sx, (sy + ty) / 2, tx, (sy + ty) / 2, tx, ty);
        edge_node.stroke = StrokeSpec{ColorRGBA{0.38f, 0.43f, 0.52f, 0.9f}, 1.8f, {}, true, true};
        edge_node.marker_end = (desc.connector == ConnectorStyle::Arrow) ? MarkerKind::ArrowHead : MarkerKind::None;
        scene.nodes.push_back(std::move(edge_node));
    }

    const TextStyle label_st{14.0f, 1.35f, true};
    const TextStyle desc_st{12.0f, 1.40f, false};

    for (std::size_t i = 0; i < solved.nodes.size(); ++i) {
        const glayout::PlacedNode& pn = solved.nodes[i];
        const float nx = offset_x + static_cast<float>(pn.x);
        const float ny = offset_y + static_cast<float>(pn.y);
        const float nw = static_cast<float>(pn.width);
        const float nh = static_cast<float>(pn.height);

        SceneRect box{};
        box.x = nx; box.y = ny; box.width = nw; box.height = nh;
        const float rad = (desc.chrome == NodeChrome::CapsuleItem) ? (nh * 0.5f) : 10.0f;
        box.radii = {rad, rad, rad, rad};
        box.fill = SolidFill{is_dark ? ColorRGBA{0.15f, 0.17f, 0.23f, 1.0f} : ColorRGBA{1.0f, 1.0f, 1.0f, 1.0f}};
        box.stroke = StrokeSpec{ColorRGBA{0.23f, 0.51f, 0.96f, 0.55f}, 1.5f};
        box.shadow = DropShadowSpec{0.0f, 4.0f, 10.0f, ColorRGBA{0.0f, 0.0f, 0.0f, 0.08f}};
        scene.nodes.push_back(std::move(box));

        scene.nodes.push_back(SceneText{
            nx + nw * 0.5f, ny + 14.0f, flat[i].label_blk, label_st,
            is_dark ? ColorRGBA{0.94f, 0.95f, 0.98f, 1.0f} : ColorRGBA{0.12f, 0.14f, 0.18f, 1.0f},
            SceneTextAlign::Center
        });
        if (!flat[i].desc_blk.lines.empty()) {
            scene.nodes.push_back(SceneText{
                nx + nw * 0.5f, ny + 14.0f + flat[i].label_blk.total_height + 6.0f,
                flat[i].desc_blk, desc_st,
                is_dark ? ColorRGBA{0.65f, 0.68f, 0.76f, 1.0f} : ColorRGBA{0.42f, 0.45f, 0.52f, 1.0f},
                SceneTextAlign::Center
            });
        }
        scene.hit_regions.push_back(HitRegion{i, nx, ny, nw, nh, flat[i].item->label, ""});
    }

    scene.height = offset_y + static_cast<float>(solved.height) + kMargin;
    return scene;
}

} // namespace flex::modules::infographic
