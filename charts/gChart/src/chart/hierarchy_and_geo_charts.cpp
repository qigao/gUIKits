#include "gChart/chart/charts.h"
#include "gChart/data/graph.h"
#include "gChart/data/tree.h"
#include "gChart/layout/layouts.h"
#include "gChart/util/color.h"
#include "gChart/util/format.h"
#include "gChart/util/layout.h"
#include "gChart/util/symbol.h"
#include "gChart/zrender/shapes.h"

#include <graphics/svg_path_format.h>

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace gChart::chart {

namespace {

zr::BoundingRect seriesAreaRect(const SeriesModel& seriesModel, const RenderContext& ctx) {
    const bool hasTitle = ctx.showTitle && !ctx.ecModel.getComponents("title").empty();
    const bool hasLegend = ctx.showLegend && !ctx.legendItems.empty();
    const float defaultTop = (hasTitle ? 48.0f : 18.0f) + (hasLegend ? 26.0f : 0.0f);
    util::BoxLayoutParams lp;
    lp.left = seriesModel.has("left", true) ? *seriesModel.getRaw("left", true) : Option(24.0);
    lp.right = seriesModel.has("right", true) ? *seriesModel.getRaw("right", true) : Option(24.0);
    lp.top = seriesModel.has("top", true) ? *seriesModel.getRaw("top", true) : Option(defaultTop);
    lp.bottom = seriesModel.has("bottom", true) ? *seriesModel.getRaw("bottom", true) : Option(24.0);
    if (seriesModel.has("width", true)) lp.width = *seriesModel.getRaw("width", true);
    if (seriesModel.has("height", true)) lp.height = *seriesModel.getRaw("height", true);
    return util::getLayoutRect(lp, ctx.width, ctx.height);
}

TreeNode* findTreemapNode(TreeNode& node, const std::string& targetId,
                          std::vector<const TreeNode*>& ancestorPath) {
    if (node.id == targetId || node.name == targetId) {
        ancestorPath.push_back(&node);
        return &node;
    }
    for (auto& ch : node.children) {
        if (auto* found = findTreemapNode(*ch, targetId, ancestorPath)) {
            if (node.name != "__root__") ancestorPath.push_back(&node);
            return found;
        }
    }
    return nullptr;
}

void emitTreemapNode(const TreeNode& node,
                     const SeriesModel& seriesModel,
                     RenderContext& ctx,
                     zr::Group& group,
                     const zr::Color& inheritedColor,
                     int baseDepth,
                     bool allowDrillDown) {
    for (std::size_t i = 0; i < node.children.size(); ++i) {
        const auto& ch = *node.children[i];
        if (ch.rect.width <= 1.0f || ch.rect.height <= 1.0f) continue;

        const int relDepth = ch.depth - baseDepth;
        zr::Color col = (relDepth <= 1)
            ? ctx.ecModel.getPaletteColor(i)
            : util::liftColor(inheritedColor, 0.12f * static_cast<float>(relDepth - 1));
        if (ch.rawItem.is_object() && ch.rawItem.contains("itemStyle") &&
            ch.rawItem["itemStyle"].is_object() && ch.rawItem["itemStyle"].contains("color")) {
            col = util::parseColor(ch.rawItem["itemStyle"].value("color", std::string{})).value_or(col);
        }

        auto* tile = group.addNew<zr::Rect>();
        tile->rx = ch.rect.x;
        tile->ry = ch.rect.y;
        tile->width = ch.rect.width;
        tile->height = ch.rect.height;
        tile->setRadius(3.0f);
        tile->z = seriesModel.z() + relDepth;
        tile->style.fill = zr::Paint::solid(ch.isLeaf() ? col : util::withAlpha(col, 0.85f));
        tile->style.stroke = zr::Paint::solid(zr::Color::White);
        tile->style.lineWidth = 1.5f;
        tile->ecData.hasDatum = true;
        tile->ecData.seriesIndex = seriesModel.seriesIndex();
        tile->ecData.dataIndex = ch.dataIndex;
        tile->ecData.dataId = ch.id;
        tile->ecData.dataName = ch.name;
        tile->ecData.seriesName = seriesModel.name();
        tile->ecData.value = ch.value;
        tile->ecData.isTreemapDrillable = allowDrillDown && !ch.isLeaf();
        applyDatumInteractionState(*tile, ctx, ch.id, seriesModel.name(), col);

        if (!ch.name.empty() && ch.rect.width > 34.0f && ch.rect.height > 18.0f) {
            auto* lbl = group.addNew<zr::Text>();
            lbl->text = ch.name;
            lbl->tx = ch.isLeaf() ? ch.rect.cx() : (ch.rect.x + 6.0f);
            lbl->ty = ch.isLeaf() ? ch.rect.cy() : (ch.rect.y + 4.0f);
            lbl->silent = true;
            lbl->z = seriesModel.z() + relDepth + 5;
            lbl->style.fontFamily = ctx.ecModel.fontFamily();
            lbl->style.fontSize = 11.0f;
            lbl->style.fontBold = !ch.isLeaf();
            lbl->style.textAlign = ch.isLeaf() ? zr::TextAlign::Center : zr::TextAlign::Left;
            lbl->style.textVerticalAlign = ch.isLeaf() ? zr::TextVerticalAlign::Middle : zr::TextVerticalAlign::Top;
            lbl->style.textFill = zr::Color::White;
            lbl->style.hasTextFill = true;
        }

        emitTreemapNode(ch, seriesModel, ctx, group, col, baseDepth, allowDrillDown);
    }
}

} // namespace

void renderFunnel(const SeriesModel& seriesModel, RenderContext& ctx) {
    const auto area = seriesAreaRect(seriesModel, ctx);
    const auto slices = layout::computeFunnelLayout(seriesModel, area);
    if (slices.empty()) return;

    const auto labelModel = seriesModel.getModel("label");
    const bool showLabel = labelModel.getBool("show", true, true);

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-funnel-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    for (const auto& sl : slices) {
        const auto& item = seriesModel.data().item(static_cast<std::size_t>(sl.dataIndex));
        const zr::Color col = item.visualColor.value_or(
            ctx.ecModel.getPaletteColor(static_cast<std::size_t>(sl.dataIndex)));

        auto* poly = group->addNew<zr::Polygon>();
        poly->points = {sl.topLeft, sl.topRight, sl.bottomRight, sl.bottomLeft};
        poly->z = seriesModel.z();
        poly->style.fill = zr::Paint::solid(col);
        poly->style.stroke = zr::Paint::solid(zr::Color::White);
        poly->style.lineWidth = 1.2f;
        poly->ecData.hasDatum = true;
        poly->ecData.seriesIndex = seriesModel.seriesIndex();
        poly->ecData.dataIndex = sl.dataIndex;
        poly->ecData.dataId = item.id;
        poly->ecData.dataName = item.name;
        poly->ecData.seriesName = item.name;
        poly->ecData.value = item.primaryValue();
        applyDatumInteractionState(*poly, ctx, item.id, item.name, col);

        if (showLabel && !item.name.empty()) {
            auto* lbl = group->addNew<zr::Text>();
            lbl->text = item.name + " (" + util::formatNumber(item.primaryValue(), 0) + ")";
            lbl->tx = sl.center.x;
            lbl->ty = sl.center.y;
            lbl->silent = true; lbl->z = seriesModel.z() + 2;
            lbl->style.fontFamily = ctx.ecModel.fontFamily();
            lbl->style.fontSize = labelModel.getFloat("fontSize", 11.5f, true);
            lbl->style.textAlign = zr::TextAlign::Center;
            lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            lbl->style.textFill = zr::Color::White;
            lbl->style.hasTextFill = true;
        }
    }
    ctx.storage.addRoot(group);
}

void renderTreemap(const SeriesModel& seriesModel, RenderContext& ctx) {
    const auto* rawData = seriesModel.getRaw("data", true);
    if (!rawData || !rawData->is_array()) return;

    auto root = Tree::fromOption(*rawData);
    if (!root || root->children.empty()) return;

    const auto bcModel = seriesModel.getModel("breadcrumb");
    const bool showBreadcrumb = bcModel.getBool("show", true, true);
    const std::string nodeClickMode = seriesModel.getString("nodeClick", "zoomToNode", true);
    const bool allowDrillDown = (nodeClickMode == "zoomToNode");

    // Resolve interactive drill-down root node and ancestor breadcrumb trail
    TreeNode* activeRoot = root.get();
    std::vector<const TreeNode*> ancestors;
    const std::string targetRootId = ctx.ecModel.treemapRootId(seriesModel.seriesIndex());
    if (!targetRootId.empty()) {
        std::vector<const TreeNode*> revPath;
        if (TreeNode* found = findTreemapNode(*root, targetRootId, revPath);
            found && !found->children.empty()) {
            activeRoot = found;
            std::reverse(revPath.begin(), revPath.end());
            ancestors = std::move(revPath);
        }
    }

    auto area = seriesAreaRect(seriesModel, ctx);
    const zr::BoundingRect layoutArea = showBreadcrumb && area.height > 48.0f
        ? zr::BoundingRect{area.x, area.y, area.width, area.height - 24.0f}
        : area;
    layout::computeTreemapLayout(*activeRoot, layoutArea, 3.0f);

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-treemap-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    emitTreemapNode(*activeRoot, seriesModel, ctx, *group, ctx.ecModel.getPaletteColor(0),
                    activeRoot->depth, allowDrillDown);

    if (showBreadcrumb) {
        struct Crumb {
            std::string targetId;
            std::string label;
            float w = 56.0f;
        };
        std::vector<Crumb> crumbs;
        const std::string rootName = seriesModel.has("name", true) ? seriesModel.name() : "Root";
        crumbs.push_back({"", rootName, (std::max)(48.0f, static_cast<float>(rootName.size()) * 6.5f + 16.0f)});
        for (const TreeNode* anc : ancestors) {
            const std::string& lblTxt = !anc->name.empty() ? anc->name : anc->id;
            crumbs.push_back({anc->id, lblTxt, (std::max)(44.0f, static_cast<float>(lblTxt.size()) * 6.5f + 16.0f)});
        }

        const float sepW = 14.0f;
        float totalW = 0.0f;
        for (std::size_t ci = 0; ci < crumbs.size(); ++ci) {
            totalW += crumbs[ci].w;
            if (ci + 1 < crumbs.size()) totalW += sepW;
        }
        float cxPos = area.cx() - totalW * 0.5f;
        const float py = layoutArea.bottom() + 4.0f;

        for (std::size_t ci = 0; ci < crumbs.size(); ++ci) {
            const auto& cr = crumbs[ci];
            const bool isCurrent = (ci + 1 == crumbs.size());
            auto* pill = group->addNew<zr::Rect>();
            pill->rx = cxPos; pill->ry = py; pill->width = cr.w; pill->height = 18.0f;
            pill->setRadius(3.0f);
            pill->silent = false;
            pill->z = seriesModel.z() + 8;
            pill->style.fill = zr::Paint::solid(isCurrent
                ? zr::Color(0.22f, 0.25f, 0.30f, 0.92f)
                : zr::Color(0.38f, 0.42f, 0.48f, 0.85f));
            pill->ecData.isTreemapBreadcrumb = true;
            pill->ecData.seriesIndex = seriesModel.seriesIndex();
            pill->ecData.dataId = cr.targetId;
            pill->ecData.dataName = cr.label;

            auto* lbl = group->addNew<zr::Text>();
            lbl->text = cr.label;
            lbl->tx = cxPos + cr.w * 0.5f; lbl->ty = py + 9.0f;
            lbl->silent = true; lbl->z = seriesModel.z() + 9;
            lbl->style.fontFamily = ctx.ecModel.fontFamily();
            lbl->style.fontSize = 10.5f;
            lbl->style.fontBold = isCurrent;
            lbl->style.textAlign = zr::TextAlign::Center;
            lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            lbl->style.textFill = zr::Color::White;
            lbl->style.hasTextFill = true;

            cxPos += cr.w;
            if (ci + 1 < crumbs.size()) {
                auto* sep = group->addNew<zr::Text>();
                sep->text = ">";
                sep->tx = cxPos + sepW * 0.5f; sep->ty = py + 9.0f;
                sep->silent = true; sep->z = seriesModel.z() + 9;
                sep->style.fontFamily = ctx.ecModel.fontFamily();
                sep->style.fontSize = 10.0f;
                sep->style.textAlign = zr::TextAlign::Center;
                sep->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
                sep->style.textFill = ctx.ecModel.axisLabelColor();
                sep->style.hasTextFill = true;
                cxPos += sepW;
            }
        }
    }

    ctx.storage.addRoot(group);
}

void renderSankey(const SeriesModel& seriesModel, RenderContext& ctx) {
    const auto* nodesOpt = seriesModel.getRaw("data", true);
    if (!nodesOpt) nodesOpt = seriesModel.getRaw("nodes", true);
    const auto* linksOpt = seriesModel.getRaw("links", true);
    if (!linksOpt) linksOpt = seriesModel.getRaw("edges", true);
    if (!nodesOpt || !linksOpt) return;

    GraphData graph = GraphData::fromOption(*nodesOpt, *linksOpt);
    if (graph.nodes.empty()) return;

    const auto area = seriesAreaRect(seriesModel, ctx);
    const std::string orient = seriesModel.getString("orient", "horizontal", true);
    const bool vertical = (orient == "vertical");
    const float nodeW = seriesModel.getFloat("nodeWidth", 18.0f, true);
    const float nodeGap = seriesModel.getFloat("nodeGap", 10.0f, true);

    if (vertical) {
        // Compute layout in transposed coordinates, then map (x, y) -> (area.x + y, area.y + x)
        const zr::BoundingRect transposed{0.0f, 0.0f, area.height, area.width};
        layout::computeSankeyLayout(graph, transposed, nodeW, nodeGap);
        for (auto& nd : graph.nodes) {
            const float nx = area.x + nd.y;
            const float ny = area.y + nd.x;
            const float nw = nd.height;
            const float nh = nd.width;
            nd.x = nx; nd.y = ny; nd.width = nw; nd.height = nh;
        }
    } else {
        layout::computeSankeyLayout(graph, area, nodeW, nodeGap);
    }

    for (std::size_t i = 0; i < graph.nodes.size(); ++i) {
        graph.nodes[i].color = ctx.ecModel.getPaletteColor(i);
    }

    const auto lineStyle = seriesModel.getModel("lineStyle");
    const std::string edgeColorMode = lineStyle.getString("color", "source", true);
    const float edgeOpacity = lineStyle.getFloat("opacity", 0.34f, true);

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-sankey-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    // 1. Flow ribbons (horizontal or vertical)
    for (const auto& e : graph.edges) {
        const auto& src = graph.nodes[static_cast<std::size_t>(e.source)];
        const auto& dst = graph.nodes[static_cast<std::size_t>(e.target)];
        zr::Color ribCol = src.color;
        if (edgeColorMode == "target") ribCol = dst.color;
        else if (edgeColorMode == "gradient") ribCol = util::lerpColor(src.color, dst.color, 0.5f);
        else if (auto parsed = util::parseColor(edgeColorMode)) ribCol = *parsed;

        char buf[384];
        if (vertical) {
            const float y0 = src.y + src.height;
            const float y1 = dst.y;
            const float cy = (y0 + y1) * 0.5f;
            const float sx0 = src.x + e.sy;
            const float sx1 = sx0 + e.dy;
            const float tx0 = dst.x + e.ty;
            const float tx1 = tx0 + e.dy;
            gUIkits::graphics::format_svg_path(buf, sizeof(buf),
                "M %.3f %.3f C %.3f %.3f %.3f %.3f %.3f %.3f L %.3f %.3f C %.3f %.3f %.3f %.3f %.3f %.3f Z",
                sx0, y0, sx0, cy, tx0, cy, tx0, y1,
                tx1, y1, tx1, cy, sx1, cy, sx1, y0);
        } else {
            const float x0 = src.x + src.width;
            const float x1 = dst.x;
            const float cx = (x0 + x1) * 0.5f;
            const float sy0 = src.y + e.sy;
            const float sy1 = sy0 + e.dy;
            const float ty0 = dst.y + e.ty;
            const float ty1 = ty0 + e.dy;
            gUIkits::graphics::format_svg_path(buf, sizeof(buf),
                "M %.3f %.3f C %.3f %.3f %.3f %.3f %.3f %.3f L %.3f %.3f C %.3f %.3f %.3f %.3f %.3f %.3f Z",
                x0, sy0, cx, sy0, cx, ty0, x1, ty0,
                x1, ty1, cx, ty1, cx, sy1, x0, sy1);
        }
        auto* ribbon = group->addNew<zr::Path>();
        ribbon->d = buf;
        ribbon->silent = true;
        ribbon->z = seriesModel.z();
        ribbon->style.fill = zr::Paint::solid(util::withAlpha(ribCol, edgeOpacity));
    }

    // 2. Nodes & labels
    for (std::size_t i = 0; i < graph.nodes.size(); ++i) {
        const auto& nd = graph.nodes[i];
        auto* r = group->addNew<zr::Rect>();
        r->rx = nd.x; r->ry = nd.y;
        r->width = nd.width; r->height = nd.height;
        r->setRadius(2.0f);
        r->z = seriesModel.z() + 1;
        r->style.fill = zr::Paint::solid(nd.color);
        r->ecData.hasDatum = true;
        r->ecData.seriesIndex = seriesModel.seriesIndex();
        r->ecData.dataIndex = static_cast<int>(i);
        r->ecData.dataId = nd.id;
        r->ecData.dataName = nd.name;
        r->ecData.seriesName = seriesModel.name();
        r->ecData.value = nd.value;
        applyDatumInteractionState(*r, ctx, nd.id, seriesModel.name(), nd.color);

        auto* lbl = group->addNew<zr::Text>();
        lbl->text = nd.name;
        if (vertical) {
            lbl->tx = nd.x + nd.width * 0.5f;
            lbl->ty = nd.y - 5.0f;
            lbl->style.textAlign = zr::TextAlign::Center;
            lbl->style.textVerticalAlign = zr::TextVerticalAlign::Bottom;
        } else {
            const bool onLeft = (nd.x + nd.width > area.right() - 40.0f);
            lbl->tx = onLeft ? (nd.x - 6.0f) : (nd.x + nd.width + 6.0f);
            lbl->ty = nd.y + nd.height * 0.5f;
            lbl->style.textAlign = onLeft ? zr::TextAlign::Right : zr::TextAlign::Left;
            lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
        }
        lbl->silent = true; lbl->z = seriesModel.z() + 2;
        lbl->style.fontFamily = ctx.ecModel.fontFamily();
        lbl->style.fontSize = 11.5f;
        lbl->style.textFill = ctx.ecModel.textColor();
        lbl->style.hasTextFill = true;
    }

    ctx.storage.addRoot(group);
}

void renderGraph(const SeriesModel& seriesModel, RenderContext& ctx) {
    const auto* nodesOpt = seriesModel.getRaw("data", true);
    if (!nodesOpt) nodesOpt = seriesModel.getRaw("nodes", true);
    const auto* linksOpt = seriesModel.getRaw("links", true);
    if (!linksOpt) linksOpt = seriesModel.getRaw("edges", true);
    if (!nodesOpt) return;

    GraphData graph = GraphData::fromOption(*nodesOpt, linksOpt ? *linksOpt : Option::array());
    if (graph.nodes.empty()) return;

    const auto area = seriesAreaRect(seriesModel, ctx);
    const std::string layoutType = seriesModel.getString("layout", "force", true);
    layout::computeGraphLayout(graph, layoutType, area);

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-graph-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();
    if (ctx.ecModel.isRoamEnabled()) {
        const auto& roam = ctx.ecModel.roamState();
        group->originX = area.cx();
        group->originY = area.cy();
        group->scaleX = roam.zoom;
        group->scaleY = roam.zoom;
        group->x = roam.panX;
        group->y = roam.panY;
    }

    // Parse optional graph categories for colors & legend sync
    std::vector<zr::Color> catColors;
    if (const auto* cats = seriesModel.getRaw("categories", true); cats && cats->is_array()) {
        for (std::size_t ci = 0; ci < cats->size(); ++ci) {
            zr::Color c = ctx.ecModel.getPaletteColor(ci);
            if ((*cats)[ci].is_object() && (*cats)[ci].contains("itemStyle") &&
                (*cats)[ci]["itemStyle"].is_object() && (*cats)[ci]["itemStyle"].contains("color")) {
                c = util::parseColor((*cats)[ci]["itemStyle"].value("color", std::string{})).value_or(c);
            }
            catColors.push_back(c);
        }
    }

    const auto lineStyle = seriesModel.getModel("lineStyle");
    const zr::Color edgeCol = lineStyle.getColor("color", true)
        .value_or(util::withAlpha(ctx.ecModel.axisLineColor(), 0.55f));
    const float edgeW = lineStyle.getFloat("width", 1.5f, true);
    const float defaultCurveness = lineStyle.getFloat("curveness", 0.0f, true);
    const auto edgeLabelModel = seriesModel.getModel("edgeLabel");
    const bool showEdgeLabel = edgeLabelModel.getBool("show", false, true);

    bool arrowEnd = false;
    bool arrowStart = false;
    if (const auto* es = seriesModel.getRaw("edgeSymbol", true)) {
        if (es->is_string() && *es == "arrow") { arrowEnd = true; }
        else if (es->is_array()) {
            if (es->size() >= 1 && (*es)[0].is_string() && (*es)[0] == "arrow") arrowStart = true;
            if (es->size() >= 2 && (*es)[1].is_string() && (*es)[1] == "arrow") arrowEnd = true;
        }
    }

    auto emitArrowHead = [&](float tipX, float tipY, float dirX, float dirY, const zr::Color& col) {
        const float len = std::hypot(dirX, dirY);
        if (len <= 1e-4f) return;
        const float ux = dirX / len;
        const float uy = dirY / len;
        const float px = -uy;
        const float py = ux;
        const float sz = 7.0f;
        const float hw = 3.5f;
        auto* tri = group->addNew<zr::Polygon>();
        tri->points = {
            {tipX, tipY},
            {tipX - ux * sz + px * hw, tipY - uy * sz + py * hw},
            {tipX - ux * sz - px * hw, tipY - uy * sz - py * hw}
        };
        tri->silent = true;
        tri->z = seriesModel.z() + 1;
        tri->style.fill = zr::Paint::solid(col);
    };

    for (const auto& e : graph.edges) {
        const auto& u = graph.nodes[static_cast<std::size_t>(e.source)];
        const auto& v = graph.nodes[static_cast<std::size_t>(e.target)];
        float curv = defaultCurveness;
        zr::Color col = edgeCol;
        if (e.rawItem.is_object() && e.rawItem.contains("lineStyle") && e.rawItem["lineStyle"].is_object()) {
            const auto& els = e.rawItem["lineStyle"];
            curv = els.value("curveness", curv);
            if (els.contains("color") && els["color"].is_string()) {
                col = util::parseColor(els["color"].get_ref<const std::string&>()).value_or(col);
            }
        }

        const float dx = v.x - u.x;
        const float dy = v.y - u.y;
        const float dist = (std::max)(1.0f, std::hypot(dx, dy));
        const float ux = dx / dist;
        const float uy = dy / dist;
        const float rSrc = u.symbolSize * 0.5f;
        const float rDst = v.symbolSize * 0.5f;

        zr::Vec2 labelPos{(u.x + v.x) * 0.5f, (u.y + v.y) * 0.5f};

        if (std::abs(curv) > 1e-4f) {
            const float mx = (u.x + v.x) * 0.5f - (u.y - v.y) * curv;
            const float my = (u.y + v.y) * 0.5f - (v.x - u.x) * curv;
            auto* bz = group->addNew<zr::BezierCurve>();
            bz->x1 = u.x; bz->y1 = u.y;
            bz->cpx1 = u.x + (mx - u.x) * (2.0f / 3.0f);
            bz->cpy1 = u.y + (my - u.y) * (2.0f / 3.0f);
            bz->cpx2 = v.x + (mx - v.x) * (2.0f / 3.0f);
            bz->cpy2 = v.y + (my - v.y) * (2.0f / 3.0f);
            bz->x2 = v.x; bz->y2 = v.y;
            bz->silent = true; bz->z = seriesModel.z();
            bz->style.stroke = zr::Paint::solid(col);
            bz->style.lineWidth = edgeW;
            labelPos = {0.25f * u.x + 0.5f * mx + 0.25f * v.x, 0.25f * u.y + 0.5f * my + 0.25f * v.y};

            if (arrowEnd) {
                const float tx = v.x - mx, ty = v.y - my;
                const float tl = (std::max)(1.0f, std::hypot(tx, ty));
                emitArrowHead(v.x - (tx / tl) * rDst, v.y - (ty / tl) * rDst, tx, ty, col);
            }
            if (arrowStart) {
                const float tx = u.x - mx, ty = u.y - my;
                const float tl = (std::max)(1.0f, std::hypot(tx, ty));
                emitArrowHead(u.x - (tx / tl) * rSrc, u.y - (ty / tl) * rSrc, tx, ty, col);
            }
        } else {
            auto* ln = group->addNew<zr::Line>();
            ln->x1 = u.x; ln->y1 = u.y;
            ln->x2 = v.x; ln->y2 = v.y;
            ln->silent = true; ln->z = seriesModel.z();
            ln->style.stroke = zr::Paint::solid(col);
            ln->style.lineWidth = edgeW;
            if (arrowEnd) emitArrowHead(v.x - ux * rDst, v.y - uy * rDst, dx, dy, col);
            if (arrowStart) emitArrowHead(u.x + ux * rSrc, u.y + uy * rSrc, -dx, -dy, col);
        }

        if (showEdgeLabel) {
            std::string eTxt;
            if (e.rawItem.is_object() && e.rawItem.contains("label") && e.rawItem["label"].is_object() &&
                e.rawItem["label"].contains("formatter") && e.rawItem["label"]["formatter"].is_string()) {
                eTxt = e.rawItem["label"]["formatter"].get<std::string>();
            } else if (e.rawItem.is_object() && e.rawItem.contains("name") && e.rawItem["name"].is_string()) {
                eTxt = e.rawItem["name"].get<std::string>();
            } else {
                eTxt = util::formatNumber(e.value, 1);
            }
            if (!eTxt.empty()) {
                auto* elbl = group->addNew<zr::Text>();
                elbl->text = eTxt;
                elbl->tx = labelPos.x; elbl->ty = labelPos.y;
                elbl->silent = true; elbl->z = seriesModel.z() + 2;
                elbl->style.fontFamily = ctx.ecModel.fontFamily();
                elbl->style.fontSize = edgeLabelModel.getFloat("fontSize", 10.0f, true);
                elbl->style.textAlign = zr::TextAlign::Center;
                elbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
                elbl->style.textFill = ctx.ecModel.axisLabelColor();
                elbl->style.hasTextFill = true;
            }
        }
    }

    const bool circularRotateLabel = (layoutType == "circular") &&
        seriesModel.getModel("circular").getBool("rotateLabel", false, true);

    for (std::size_t i = 0; i < graph.nodes.size(); ++i) {
        const auto& nd = graph.nodes[i];
        zr::Color col = (nd.category >= 0 && static_cast<std::size_t>(nd.category) < catColors.size())
            ? catColors[static_cast<std::size_t>(nd.category)]
            : ctx.ecModel.getPaletteColor(static_cast<std::size_t>(nd.category >= 0 ? nd.category : i));
        auto* c = group->addNew<zr::Circle>();
        c->cx = nd.x; c->cy = nd.y; c->r = nd.symbolSize * 0.5f;
        c->z = seriesModel.z() + 1;
        c->style.fill = zr::Paint::solid(col);
        c->style.stroke = zr::Paint::solid(zr::Color::White);
        c->style.lineWidth = 1.5f;
        c->ecData.hasDatum = true;
        c->ecData.seriesIndex = seriesModel.seriesIndex();
        c->ecData.dataIndex = static_cast<int>(i);
        c->ecData.dataId = nd.id;
        c->ecData.dataName = nd.name;
        c->ecData.seriesName = seriesModel.name();
        c->ecData.value = nd.value;
        applyDatumInteractionState(*c, ctx, nd.id, seriesModel.name(), col);

        if (!nd.name.empty()) {
            auto* lbl = group->addNew<zr::Text>();
            lbl->text = nd.name;
            if (circularRotateLabel) {
                constexpr float kPiLocal = 3.14159265358979323846f;
                const float ang = std::atan2(nd.y - area.cy(), nd.x - area.cx());
                const float off = c->r + 6.0f;
                lbl->tx = nd.x + off * std::cos(ang);
                lbl->ty = nd.y + off * std::sin(ang);
                lbl->originX = lbl->tx;
                lbl->originY = lbl->ty;
                const bool leftHalf = std::cos(ang) < 0.0f;
                lbl->rotation = leftHalf ? (ang + kPiLocal) : ang;
                lbl->style.textAlign = leftHalf ? zr::TextAlign::Right : zr::TextAlign::Left;
                lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            } else {
                lbl->tx = nd.x;
                lbl->ty = nd.y + c->r + 5.0f;
                lbl->style.textAlign = zr::TextAlign::Center;
                lbl->style.textVerticalAlign = zr::TextVerticalAlign::Top;
            }
            lbl->silent = true; lbl->z = seriesModel.z() + 2;
            lbl->style.fontFamily = ctx.ecModel.fontFamily();
            lbl->style.fontSize = 11.0f;
            lbl->style.textFill = ctx.ecModel.textColor();
            lbl->style.hasTextFill = true;
        }
    }

    ctx.storage.addRoot(group);
}

void renderMap(const SeriesModel& seriesModel, RenderContext& ctx) {
    const auto* geo = ctx.coordMgr.getGeo(seriesModel.geoIndex());
    if (!geo && !ctx.coordMgr.geos().empty()) geo = &ctx.coordMgr.geos().front();
    if (!geo || geo->regions.empty()) return;

    // Index series data by region name
    std::unordered_map<std::string, std::size_t> nameToDataIdx;
    for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
        const auto& it = seriesModel.data().item(i);
        if (!it.name.empty()) nameToDataIdx[it.name] = i;
    }

    const auto isModel = seriesModel.getModel("itemStyle");
    const zr::Color defaultArea = isModel.getColor("areaColor", true)
        .value_or(util::parseColor("#d8e2f0").value());
    const zr::Color borderCol = isModel.getColor("borderColor", true).value_or(zr::Color::White);
    const float borderW = isModel.getFloat("borderWidth", 1.0f, true);
    const auto emphIs = seriesModel.getModel("emphasis").getModel("itemStyle");
    const auto emphAreaCol = emphIs.getColor("areaColor", true);
    const auto emphBorderCol = emphIs.getColor("borderColor", true);
    const auto labelModel = seriesModel.getModel("label");
    const bool showLabel = labelModel.getBool("show", false, true);
    const std::string lblFmt = labelModel.getString("formatter", "", true);

    auto group = std::make_shared<zr::Group>();
    group->id = "ec-map-" + std::to_string(seriesModel.seriesIndex());
    group->z = seriesModel.z();

    for (std::size_t ri = 0; ri < geo->regions.size(); ++ri) {
        const auto& region = geo->regions[ri];
        auto dit = nameToDataIdx.find(region.name);
        std::size_t matchedIdx = 0;
        bool hasDatum = (dit != nameToDataIdx.end());
        if (hasDatum) {
            matchedIdx = dit->second;
        } else {
            for (std::size_t di = 0; di < seriesModel.data().count(); ++di) {
                if (util::matchGeoRegionName(region.name, seriesModel.data().item(di).name)) {
                    hasDatum = true;
                    matchedIdx = di;
                    break;
                }
            }
        }
        const DataItem* item = hasDatum ? &seriesModel.data().item(matchedIdx) : nullptr;

        zr::Color fillCol = defaultArea;
        if (item && item->visualColor) {
            fillCol = *item->visualColor;
        } else if (hasDatum) {
            fillCol = ctx.ecModel.getPaletteColor(ri);
        }

        const std::string datumId = item ? item->id : region.name;
        const double datumVal = item ? item->primaryValue() : 0.0;

        for (const auto& pts : region.polygons) {
            auto* poly = group->addNew<zr::Polygon>();
            poly->points = pts;
            poly->z = seriesModel.z();
            poly->style.fill = zr::Paint::solid(fillCol);
            poly->style.stroke = zr::Paint::solid(borderCol);
            poly->style.lineWidth = borderW;
            poly->ecData.hasDatum = true;
            poly->ecData.seriesIndex = seriesModel.seriesIndex();
            poly->ecData.dataIndex = hasDatum ? static_cast<int>(matchedIdx) : static_cast<int>(ri);
            poly->ecData.dataId = datumId;
            poly->ecData.dataName = region.name;
            poly->ecData.seriesName = region.name;
            poly->ecData.value = datumVal;
            applyDatumInteractionState(*poly, ctx, datumId, region.name, fillCol);
            if (emphAreaCol || emphBorderCol) {
                zr::StyleOverride emph = poly->states["emphasis"];
                if (emphAreaCol) emph.fill = zr::Paint::solid(*emphAreaCol);
                if (emphBorderCol) emph.stroke = zr::Paint::solid(*emphBorderCol);
                poly->setState("emphasis", emph);
            }
        }

        if (showLabel && !region.name.empty()) {
            auto* lbl = group->addNew<zr::Text>();
            lbl->text = lblFmt.empty()
                ? region.name
                : util::formatTemplate(lblFmt, seriesModel.name(), region.name, util::formatNumber(datumVal, 1));
            lbl->tx = region.centroid.x;
            lbl->ty = region.centroid.y;
            lbl->silent = true; lbl->z = seriesModel.z() + 2;
            lbl->style.fontFamily = ctx.ecModel.fontFamily();
            lbl->style.fontSize = labelModel.getFloat("fontSize", 10.5f, true);
            lbl->style.textAlign = zr::TextAlign::Center;
            lbl->style.textVerticalAlign = zr::TextVerticalAlign::Middle;
            lbl->style.textFill = labelModel.getColor("color", true).value_or(ctx.ecModel.textColor());
            lbl->style.hasTextFill = true;
        }
    }

    ctx.storage.addRoot(group);
}

} // namespace gChart::chart
