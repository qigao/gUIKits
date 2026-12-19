#include "gChart/layout/layouts.h"
#include "gChart/util/number.h"

#include <glayout/force.h>
#include <glayout/stress.h>
#include <glayout/tidy_tree.h>
#include <algorithm>
#include <stdexcept>
#include <cmath>
#include <numeric>
#include <queue>

namespace gChart::layout {

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;
} // namespace

std::unordered_map<int, BarColumnLayout> computeBarGridLayout(
    const GlobalModel& ecModel,
    const Cartesian2D& cartesian) {
    std::unordered_map<int, BarColumnLayout> result;
    const Axis* baseAxis = cartesian.getBaseAxis();
    const float bandWidth = baseAxis ? baseAxis->getBandWidth() : 40.0f;

    // Group bar series on this cartesian coordinate system by stack name (unstacked get unique slots)
    struct BarGroup {
        std::string stackId;
        std::vector<int> seriesIndices;
        float explicitWidth = -1.0f;
        float maxWidth = 48.0f;
    };
    std::vector<BarGroup> groups;
    std::unordered_map<std::string, std::size_t> stackToGroup;

    for (const auto& s : ecModel.series()) {
        if (!s->visible || s->subType() != "bar" || s->coordinateSystem() != "cartesian2d") continue;
        if (s->xAxisIndex() != cartesian.xAxisIndex || s->yAxisIndex() != cartesian.yAxisIndex) continue;

        float ew = -1.0f;
        if (const auto* bw = s->getRaw("barWidth", true)) {
            ew = static_cast<float>(util::parsePercent(*bw, bandWidth, -1.0));
        }
        float mw = 48.0f;
        if (const auto* bmw = s->getRaw("barMaxWidth", true)) {
            mw = static_cast<float>(util::parsePercent(*bmw, bandWidth, 48.0));
        }

        if (!s->stack().empty()) {
            auto it = stackToGroup.find(s->stack());
            if (it != stackToGroup.end()) {
                groups[it->second].seriesIndices.push_back(s->seriesIndex());
                continue;
            }
            stackToGroup[s->stack()] = groups.size();
            groups.push_back({s->stack(), {s->seriesIndex()}, ew, mw});
        } else {
            groups.push_back({"", {s->seriesIndex()}, ew, mw});
        }
    }

    if (groups.empty()) return result;

    // Parse ECharts barCategoryGap (default "30%") and barGap (default "20%", supports "-100%" overlap)
    float catGapRatio = 0.32f;
    float gapRatio = 0.20f;
    for (const auto& s : ecModel.series()) {
        if (!s->visible || s->subType() != "bar" || s->coordinateSystem() != "cartesian2d") continue;
        if (s->xAxisIndex() != cartesian.xAxisIndex || s->yAxisIndex() != cartesian.yAxisIndex) continue;
        if (const auto* bcg = s->getRaw("barCategoryGap", true)) {
            catGapRatio = std::clamp(static_cast<float>(util::parsePercent(*bcg, 1.0, 0.32)), 0.0f, 0.9f);
        }
        if (const auto* bg = s->getRaw("barGap", true)) {
            gapRatio = std::clamp(static_cast<float>(util::parsePercent(*bg, 1.0, 0.20)), -1.0f, 2.0f);
        }
    }

    const float usable = bandWidth * (1.0f - catGapRatio);
    const std::size_t n = groups.size();
    const float denom = (std::max)(0.5f, static_cast<float>(n) + gapRatio * static_cast<float>(n - 1));
    const float autoColW = usable / denom;

    std::vector<float> widths(n);
    float totalW = 0.0f;
    const float barGap = autoColW * gapRatio;
    for (std::size_t i = 0; i < n; ++i) {
        float w = groups[i].explicitWidth > 0.0f ? groups[i].explicitWidth : autoColW;
        w = std::clamp(w, 2.0f, groups[i].maxWidth);
        widths[i] = w;
        totalW += w;
        if (i + 1 < n) totalW += barGap;
    }

    float cursor = -totalW * 0.5f;
    for (std::size_t i = 0; i < n; ++i) {
        const float centerOffset = cursor + widths[i] * 0.5f;
        for (int sIdx : groups[i].seriesIndices) {
            result[sIdx] = {widths[i], centerOffset};
        }
        cursor += widths[i] + barGap;
    }
    return result;
}

std::vector<PieSliceLayout> computePieLayout(
    const SeriesModel& seriesModel,
    float viewWidth,
    float viewHeight,
    bool hasTitle,
    bool hasLegend) {
    std::vector<PieSliceLayout> slices;

    float cx = viewWidth * 0.5f;
    float cy = viewHeight * ((hasTitle || hasLegend) ? 0.55f : 0.5f);
    if (const auto* c = seriesModel.getRaw("center", true); c && c->is_array() && c->size() >= 2) {
        cx = static_cast<float>(util::parsePercent((*c)[0], viewWidth, cx));
        cy = static_cast<float>(util::parsePercent((*c)[1], viewHeight, cy));
    }

    const float minDim = (std::min)(viewWidth, viewHeight);
    float r0 = 0.0f;
    float rMax = minDim * 0.36f;
    if (const auto* rad = seriesModel.getRaw("radius", true)) {
        if (rad->is_array() && rad->size() >= 2) {
            r0 = static_cast<float>(util::parsePercent((*rad)[0], minDim * 0.5f, 0.0));
            rMax = static_cast<float>(util::parsePercent((*rad)[1], minDim * 0.5f, rMax));
        } else {
            rMax = static_cast<float>(util::parsePercent(*rad, minDim * 0.5f, rMax));
        }
    }
    if (rMax <= r0) rMax = r0 + 10.0f;

    const float startDeg = seriesModel.getFloat("startAngle", 90.0f, true);
    const bool clockwise = seriesModel.getBool("clockwise", true, true);
    const float padAngleRad = seriesModel.getFloat("padAngle", 0.0f, true) * kPi / 180.0f;
    const float minAngleRad = seriesModel.getFloat("minAngle", 0.0f, true) * kPi / 180.0f;
    std::string roseType;
    if (const auto* rt = seriesModel.getRaw("roseType", true)) {
        if (rt->is_boolean() && rt->get<bool>()) roseType = "radius";
        else if (rt->is_string()) roseType = rt->get<std::string>();
    }

    float totalArc = kTwoPi;
    if (const auto* ea = seriesModel.getRaw("endAngle", true); ea && ea->is_number()) {
        const float startRad = -startDeg * kPi / 180.0f;
        const float endRad = -ea->get<float>() * kPi / 180.0f;
        float diff = clockwise ? (endRad - startRad) : (startRad - endRad);
        while (diff <= 1e-4f) diff += kTwoPi;
        while (diff > kTwoPi + 1e-4f) diff -= kTwoPi;
        totalArc = diff;
    }

    double total = 0.0;
    double maxVal = 0.0;
    std::size_t validCount = 0;
    for (const auto& it : seriesModel.data().items()) {
        if (it.filteredOut) continue;
        const double v = it.primaryValue();
        if (std::isfinite(v) && v > 0.0) {
            total += v;
            maxVal = (std::max)(maxVal, v);
            ++validCount;
        }
    }
    if (total <= 0.0 || validCount == 0) return slices;

    const bool isFullCircle = totalArc >= kTwoPi - 1e-3f;
    const std::size_t padCount = validCount > 1 ? (isFullCircle ? validCount : (validCount - 1)) : 0;
    const float totalPad = padAngleRad * static_cast<float>(padCount);
    const float availAngle = (std::max)(0.05f, totalArc - totalPad);
    float current = -startDeg * kPi / 180.0f;

    // Precompute raw spans with optional minAngle enforcement
    std::vector<std::pair<std::size_t, float>> rawSpans;
    rawSpans.reserve(validCount);
    float spanSum = 0.0f;
    for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
        const auto& it = seriesModel.data().item(i);
        if (it.filteredOut) continue;
        const double v = it.primaryValue();
        if (!std::isfinite(v) || v <= 0.0) continue;
        float sp = (roseType == "area")
            ? (availAngle / static_cast<float>(validCount))
            : static_cast<float>(v / total) * availAngle;
        if (minAngleRad > 0.0f && sp < minAngleRad) sp = minAngleRad;
        rawSpans.push_back({i, sp});
        spanSum += sp;
    }
    const float spanScale = spanSum > 1e-5f ? (availAngle / spanSum) : 1.0f;

    for (std::size_t si = 0; si < rawSpans.size(); ++si) {
        const std::size_t i = rawSpans[si].first;
        const auto& it = seriesModel.data().item(i);
        const double v = it.primaryValue();
        const double pct = (v / total) * 100.0;
        const float span = rawSpans[si].second * spanScale;
        const float ratio = maxVal > 0.0 ? static_cast<float>(v / maxVal) : 1.0f;
        const float roseFrac = (roseType == "area") ? std::sqrt(std::clamp(ratio, 0.0f, 1.0f)) : ratio;
        const float sliceR = !roseType.empty() && maxVal > 0.0
            ? (r0 + (rMax - r0) * (0.25f + 0.75f * roseFrac))
            : rMax;

        const float a0 = current;
        const float a1 = clockwise ? (current + span) : (current - span);
        PieSliceLayout sl;
        sl.dataIndex = static_cast<int>(i);
        sl.cx = cx;
        sl.cy = cy;
        sl.r0 = r0;
        sl.r = sliceR;
        sl.startAngle = a0;
        sl.endAngle = a1;
        sl.midAngle = (a0 + a1) * 0.5f;
        sl.percent = pct;
        slices.push_back(sl);

        const bool addGap = validCount > 1 && (isFullCircle || si + 1 < rawSpans.size());
        current = clockwise ? (a1 + (addGap ? padAngleRad : 0.0f))
                            : (a1 - (addGap ? padAngleRad : 0.0f));
    }
    return slices;
}

namespace {

void squarifyChildren(std::vector<TreeNode*>& items, zr::BoundingRect rect, float gap) {
    if (items.empty() || rect.width <= 1.0f || rect.height <= 1.0f) return;

    // Sort descending by value for better aspect ratios
    std::stable_sort(items.begin(), items.end(),
        [](const TreeNode* a, const TreeNode* b) { return a->value > b->value; });

    double total = 0.0;
    for (const auto* n : items) total += (std::max)(0.0, n->value);
    if (total <= 0.0) return;

    // Slice-and-dice / strip-squarified partition
    std::size_t start = 0;
    zr::BoundingRect rem = rect;
    double remVal = total;

    while (start < items.size() && rem.width > 1.0f && rem.height > 1.0f && remVal > 0.0) {
        const bool horizontal = rem.width >= rem.height;
        const float shortSide = horizontal ? rem.height : rem.width;
        const double scale = (rem.width * rem.height) / remVal;

        auto worstAspect = [&](std::size_t endIdx, double rowSum) -> double {
            const double rowArea = rowSum * scale;
            const double stripThickness = rowArea / (std::max)(1.0, static_cast<double>(shortSide));
            double worst = 0.0;
            for (std::size_t k = start; k < endIdx; ++k) {
                const double itemArea = (std::max)(1e-6, items[k]->value) * scale;
                const double itemLen = itemArea / (std::max)(1e-6, stripThickness);
                const double ar = (std::max)(stripThickness / itemLen, itemLen / stripThickness);
                worst = (std::max)(worst, ar);
            }
            return worst;
        };

        std::size_t end = start + 1;
        double rowSum = (std::max)(0.0, items[start]->value);
        double bestWorst = worstAspect(end, rowSum);
        while (end < items.size()) {
            const double nextSum = rowSum + (std::max)(0.0, items[end]->value);
            const double nextWorst = worstAspect(end + 1, nextSum);
            if (nextWorst <= bestWorst) {
                rowSum = nextSum;
                bestWorst = nextWorst;
                ++end;
            } else {
                break;
            }
        }

        const float frac = static_cast<float>(rowSum / remVal);
        const float stripW = horizontal ? rem.width * frac : rem.width;
        const float stripH = horizontal ? rem.height : rem.height * frac;

        float offset = 0.0f;
        for (std::size_t k = start; k < end; ++k) {
            const float itemFrac = rowSum > 0.0 ? static_cast<float>(items[k]->value / rowSum) : 0.0f;
            zr::BoundingRect r;
            if (horizontal) {
                const float ih = stripH * itemFrac;
                r = {rem.x + gap * 0.5f, rem.y + offset + gap * 0.5f,
                     (std::max)(0.0f, stripW - gap), (std::max)(0.0f, ih - gap)};
                offset += ih;
            } else {
                const float iw = stripW * itemFrac;
                r = {rem.x + offset + gap * 0.5f, rem.y + gap * 0.5f,
                     (std::max)(0.0f, iw - gap), (std::max)(0.0f, stripH - gap)};
                offset += iw;
            }
            items[k]->rect = r;
            if (!items[k]->children.empty() && r.width > 12.0f && r.height > 20.0f) {
                std::vector<TreeNode*> sub;
                for (auto& ch : items[k]->children) sub.push_back(ch.get());
                zr::BoundingRect inner{r.x + 2.0f, r.y + 18.0f,
                                       (std::max)(0.0f, r.width - 4.0f),
                                       (std::max)(0.0f, r.height - 20.0f)};
                squarifyChildren(sub, inner, gap);
            }
        }

        if (horizontal) {
            rem.x += stripW;
            rem.width = (std::max)(0.0f, rem.width - stripW);
        } else {
            rem.y += stripH;
            rem.height = (std::max)(0.0f, rem.height - stripH);
        }
        remVal -= rowSum;
        start = end;
    }
}

void layoutSunburstSubtree(TreeNode& node, float rStep, float r0, float startAngle, float endAngle) {
    if (node.children.empty()) return;
    double sum = 0.0;
    for (const auto& ch : node.children) sum += (std::max)(0.0, ch->value);
    if (sum <= 0.0) return;

    float cur = startAngle;
    const float span = endAngle - startAngle;
    for (auto& ch : node.children) {
        const float chSpan = span * static_cast<float>((std::max)(0.0, ch->value) / sum);
        ch->r0 = r0;
        ch->r = r0 + rStep;
        ch->startAngle = cur;
        ch->endAngle = cur + chSpan;
        layoutSunburstSubtree(*ch, rStep, ch->r, ch->startAngle, ch->endAngle);
        cur += chSpan;
    }
}

} // namespace

void computeTreemapLayout(TreeNode& root, const zr::BoundingRect& area, float gap) {
    root.rect = area;
    std::vector<TreeNode*> top;
    for (auto& ch : root.children) top.push_back(ch.get());
    squarifyChildren(top, area, gap);
}

void computeSunburstLayout(TreeNode& root, float r0, float rMax) {
    const int depth = (std::max)(1, root.maxDepth() - root.depth);
    const float rStep = (rMax - r0) / static_cast<float>(depth);
    layoutSunburstSubtree(root, rStep, r0, -kPi * 0.5f, -kPi * 0.5f + kTwoPi);
}

std::vector<FunnelSliceLayout> computeFunnelLayout(
    const SeriesModel& seriesModel,
    const zr::BoundingRect& area) {
    std::vector<FunnelSliceLayout> out;
    struct Entry { int idx; double val; };
    std::vector<Entry> items;
    double maxVal = 0.0;
    for (std::size_t i = 0; i < seriesModel.data().count(); ++i) {
        const auto& it = seriesModel.data().item(i);
        if (it.filteredOut) continue;
        const double v = it.primaryValue();
        if (std::isfinite(v) && v >= 0.0) {
            items.push_back({static_cast<int>(i), v});
            maxVal = (std::max)(maxVal, v);
        }
    }
    if (items.empty() || maxVal <= 0.0) return out;

    const std::string sortOrder = seriesModel.getString("sort", "descending", true);
    if (sortOrder == "descending") {
        std::stable_sort(items.begin(), items.end(), [](const Entry& a, const Entry& b) { return a.val > b.val; });
    } else if (sortOrder == "ascending") {
        std::stable_sort(items.begin(), items.end(), [](const Entry& a, const Entry& b) { return a.val < b.val; });
    }

    const float gap = seriesModel.getFloat("gap", 2.0f, true);
    const std::string align = seriesModel.getString("funnelAlign", "center", true);
    const std::string orient = seriesModel.getString("orient", "vertical", true);
    const float totalGap = gap * static_cast<float>(items.size() > 1 ? items.size() - 1 : 0);

    if (orient == "horizontal") {
        const float sliceW = (std::max)(4.0f, (area.width - totalGap) / static_cast<float>(items.size()));
        auto yRange = [&](float h) -> std::pair<float, float> {
            if (align == "top") return {area.y, area.y + h};
            if (align == "bottom") return {area.bottom() - h, area.bottom()};
            return {area.cy() - h * 0.5f, area.cy() + h * 0.5f};
        };
        for (std::size_t i = 0; i < items.size(); ++i) {
            const float leftH = area.height * static_cast<float>(items[i].val / maxVal);
            const float rightH = (i + 1 < items.size())
                ? area.height * static_cast<float>(items[i + 1].val / maxVal)
                : (sortOrder == "descending" ? leftH * 0.35f : leftH);
            const float x0 = area.x + static_cast<float>(i) * (sliceW + gap);
            const float x1 = x0 + sliceW;
            const auto [ly0, ly1] = yRange(leftH);
            const auto [ry0, ry1] = yRange(rightH);

            FunnelSliceLayout sl;
            sl.dataIndex = items[i].idx;
            sl.topLeft = {x0, ly0};
            sl.topRight = {x1, ry0};
            sl.bottomRight = {x1, ry1};
            sl.bottomLeft = {x0, ly1};
            sl.center = {(x0 + x1) * 0.5f, (ly0 + ly1 + ry0 + ry1) * 0.25f};
            out.push_back(sl);
        }
        return out;
    }

    const float sliceH = (std::max)(4.0f, (area.height - totalGap) / static_cast<float>(items.size()));

    auto xRange = [&](float w) -> std::pair<float, float> {
        if (align == "left") return {area.x, area.x + w};
        if (align == "right") return {area.right() - w, area.right()};
        return {area.cx() - w * 0.5f, area.cx() + w * 0.5f};
    };

    for (std::size_t i = 0; i < items.size(); ++i) {
        const float topW = area.width * static_cast<float>(items[i].val / maxVal);
        const float botW = (i + 1 < items.size())
            ? area.width * static_cast<float>(items[i + 1].val / maxVal)
            : (sortOrder == "descending" ? topW * 0.35f : topW);
        const float y0 = area.y + static_cast<float>(i) * (sliceH + gap);
        const float y1 = y0 + sliceH;
        const auto [tx0, tx1] = xRange(topW);
        const auto [bx0, bx1] = xRange(botW);

        FunnelSliceLayout sl;
        sl.dataIndex = items[i].idx;
        sl.topLeft = {tx0, y0};
        sl.topRight = {tx1, y0};
        sl.bottomRight = {bx1, y1};
        sl.bottomLeft = {bx0, y1};
        sl.center = {(tx0 + tx1 + bx0 + bx1) * 0.25f, (y0 + y1) * 0.5f};
        out.push_back(sl);
    }
    return out;
}

void computeSankeyLayout(GraphData& graph, const zr::BoundingRect& area,
                         float nodeWidth, float nodeGap) {
    const std::size_t n = graph.nodes.size();
    if (n == 0) return;

    // 1. Compute node values as max(inSum, outSum)
    std::vector<double> inSum(n, 0.0), outSum(n, 0.0);
    std::vector<int> inDeg(n, 0);
    for (const auto& e : graph.edges) {
        const double v = (std::max)(0.0, e.value);
        outSum[static_cast<std::size_t>(e.source)] += v;
        inSum[static_cast<std::size_t>(e.target)] += v;
        ++inDeg[static_cast<std::size_t>(e.target)];
    }
    for (std::size_t i = 0; i < n; ++i) {
        const double flow = (std::max)(inSum[i], outSum[i]);
        if (flow > 0.0) graph.nodes[i].value = flow;
    }

    // 2. Topological longest-path depth assignment
    std::queue<int> q;
    for (std::size_t i = 0; i < n; ++i) {
        graph.nodes[i].depth = 0;
        if (inDeg[i] == 0) q.push(static_cast<int>(i));
    }
    int maxDepth = 0;
    int visited = 0;
    while (!q.empty() && visited < static_cast<int>(n) * 4) {
        const int u = q.front();
        q.pop();
        ++visited;
        for (const auto& e : graph.edges) {
            if (e.source != u) continue;
            auto& target = graph.nodes[static_cast<std::size_t>(e.target)];
            if (target.depth < graph.nodes[static_cast<std::size_t>(u)].depth + 1) {
                target.depth = graph.nodes[static_cast<std::size_t>(u)].depth + 1;
                maxDepth = (std::max)(maxDepth, target.depth);
            }
            if (--inDeg[static_cast<std::size_t>(e.target)] <= 0) {
                q.push(e.target);
            }
        }
    }

    std::vector<std::vector<int>> columns(static_cast<std::size_t>(maxDepth + 1));
    for (std::size_t i = 0; i < n; ++i) {
        columns[static_cast<std::size_t>(graph.nodes[i].depth)].push_back(static_cast<int>(i));
    }

    // 3. Determine vertical value->pixel scale that fits all columns
    float ky = 1e9f;
    for (const auto& col : columns) {
        if (col.empty()) continue;
        double colSum = 0.0;
        for (int idx : col) colSum += graph.nodes[static_cast<std::size_t>(idx)].value;
        const float availH = (std::max)(10.0f, area.height - nodeGap * static_cast<float>(col.size() - 1));
        if (colSum > 0.0) ky = (std::min)(ky, availH / static_cast<float>(colSum));
    }
    if (ky > 1e8f) ky = 1.0f;

    const float colStep = maxDepth > 0 ? (area.width - nodeWidth) / static_cast<float>(maxDepth) : 0.0f;
    for (std::size_t c = 0; c < columns.size(); ++c) {
        float cy = area.y;
        for (int idx : columns[c]) {
            auto& node = graph.nodes[static_cast<std::size_t>(idx)];
            node.x = area.x + static_cast<float>(c) * colStep;
            node.y = cy;
            node.width = nodeWidth;
            node.height = (std::max)(4.0f, static_cast<float>(node.value) * ky);
            cy += node.height + nodeGap;
        }
    }

    // 4. Compute edge ribbon y offsets
    std::vector<float> srcOff(n, 0.0f), dstOff(n, 0.0f);
    for (auto& e : graph.edges) {
        e.dy = (std::max)(1.5f, static_cast<float>(e.value) * ky);
        e.sy = srcOff[static_cast<std::size_t>(e.source)];
        e.ty = dstOff[static_cast<std::size_t>(e.target)];
        srcOff[static_cast<std::size_t>(e.source)] += e.dy;
        dstOff[static_cast<std::size_t>(e.target)] += e.dy;
    }
}

void computeGraphLayout(GraphData& graph, const std::string& layoutType,
                        const zr::BoundingRect& area) {
    const std::size_t n = graph.nodes.size();
    if (n == 0) return;

    if (layoutType == "none") {
        // Fit fixed positions into area if present
        float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
        for (const auto& nd : graph.nodes) {
            minX = (std::min)(minX, nd.x); maxX = (std::max)(maxX, nd.x);
            minY = (std::min)(minY, nd.y); maxY = (std::max)(maxY, nd.y);
        }
        const float spanX = (std::max)(1.0f, maxX - minX);
        const float spanY = (std::max)(1.0f, maxY - minY);
        const float scale = (std::min)((area.width - 40.0f) / spanX, (area.height - 40.0f) / spanY);
        for (auto& nd : graph.nodes) {
            nd.x = area.x + 20.0f + (nd.x - minX) * scale;
            nd.y = area.y + 20.0f + (nd.y - minY) * scale;
        }
        return;
    }

    // Initial circular placement
    const float radius = (std::min)(area.width, area.height) * 0.36f;
    for (std::size_t i = 0; i < n; ++i) {
        const float a = -kPi * 0.5f + kTwoPi * static_cast<float>(i) / static_cast<float>(n);
        graph.nodes[i].x = area.cx() + radius * std::cos(a);
        graph.nodes[i].y = area.cy() + radius * std::sin(a);
    }

    if (layoutType != "force" && layoutType != "stress") return;
    if (n == 1 || area.empty()) {
        for (auto& nd : graph.nodes) {
            nd.x = area.cx();
            nd.y = area.cy();
        }
        return;
    }

    glayout::Graph topology;
    glayout::Layout seed;
    seed.width = area.width;
    seed.height = area.height;
    for (const auto& node : graph.nodes) {
        const double size = (std::max)(1.f, node.symbolSize);
        topology.nodes.push_back({std::to_string(topology.nodes.size()), size, size});
        seed.nodes.push_back({node.x - area.x - size / 2, node.y - area.y - size / 2, size, size});
    }
    for (const auto& edge : graph.edges) {
        const auto from = static_cast<std::size_t>(edge.source);
        const auto to = static_cast<std::size_t>(edge.target);
        if (from >= n || to >= n) throw std::invalid_argument("Invalid graph edge index");
        if (from != to) topology.edges.push_back({from, to});
    }

    // Bound interactive work. A chart outside the solver budget retains the
    // deterministic circular seed, including disconnected components.
    glayout::Layout placed;
    if (layoutType == "stress") {
        glayout::StressResult result;
        const auto status = glayout::layout_stress_smacof(topology, seed, {}, result);
        if (!status) {
            if (status.error == glayout::StressError::CapacityExceeded) return;
            throw std::invalid_argument("Chart stress layout: " + status.message);
        }
        placed = std::move(result.layout);
    } else {
        glayout::ForceResult result;
        const auto status = glayout::layout_force(topology, seed, {}, result);
        if (!status) {
            if (status.error == glayout::ForceError::CapacityExceeded) return;
            throw std::invalid_argument("Chart force layout: " + status.message);
        }
        placed = std::move(result.layout);
    }

    // Project the solved centers with a common scale and a bounded margin.
    double left = INFINITY, right = -INFINITY, top = INFINITY, bottom = -INFINITY;
    for (const auto& node : placed.nodes) {
        const double x = node.x + node.width / 2, y = node.y + node.height / 2;
        left = (std::min)(left, x);
        right = (std::max)(right, x);
        top = (std::min)(top, y);
        bottom = (std::max)(bottom, y);
    }
    const auto margin = (std::min)({24.f, area.width * .2f, area.height * .2f});
    const double scale = (std::min)((area.width - 2 * margin) / (std::max)(1e-6, right - left),
                                    (area.height - 2 * margin) / (std::max)(1e-6, bottom - top));
    for (std::size_t i = 0; i < n; ++i) {
        const auto& node = placed.nodes[i];
        graph.nodes[i].x = area.cx() + static_cast<float>((node.x + (node.width - left - right) / 2) * scale);
        graph.nodes[i].y = area.cy() + static_cast<float>((node.y + (node.height - top - bottom) / 2) * scale);
    }
}

void computeTreeLayout(TreeNode& root, const zr::BoundingRect& area,
                       const std::string& layoutMode, const std::string& orient) {
    TreeNode* start = root.name == "__root__" && root.children.size() == 1
        ? root.children.front().get() : &root;
    glayout::Tree tree;
    std::vector<TreeNode*> visible;
    const auto append = [&](TreeNode* node, std::size_t parent) {
        tree.nodes.push_back({std::to_string(visible.size()), 1, 1, parent});
        visible.push_back(node);
    };
    append(start, glayout::TreeNoParent);
    for (std::size_t i = 0; i < visible.size(); ++i) {
        if (!visible[i]->collapsed)
            for (const auto& child : visible[i]->children) append(child.get(), i);
    }

    glayout::TidyTreeLayout solved;
    glayout::TidyTreeOptions options;
    options.layer_gap = options.sibling_gap = 0;
    const auto status = glayout::layout_tidy_tree(tree, solved, options);
    if (!status) throw std::invalid_argument("Chart tree layout: " + status.message);

    // Leave a one-slot gap across the radial seam.
    const float angularSpan = static_cast<float>((solved.width - 1) / solved.width);
    for (std::size_t i = 0; i < visible.size(); ++i) {
        auto& node = *visible[i];
        const auto& pos = solved.nodes[i];
        node.depth = static_cast<int>(pos.depth);
        const float u = solved.height > 1 ? static_cast<float>(pos.y / (solved.height - 1)) : 0.f;
        const float v = solved.width > 1 ? static_cast<float>(pos.x / (solved.width - 1)) : .5f;
        if (layoutMode == "radial") {
            const float cx = area.cx();
            const float cy = area.cy();
            const float maxR = (std::min)(area.width, area.height) * 0.44f;
            const float r = u * maxR;
            const float ang = -kPi * 0.5f + v * kTwoPi * angularSpan;
            node.x = cx + r * std::cos(ang);
            node.y = cy + r * std::sin(ang);
        } else if (orient == "RL") {
            node.x = area.right() - u * area.width;
            node.y = area.y + v * area.height;
        } else if (orient == "TB") {
            node.x = area.x + v * area.width;
            node.y = area.y + u * area.height;
        } else if (orient == "BT") {
            node.x = area.x + v * area.width;
            node.y = area.bottom() - u * area.height;
        } else {
            // Default "LR"
            node.x = area.x + u * area.width;
            node.y = area.y + v * area.height;
        }
    }
}

void computeChordLayout(GraphData& graph,
                        float startAngleRad,
                        bool clockwise,
                        float padAngleRad,
                        float minAngleRad) {
    const std::size_t n = graph.nodes.size();
    if (n == 0) return;

    // 1. Compute each node's total weight (sum of incident edge values, or fallback to node.value)
    std::vector<double> weights(n, 0.0);
    for (const auto& e : graph.edges) {
        const double v = (std::max)(0.0, e.value);
        if (e.source >= 0 && static_cast<std::size_t>(e.source) < n) {
            weights[static_cast<std::size_t>(e.source)] += v;
        }
        if (e.target >= 0 && static_cast<std::size_t>(e.target) < n && e.target != e.source) {
            weights[static_cast<std::size_t>(e.target)] += v;
        }
    }
    double totalWeight = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        if (weights[i] <= 0.0) weights[i] = (std::max)(1.0, graph.nodes[i].value);
        graph.nodes[i].value = weights[i];
        totalWeight += weights[i];
    }
    if (totalWeight <= 0.0) return;

    const float dir = clockwise ? 1.0f : -1.0f;
    const float totalPad = padAngleRad * static_cast<float>(n);
    const float availAngle = (std::max)(0.1f, kTwoPi - totalPad);

    // 2. Allocate node arc angles (enforcing minAngleRad)
    std::vector<float> spans(n, 0.0f);
    float sumSpan = 0.0f;
    for (std::size_t i = 0; i < n; ++i) {
        spans[i] = (std::max)(minAngleRad, static_cast<float>(weights[i] / totalWeight) * availAngle);
        sumSpan += spans[i];
    }
    if (sumSpan > availAngle && sumSpan > 0.0f) {
        const float s = availAngle / sumSpan;
        for (float& sp : spans) sp *= s;
    }

    float cur = startAngleRad;
    std::vector<float> cursor(n, 0.0f);
    for (std::size_t i = 0; i < n; ++i) {
        graph.nodes[i].startAngle = cur;
        graph.nodes[i].endAngle = cur + dir * spans[i];
        cursor[i] = cur;
        cur = graph.nodes[i].endAngle + dir * padAngleRad;
    }

    // 3. Allocate edge sub-arcs along source and target nodes
    for (auto& e : graph.edges) {
        if (e.source < 0 || e.target < 0) continue;
        const auto s = static_cast<std::size_t>(e.source);
        const auto t = static_cast<std::size_t>(e.target);
        if (s >= n || t >= n) continue;
        const double v = (std::max)(0.0, e.value);
        const float sArc = weights[s] > 0.0 ? static_cast<float>(v / weights[s]) * spans[s] : 0.0f;
        const float tArc = weights[t] > 0.0 ? static_cast<float>(v / weights[t]) * spans[t] : 0.0f;

        e.srcStartAngle = cursor[s];
        e.srcEndAngle = cursor[s] + dir * sArc;
        cursor[s] = e.srcEndAngle;

        if (s == t) {
            e.dstStartAngle = e.srcStartAngle;
            e.dstEndAngle = e.srcEndAngle;
        } else {
            e.dstStartAngle = cursor[t];
            e.dstEndAngle = cursor[t] + dir * tArc;
            cursor[t] = e.dstEndAngle;
        }
    }
}

} // namespace gChart::layout
