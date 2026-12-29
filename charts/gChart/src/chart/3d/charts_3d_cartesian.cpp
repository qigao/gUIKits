#include "chart/3d/charts_3d_internal.h"

namespace gChart::chart::detail3d {

void renderCartesian3DScene(RenderContext& ctx) {
    // Collect cartesian3D series
    std::vector<std::shared_ptr<SeriesModel>> s3d;
    for (const auto& s : ctx.ecModel.series()) {
        if (!s->visible) continue;
        const auto& t = s->subType();
        if (t == "bar3D" || t == "scatter3D" || t == "line3D" || t == "surface" ||
            t == "voxel3D" || t == "heatmap3D") {
            if (s->coordinateSystem() == "cartesian3D" || !s->has("coordinateSystem", true)) {
                s3d.push_back(s);
            }
        }
    }
    if (s3d.empty() && !ctx.ecModel.getComponent("grid3D", 0)) return;

    // Pre-generate equation & parametric surface points (so extents and rendering share the exact same grid)
    std::map<int, std::vector<GeneratedPoint3D>> eqSurfaces;
    std::map<int, ParametricSurfaceGrid> paramSurfaces;
    for (const auto& s : s3d) {
        if (s->subType() == "surface") {
            if (s->getBool("parametric", false, true) || s->has("parametricEquation", true)) {
                paramSurfaces[s->seriesIndex()] = generateParametricSurfaceGrid(*s);
            } else if (s->data().empty() && s->has("equation", true)) {
                eqSurfaces[s->seriesIndex()] = generateEquationSurfacePoints(*s);
            }
        }
    }

    // Precompute stacked bar3D cumulative sums per (stackName, cellX, cellY)
    struct StackCellKey {
        std::string stack;
        long long ix = 0;
        long long iy = 0;
        bool operator<(const StackCellKey& o) const {
            if (stack != o.stack) return stack < o.stack;
            if (ix != o.ix) return ix < o.ix;
            return iy < o.iy;
        }
    };
    struct StackedBarSpan { double base = 0.0; double top = 0.0; };
    std::map<std::pair<int, std::size_t>, StackedBarSpan> bar3dStacks;
    double maxStackedZ = -1e300;
    {
        std::map<StackCellKey, std::pair<double, double>> accum; // (negSum, posSum)
        for (const auto& s : s3d) {
            if (s->subType() != "bar3D" || s->stack().empty()) continue;
            for (std::size_t i = 0; i < s->data().count(); ++i) {
                const auto& it = s->data().item(i);
                if (it.filteredOut || it.values.size() < 3 || !std::isfinite(it.values[2])) continue;
                StackCellKey key{s->stack(), std::llround(it.values[0] * 100.0), std::llround(it.values[1] * 100.0)};
                auto& [negS, posS] = accum[key];
                const double vz = it.values[2];
                StackedBarSpan sp;
                if (vz < 0.0) { sp.base = negS; negS += vz; sp.top = negS; }
                else { sp.base = posS; posS += vz; sp.top = posS; }
                bar3dStacks[{s->seriesIndex(), i}] = sp;
                maxStackedZ = (std::max)(maxStackedZ, sp.top);
            }
        }
    }

    auto initAxis3D = [&](const std::string& mainType, std::size_t dimIdx) -> Axis3DInfo {
        Axis3DInfo info;
        auto comp = ctx.ecModel.getComponent(mainType, 0);
        if (comp) {
            info.name = comp->getString("name", "", true);
            info.isLog = (comp->getString("type", "", true) == "log");
            info.logBase = (std::max)(1.1, comp->getNumber("logBase", 10.0, true));
            info.inverse = comp->getBool("inverse", false, true);
            info.splitNumber = std::clamp(comp->getInt("splitNumber", 4, true), 2, 10);
            const auto lblM = comp->getModel("axisLabel");
            info.showLabels = lblM.getBool("show", true, true);
            info.labelFormatter = lblM.getString("formatter", "", true);
            info.showSplitLine = comp->getModel("splitLine").getBool("show", true, true);
            if (const auto* d = comp->getRaw("data", true); d && d->is_array() && !d->empty()) {
                info.isCategory = true;
                for (const auto& el : *d) {
                    if (el.is_string()) info.categories.push_back(el.get<std::string>());
                    else if (el.is_number_integer()) info.categories.push_back(std::to_string(el.get<long long>()));
                    else if (el.is_number()) info.categories.push_back(util::formatNumber(el.get<double>(), 1));
                }
            }
        }
        if (!info.isCategory) {
            double lo = 1e300, hi = -1e300;
            for (const auto& s : s3d) {
                for (const auto& it : s->data().items()) {
                    if (it.filteredOut || it.values.size() <= dimIdx) continue;
                    const double v = it.values[dimIdx];
                    if (std::isfinite(v) && (!info.isLog || v > 0.0)) {
                        lo = (std::min)(lo, v);
                        hi = (std::max)(hi, v);
                    }
                }
                if (auto eqIt = eqSurfaces.find(s->seriesIndex()); eqIt != eqSurfaces.end()) {
                    for (const auto& pt : eqIt->second) {
                        const double v = (dimIdx == 0) ? pt.x : (dimIdx == 1 ? pt.y : pt.z);
                        if (std::isfinite(v) && (!info.isLog || v > 0.0)) {
                            lo = (std::min)(lo, v);
                            hi = (std::max)(hi, v);
                        }
                    }
                }
                if (auto pIt = paramSurfaces.find(s->seriesIndex()); pIt != paramSurfaces.end()) {
                    for (const auto& pt : pIt->second.pts) {
                        const double v = (dimIdx == 0) ? pt.x : (dimIdx == 1 ? pt.y : pt.z);
                        if (std::isfinite(v) && (!info.isLog || v > 0.0)) {
                            lo = (std::min)(lo, v);
                            hi = (std::max)(hi, v);
                        }
                    }
                }
            }
            if (dimIdx == 2 && maxStackedZ > -1e200) {
                hi = (std::max)(hi, maxStackedZ);
            }
            if (lo > hi) { lo = info.isLog ? 1.0 : 0.0; hi = 100.0; }
            if (dimIdx == 2 && !info.isLog) {
                // Include 0 baseline for linear bar3D height axis
                for (const auto& s : s3d) {
                    if (s->subType() == "bar3D") { lo = (std::min)(lo, 0.0); break; }
                }
            }
            if (comp) {
                if (const auto* mn = comp->getRaw("min", true); mn && mn->is_number()) lo = mn->get<double>();
                if (const auto* mx = comp->getRaw("max", true); mx && mx->is_number()) hi = mx->get<double>();
            }
            if (info.isLog) {
                lo = (std::max)(1e-6, lo);
                if (hi <= lo) hi = lo * info.logBase;
            } else if (hi <= lo) {
                hi = lo + 1.0;
            }
            info.minVal = lo;
            info.maxVal = hi;
        }
        return info;
    };

    Axis3DInfo axX = initAxis3D("xAxis3D", 0);
    const Axis3DInfo axY = initAxis3D("yAxis3D", 1); // ECharts-GL Y = depth
    const Axis3DInfo axZ = initAxis3D("zAxis3D", 2); // ECharts-GL Z = vertical up

    // Optional dataZoom X-axis slicing on grid3D
    double zoomXStart = 0.0, zoomXEnd = 100.0;
    bool hasZoomX = false;
    if (!ctx.ecModel.zoomWindows().empty()) {
        const auto& zw = ctx.ecModel.zoomWindows()[0];
        if (zw.start > 0.01 || zw.end < 99.99) {
            zoomXStart = zw.start;
            zoomXEnd = zw.end;
            hasZoomX = true;
            if (!axX.isCategory && !axX.isLog) {
                const double span = axX.maxVal - axX.minVal;
                const double lo = axX.minVal + span * (zoomXStart / 100.0);
                const double hi = axX.minVal + span * (zoomXEnd / 100.0);
                axX.minVal = lo;
                axX.maxVal = (hi > lo) ? hi : (lo + 1e-3);
            }
        }
    }
    auto inZoomX = [&](double vx) -> bool {
        if (!hasZoomX) return true;
        if (axX.isCategory) {
            const double cnt = (std::max)(1.0, static_cast<double>(axX.categories.size()));
            const double pct = ((vx + 0.5) / cnt) * 100.0;
            return pct >= zoomXStart - 1e-4 && pct <= zoomXEnd + 1e-4;
        }
        return vx >= axX.minVal - 1e-6 && vx <= axX.maxVal + 1e-6;
    };

    const auto& v3 = ctx.ecModel.view3DState();
    const auto grid3d = ctx.ecModel.getComponent("grid3D", 0);
    const float boxW = grid3d ? std::clamp(grid3d->getFloat("boxWidth", 100.0f, true) / 52.0f, 1.0f, 2.8f) : 1.92f;
    const float boxD = grid3d ? std::clamp(grid3d->getFloat("boxDepth", 80.0f, true) / 52.0f, 0.8f, 2.4f) : 1.54f;
    const float boxH = grid3d ? std::clamp(grid3d->getFloat("boxHeight", 68.0f, true) / 52.0f, 0.7f, 2.0f) : 1.28f;

    const Camera3D cam(ctx.width, ctx.height, v3.alpha, v3.beta, v3.distance, boxH * 0.42f,
                       v3.orthographic, v3.orthographicSize, v3.panX, v3.panY);
    const Light3D light = parseLight3D(grid3d.get());
    Scene3DBuilder scene(cam, light);

    const float hx = boxW * 0.5f;
    const float hz = boxD * 0.5f;

    // 1. Adaptive 3D stage box (floor + back walls away from camera so data is never occluded)
    const zr::Color axisCol = ctx.ecModel.axisLineColor();
    const zr::Color labelCol = ctx.ecModel.axisLabelColor();
    const zr::Color splitCol = util::withAlpha(ctx.ecModel.splitLineColor(), 0.72f);

    // Floor plane (y = 0)
    scene.addPoly({{-hx, 0, -hz}, {hx, 0, -hz}, {hx, 0, hz}, {-hx, 0, hz}},
                  util::withAlpha(axisCol, 0.06f), util::withAlpha(axisCol, 0.32f), 1.0f, 0);

    const float backZ = (scene.viewDir.z >= 0.0f) ? -hz : hz;
    const float frontZ = -backZ;
    const float backX = (scene.viewDir.x >= 0.0f) ? -hx : hx;
    const float frontX = -backX;

    // Back-Z wall & Back-X wall
    scene.addPoly({{-hx, 0, backZ}, {hx, 0, backZ}, {hx, boxH, backZ}, {-hx, boxH, backZ}},
                  util::withAlpha(axisCol, 0.03f), util::withAlpha(axisCol, 0.25f), 0.9f, 0);
    scene.addPoly({{backX, 0, -hz}, {backX, 0, hz}, {backX, boxH, hz}, {backX, boxH, -hz}},
                  util::withAlpha(axisCol, 0.04f), util::withAlpha(axisCol, 0.25f), 0.9f, 0);

    // Optional grid3D.splitArea alternating floor & back-wall bands
    const bool showSplitArea = (grid3d && grid3d->getModel("splitArea").getBool("show", false, true)) ||
        (ctx.ecModel.getComponent("xAxis3D", 0) &&
         ctx.ecModel.getComponent("xAxis3D", 0)->getModel("splitArea").getBool("show", false, true));
    if (showSplitArea) {
        constexpr int kBands = 4;
        for (int ix = 0; ix < kBands; ++ix) {
            const float x0 = -hx + boxW * static_cast<float>(ix) / static_cast<float>(kBands);
            const float x1 = -hx + boxW * static_cast<float>(ix + 1) / static_cast<float>(kBands);
            for (int iz = 0; iz < kBands; ++iz) {
                if ((ix + iz) % 2 != 0) continue;
                const float z0 = -hz + boxD * static_cast<float>(iz) / static_cast<float>(kBands);
                const float z1 = -hz + boxD * static_cast<float>(iz + 1) / static_cast<float>(kBands);
                scene.addPoly({{x0, 0.001f, z0}, {x1, 0.001f, z0}, {x1, 0.001f, z1}, {x0, 0.001f, z1}},
                              util::withAlpha(axisCol, 0.055f), zr::Color(0, 0, 0, 0), 0.0f, 0);
            }
            if (ix % 2 == 0) {
                scene.addPoly({{x0, 0, backZ}, {x1, 0, backZ}, {x1, boxH, backZ}, {x0, boxH, backZ}},
                              util::withAlpha(axisCol, 0.035f), zr::Color(0, 0, 0, 0), 0.0f, 0);
            }
        }
    }

    // Grid split lines & tick labels
    const int zSplits = axZ.splitNumber;
    for (int i = 0; i <= zSplits; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(zSplits);
        const float yH = t * boxH;
        if (axZ.showSplitLine) {
            scene.addLine({-hx, yH, backZ}, {hx, yH, backZ}, splitCol, 0.8f, 1);
            scene.addLine({backX, yH, -hz}, {backX, yH, hz}, splitCol, 0.8f, 1);
        }
        if (axZ.showLabels) {
            const double zVal = axZ.tickValue(t);
            const auto lp = cam.project({backX + (backX < 0 ? -0.10f : 0.10f), yH, frontZ});
            const std::string txt = axZ.formatTick(util::formatNumber(zVal, axZ.isLog && zVal >= 10.0 ? 0 : 1));
            scene.labels.push_back({txt, lp, labelCol, 9.8f,
                                    backX < 0 ? zr::TextAlign::Right : zr::TextAlign::Left});
        }
    }

    const int xSteps = axX.isCategory ? static_cast<int>(axX.categories.size()) : axX.splitNumber;
    for (int i = 0; i <= xSteps; ++i) {
        if (axX.isCategory && i == xSteps) break;
        const float rawT = axX.isCategory
            ? ((static_cast<float>(i) + 0.5f) / static_cast<float>((std::max)(1, xSteps)))
            : (static_cast<float>(i) / static_cast<float>(axX.splitNumber));
        const float t = (axX.isCategory && axX.inverse) ? (1.0f - rawT) : rawT;
        const float wx = -hx + t * boxW;
        if (axX.showSplitLine) {
            scene.addLine({wx, 0, -hz}, {wx, 0, hz}, splitCol, 0.8f, 1);
            scene.addLine({wx, 0, backZ}, {wx, boxH, backZ}, util::withAlpha(splitCol, 0.5f), 0.7f, 1);
        }
        if (axX.showLabels) {
            const std::string rawTxt = axX.isCategory
                ? axX.categories[static_cast<std::size_t>(i)]
                : util::formatNumber(axX.tickValue(t), 1);
            const auto lp = cam.project({wx, -0.06f, frontZ + (frontZ > 0 ? 0.12f : -0.12f)});
            scene.labels.push_back({axX.formatTick(rawTxt), lp, labelCol, 9.8f, zr::TextAlign::Center});
        }
    }

    const int ySteps = axY.isCategory ? static_cast<int>(axY.categories.size()) : axY.splitNumber;
    for (int i = 0; i <= ySteps; ++i) {
        if (axY.isCategory && i == ySteps) break;
        const float rawT = axY.isCategory
            ? ((static_cast<float>(i) + 0.5f) / static_cast<float>((std::max)(1, ySteps)))
            : (static_cast<float>(i) / static_cast<float>(axY.splitNumber));
        const float t = (axY.isCategory && axY.inverse) ? (1.0f - rawT) : rawT;
        const float wz = -hz + t * boxD;
        if (axY.showSplitLine) {
            scene.addLine({-hx, 0, wz}, {hx, 0, wz}, splitCol, 0.8f, 1);
            scene.addLine({backX, 0, wz}, {backX, boxH, wz}, util::withAlpha(splitCol, 0.5f), 0.7f, 1);
        }
        if (axY.showLabels) {
            const std::string rawTxt = axY.isCategory
                ? axY.categories[static_cast<std::size_t>(i)]
                : util::formatNumber(axY.tickValue(t), 1);
            const auto lp = cam.project({frontX + (frontX > 0 ? 0.14f : -0.14f), -0.06f, wz});
            scene.labels.push_back({axY.formatTick(rawTxt), lp, labelCol, 9.8f,
                                    frontX > 0 ? zr::TextAlign::Left : zr::TextAlign::Right});
        }
    }

    // Optional axis names
    if (!axX.name.empty()) {
        scene.labels.push_back({axX.name, cam.project({0.0f, -0.18f, frontZ + (frontZ > 0 ? 0.24f : -0.24f)}), labelCol, 11.0f});
    }
    if (!axY.name.empty()) {
        scene.labels.push_back({axY.name, cam.project({frontX + (frontX > 0 ? 0.28f : -0.28f), -0.18f, 0.0f}), labelCol, 11.0f});
    }
    if (!axZ.name.empty()) {
        scene.labels.push_back({axZ.name, cam.project({backX, boxH + 0.14f, frontZ}), labelCol, 11.0f});
    }

    const bool hasVisualMap = !ctx.ecModel.getComponents("visualMap").empty();
    std::optional<Vec3> hoveredWorldPos;
    zr::Color hoveredColor = ctx.ecModel.axisLineColor();

    auto mapPoint = [&](double vx, double vy, double vz, bool onBand) -> Vec3 {
        const float nx = axX.normalize(vx, onBand);
        const float ny = axY.normalize(vy, onBand);
        const float nz = axZ.normalize(vz, false);
        return {-hx + nx * boxW, nz * boxH * ctx.animProgress, -hz + ny * boxD};
    };

    // 2. Render each cartesian3D series into the unified depth-sorted scene
    for (const auto& s : s3d) {
        const auto& st = s->subType();
        const std::string shading = s->getString("shading", "lambert", true);
        const zr::Color sCol = s->data().seriesColor;

        if (st == "bar3D") {
            const float cellX = boxW / static_cast<float>((std::max)(1, xSteps));
            const float cellZ = boxD / static_cast<float>((std::max)(1, ySteps));
            const float halfW = (std::min)(0.16f, cellX * 0.34f);
            const float halfD = (std::min)(0.16f, cellZ * 0.34f);
            const float bevelSize = s->getFloat("bevelSize", 0.0f, true);
            const std::string barShape = s->getString("shape", "box", true);
            const float minHWorld = std::clamp(s->getFloat("minHeight", 0.0f, true) * 0.015f, 0.0f, 0.35f);
            const auto barLblM = s->getModel("label");
            const bool showBarLbl = barLblM.getBool("show", false, true);
            for (std::size_t i = 0; i < s->data().count(); ++i) {
                const auto& it = s->data().item(i);
                if (it.filteredOut || it.values.size() < 3) continue;
                const double vx = it.values[0], vy = it.values[1], vz = it.values[2];
                if (!std::isfinite(vx) || !std::isfinite(vy) || !std::isfinite(vz) || !inZoomX(vx)) continue;
                double baseZ = axZ.isLog ? axZ.minVal : 0.0, topZ = vz;
                if (auto stIt = bar3dStacks.find({s->seriesIndex(), i}); stIt != bar3dStacks.end()) {
                    baseZ = stIt->second.base;
                    topZ = stIt->second.top;
                }
                const Vec3 baseP = mapPoint(vx, vy, baseZ, axX.isCategory || axY.isCategory);
                const Vec3 topP = mapPoint(vx, vy, topZ, axX.isCategory || axY.isCategory);
                const float yBase = baseP.y;
                const float yTop = (std::max)(yBase + (std::max)(0.02f, minHWorld), topP.y);
                const zr::Color col = hasVisualMap && it.visualColor
                    ? *it.visualColor
                    : (!s->stack().empty()
                        ? sCol
                        : (it.visualColor.value_or(defaultHeightColor(axZ.normalize(vz, false)))));
                const bool hi = ctx.hovered && ctx.hovered->id == it.id;
                if (hi) {
                    hoveredWorldPos = Vec3{topP.x, yTop, topP.z};
                    hoveredColor = col;
                }
                std::string dispName = it.name;
                if (dispName.empty()) {
                    const std::string xStr = (axX.isCategory && vx >= 0 && static_cast<std::size_t>(vx) < axX.categories.size())
                        ? axX.categories[static_cast<std::size_t>(vx)] : util::formatNumber(vx, 1);
                    const std::string yStr = (axY.isCategory && vy >= 0 && static_cast<std::size_t>(vy) < axY.categories.size())
                        ? axY.categories[static_cast<std::size_t>(vy)] : util::formatNumber(vy, 1);
                    dispName = xStr + ", " + yStr;
                }
                if (light.shadow && yTop > 0.02f) {
                    const float shX = -light.dir.x / (std::max)(0.35f, light.dir.y) * (yTop - yBase) * 0.45f;
                    const float shZ = -light.dir.z / (std::max)(0.35f, light.dir.y) * (yTop - yBase) * 0.45f;
                    scene.addPoly(
                        {{topP.x - halfW + shX, 0.002f, topP.z - halfD + shZ},
                         {topP.x + halfW + shX, 0.002f, topP.z - halfD + shZ},
                         {topP.x + halfW + shX, 0.002f, topP.z + halfD + shZ},
                         {topP.x - halfW + shX, 0.002f, topP.z + halfD + shZ}},
                        zr::Color(0.0f, 0.0f, 0.0f, 0.14f), zr::Color(0, 0, 0, 0), 0.0f, 1);
                }
                if (barShape == "cylinder" || barShape == "hex" || barShape == "hexagon" ||
                    barShape == "cone" || barShape == "pyramid") {
                    scene.addColumnShape(barShape, topP.x, topP.z, halfW, halfD, yBase, yTop,
                                         col, shading, hi, s->seriesIndex(), static_cast<int>(i),
                                         it.id, dispName, s->name(), vz);
                } else {
                    scene.addPrism(topP.x - halfW, topP.x + halfW, yBase, yTop,
                                   topP.z - halfD, topP.z + halfD, col, shading, hi,
                                   s->seriesIndex(), static_cast<int>(i), it.id, dispName, s->name(), vz, bevelSize);
                }
                if (showBarLbl) {
                    const auto lp = cam.project({topP.x, yTop + 0.05f, topP.z});
                    scene.labels.push_back({util::formatNumber(vz, 0), lp,
                                            barLblM.getColor("color", true).value_or(ctx.ecModel.textColor()),
                                            barLblM.getFloat("fontSize", 9.5f, true)});
                }
            }
        } else if (st == "scatter3D") {
            const float defSz = s->getFloat("symbolSize", 10.0f, true);
            const std::string symType = s->getString("symbol", "sphere", true);
            const bool dropLines = s->getBool("dropLines", true, true);
            for (std::size_t i = 0; i < s->data().count(); ++i) {
                const auto& it = s->data().item(i);
                if (it.filteredOut || it.values.size() < 3) continue;
                const double vx = it.values[0], vy = it.values[1], vz = it.values[2];
                if (!std::isfinite(vx) || !std::isfinite(vy) || !std::isfinite(vz) || !inZoomX(vx)) continue;
                const Vec3 p = mapPoint(vx, vy, vz, false);
                const zr::Color col = it.visualColor.value_or(sCol);
                float sz = it.visualSize.value_or(defSz);
                if (it.values.size() >= 4 && std::isfinite(it.values[3]) && !it.visualSize) {
                    sz = std::clamp(static_cast<float>(it.values[3]) * 0.45f, 5.0f, 20.0f);
                }
                if (dropLines) {
                    scene.addLine({p.x, 0.0f, p.z}, p, util::withAlpha(col, 0.35f), 0.9f, 2);
                }
                if (light.shadow) {
                    const float sr = 0.055f;
                    scene.addPoly(
                        {{p.x - sr, 0.002f, p.z - sr}, {p.x + sr, 0.002f, p.z - sr},
                         {p.x + sr, 0.002f, p.z + sr}, {p.x - sr, 0.002f, p.z + sr}},
                        zr::Color(0.0f, 0.0f, 0.0f, 0.14f), zr::Color(0, 0, 0, 0), 0.0f, 1);
                }
                const bool hi = ctx.hovered && ctx.hovered->id == it.id;
                if (hi) {
                    hoveredWorldPos = p;
                    hoveredColor = col;
                }
                scene.addScatterGlyph(symType, p, sz, col, shading, hi, 3,
                                      s->seriesIndex(), static_cast<int>(i),
                                      it.id, it.name, s->name(), vz);
            }
        } else if (st == "line3D") {
            const auto ls = s->getModel("lineStyle");
            const float lineW = ls.getFloat("width", 2.2f, true);
            const zr::Color baseCol = ls.getColor("color", true).value_or(sCol);
            bool smooth3D = false;
            if (const Option* sm = s->getRaw("smooth", true)) {
                if (sm->is_boolean()) smooth3D = sm->get<bool>();
                else if (sm->is_number()) smooth3D = sm->get<double>() > 0.0;
            }
            const bool hasAreaStyle = s->has("areaStyle", true) || s->getBool("ribbon", false, true);
            const float areaAlpha = hasAreaStyle
                ? std::clamp(s->getModel("areaStyle").getFloat("opacity", 0.26f, true), 0.05f, 0.85f)
                : 0.0f;

            struct LinePt3D {
                Vec3 p;
                zr::Color col;
                int dataIdx = 0;
                std::string id;
                std::string name;
                double vz = 0.0;
            };
            std::vector<LinePt3D> pts;
            const std::size_t cnt = s->data().count();
            pts.reserve(cnt);
            for (std::size_t i = 0; i < cnt; ++i) {
                const auto& it = s->data().item(i);
                if (it.filteredOut || it.values.size() < 3) continue;
                const double vx = it.values[0], vy = it.values[1], vz = it.values[2];
                if (!std::isfinite(vx) || !std::isfinite(vy) || !std::isfinite(vz) || !inZoomX(vx)) continue;
                const Vec3 cur = mapPoint(vx, vy, vz, false);
                const zr::Color col = hasVisualMap && it.visualColor ? *it.visualColor : baseCol;
                pts.push_back({cur, col, static_cast<int>(i), it.id, it.name, vz});
            }

            auto emitSegment = [&](Vec3 a, Vec3 b, zr::Color col) {
                scene.addLine(a, b, col, lineW, 3);
                if (hasAreaStyle && areaAlpha > 0.0f) {
                    const Vec3 e = b - a;
                    const Vec3 n = normalize3({e.z, 0.0f, -e.x});
                    const zr::Color shaded = shadeBlinnPhong(col, n, scene.viewDir, shading, false, light);
                    scene.addPoly({a, b, {b.x, 0.0f, b.z}, {a.x, 0.0f, a.z}},
                                  util::withAlpha(shaded, areaAlpha), zr::Color(0, 0, 0, 0), 0.0f, 2);
                }
            };

            if (smooth3D && pts.size() >= 3) {
                auto catmull = [](Vec3 p0, Vec3 p1, Vec3 p2, Vec3 p3, float t) -> Vec3 {
                    const float t2 = t * t;
                    const float t3 = t2 * t;
                    return (p1 * 2.0f + (p2 - p0) * t +
                            (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 +
                            (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f;
                };
                constexpr int kSub = 4;
                for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
                    const Vec3 p0 = pts[i > 0 ? i - 1 : 0].p;
                    const Vec3 p1 = pts[i].p;
                    const Vec3 p2 = pts[i + 1].p;
                    const Vec3 p3 = pts[i + 2 < pts.size() ? i + 2 : pts.size() - 1].p;
                    Vec3 prev = p1;
                    for (int k = 1; k <= kSub; ++k) {
                        const float t = static_cast<float>(k) / static_cast<float>(kSub);
                        const Vec3 cur = catmull(p0, p1, p2, p3, t);
                        emitSegment(prev, cur, util::lerpColor(pts[i].col, pts[i + 1].col, t));
                        prev = cur;
                    }
                }
            } else {
                for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
                    emitSegment(pts[i].p, pts[i + 1].p, pts[i + 1].col);
                }
            }

            const std::size_t markerStride = pts.size() > 40 ? (pts.size() / 24) : 1;
            for (std::size_t i = 0; i < pts.size(); ++i) {
                if (i % markerStride == 0 || i + 1 == pts.size()) {
                    if (ctx.hovered && ctx.hovered->id == pts[i].id) {
                        hoveredWorldPos = pts[i].p;
                        hoveredColor = pts[i].col;
                    }
                    scene.addSphere(pts[i].p, 3.0f, pts[i].col, 3, true, s->seriesIndex(), pts[i].dataIdx,
                                    pts[i].id, pts[i].name, s->name(), pts[i].vz);
                }
            }
        } else if (st == "surface") {
            // Optional visualMap for equation/parametric surface coloring
            std::optional<visual::VisualMapping> eqVisualMap;
            if (hasVisualMap) {
                if (auto vm = ctx.ecModel.getComponent("visualMap", 0)) {
                    visual::VisualMapping m;
                    m.initFromModel(*vm, ctx.ecModel);
                    eqVisualMap = std::move(m);
                }
            }
            const auto wfModel = s->getModel("wireframe");
            const bool showWire = wfModel.getBool("show", true, true);
            const zr::Color wireCol = wfModel.getModel("lineStyle").getColor("color", true)
                .value_or(zr::Color(0.15f, 0.18f, 0.24f, 0.35f));

            bool showGroundProj = false;
            float groundProjAlpha = 0.42f;
            if (const Option* gp = s->getRaw("groundProjection", true)) {
                if (gp->is_boolean()) showGroundProj = gp->get<bool>();
                else if (gp->is_object()) {
                    showGroundProj = gp->value("show", true);
                    groundProjAlpha = std::clamp(gp->value("opacity", 0.42f), 0.1f, 0.9f);
                }
            }
            if (!showGroundProj) {
                if (const Option* ct = s->getRaw("contour", true)) {
                    if (ct->is_boolean()) showGroundProj = ct->get<bool>();
                    else if (ct->is_object()) {
                        showGroundProj = ct->value("show", true);
                        groundProjAlpha = std::clamp(ct->value("opacity", 0.42f), 0.1f, 0.9f);
                    }
                }
            }

            // Parametric 3D surface (u, v) -> (x, y, z): renders directly from (nu x nv) grid
            if (auto pIt = paramSurfaces.find(s->seriesIndex()); pIt != paramSurfaces.end() &&
                pIt->second.nu >= 2 && pIt->second.nv >= 2) {
                const auto& pg = pIt->second;
                auto at = [&](int iu, int iv) -> const GeneratedPoint3D& {
                    return pg.pts[static_cast<std::size_t>(iv * pg.nu + iu)];
                };
                for (int iv = 0; iv + 1 < pg.nv; ++iv) {
                    for (int iu = 0; iu + 1 < pg.nu; ++iu) {
                        const auto& a = at(iu, iv);
                        const auto& b = at(iu + 1, iv);
                        const auto& c = at(iu + 1, iv + 1);
                        const auto& d = at(iu, iv + 1);
                        const Vec3 wa = mapPoint(a.x, a.y, a.z, false);
                        const Vec3 wb = mapPoint(b.x, b.y, b.z, false);
                        const Vec3 wc = mapPoint(c.x, c.y, c.z, false);
                        const Vec3 wd = mapPoint(d.x, d.y, d.z, false);
                        const Vec3 n = normalize3(cross3(wb - wa, wd - wa));
                        const double avgZ = (a.z + b.z + c.z + d.z) * 0.25;
                        const zr::Color col = eqVisualMap
                            ? eqVisualMap->mapColor(avgZ)
                            : defaultHeightColor(axZ.normalize(avgZ, false));
                        const int flatIdx = iv * pg.nu + iu;
                        const std::string pid = "uv_" + std::to_string(iu) + "_" + std::to_string(iv);
                        const bool hi = ctx.hovered && ctx.hovered->id == pid;
                        if (hi) {
                            hoveredWorldPos = (wa + wb + wc + wd) * 0.25f;
                            hoveredColor = col;
                        }
                        if (showGroundProj) {
                            scene.addPoly(
                                {{wa.x, 0.005f, wa.z}, {wb.x, 0.005f, wb.z},
                                 {wc.x, 0.005f, wc.z}, {wd.x, 0.005f, wd.z}},
                                util::withAlpha(col, groundProjAlpha),
                                util::withAlpha(col, groundProjAlpha * 0.6f), 0.4f, 1);
                        }
                        scene.addPoly(
                            {wa, wb, wc, wd},
                            shadeBlinnPhong(col, n, scene.viewDir, shading, hi, light),
                            showWire ? wireCol : zr::Color(0, 0, 0, 0),
                            showWire ? 0.6f : 0.0f,
                            2, true, s->seriesIndex(), flatIdx, pid, pid, s->name(), avgZ, col);
                    }
                }
                continue;
            }

            // Organize [x, y, z] grid samples into a 2D mesh (unique sorted X and Y keys)
            struct Sample3D {
                int dataIdx = 0;
                double vx = 0.0, vy = 0.0, vz = 0.0;
                Vec3 world;
                zr::Color col;
                std::string id;
            };
            std::vector<double> xs, ys;
            std::map<std::pair<int, int>, Sample3D> gridMap;
            std::vector<Sample3D> rawSamples;

            if (auto eqIt = eqSurfaces.find(s->seriesIndex()); eqIt != eqSurfaces.end()) {
                const auto& pts = eqIt->second;
                for (std::size_t i = 0; i < pts.size(); ++i) {
                    const double vx = pts[i].x, vy = pts[i].y, vz = pts[i].z;
                    xs.push_back(vx);
                    ys.push_back(vy);
                    const zr::Color col = eqVisualMap
                        ? eqVisualMap->mapColor(vz)
                        : defaultHeightColor(axZ.normalize(vz, false));
                    const std::string pid = util::formatNumber(vx, 1) + "," + util::formatNumber(vy, 1);
                    rawSamples.push_back({static_cast<int>(i), vx, vy, vz, mapPoint(vx, vy, vz, false), col, pid});
                }
            } else {
                for (std::size_t i = 0; i < s->data().count(); ++i) {
                    const auto& it = s->data().item(i);
                    if (it.filteredOut || it.values.size() < 3) continue;
                    const double vx = it.values[0], vy = it.values[1], vz = it.values[2];
                    if (!std::isfinite(vx) || !std::isfinite(vy) || !std::isfinite(vz)) continue;
                    xs.push_back(vx);
                    ys.push_back(vy);
                    const zr::Color col = hasVisualMap && it.visualColor
                        ? *it.visualColor
                        : defaultHeightColor(axZ.normalize(vz, false));
                    rawSamples.push_back({static_cast<int>(i), vx, vy, vz, mapPoint(vx, vy, vz, false), col, it.id});
                }
            }
            auto dedupSorted = [](std::vector<double>& v) {
                std::sort(v.begin(), v.end());
                std::vector<double> out;
                for (double x : v) {
                    if (out.empty() || std::abs(x - out.back()) > 1e-6) out.push_back(x);
                }
                v = std::move(out);
            };
            dedupSorted(xs);
            dedupSorted(ys);

            auto findNearest = [](const std::vector<double>& arr, double v) -> int {
                auto it = std::lower_bound(arr.begin(), arr.end(), v - 1e-6);
                if (it == arr.end()) return static_cast<int>(arr.size()) - 1;
                return static_cast<int>(it - arr.begin());
            };
            for (const auto& sp : rawSamples) {
                gridMap[{findNearest(xs, sp.vx), findNearest(ys, sp.vy)}] = sp;
            }

            for (int ix = 0; ix + 1 < static_cast<int>(xs.size()); ++ix) {
                for (int iy = 0; iy + 1 < static_cast<int>(ys.size()); ++iy) {
                    auto i00 = gridMap.find({ix, iy});
                    auto i10 = gridMap.find({ix + 1, iy});
                    auto i11 = gridMap.find({ix + 1, iy + 1});
                    auto i01 = gridMap.find({ix, iy + 1});
                    if (i00 == gridMap.end() || i10 == gridMap.end() ||
                        i11 == gridMap.end() || i01 == gridMap.end()) continue;
                    const auto& p00 = i00->second;
                    const auto& p10 = i10->second;
                    const auto& p11 = i11->second;
                    const auto& p01 = i01->second;
                    const Vec3 n = normalize3(cross3(p10.world - p00.world, p01.world - p00.world));
                    const double avgZ = (p00.vz + p10.vz + p11.vz + p01.vz) * 0.25;
                    const zr::Color avgCol = util::lerpColor(
                        util::lerpColor(p00.col, p10.col, 0.5f),
                        util::lerpColor(p01.col, p11.col, 0.5f), 0.5f);
                    const bool hi = ctx.hovered && ctx.hovered->id == p00.id;
                    if (hi) {
                        hoveredWorldPos = (p00.world + p10.world + p11.world + p01.world) * 0.25f;
                        hoveredColor = avgCol;
                    }
                    if (showGroundProj) {
                        scene.addPoly(
                            {{p00.world.x, 0.005f, p00.world.z}, {p10.world.x, 0.005f, p10.world.z},
                             {p11.world.x, 0.005f, p11.world.z}, {p01.world.x, 0.005f, p01.world.z}},
                            util::withAlpha(avgCol, groundProjAlpha),
                            util::withAlpha(avgCol, groundProjAlpha * 0.55f), 0.4f, 1);
                    }
                    scene.addPoly(
                        {p00.world, p10.world, p11.world, p01.world},
                        shadeBlinnPhong(avgCol, n, scene.viewDir, shading, hi, light),
                        showWire ? wireCol : zr::Color(0, 0, 0, 0),
                        showWire ? 0.65f : 0.0f,
                        2, true, s->seriesIndex(), p00.dataIdx, p00.id, p00.id, s->name(), avgZ, avgCol);
                }
            }
        } else if (st == "voxel3D" || st == "heatmap3D") {
            std::optional<visual::VisualMapping> voxelVm;
            if (hasVisualMap) {
                if (auto vm = ctx.ecModel.getComponent("visualMap", 0)) {
                    visual::VisualMapping m;
                    m.initFromModel(*vm, ctx.ecModel);
                    voxelVm = std::move(m);
                }
            }
            double minInt = 1e300, maxInt = -1e300;
            for (const auto& it : s->data().items()) {
                if (it.filteredOut || it.values.size() < 3) continue;
                const double iv = it.values.size() >= 4 ? it.values[3] : it.values[2];
                if (std::isfinite(iv)) {
                    minInt = (std::min)(minInt, iv);
                    maxInt = (std::max)(maxInt, iv);
                }
            }
            if (minInt > maxInt) { minInt = 0.0; maxInt = 100.0; }
            const double spanInt = (std::max)(1e-6, maxInt - minInt);
            const bool hasThresh = s->has("threshold", true) || s->has("minValue", true);
            const double thresh = s->has("threshold", true)
                ? s->getNumber("threshold", -1e300, true)
                : s->getNumber("minValue", -1e300, true);
            const float voxelFrac = std::clamp(s->getFloat("voxelSize", 0.78f, true), 0.25f, 0.98f);
            const float voxelAlpha = std::clamp(s->getModel("itemStyle").getFloat("opacity", 0.86f, true), 0.18f, 1.0f);
            const float cellX = boxW / static_cast<float>((std::max)(2, xSteps));
            const float cellZ = boxD / static_cast<float>((std::max)(2, ySteps));
            const float cellY = boxH / static_cast<float>((std::max)(2, zSplits));
            const float rX = (std::min)(0.16f, cellX * 0.44f * voxelFrac);
            const float rZ = (std::min)(0.16f, cellZ * 0.44f * voxelFrac);
            const float rY = (std::min)(0.14f, cellY * 0.44f * voxelFrac);
            const bool onBand = axX.isCategory || axY.isCategory;

            for (std::size_t i = 0; i < s->data().count(); ++i) {
                const auto& it = s->data().item(i);
                if (it.filteredOut || it.values.size() < 3) continue;
                const double vx = it.values[0], vy = it.values[1], vz = it.values[2];
                const double iv = it.values.size() >= 4 ? it.values[3] : vz;
                if (!std::isfinite(vx) || !std::isfinite(vy) || !std::isfinite(vz) || !std::isfinite(iv)) continue;
                if (!inZoomX(vx)) continue;
                if (hasThresh && iv < thresh) continue;

                const float normI = static_cast<float>(std::clamp((iv - minInt) / spanInt, 0.0, 1.0));
                const Vec3 c = mapPoint(vx, vy, vz, onBand);
                const float scaleP = (0.72f + 0.28f * normI) * ctx.animProgress;
                const float rx = rX * scaleP, ry = rY * scaleP, rz = rZ * scaleP;
                const float cy = (std::max)(ry + 0.01f, c.y);
                const zr::Color rawCol = voxelVm
                    ? voxelVm->mapColor(iv)
                    : (it.visualColor.value_or(defaultHeightColor(normI)));
                const zr::Color col = util::withAlpha(rawCol, voxelAlpha);
                const zr::Color border = util::withAlpha(util::liftColor(rawCol, -0.25f), voxelAlpha);
                const bool hi = ctx.hovered && ctx.hovered->id == it.id;
                if (hi) {
                    hoveredWorldPos = Vec3{c.x, cy, c.z};
                    hoveredColor = rawCol;
                }
                const float x0 = c.x - rx, x1 = c.x + rx;
                const float y0 = cy - ry, y1 = cy + ry;
                const float z0 = c.z - rz, z1 = c.z + rz;
                const std::string dispName = it.name.empty()
                    ? ("(" + util::formatNumber(vx, 0) + "," + util::formatNumber(vy, 0) + "," + util::formatNumber(vz, 0) + ")")
                    : it.name;
                scene.addPoly({{x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}},
                              shadeBlinnPhong(col, {0, 1, 0}, scene.viewDir, shading, hi, light),
                              border, 0.5f, 2, true, s->seriesIndex(), static_cast<int>(i), it.id, dispName, s->name(), iv, rawCol);
                scene.addPoly({{x0, y0, z1}, {x1, y0, z1}, {x1, y0, z0}, {x0, y0, z0}},
                              shadeBlinnPhong(col, {0, -1, 0}, scene.viewDir, shading, hi, light),
                              border, 0.5f, 2, true, s->seriesIndex(), static_cast<int>(i), it.id, dispName, s->name(), iv, rawCol);
                scene.addPoly({{x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}},
                              shadeBlinnPhong(col, {0, 0, 1}, scene.viewDir, shading, hi, light),
                              border, 0.5f, 2, true, s->seriesIndex(), static_cast<int>(i), it.id, dispName, s->name(), iv, rawCol);
                scene.addPoly({{x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}},
                              shadeBlinnPhong(col, {0, 0, -1}, scene.viewDir, shading, hi, light),
                              border, 0.5f, 2, true, s->seriesIndex(), static_cast<int>(i), it.id, dispName, s->name(), iv, rawCol);
                scene.addPoly({{x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}},
                              shadeBlinnPhong(col, {1, 0, 0}, scene.viewDir, shading, hi, light),
                              border, 0.5f, 2, true, s->seriesIndex(), static_cast<int>(i), it.id, dispName, s->name(), iv, rawCol);
                scene.addPoly({{x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}},
                              shadeBlinnPhong(col, {-1, 0, 0}, scene.viewDir, shading, hi, light),
                              border, 0.5f, 2, true, s->seriesIndex(), static_cast<int>(i), it.id, dispName, s->name(), iv, rawCol);
            }
        }

        // 3D markPoint (type: max/min/average or explicit coord: [x, y, z])
        if (s->has("markPoint", true)) {
            const auto mpM = s->getModel("markPoint");
            const Option* mpData = mpM.getRaw("data", true);
            const zr::Color defCol = mpM.getModel("itemStyle").getColor("color", true).value_or(sCol);
            const bool onBand = (st == "bar3D") && (axX.isCategory || axY.isCategory);
            if (mpData && mpData->is_array()) {
                for (const auto& entry : *mpData) {
                    if (!entry.is_object()) continue;
                    double mx = 0.0, my = 0.0, mz = 0.0;
                    bool found = false;
                    std::string label = entry.value("name", std::string{});
                    if (entry.contains("coord") && entry["coord"].is_array() && entry["coord"].size() >= 3) {
                        mx = axX.resolveCoord(entry["coord"][0], 0);
                        my = axY.resolveCoord(entry["coord"][1], 0);
                        mz = axZ.resolveCoord(entry["coord"][2], 0);
                        found = true;
                    } else if (entry.contains("type") && entry["type"].is_string()) {
                        const std::string kind = entry["type"].get<std::string>();
                        if (kind == "max" || kind == "min") {
                            double bestZ = (kind == "max") ? -1e300 : 1e300;
                            for (const auto& it : s->data().items()) {
                                if (it.filteredOut || it.values.size() < 3 || !std::isfinite(it.values[2])) continue;
                                if ((kind == "max" && it.values[2] > bestZ) || (kind == "min" && it.values[2] < bestZ)) {
                                    bestZ = it.values[2]; mx = it.values[0]; my = it.values[1]; mz = it.values[2]; found = true;
                                }
                            }
                            if (label.empty()) label = (kind == "max" ? "Max" : "Min");
                        } else if (kind == "average") {
                            double sx = 0.0, sy = 0.0, sz = 0.0; int cnt = 0;
                            for (const auto& it : s->data().items()) {
                                if (it.filteredOut || it.values.size() < 3 || !std::isfinite(it.values[2])) continue;
                                sx += it.values[0]; sy += it.values[1]; sz += it.values[2]; ++cnt;
                            }
                            if (cnt > 0) {
                                mx = sx / cnt; my = sy / cnt; mz = sz / cnt; found = true;
                                if (label.empty()) label = "Avg";
                            }
                        }
                    }
                    if (!found) continue;
                    zr::Color mCol = defCol;
                    if (entry.contains("itemStyle") && entry["itemStyle"].is_object() && entry["itemStyle"].contains("color")) {
                        mCol = util::parseColor(entry["itemStyle"].value("color", std::string{})).value_or(mCol);
                    }
                    const Vec3 anchor = mapPoint(mx, my, mz, onBand);
                    const Vec3 beacon = {anchor.x, anchor.y + 0.16f, anchor.z};
                    scene.addLine(anchor, beacon, mCol, 1.6f, 4);
                    scene.addSphere(beacon, 5.2f, mCol, 4, false, -1, -1, "", "", "", mz);
                    const std::string txt = label.empty()
                        ? util::formatNumber(mz, 1)
                        : (label + ": " + util::formatNumber(mz, 1));
                    const auto lp = cam.project({beacon.x, beacon.y + 0.09f, beacon.z});
                    scene.labels.push_back({txt, lp, ctx.ecModel.textColor(), 9.8f, zr::TextAlign::Center});
                }
            }
        }

        // 3D markLine (zAxis horizontal threshold plane frame or 2-point 3D coord segment)
        if (s->has("markLine", true)) {
            const auto mlM = s->getModel("markLine");
            const Option* mlData = mlM.getRaw("data", true);
            const zr::Color defCol = mlM.getModel("lineStyle").getColor("color", true)
                .value_or(util::parseColor("#ef4444").value_or(sCol));
            const float defW = mlM.getModel("lineStyle").getFloat("width", 1.6f, true);
            if (mlData && mlData->is_array()) {
                for (const auto& entry : *mlData) {
                    if (entry.is_object() && (entry.contains("zAxis") || entry.contains("yAxis"))) {
                        const double zVal = entry.contains("zAxis")
                            ? axZ.resolveCoord(entry["zAxis"], 0)
                            : axZ.resolveCoord(entry["yAxis"], 0);
                        const float yM = axZ.normalize(zVal, false) * boxH * ctx.animProgress;
                        const std::string lbl = entry.value("name", util::formatNumber(zVal, 1));
                        scene.addPoly({{-hx, yM, -hz}, {hx, yM, -hz}, {hx, yM, hz}, {-hx, yM, hz}},
                                      util::withAlpha(defCol, 0.08f), defCol, defW, 4);
                        const auto lp = cam.project({frontX + (frontX > 0 ? 0.12f : -0.12f), yM, frontZ});
                        scene.labels.push_back({lbl, lp, defCol, 9.8f,
                                                frontX > 0 ? zr::TextAlign::Left : zr::TextAlign::Right});
                    } else if (entry.is_array() && entry.size() >= 2 &&
                               entry[0].is_object() && entry[1].is_object() &&
                               entry[0].contains("coord") && entry[1].contains("coord") &&
                               entry[0]["coord"].is_array() && entry[0]["coord"].size() >= 3 &&
                               entry[1]["coord"].is_array() && entry[1]["coord"].size() >= 3) {
                        const Vec3 a = mapPoint(axX.resolveCoord(entry[0]["coord"][0], 0),
                                                axY.resolveCoord(entry[0]["coord"][1], 0),
                                                axZ.resolveCoord(entry[0]["coord"][2], 0), false);
                        const Vec3 b = mapPoint(axX.resolveCoord(entry[1]["coord"][0], 0),
                                                axY.resolveCoord(entry[1]["coord"][1], 0),
                                                axZ.resolveCoord(entry[1]["coord"][2], 0), false);
                        scene.addLine(a, b, defCol, defW, 4);
                        const std::string lbl = entry[0].value("name", std::string{});
                        if (!lbl.empty()) {
                            scene.labels.push_back({lbl, cam.project((a + b) * 0.5f + Vec3{0, 0.08f, 0}), defCol, 9.8f});
                        }
                    }
                }
            }
        }

        // 3D markArea (zAxis horizontal slab volume or 2-corner [coord0, coord1] 3D bounding box)
        if (s->has("markArea", true)) {
            const auto maM = s->getModel("markArea");
            const Option* maData = maM.getRaw("data", true);
            const zr::Color defFill = maM.getModel("itemStyle").getColor("color", true)
                .value_or(util::parseColor("#38bdf8").value_or(sCol));
            const float defOpacity = std::clamp(maM.getModel("itemStyle").getFloat("opacity", 0.14f, true), 0.04f, 0.65f);
            if (maData && maData->is_array()) {
                for (const auto& pair : *maData) {
                    if (!pair.is_array() || pair.size() < 2 || !pair[0].is_object() || !pair[1].is_object()) continue;
                    const auto& p0 = pair[0];
                    const auto& p1 = pair[1];
                    float x0 = -hx, x1 = hx, y0 = 0.0f, y1 = boxH, z0 = -hz, z1 = hz;
                    bool valid = false;
                    if ((p0.contains("zAxis") || p0.contains("yAxis")) && (p1.contains("zAxis") || p1.contains("yAxis"))) {
                        const double zv0 = p0.contains("zAxis") ? axZ.resolveCoord(p0["zAxis"], 0) : axZ.resolveCoord(p0["yAxis"], 0);
                        const double zv1 = p1.contains("zAxis") ? axZ.resolveCoord(p1["zAxis"], 0) : axZ.resolveCoord(p1["yAxis"], 0);
                        const float ya = axZ.normalize(zv0, false) * boxH * ctx.animProgress;
                        const float yb = axZ.normalize(zv1, false) * boxH * ctx.animProgress;
                        y0 = (std::min)(ya, yb);
                        y1 = (std::max)(ya, yb);
                        valid = true;
                    } else if (p0.contains("coord") && p1.contains("coord") &&
                               p0["coord"].is_array() && p0["coord"].size() >= 3 &&
                               p1["coord"].is_array() && p1["coord"].size() >= 3) {
                        const Vec3 a = mapPoint(axX.resolveCoord(p0["coord"][0], 0),
                                                axY.resolveCoord(p0["coord"][1], 0),
                                                axZ.resolveCoord(p0["coord"][2], 0), false);
                        const Vec3 b = mapPoint(axX.resolveCoord(p1["coord"][0], 0),
                                                axY.resolveCoord(p1["coord"][1], 0),
                                                axZ.resolveCoord(p1["coord"][2], 0), false);
                        x0 = (std::min)(a.x, b.x); x1 = (std::max)(a.x, b.x);
                        y0 = (std::min)(a.y, b.y); y1 = (std::max)(a.y, b.y);
                        z0 = (std::min)(a.z, b.z); z1 = (std::max)(a.z, b.z);
                        valid = true;
                    }
                    if (!valid) continue;
                    zr::Color boxCol = defFill;
                    if (p0.contains("itemStyle") && p0["itemStyle"].is_object() && p0["itemStyle"].contains("color")) {
                        boxCol = util::parseColor(p0["itemStyle"].value("color", std::string{})).value_or(boxCol);
                    }
                    const zr::Color fillC = util::withAlpha(boxCol, defOpacity);
                    const zr::Color edgeC = util::withAlpha(boxCol, (std::min)(0.9f, defOpacity * 3.5f));
                    scene.addPoly({{x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}}, fillC, edgeC, 1.1f, 3);
                    scene.addPoly({{x0, y0, z1}, {x1, y0, z1}, {x1, y0, z0}, {x0, y0, z0}}, fillC, edgeC, 1.1f, 3);
                    scene.addPoly({{x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}}, fillC, edgeC, 1.1f, 3);
                    scene.addPoly({{x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}}, fillC, edgeC, 1.1f, 3);
                    scene.addPoly({{x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}}, fillC, edgeC, 1.1f, 3);
                    scene.addPoly({{x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}}, fillC, edgeC, 1.1f, 3);
                    const std::string lbl = p0.value("name", std::string{});
                    if (!lbl.empty()) {
                        scene.labels.push_back({lbl, cam.project({(x0 + x1) * 0.5f, y1 + 0.08f, (z0 + z1) * 0.5f}),
                                                edgeC, 10.0f, zr::TextAlign::Center});
                    }
                }
            }
        }
    }

    // Optional grid3D.axisPointer 3D crosshair projection lines on hovered datum
    const bool showAxisPtr = grid3d
        ? grid3d->getModel("axisPointer").getBool("show", true, true)
        : true;
    if (showAxisPtr && hoveredWorldPos.has_value()) {
        const Vec3 hp = *hoveredWorldPos;
        const zr::Color ptrCol = grid3d
            ? grid3d->getModel("axisPointer").getModel("lineStyle").getColor("color", true)
                .value_or(util::withAlpha(hoveredColor, 0.85f))
            : util::withAlpha(hoveredColor, 0.85f);
        const float ptrW = grid3d
            ? grid3d->getModel("axisPointer").getModel("lineStyle").getFloat("width", 1.3f, true)
            : 1.3f;
        // Vertical drop to floor + horizontal projections to both adaptive back walls
        scene.addLine(hp, {hp.x, 0.0f, hp.z}, ptrCol, ptrW, 4);
        scene.addLine(hp, {hp.x, hp.y, backZ}, ptrCol, ptrW, 4);
        scene.addLine(hp, {backX, hp.y, hp.z}, ptrCol, ptrW, 4);
        // Floor traces to walls
        scene.addLine({hp.x, 0.004f, hp.z}, {hp.x, 0.004f, backZ}, util::withAlpha(ptrCol, 0.6f), ptrW * 0.85f, 4);
        scene.addLine({hp.x, 0.004f, hp.z}, {backX, 0.004f, hp.z}, util::withAlpha(ptrCol, 0.6f), ptrW * 0.85f, 4);
        // Floor target dot
        scene.addSphere({hp.x, 0.006f, hp.z}, 3.2f, ptrCol, 4, false, -1, -1, "", "", "", 0.0);
    }

    scene.emitToStorage(ctx, "ec-grid-3d", 2);
}


} // namespace gChart::chart::detail3d
