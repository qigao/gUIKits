#include "chart/3d/charts_3d_internal.h"

namespace gChart::chart::detail3d {

void renderGlobeScene(RenderContext& ctx, const std::shared_ptr<ComponentModel>& globeComp) {
    const auto& v3 = ctx.ecModel.view3DState();
    const Camera3D cam(ctx.width, ctx.height, v3.alpha, v3.beta, v3.distance, 0.0f,
                       v3.orthographic, v3.orthographicSize, v3.panX, v3.panY);
    const Light3D light = parseLight3D(globeComp.get());
    Scene3DBuilder scene(cam, light);

    const float R = 1.02f;
    float cDepth = 0.0f, cScale = 100.0f;
    const zr::Vec2 center2D = cam.project({0, 0, 0}, &cDepth, &cScale);
    // Exact perspective tangent-cone silhouette radius and horizon plane distance
    const float horizonDot = cam.orthographic ? 0.0f : (R / cam.distance);
    const float screenR = cam.orthographic
        ? (R * cam.orthoScale)
        : (R * cam.focal / std::sqrt((std::max)(0.1f, cam.distance * cam.distance - R * R)));

    auto bgGroup = std::make_shared<zr::Group>();
    bgGroup->id = "ec-globe-base";
    bgGroup->z = 1;

    // Optional globe.environment backdrop ("starfield" / "stars" / CSS color)
    if (globeComp && globeComp->has("environment", true)) {
        const std::string envStr = globeComp->getString("environment", "", true);
        if (envStr == "starfield" || envStr == "stars") {
            auto* sky = bgGroup->addNew<zr::Rect>();
            sky->rx = 0.0f; sky->ry = 0.0f;
            sky->width = ctx.width; sky->height = ctx.height;
            sky->silent = true; sky->z = 0;
            sky->style.fill = zr::Paint::solid(zr::Color(0.025f, 0.05f, 0.12f, 1.0f));

            // Deterministic cosmic starfield
            unsigned int seed = 0x5EED1234u;
            auto nextRand = [&]() -> float {
                seed = seed * 1664525u + 1013904223u;
                return static_cast<float>((seed >> 8) & 0xFFFFu) / 65535.0f;
            };
            for (int si = 0; si < 56; ++si) {
                const float sx = nextRand() * ctx.width;
                const float sy = nextRand() * ctx.height;
                const float sr = 0.7f + nextRand() * 1.4f;
                const float sa = 0.35f + nextRand() * 0.6f;
                auto* star = bgGroup->addNew<zr::Circle>();
                star->cx = sx; star->cy = sy; star->r = sr;
                star->silent = true; star->z = 0;
                star->style.fill = zr::Paint::solid(zr::Color(0.88f, 0.94f, 1.0f, sa));
            }
        } else if (auto envCol = util::parseColor(envStr)) {
            auto* sky = bgGroup->addNew<zr::Rect>();
            sky->rx = 0.0f; sky->ry = 0.0f;
            sky->width = ctx.width; sky->height = ctx.height;
            sky->silent = true; sky->z = 0;
            sky->style.fill = zr::Paint::solid(*envCol);
        }
    }

    // Atmosphere rim halo (customizable via globe.atmosphere: { show, color, offset })
    const bool showAtmo = !globeComp || !globeComp->has("atmosphere", true) ||
                          globeComp->getModel("atmosphere").getBool("show", true, true);
    if (showAtmo) {
        const auto atmoM = globeComp ? globeComp->getModel("atmosphere") : Model{};
        const zr::Color atmoCol = atmoM.getColor("color", true).value_or(zr::Color(0.28f, 0.68f, 1.0f, 1.0f));
        const float atmoOffset = std::clamp(atmoM.getFloat("offset", 6.0f, true), 2.0f, 22.0f);
        auto* halo = bgGroup->addNew<zr::Circle>();
        halo->cx = center2D.x; halo->cy = center2D.y; halo->r = screenR * (1.0f + atmoOffset * 0.01f);
        halo->silent = true; halo->z = 1;
        zr::RadialGradient haloGrad(0.5f, 0.5f, 0.52f);
        haloGrad.add_stop(0.82f, util::withAlpha(atmoCol, 0.0f));
        haloGrad.add_stop(0.96f, util::withAlpha(atmoCol, 0.30f));
        haloGrad.add_stop(1.0f, util::withAlpha(atmoCol, 0.0f));
        halo->style.fill = zr::Paint(haloGrad);
    }

    // Shaded Earth sphere
    const zr::Color oceanBase = globeComp && globeComp->has("baseColor", true)
        ? globeComp->getColor("baseColor", true).value_or(zr::Color(0.08f, 0.24f, 0.48f, 1.0f))
        : zr::Color(0.08f, 0.24f, 0.48f, 1.0f);
    auto* sphere = bgGroup->addNew<zr::Circle>();
    sphere->cx = center2D.x; sphere->cy = center2D.y; sphere->r = screenR;
    sphere->silent = true; sphere->z = 1;
    zr::RadialGradient earthGrad(0.36f, 0.32f, 0.72f);
    earthGrad.add_stop(0.0f, util::liftColor(oceanBase, 0.32f));
    earthGrad.add_stop(0.62f, oceanBase);
    earthGrad.add_stop(1.0f, util::liftColor(oceanBase, -0.45f));
    sphere->style.fill = zr::Paint(earthGrad);
    sphere->style.stroke = zr::Paint::solid(util::withAlpha(util::liftColor(oceanBase, 0.4f), 0.5f));
    sphere->style.lineWidth = 1.2f;
    ctx.storage.addRoot(bgGroup);

    const Vec3 viewDir = cam.viewDirWorld();
    const float surfR = R * 1.003f;
    const float horizonDist = surfR * horizonDot;
    const float horizonRingR = std::sqrt((std::max)(0.0f, surfR * surfR - horizonDist * horizonDist));
    const zr::Color gratCol = util::withAlpha(zr::Color(0.65f, 0.85f, 1.0f, 1.0f), 0.22f);

    auto projectToHorizonRim = [&](Vec3 p) -> Vec3 {
        Vec3 perp = p - viewDir * dot3(p, viewDir);
        const float plen = std::sqrt(dot3(perp, perp));
        if (plen < 1e-5f) return viewDir * surfR;
        return viewDir * horizonDist + perp * (horizonRingR / plen);
    };

    auto addClippedGlobeLine = [&](Vec3 a, Vec3 b, zr::Color col, float width, int layer) {
        const float fa = dot3(a, viewDir) - horizonDist;
        const float fb = dot3(b, viewDir) - horizonDist;
        if (fa < 0.0f && fb < 0.0f) return;
        Vec3 pa = a, pb = b;
        if (fa < 0.0f) {
            const float t = fa / (fa - fb);
            pa = projectToHorizonRim(a + (b - a) * t);
        } else if (fb < 0.0f) {
            const float t = fa / (fa - fb);
            pb = projectToHorizonRim(a + (b - a) * t);
        }
        scene.addLine(pa, pb, col, width, layer);
    };

    // Latitude parallels & longitude meridians (exact horizon-clipped)
    for (int lat = -60; lat <= 60; lat += 30) {
        for (int lon = -180; lon < 180; lon += 10) {
            addClippedGlobeLine(lonLatToSphere(lon, lat, surfR),
                                lonLatToSphere(lon + 10, lat, surfR), gratCol, 0.75f, 1);
        }
    }
    for (int lon = -180; lon < 180; lon += 30) {
        for (int lat = -80; lat < 80; lat += 10) {
            addClippedGlobeLine(lonLatToSphere(lon, lat, surfR),
                                lonLatToSphere(lon, lat + 10, surfR), gratCol, 0.75f, 1);
        }
    }

    // Real world coastlines on front hemisphere (with great-circle subdivision + exact Sutherland-Hodgman horizon clipping)
    util::GeoMapData landMap;
    if (globeComp && globeComp->has("map", true)) {
        if (const auto* reg = util::getRegisteredMap(globeComp->getString("map", "", true))) {
            landMap = *reg;
        }
    }
    if (landMap.regions.empty()) {
        if (const auto* worldReg = util::getRegisteredMap("world")) {
            landMap = *worldReg;
        }
    }
    zr::Color landCol = util::parseColor("#2d6a4f").value_or(zr::Color(0.2f, 0.5f, 0.35f, 1.0f));
    if (globeComp) {
        if (auto c = globeComp->getColor("landColor", true)) landCol = *c;
        else if (auto c2 = globeComp->getModel("itemStyle").getColor("areaColor", true)) landCol = *c2;
    }
    const zr::Color landStroke = util::withAlpha(util::liftColor(landCol, 0.38f), 0.35f);
    for (const auto& reg : landMap.regions) {
        for (const auto& poly : reg.polygons) {
            if (poly.size() < 3) continue;
            // Convert to 3D sphere points with great-circle subdivision for long edges
            std::vector<Vec3> ring3d;
            ring3d.reserve(poly.size() + 8);
            bool anyFront = false;
            for (std::size_t k = 0; k < poly.size(); ++k) {
                const auto& a = poly[k];
                const auto& b = poly[(k + 1) % poly.size()];
                const Vec3 va = lonLatToSphere(a.x, a.y, surfR);
                const Vec3 vb = lonLatToSphere(b.x, b.y, surfR);
                if (dot3(va, viewDir) >= horizonDist) anyFront = true;
                ring3d.push_back(va);
                const float cosAng = std::clamp(dot3(normalize3(va), normalize3(vb)), -1.0f, 1.0f);
                const float ang = std::acos(cosAng);
                if (ang > 0.14f) { // > ~8 deg: subdivide along great circle
                    const int subs = (std::min)(8, static_cast<int>(std::ceil(ang / 0.14f)));
                    for (int s = 1; s < subs; ++s) {
                        const float t = static_cast<float>(s) / static_cast<float>(subs);
                        const Vec3 mid = normalize3(va * (1.0f - t) + vb * t) * surfR;
                        if (dot3(mid, viewDir) >= horizonDist) anyFront = true;
                        ring3d.push_back(mid);
                    }
                }
            }
            if (!anyFront || ring3d.size() < 3) continue;

            // Exact Sutherland-Hodgman clipping against tangent horizon plane dot(p, viewDir) >= horizonDist
            std::vector<Vec3> clipped;
            clipped.reserve(ring3d.size() + 4);
            const std::size_t rn = ring3d.size();
            for (std::size_t k = 0; k < rn; ++k) {
                const Vec3& curr = ring3d[k];
                const Vec3& next = ring3d[(k + 1) % rn];
                const float fc = dot3(curr, viewDir) - horizonDist;
                const float fn = dot3(next, viewDir) - horizonDist;
                if (fc >= 0.0f) {
                    clipped.push_back(curr);
                    if (fn < 0.0f) {
                        const float t = fc / (fc - fn);
                        clipped.push_back(projectToHorizonRim(curr + (next - curr) * t));
                    }
                } else if (fn >= 0.0f) {
                    const float t = fc / (fc - fn);
                    clipped.push_back(projectToHorizonRim(curr + (next - curr) * t));
                }
            }
            if (clipped.size() >= 3) {
                Vec3 avgN{0, 0, 0};
                for (const auto& p : clipped) avgN = avgN + p;
                scene.addPoly(clipped, shadeBlinnPhong(landCol, normalize3(avgN), viewDir, "lambert", false, light),
                              landStroke, 0.5f, 1);
            }
        }
    }

    auto isVisibleOnGlobe = [&](Vec3 p) -> bool {
        const float dAlong = dot3(p, viewDir);
        if (dAlong >= horizonDist) return true;
        // Elevated point behind horizon plane is still visible if outside the sphere's silhouette cylinder
        const Vec3 perp = p - viewDir * dAlong;
        return dot3(perp, perp) > (R * R * 1.01f);
    };

    // Render globe-bound series: lines3D, scatter3D, bar3D
    for (const auto& s : ctx.ecModel.series()) {
        if (!s->visible) continue;
        const auto& st = s->subType();
        if (st != "lines3D" && st != "scatter3D" && st != "bar3D") continue;
        if (s->has("coordinateSystem", true) && s->coordinateSystem() != "globe") continue;

        const zr::Color sCol = s->data().seriesColor;
        if (st == "lines3D") {
            const Option* rawData = s->getRaw("data", true);
            if (!rawData || !rawData->is_array()) continue;
            const auto ls = s->getModel("lineStyle");
            const zr::Color lineCol = ls.getColor("color", true).value_or(sCol);
            const float lineW = ls.getFloat("width", 1.8f, true);
            const auto eff = s->getModel("effect");
            const bool showEffect = eff.getBool("show", false, true);
            const float effSize = eff.getFloat("symbolSize", 6.5f, true);
            const float trailLen = std::clamp(eff.getFloat("trailLength", 0.22f, true), 0.05f, 0.5f);
            const zr::Color effCol = eff.getColor("color", true).value_or(util::liftColor(lineCol, 0.35f));

            for (std::size_t ri = 0; ri < rawData->size(); ++ri) {
                const auto& item = (*rawData)[ri];
                const Option* coords = item.is_array() ? &item
                    : (item.is_object() && item.contains("coords") && item["coords"].is_array() ? &item["coords"] : nullptr);
                if (!coords || coords->size() < 2) continue;
                const auto& c0 = (*coords)[0];
                const auto& c1 = (*coords)[1];
                if (!c0.is_array() || c0.size() < 2 || !c1.is_array() || c1.size() < 2) continue;
                const Vec3 p0 = lonLatToSphere(c0[0].get<double>(), c0[1].get<double>(), R * 1.01f);
                const Vec3 p1 = lonLatToSphere(c1[0].get<double>(), c1[1].get<double>(), R * 1.01f);
                const float chord = std::sqrt(dot3(p1 - p0, p1 - p0));
                const Vec3 midDir = normalize3(p0 + p1);
                const Vec3 ctrl = midDir * (R * (1.16f + 0.28f * chord));
                auto evalArc = [&](float t) -> Vec3 {
                    const float u = 1.0f - t;
                    return p0 * (u * u) + ctrl * (2.0f * u * t) + p1 * (t * t);
                };
                const std::string routeName = item.is_object()
                    ? item.value("name", "Route " + std::to_string(ri + 1))
                    : ("Route " + std::to_string(ri + 1));
                const std::string routeId = s->name() + "_route_" + std::to_string(ri);
                const double routeVal = (item.is_object() && item.contains("value") && item["value"].is_number())
                    ? item["value"].get<double>() : static_cast<double>(chord * 1000.0f);
                constexpr int kSegs = 20;
                Vec3 prev = p0;
                for (int k = 1; k <= kSegs; ++k) {
                    const Vec3 cur = evalArc(static_cast<float>(k) / static_cast<float>(kSegs));
                    if (isVisibleOnGlobe(prev) && isVisibleOnGlobe(cur)) {
                        scene.addLine(prev, cur, lineCol, lineW, 3, true,
                                      s->seriesIndex(), static_cast<int>(ri), routeId, routeName,
                                      s->name(), routeVal, lineCol);
                    }
                    prev = cur;
                }
                if (showEffect) {
                    const float headT = std::fmod(v3.effectPhase + static_cast<float>(ri) * 0.23f, 1.0f);
                    const Vec3 headPos = evalArc(headT);
                    if (isVisibleOnGlobe(headPos)) {
                        constexpr int kTrail = 5;
                        for (int tk = 0; tk < kTrail; ++tk) {
                            const float t0 = (std::max)(0.0f, headT - trailLen * static_cast<float>(kTrail - tk) / static_cast<float>(kTrail));
                            const float t1 = (std::max)(0.0f, headT - trailLen * static_cast<float>(kTrail - tk - 1) / static_cast<float>(kTrail));
                            if (t1 > t0 + 1e-4f) {
                                const Vec3 a = evalArc(t0), b = evalArc(t1);
                                if (isVisibleOnGlobe(a) && isVisibleOnGlobe(b)) {
                                    const float alpha = 0.25f + 0.7f * static_cast<float>(tk + 1) / static_cast<float>(kTrail);
                                    scene.addLine(a, b, util::withAlpha(effCol, alpha), lineW + 1.4f, 4);
                                }
                            }
                        }
                        scene.addSphere(headPos, effSize * 0.5f, effCol, 4, false, -1, -1, "", "", "", 0.0);
                    }
                }
            }
        } else if (st == "scatter3D") {
            const float symSz = s->getFloat("symbolSize", 10.0f, true);
            for (std::size_t i = 0; i < s->data().count(); ++i) {
                const auto& it = s->data().item(i);
                if (it.filteredOut || it.values.size() < 2) continue;
                const Vec3 p = lonLatToSphere(it.values[0], it.values[1], R * 1.012f);
                if (dot3(p, viewDir) < horizonDist) continue;
                const double val = it.values.size() >= 3 ? it.values[2] : it.values[1];
                const zr::Color col = it.visualColor.value_or(sCol);
                const float rPx = (it.visualSize.value_or(symSz)) * 0.5f;
                scene.addSphere(p, rPx, col, 4, true, s->seriesIndex(), static_cast<int>(i),
                                it.id, it.name, s->name(), val);
            }
        } else if (st == "bar3D") {
            double maxVal = 1.0;
            for (const auto& it : s->data().items()) {
                if (it.values.size() >= 3 && std::isfinite(it.values[2])) {
                    maxVal = (std::max)(maxVal, std::abs(it.values[2]));
                }
            }
            const std::string shading = s->getString("shading", "lambert", true);
            const float barRad = std::clamp(s->getFloat("barSize", 1.0f, true) * 0.024f, 0.014f, 0.055f);
            for (std::size_t i = 0; i < s->data().count(); ++i) {
                const auto& it = s->data().item(i);
                if (it.filteredOut || it.values.size() < 3) continue;
                const Vec3 base = lonLatToSphere(it.values[0], it.values[1], R * 1.005f);
                const Vec3 dir = normalize3(base);
                if (dot3(dir, viewDir) < -0.05f) continue;
                const float h = 0.06f + static_cast<float>(std::clamp(std::abs(it.values[2]) / maxVal, 0.0, 1.0)) * 0.42f;
                const Vec3 tip = dir * (R * 1.005f + h * ctx.animProgress);
                const zr::Color col = it.visualColor.value_or(sCol);
                const zr::Color border = util::liftColor(col, -0.25f);
                const bool hi = ctx.hovered && ctx.hovered->id == it.id;

                // Orthonormal tangent basis on sphere surface for true 3D radial pillar
                const Vec3 refUp = std::abs(dir.y) < 0.92f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
                const Vec3 t1 = normalize3(cross3(refUp, dir)) * barRad;
                const Vec3 t2 = normalize3(cross3(dir, t1)) * barRad;
                const Vec3 b0 = base - t1 - t2, b1 = base + t1 - t2, b2 = base + t1 + t2, b3 = base - t1 + t2;
                const Vec3 u0 = tip - t1 - t2, u1 = tip + t1 - t2, u2 = tip + t1 + t2, u3 = tip - t1 + t2;
                const Vec3 bPts[4] = {b0, b1, b2, b3};
                const Vec3 uPts[4] = {u0, u1, u2, u3};
                const Vec3 sNormals[4] = {
                    normalize3(t2 * -1.0f), normalize3(t1), normalize3(t2), normalize3(t1 * -1.0f)
                };
                for (int k = 0; k < 4; ++k) {
                    const int kn = (k + 1) % 4;
                    scene.addPoly({bPts[k], bPts[kn], uPts[kn], uPts[k]},
                                  shadeBlinnPhong(col, sNormals[k], viewDir, shading, hi, light),
                                  border, 0.45f, 3, true, s->seriesIndex(), static_cast<int>(i),
                                  it.id, it.name, s->name(), it.values[2], col);
                }
                scene.addPoly({u0, u1, u2, u3},
                              shadeBlinnPhong(col, dir, viewDir, shading, hi, light),
                              border, 0.55f, 3, true, s->seriesIndex(), static_cast<int>(i),
                              it.id, it.name, s->name(), it.values[2], col);
            }
        }
    }

    scene.emitToStorage(ctx, "ec-globe-3d", 2);
}

void renderGeo3DScene(RenderContext& ctx) {
    const auto& v3 = ctx.ecModel.view3DState();
    const Camera3D cam(ctx.width, ctx.height, v3.alpha, v3.beta, v3.distance, 0.14f,
                       v3.orthographic, v3.orthographicSize, v3.panX, v3.panY);
    const auto geo3dCompInit = ctx.ecModel.getComponent("geo3D", 0);
    Scene3DBuilder scene(cam, parseLight3D(geo3dCompInit.get()));

    // Find geo3D component or map3D series
    std::shared_ptr<SeriesModel> mapSeries;
    for (const auto& s : ctx.ecModel.series()) {
        if (s->visible && s->subType() == "map3D") {
            mapSeries = s;
            break;
        }
    }
    const auto geo3dComp = ctx.ecModel.getComponent("geo3D", 0);
    util::GeoMapData mapData;
    if (mapSeries) {
        util::GeoMapData inlineItems;
        for (const auto& it : mapSeries->data().items()) {
            if (it.rawItem.is_object() && it.rawItem.contains("geometry")) {
                auto parsed = util::parseGeoJson(it.rawItem["geometry"], it.name);
                for (auto& r : parsed.regions) {
                    if (r.name.empty()) r.name = it.name;
                    inlineItems.regions.push_back(std::move(r));
                }
            }
        }
        if (const auto* inlineGeo = mapSeries->getRaw("geoJson", true)) {
            mapData = util::parseGeoJson(*inlineGeo, "map3D");
        } else if (!inlineItems.regions.empty()) {
            mapData = std::move(inlineItems);
        } else if (const auto* reg = util::getRegisteredMap(mapSeries->getString("map", "", true))) {
            mapData = *reg;
        }
    }
    if (mapData.regions.empty() && geo3dComp) {
        if (const auto* inlineGeo = geo3dComp->getRaw("geoJson", true)) {
            mapData = util::parseGeoJson(*inlineGeo, geo3dComp->getString("map", "geo3D", true));
        } else if (const auto* reg = util::getRegisteredMap(geo3dComp->getString("map", "", true))) {
            mapData = *reg;
        }
    }
    if (mapData.regions.empty()) return;

    const float aspectScale = mapSeries
        ? std::clamp(mapSeries->getFloat("aspectScale", 0.75f, true), 0.25f, 2.0f)
        : (geo3dComp ? std::clamp(geo3dComp->getFloat("aspectScale", 0.75f, true), 0.25f, 2.0f) : 0.75f);
    const bool useMercator = (mapSeries && mapSeries->getString("projection", "", true) == "mercator") ||
                             (geo3dComp && geo3dComp->getString("projection", "", true) == "mercator");
    auto projGeo = [&](double lon, double lat) -> zr::Vec2 {
        return useMercator ? util::projectMercator(lon, lat)
                           : util::projectEquirectangular(lon, lat, aspectScale);
    };

    float minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
    for (const auto& r : mapData.regions) {
        for (const auto& poly : r.polygons) {
            for (const auto& pt : poly) {
                const auto m = projGeo(pt.x, pt.y);
                minX = (std::min)(minX, m.x); maxX = (std::max)(maxX, m.x);
                minZ = (std::min)(minZ, m.y); maxZ = (std::max)(maxZ, m.y);
            }
        }
    }
    const float spanX = (std::max)(1e-4f, maxX - minX);
    const float spanZ = (std::max)(1e-4f, maxZ - minZ);
    const float mapScale = (std::min)(2.25f / spanX, 1.55f / spanZ);
    auto toWorld = [&](double lon, double lat, float y) -> Vec3 {
        const auto m = projGeo(lon, lat);
        return {(m.x - (minX + maxX) * 0.5f) * mapScale, y, (m.y - (minZ + maxZ) * 0.5f) * mapScale};
    };

    double maxV = 1.0;
    if (mapSeries) {
        for (const auto& it : mapSeries->data().items()) maxV = (std::max)(maxV, std::abs(it.primaryValue()));
    }
    const std::string shading = mapSeries ? mapSeries->getString("shading", "lambert", true) : "lambert";
    const float baseH = mapSeries ? mapSeries->getFloat("regionHeight", 0.14f, true) : 0.12f;
    const auto mapIs = mapSeries ? mapSeries->getModel("itemStyle")
        : (geo3dComp ? geo3dComp->getModel("itemStyle") : Model{});
    const zr::Color defaultRegionCol = mapIs.getColor("areaColor", true)
        .value_or(mapIs.getColor("color", true).value_or(util::parseColor("#cbd5e1").value()));
    const zr::Color mapBorderCol = mapIs.getColor("borderColor", true).value_or(zr::Color(0.25f, 0.30f, 0.38f, 0.65f));
    const auto mapLblM = mapSeries ? mapSeries->getModel("label")
        : (geo3dComp ? geo3dComp->getModel("label") : Model{});
    const bool showMapLbl = mapLblM.getBool("show", false, true);
    const zr::Color mapLblCol = mapLblM.getColor("color", true).value_or(ctx.ecModel.textColor());
    const float mapLblSz = mapLblM.getFloat("fontSize", 9.8f, true);
    std::optional<zr::Color> emphAreaCol;
    if (mapSeries) {
        const auto emphItem = mapSeries->getModel("emphasis").getModel("itemStyle");
        emphAreaCol = emphItem.getColor("areaColor", true);
        if (!emphAreaCol) emphAreaCol = emphItem.getColor("color", true);
    }

    for (std::size_t ri = 0; ri < mapData.regions.size(); ++ri) {
        const auto& r = mapData.regions[ri];
        double val = 0.0;
        bool hasSeriesMatch = false;
        std::string id = r.name;
        int dIdx = static_cast<int>(ri);
        zr::Color col = mapSeries ? defaultRegionCol : ctx.ecModel.getPaletteColor(ri);
        if (mapSeries) {
            for (std::size_t i = 0; i < mapSeries->data().count(); ++i) {
                const auto& it = mapSeries->data().item(i);
                if (util::matchGeoRegionName(r.name, it.name)) {
                    val = it.primaryValue();
                    id = it.id;
                    dIdx = static_cast<int>(i);
                    hasSeriesMatch = true;
                    col = it.visualColor.value_or(ctx.ecModel.getPaletteColor(i));
                    break;
                }
            }
        }
        const bool hi = ctx.hovered && (ctx.hovered->id == id || util::matchGeoRegionName(r.name, ctx.hovered->name));
        const zr::Color drawCol = (hi && emphAreaCol) ? *emphAreaCol : col;
        const float h = (hasSeriesMatch
            ? (baseH * 0.45f + static_cast<float>(std::clamp(std::abs(val) / maxV, 0.0, 1.0)) * 0.34f)
            : (baseH * 0.45f)) * ctx.animProgress;

        for (const auto& poly : r.polygons) {
            if (poly.size() < 3) continue;
            std::vector<Vec3> topPts;
            topPts.reserve(poly.size());
            for (const auto& pt : poly) {
                const Vec3 wp = toWorld(pt.x, pt.y, h);
                if (topPts.empty() || std::hypot(wp.x - topPts.back().x, wp.z - topPts.back().z) > 1e-4f) {
                    topPts.push_back(wp);
                }
            }
            if (topPts.size() >= 2 && std::hypot(topPts.front().x - topPts.back().x, topPts.front().z - topPts.back().z) < 1e-4f) {
                topPts.pop_back();
            }
            if (topPts.size() < 3) continue;

            // Compute signed area in (x, z) so outward side normals always point outward
            float area2 = 0.0f;
            for (std::size_t k = 0; k < topPts.size(); ++k) {
                const auto& a = topPts[k];
                const auto& b = topPts[(k + 1) % topPts.size()];
                area2 += a.x * b.z - b.x * a.z;
            }
            const float windSign = area2 >= 0.0f ? 1.0f : -1.0f;

            if (scene.light.shadow && h > 0.02f) {
                const float shX = -scene.light.dir.x / (std::max)(0.35f, scene.light.dir.y) * h * 0.36f;
                const float shZ = -scene.light.dir.z / (std::max)(0.35f, scene.light.dir.y) * h * 0.36f;
                std::vector<Vec3> shPts;
                shPts.reserve(topPts.size());
                for (const auto& tp : topPts) shPts.push_back({tp.x + shX, 0.002f, tp.z + shZ});
                scene.addPoly(shPts, zr::Color(0.0f, 0.0f, 0.0f, 0.12f), zr::Color(0, 0, 0, 0), 0.0f, 1);
            }
            // Emit front-facing closed extruded side walls on layer 2 (back-face culled to avoid concave bleed)
            const std::size_t rn = topPts.size();
            for (std::size_t k = 0; k < rn; ++k) {
                const Vec3& a = topPts[k];
                const Vec3& b = topPts[(k + 1) % rn];
                const Vec3 e = b - a;
                const Vec3 n = normalize3({e.z * windSign, 0.0f, -e.x * windSign});
                if (dot3(n, scene.viewDir) <= 0.0f) continue;
                scene.addPoly({{a.x, 0.0f, a.z}, {b.x, 0.0f, b.z}, b, a},
                              shadeBlinnPhong(drawCol, n, scene.viewDir, shading, hi, scene.light),
                              util::liftColor(drawCol, -0.22f), 0.35f, 2,
                              true, mapSeries ? mapSeries->seriesIndex() : 0, dIdx, id, r.name,
                              mapSeries ? mapSeries->name() : r.name, val, drawCol);
            }
            // Emit top surface cap cleanly on layer 3 above side walls
            scene.addPoly(topPts, shadeBlinnPhong(drawCol, {0, 1, 0}, scene.viewDir, shading, hi, scene.light),
                          mapBorderCol, 0.55f, 3,
                          true, mapSeries ? mapSeries->seriesIndex() : 0, dIdx, id, r.name,
                          mapSeries ? mapSeries->name() : r.name, val, drawCol);
        }
        if (showMapLbl && !r.name.empty() && (hasSeriesMatch || mapData.regions.size() <= 40)) {
            const Vec3 ctr = toWorld(r.centroid.x, r.centroid.y, h + 0.055f);
            scene.labels.push_back({r.name, cam.project(ctr), mapLblCol, mapLblSz});
        }
    }

    // Elevated lines3D arcs (with optional animated effect pulses) over geo3D
    for (const auto& s : ctx.ecModel.series()) {
        if (!s->visible || s->subType() != "lines3D") continue;
        const Option* rawData = s->getRaw("data", true);
        if (!rawData || !rawData->is_array()) continue;
        const zr::Color lineCol = s->getModel("lineStyle").getColor("color", true).value_or(s->data().seriesColor);
        const float lineW = s->getModel("lineStyle").getFloat("width", 2.0f, true);
        const auto eff = s->getModel("effect");
        const bool showEffect = eff.getBool("show", false, true);
        const float effSize = eff.getFloat("symbolSize", 6.5f, true);
        const zr::Color effCol = eff.getColor("color", true).value_or(util::liftColor(lineCol, 0.35f));
        for (std::size_t ri = 0; ri < rawData->size(); ++ri) {
            const auto& item = (*rawData)[ri];
            const Option* coords = item.is_array() ? &item
                : (item.is_object() && item.contains("coords") && item["coords"].is_array() ? &item["coords"] : nullptr);
            if (!coords || coords->size() < 2) continue;
            const Vec3 p0 = toWorld((*coords)[0][0].get<double>(), (*coords)[0][1].get<double>(), 0.22f);
            const Vec3 p1 = toWorld((*coords)[1][0].get<double>(), (*coords)[1][1].get<double>(), 0.22f);
            const Vec3 ctrl = (p0 + p1) * 0.5f + Vec3{0.0f, 0.55f, 0.0f};
            auto evalArc = [&](float t) -> Vec3 {
                const float u = 1.0f - t;
                return p0 * (u * u) + ctrl * (2.0f * u * t) + p1 * (t * t);
            };
            const std::string routeName = item.is_object()
                ? item.value("name", "Route " + std::to_string(ri + 1))
                : ("Route " + std::to_string(ri + 1));
            const std::string routeId = s->name() + "_geo_route_" + std::to_string(ri);
            const double routeVal = (item.is_object() && item.contains("value") && item["value"].is_number())
                ? item["value"].get<double>() : 1.0;
            constexpr int kSegs = 14;
            Vec3 prev = p0;
            for (int k = 1; k <= kSegs; ++k) {
                const Vec3 cur = evalArc(static_cast<float>(k) / static_cast<float>(kSegs));
                scene.addLine(prev, cur, lineCol, lineW, 3, true,
                              s->seriesIndex(), static_cast<int>(ri), routeId, routeName,
                              s->name(), routeVal, lineCol);
                prev = cur;
            }
            if (showEffect) {
                const float headT = std::fmod(v3.effectPhase + static_cast<float>(ri) * 0.23f, 1.0f);
                scene.addSphere(evalArc(headT), effSize * 0.5f, effCol, 4, false, -1, -1, "", "", "", 0.0);
            }
        }
    }

    scene.emitToStorage(ctx, "ec-geo-3d", 2);
}


void renderGraph3DScene(RenderContext& ctx) {
    const auto& v3 = ctx.ecModel.view3DState();
    const Camera3D cam(ctx.width, ctx.height, v3.alpha, v3.beta, v3.distance, 0.0f,
                       v3.orthographic, v3.orthographicSize, v3.panX, v3.panY);
    Scene3DBuilder scene(cam);

    for (const auto& s : ctx.ecModel.series()) {
        if (!s->visible) continue;
        if (s->subType() != "graph3D" && s->subType() != "graphGL") continue;
        const Option* nodesOpt = s->getRaw("data", true);
        if (!nodesOpt) nodesOpt = s->getRaw("nodes", true);
        const Option* linksOpt = s->getRaw("links", true);
        if (!linksOpt) linksOpt = s->getRaw("edges", true);
        if (!nodesOpt || !nodesOpt->is_array()) continue;

        GraphData graph = GraphData::fromOption(*nodesOpt, linksOpt ? *linksOpt : Option::array());
        const std::size_t n = graph.nodes.size();
        if (n == 0) continue;

        std::vector<zr::Color> catColors;
        if (const auto* cats = s->getRaw("categories", true); cats && cats->is_array()) {
            for (std::size_t ci = 0; ci < cats->size(); ++ci) {
                zr::Color c = ctx.ecModel.getPaletteColor(ci);
                if ((*cats)[ci].is_object() && (*cats)[ci].contains("itemStyle") &&
                    (*cats)[ci]["itemStyle"].is_object() && (*cats)[ci]["itemStyle"].contains("color")) {
                    c = util::parseColor((*cats)[ci]["itemStyle"].value("color", std::string{})).value_or(c);
                }
                catColors.push_back(c);
            }
        }

        // Seed deterministic 3D Fibonacci sphere positions
        std::vector<Vec3> pos(n);
        constexpr float kGoldenAngle = 2.39996322972865332f;
        for (std::size_t i = 0; i < n; ++i) {
            const float y = 1.0f - (2.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(n));
            const float rad = std::sqrt((std::max)(0.0f, 1.0f - y * y));
            const float theta = kGoldenAngle * static_cast<float>(i);
            pos[i] = {std::cos(theta) * rad * 0.85f, y * 0.85f, std::sin(theta) * rad * 0.85f};
        }

        // 3D Fruchterman-Reingold force-directed layout when layout != "spherical"
        const std::string layoutMode = s->getString("layout", "force", true);
        if (layoutMode != "spherical" && n > 1) {
            const float kOpt = std::cbrt(8.0f / static_cast<float>(n)) * 0.65f;
            float temp = 0.22f;
            std::vector<Vec3> disp(n);
            for (int iter = 0; iter < 42; ++iter) {
                std::fill(disp.begin(), disp.end(), Vec3{0, 0, 0});
                for (std::size_t i = 0; i < n; ++i) {
                    for (std::size_t j = i + 1; j < n; ++j) {
                        Vec3 d = pos[i] - pos[j];
                        const float dist = (std::max)(0.04f, std::sqrt(dot3(d, d)));
                        const float rep = (kOpt * kOpt) / dist;
                        const Vec3 f = d * (rep / dist);
                        disp[i] = disp[i] + f;
                        disp[j] = disp[j] - f;
                    }
                }
                for (const auto& e : graph.edges) {
                    const std::size_t u = static_cast<std::size_t>(e.source);
                    const std::size_t v = static_cast<std::size_t>(e.target);
                    if (u >= n || v >= n || u == v) continue;
                    Vec3 d = pos[u] - pos[v];
                    const float dist = (std::max)(0.04f, std::sqrt(dot3(d, d)));
                    const float att = (dist * dist) / (std::max)(0.05f, kOpt);
                    const Vec3 f = d * (att / dist);
                    disp[u] = disp[u] - f;
                    disp[v] = disp[v] + f;
                }
                for (std::size_t i = 0; i < n; ++i) {
                    // Mild centering gravity
                    disp[i] = disp[i] - pos[i] * 0.35f;
                    const float len = std::sqrt(dot3(disp[i], disp[i]));
                    if (len > 1e-5f) {
                        const float step = (std::min)(len, temp);
                        pos[i] = pos[i] + disp[i] * (step / len);
                    }
                    pos[i].x = std::clamp(pos[i].x, -1.05f, 1.05f);
                    pos[i].y = std::clamp(pos[i].y, -0.95f, 0.95f);
                    pos[i].z = std::clamp(pos[i].z, -1.05f, 1.05f);
                }
                temp *= 0.94f;
            }
        }

        const auto ls = s->getModel("lineStyle");
        const zr::Color edgeCol = ls.getColor("color", true)
            .value_or(util::withAlpha(ctx.ecModel.axisLineColor(), 0.48f));
        const float edgeW = ls.getFloat("width", 1.3f, true);
        const bool showLbl = s->getModel("label").getBool("show", true, true);

        for (const auto& e : graph.edges) {
            const std::size_t u = static_cast<std::size_t>(e.source);
            const std::size_t v = static_cast<std::size_t>(e.target);
            if (u < n && v < n) {
                scene.addLine(pos[u] * ctx.animProgress, pos[v] * ctx.animProgress, edgeCol, edgeW, 2);
            }
        }

        for (std::size_t i = 0; i < n; ++i) {
            const auto& nd = graph.nodes[i];
            const Vec3 p = pos[i] * ctx.animProgress;
            const zr::Color col = (nd.category >= 0 && static_cast<std::size_t>(nd.category) < catColors.size())
                ? catColors[static_cast<std::size_t>(nd.category)]
                : ctx.ecModel.getPaletteColor(static_cast<std::size_t>(nd.category >= 0 ? nd.category : i));
            const float rPx = (std::max)(4.5f, nd.symbolSize * 0.42f);
            scene.addSphere(p, rPx, col, 3, true, s->seriesIndex(), static_cast<int>(i),
                            nd.id, nd.name, s->name(), nd.value);
            if (showLbl && !nd.name.empty()) {
                const auto lp = cam.project(p);
                scene.labels.push_back({nd.name, {lp.x, lp.y + rPx + 8.0f}, ctx.ecModel.textColor(), 10.0f});
            }
        }
    }

    if (!scene.items.empty()) {
        scene.emitToStorage(ctx, "ec-graph-3d", 2);
    }
}

void renderFlowGLScene(RenderContext& ctx) {
    const auto& v3 = ctx.ecModel.view3DState();
    const bool hasGrid3D = ctx.ecModel.getComponent("grid3D", 0) != nullptr;
    const float alpha = hasGrid3D ? v3.alpha : (v3.initialized ? v3.alpha : 42.0f);
    const float beta = hasGrid3D ? v3.beta : (v3.initialized ? v3.beta : 18.0f);
    const Camera3D cam(ctx.width, ctx.height, alpha, beta, v3.distance, 0.10f,
                       v3.orthographic, v3.orthographicSize, v3.panX, v3.panY);
    Scene3DBuilder scene(cam);

    const bool hasVisualMap = !ctx.ecModel.getComponents("visualMap").empty();
    std::optional<visual::VisualMapping> vm;
    if (hasVisualMap) {
        if (auto vmComp = ctx.ecModel.getComponent("visualMap", 0)) {
            visual::VisualMapping m;
            m.initFromModel(*vmComp, ctx.ecModel);
            vm = std::move(m);
        }
    }

    const float boxW = 2.1f;
    const float boxD = 1.6f;
    const float hx = boxW * 0.5f;
    const float hz = boxD * 0.5f;

    // Subtle recessed flow stage plane when standalone
    if (!hasGrid3D) {
        const zr::Color axisCol = ctx.ecModel.axisLineColor();
        scene.addPoly({{-hx, 0, -hz}, {hx, 0, -hz}, {hx, 0, hz}, {-hx, 0, hz}},
                      util::withAlpha(axisCol, 0.05f), util::withAlpha(axisCol, 0.28f), 1.0f, 0);
        for (int k = 1; k < 4; ++k) {
            const float tx = -hx + boxW * static_cast<float>(k) / 4.0f;
            const float tz = -hz + boxD * static_cast<float>(k) / 4.0f;
            scene.addLine({tx, 0, -hz}, {tx, 0, hz}, util::withAlpha(axisCol, 0.14f), 0.7f, 1);
            scene.addLine({-hx, 0, tz}, {hx, 0, tz}, util::withAlpha(axisCol, 0.14f), 0.7f, 1);
        }
    }

    for (const auto& s : ctx.ecModel.series()) {
        if (!s->visible || s->subType() != "flowGL") continue;

        struct FlowSample { double x, y, vx, vy; };
        std::vector<FlowSample> samples;
        double xMin = -3.0, xMax = 3.0, yMin = -2.2, yMax = 2.2;

        if (!s->data().empty()) {
            double loX = 1e300, hiX = -1e300, loY = 1e300, hiY = -1e300;
            for (const auto& it : s->data().items()) {
                if (it.filteredOut || it.values.size() < 4) continue;
                const double x = it.values[0], y = it.values[1], vx = it.values[2], vy = it.values[3];
                if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(vx) || !std::isfinite(vy)) continue;
                samples.push_back({x, y, vx, vy});
                loX = (std::min)(loX, x); hiX = (std::max)(hiX, x);
                loY = (std::min)(loY, y); hiY = (std::max)(hiY, y);
            }
            if (!samples.empty()) {
                xMin = loX; xMax = (hiX > loX) ? hiX : loX + 1.0;
                yMin = loY; yMax = (hiY > loY) ? hiY : loY + 1.0;
            }
        }

        std::string preset = "vortex";
        std::string vxExpr, vyExpr;
        if (const Option* eq = s->getRaw("equation", true); eq && eq->is_object()) {
            preset = eq->value("preset", eq->value("type", preset));
            if (eq->contains("vx") && (*eq)["vx"].is_string()) vxExpr = (*eq)["vx"].get<std::string>();
            if (eq->contains("vy") && (*eq)["vy"].is_string()) vyExpr = (*eq)["vy"].get<std::string>();
            if (eq->contains("x") && (*eq)["x"].is_object()) {
                xMin = (*eq)["x"].value("min", xMin);
                xMax = (*eq)["x"].value("max", xMax);
            }
            if (eq->contains("y") && (*eq)["y"].is_object()) {
                yMin = (*eq)["y"].value("min", yMin);
                yMax = (*eq)["y"].value("max", yMax);
            }
        }
        if (xMax <= xMin) xMax = xMin + 1.0;
        if (yMax <= yMin) yMax = yMin + 1.0;

        auto evalField = [&](double x, double y) -> std::pair<double, double> {
            if (!samples.empty()) {
                double wSum = 0.0, vxSum = 0.0, vySum = 0.0;
                for (const auto& sp : samples) {
                    const double dx = x - sp.x;
                    const double dy = y - sp.y;
                    const double d2 = dx * dx + dy * dy;
                    if (d2 < 1e-8) return {sp.vx, sp.vy};
                    const double w = 1.0 / (d2 + 0.05);
                    wSum += w;
                    vxSum += w * sp.vx;
                    vySum += w * sp.vy;
                }
                return wSum > 0.0 ? std::pair<double, double>{vxSum / wSum, vySum / wSum} : std::pair<double, double>{0.0, 0.0};
            }
            if (!vxExpr.empty() && !vyExpr.empty()) {
                return {ExprEval3D(vxExpr, x, y).eval(), ExprEval3D(vyExpr, x, y).eval()};
            }
            if (preset == "dipole") {
                const double x1 = x + 1.15, x2 = x - 1.15;
                const double r1 = x1 * x1 + y * y + 0.25;
                const double r2 = x2 * x2 + y * y + 0.25;
                return {-y / r1 + y / r2, x1 / r1 - x2 / r2};
            }
            if (preset == "saddle") {
                return {x * 0.65, -y * 0.65};
            }
            if (preset == "wave") {
                return {1.0, std::cos(x * 1.4) * 0.85};
            }
            // Default "vortex" swirl
            const double r2 = x * x + y * y + 0.35;
            return {-y / std::sqrt(r2) - 0.12 * x, x / std::sqrt(r2) - 0.12 * y};
        };

        const int nx = std::clamp(s->getInt("gridX", 9, true), 4, 16);
        const int ny = std::clamp(s->getInt("gridY", 7, true), 4, 14);
        const int steps = std::clamp(s->getInt("steps", 12, true), 4, 24);
        const float elevScale = s->getFloat("elevation", 0.28f, true);
        const float lineW = s->getModel("lineStyle").getFloat("width", 1.8f, true);
        const bool animate = s->getBool("animate", true, true);
        const double spanX = xMax - xMin;
        const double spanY = yMax - yMin;
        const double dt = (std::min)(spanX, spanY) * 0.032;

        // First pass: trace RK2 streamlines and discover max speed for color normalization
        struct TracePt { double x, y, speed; };
        std::vector<std::vector<TracePt>> traces;
        traces.reserve(static_cast<std::size_t>(nx * ny));
        double maxSpeed = 1e-4;

        for (int iy = 0; iy < ny; ++iy) {
            const double ty = (static_cast<double>(iy) + 0.5) / static_cast<double>(ny);
            for (int ix = 0; ix < nx; ++ix) {
                const double tx = (static_cast<double>(ix) + 0.5) / static_cast<double>(nx);
                double cx = xMin + tx * spanX;
                double cy = yMin + ty * spanY;
                std::vector<TracePt> tr;
                tr.reserve(static_cast<std::size_t>(steps + 1));
                for (int k = 0; k <= steps; ++k) {
                    const auto [vx0, vy0] = evalField(cx, cy);
                    const double spd = std::hypot(vx0, vy0);
                    maxSpeed = (std::max)(maxSpeed, spd);
                    tr.push_back({cx, cy, spd});
                    if (spd < 1e-5) break;
                    // Normalized RK2 midpoint step so slow regions still draw readable streamlines
                    const double ux0 = vx0 / spd;
                    const double uy0 = vy0 / spd;
                    const double mx = cx + ux0 * dt * 0.5;
                    const double my = cy + uy0 * dt * 0.5;
                    const auto [vx1, vy1] = evalField(mx, my);
                    const double spd1 = std::hypot(vx1, vy1);
                    if (spd1 < 1e-5) break;
                    cx += (vx1 / spd1) * dt;
                    cy += (vy1 / spd1) * dt;
                    if (cx < xMin || cx > xMax || cy < yMin || cy > yMax) break;
                }
                if (tr.size() >= 2) traces.push_back(std::move(tr));
            }
        }

        auto toWorld = [&](double x, double y, double spd) -> Vec3 {
            const float u = static_cast<float>((x - xMin) / spanX);
            const float v = static_cast<float>((y - yMin) / spanY);
            const float h = static_cast<float>(std::clamp(spd / maxSpeed, 0.0, 1.0)) * elevScale * ctx.animProgress;
            return {-hx + u * boxW, h + 0.02f, -hz + v * boxD};
        };

        for (std::size_t ti = 0; ti < traces.size(); ++ti) {
            const auto& tr = traces[ti];
            const std::size_t segs = tr.size() - 1;
            const std::string tid = "flow_" + std::to_string(ti);
            const std::string tname = "(" + util::formatNumber(tr[0].x, 1) + ", " + util::formatNumber(tr[0].y, 1) + ")";
            const double meanSpd = tr[tr.size() / 2].speed;

            for (std::size_t k = 0; k < segs; ++k) {
                const float frac = static_cast<float>(k + 1) / static_cast<float>(segs);
                const double avgSpd = (tr[k].speed + tr[k + 1].speed) * 0.5;
                const float normSpd = static_cast<float>(std::clamp(avgSpd / maxSpeed, 0.0, 1.0));
                const zr::Color baseCol = vm ? vm->mapColor(avgSpd) : defaultHeightColor(normSpd);
                const float alphaSeg = 0.25f + 0.72f * frac;
                const Vec3 w0 = toWorld(tr[k].x, tr[k].y, tr[k].speed);
                const Vec3 w1 = toWorld(tr[k + 1].x, tr[k + 1].y, tr[k + 1].speed);
                scene.addLine(w0, w1, util::withAlpha(baseCol, alphaSeg), lineW * (0.7f + 0.5f * frac), 3,
                              true, s->seriesIndex(), static_cast<int>(ti), tid, tname, s->name(), meanSpd, baseCol);
            }

            // Animated or static flow particle head along streamline
            const float phase = animate
                ? std::fmod(v3.effectPhase + static_cast<float>(ti) * 0.137f, 1.0f)
                : 0.85f;
            const float fIdx = phase * static_cast<float>(segs);
            const std::size_t idx0 = (std::min)(segs - 1, static_cast<std::size_t>(std::floor(fIdx)));
            const float sub = fIdx - static_cast<float>(idx0);
            const double px = tr[idx0].x + (tr[idx0 + 1].x - tr[idx0].x) * sub;
            const double py = tr[idx0].y + (tr[idx0 + 1].y - tr[idx0].y) * sub;
            const double ps = tr[idx0].speed + (tr[idx0 + 1].speed - tr[idx0].speed) * sub;
            const float normSpd = static_cast<float>(std::clamp(ps / maxSpeed, 0.0, 1.0));
            const zr::Color pCol = vm ? vm->mapColor(ps) : util::liftColor(defaultHeightColor(normSpd), 0.22f);
            scene.addSphere(toWorld(px, py, ps), 3.2f, pCol, 4, true,
                            s->seriesIndex(), static_cast<int>(ti), tid, tname, s->name(), ps);
        }
    }

    if (!scene.items.empty()) {
        scene.emitToStorage(ctx, "ec-flow-gl", 2);
    }
}

void renderPolygons3DScene(RenderContext& ctx) {
    const auto& v3 = ctx.ecModel.view3DState();
    const auto host3d = ctx.ecModel.getComponent("geo3D", 0)
        ? ctx.ecModel.getComponent("geo3D", 0)
        : ctx.ecModel.getComponent("grid3D", 0);
    const Camera3D cam(ctx.width, ctx.height, v3.alpha, v3.beta, v3.distance, 0.24f,
                       v3.orthographic, v3.orthographicSize, v3.panX, v3.panY);
    const Light3D light = parseLight3D(host3d.get());
    Scene3DBuilder scene(cam, light);

    struct PolyBuilding {
        int seriesIdx = 0;
        int dataIdx = 0;
        std::string seriesName;
        std::string id;
        std::string name;
        double height = 10.0;
        double value = 10.0;
        std::string shading = "lambert";
        bool showLabel = false;
        zr::Color labelColor{};
        float labelFontSize = 9.5f;
        std::optional<zr::Color> explicitColor;
        std::vector<std::vector<zr::Vec2>> rings;
    };

    std::vector<PolyBuilding> buildings;
    double minX = 1e300, maxX = -1e300, minY = 1e300, maxY = -1e300, maxH = 1.0;

    auto extractRing = [&](const Option& arr, std::vector<zr::Vec2>& ring) {
        if (!arr.is_array()) return;
        for (const auto& pt : arr) {
            if (pt.is_array() && pt.size() >= 2 && pt[0].is_number() && pt[1].is_number()) {
                const double x = pt[0].get<double>();
                const double y = pt[1].get<double>();
                ring.push_back({static_cast<float>(x), static_cast<float>(y)});
                minX = (std::min)(minX, x); maxX = (std::max)(maxX, x);
                minY = (std::min)(minY, y); maxY = (std::max)(maxY, y);
            }
        }
    };

    for (const auto& s : ctx.ecModel.series()) {
        if (!s->visible || s->subType() != "polygons3D") continue;
        const Option* rawData = s->getRaw("data", true);
        if (!rawData || !rawData->is_array()) continue;
        const std::string shading = s->getString("shading", "lambert", true);
        const bool multiPoly = s->getBool("multiPolygon", false, true);
        const auto lblM = s->getModel("label");
        const bool showLbl = lblM.getBool("show", false, true);
        const zr::Color lblCol = lblM.getColor("color", true).value_or(ctx.ecModel.textColor());
        const float lblSz = lblM.getFloat("fontSize", 9.5f, true);
        const auto seriesItemColor = s->getModel("itemStyle").getColor("color", true);

        for (std::size_t i = 0; i < rawData->size(); ++i) {
            const auto& item = (*rawData)[i];
            PolyBuilding b;
            b.seriesIdx = s->seriesIndex();
            b.dataIdx = static_cast<int>(i);
            b.seriesName = s->name();
            b.shading = shading;
            b.showLabel = showLbl;
            b.labelColor = lblCol;
            b.labelFontSize = lblSz;
            b.explicitColor = seriesItemColor;

            const Option* coordsOpt = nullptr;
            if (item.is_object()) {
                b.name = item.value("name", "Block " + std::to_string(i + 1));
                b.id = item.value("id", b.name);
                b.height = item.value("height", item.value("value", 20.0));
                b.value = item.value("value", b.height);
                if (item.contains("itemStyle") && item["itemStyle"].is_object() && item["itemStyle"].contains("color")) {
                    if (auto c = util::parseColor(item["itemStyle"].value("color", std::string{}))) {
                        b.explicitColor = *c;
                    }
                }
                if (item.contains("coords") && item["coords"].is_array()) coordsOpt = &item["coords"];
            } else if (item.is_array()) {
                b.name = "Block " + std::to_string(i + 1);
                b.id = b.name;
                coordsOpt = &item;
            }
            if (!coordsOpt || coordsOpt->empty()) continue;

            const bool nestedRings = multiPoly ||
                ((*coordsOpt)[0].is_array() && !(*coordsOpt)[0].empty() && (*coordsOpt)[0][0].is_array());
            if (nestedRings) {
                for (const auto& rOpt : *coordsOpt) {
                    std::vector<zr::Vec2> ring;
                    extractRing(rOpt, ring);
                    if (ring.size() >= 3) b.rings.push_back(std::move(ring));
                }
            } else {
                std::vector<zr::Vec2> ring;
                extractRing(*coordsOpt, ring);
                if (ring.size() >= 3) b.rings.push_back(std::move(ring));
            }
            if (!b.rings.empty()) {
                maxH = (std::max)(maxH, std::abs(b.height));
                buildings.push_back(std::move(b));
            }
        }
    }
    if (buildings.empty()) return;

    const double spanX = (std::max)(1e-4, maxX - minX);
    const double spanY = (std::max)(1e-4, maxY - minY);
    const float stageW = 2.20f;
    const float stageD = 1.65f;
    const float scale = (std::min)(stageW * 0.86f / static_cast<float>(spanX),
                                   stageD * 0.86f / static_cast<float>(spanY));
    const double midX = (minX + maxX) * 0.5;
    const double midY = (minY + maxY) * 0.5;

    auto toWorld = [&](float px, float py, float h) -> Vec3 {
        return {
            static_cast<float>(px - midX) * scale,
            h,
            static_cast<float>(py - midY) * scale
        };
    };

    // Architectural ground slab & city block grid
    const float hx = stageW * 0.5f;
    const float hz = stageD * 0.5f;
    const zr::Color axisCol = ctx.ecModel.axisLineColor();
    scene.addPoly({{-hx, 0, -hz}, {hx, 0, -hz}, {hx, 0, hz}, {-hx, 0, hz}},
                  util::withAlpha(axisCol, 0.06f), util::withAlpha(axisCol, 0.30f), 1.0f, 0);
    for (int k = 1; k < 5; ++k) {
        const float tx = -hx + stageW * static_cast<float>(k) / 5.0f;
        const float tz = -hz + stageD * static_cast<float>(k) / 5.0f;
        scene.addLine({tx, 0, -hz}, {tx, 0, hz}, util::withAlpha(axisCol, 0.14f), 0.7f, 1);
        scene.addLine({-hx, 0, tz}, {hx, 0, tz}, util::withAlpha(axisCol, 0.14f), 0.7f, 1);
    }

    std::optional<visual::VisualMapping> vm;
    if (!ctx.ecModel.getComponents("visualMap").empty()) {
        if (auto vmComp = ctx.ecModel.getComponent("visualMap", 0)) {
            visual::VisualMapping m;
            m.initFromModel(*vmComp, ctx.ecModel);
            vm = std::move(m);
        }
    }

    for (const auto& b : buildings) {
        const float normH = static_cast<float>(std::clamp(std::abs(b.height) / maxH, 0.05, 1.0));
        const float h = (0.08f + normH * 0.92f) * ctx.animProgress;
        const zr::Color baseCol = b.explicitColor
            ? *b.explicitColor
            : (vm ? vm->mapColor(b.height) : defaultHeightColor(normH));
        const zr::Color border = util::liftColor(baseCol, -0.25f);
        const bool hi = ctx.hovered && ctx.hovered->id == b.id;

        Vec3 labelSum{0, 0, 0};
        int labelPts = 0;

        for (const auto& ring : b.rings) {
            std::vector<Vec3> topPts;
            topPts.reserve(ring.size());
            for (const auto& pt : ring) {
                const Vec3 wp = toWorld(pt.x, pt.y, h);
                topPts.push_back(wp);
                labelSum = labelSum + wp;
                ++labelPts;
            }
            if (light.shadow && h > 0.02f) {
                const float shX = -light.dir.x / (std::max)(0.35f, light.dir.y) * h * 0.42f;
                const float shZ = -light.dir.z / (std::max)(0.35f, light.dir.y) * h * 0.42f;
                std::vector<Vec3> shPts;
                shPts.reserve(topPts.size());
                for (const auto& tp : topPts) {
                    shPts.push_back({tp.x + shX, 0.002f, tp.z + shZ});
                }
                scene.addPoly(shPts, zr::Color(0.0f, 0.0f, 0.0f, 0.14f), zr::Color(0, 0, 0, 0), 0.0f, 1);
            }
            // Side walls around closed ring
            const std::size_t rn = topPts.size();
            for (std::size_t k = 0; k < rn; ++k) {
                const Vec3& a = topPts[k];
                const Vec3& c = topPts[(k + 1) % rn];
                const Vec3 e = c - a;
                const Vec3 n = normalize3({e.z, 0.0f, -e.x});
                scene.addPoly({{a.x, 0.0f, a.z}, {c.x, 0.0f, c.z}, c, a},
                              shadeBlinnPhong(baseCol, n, scene.viewDir, b.shading, hi, light),
                              border, 0.55f, 2, true, b.seriesIdx, b.dataIdx,
                              b.id, b.name, b.seriesName, b.value, baseCol);
            }
            // Rooftop cap
            scene.addPoly(topPts,
                          shadeBlinnPhong(baseCol, {0, 1, 0}, scene.viewDir, b.shading, hi, light),
                          border, 0.65f, 2, true, b.seriesIdx, b.dataIdx,
                          b.id, b.name, b.seriesName, b.value, baseCol);
        }

        if (b.showLabel && labelPts > 0 && !b.name.empty()) {
            const Vec3 center = labelSum * (1.0f / static_cast<float>(labelPts));
            const auto lp = cam.project({center.x, h + 0.06f, center.z});
            scene.labels.push_back({b.name, lp, b.labelColor, b.labelFontSize});
        }
    }

    scene.emitToStorage(ctx, "ec-polygons-3d", 2);
}

void renderPie3DScene(RenderContext& ctx) {
    const auto& v3 = ctx.ecModel.view3DState();
    const float alpha = v3.initialized ? v3.alpha : 32.0f;
    const float beta = v3.initialized ? v3.beta : 18.0f;
    const Camera3D cam(ctx.width, ctx.height, alpha, beta, v3.distance, 0.14f,
                       v3.orthographic, v3.orthographicSize, v3.panX, v3.panY);
    const auto host3d = ctx.ecModel.getComponent("grid3D", 0);
    const Light3D light = parseLight3D(host3d.get());
    Scene3DBuilder scene(cam, light);

    for (const auto& s : ctx.ecModel.series()) {
        if (!s->visible || s->subType() != "pie3D") continue;

        double total = 0.0;
        double maxVal = 1.0;
        for (const auto& it : s->data().items()) {
            if (it.filteredOut) continue;
            if (!ctx.ecModel.isLegendSelected(it.name)) continue;
            const double v = (std::max)(0.0, it.primaryValue());
            total += v;
            maxVal = (std::max)(maxVal, v);
        }
        if (total <= 1e-9) continue;

        auto parseRad = [](const Option& o, float fallback) -> float {
            if (o.is_number()) return std::clamp(o.get<float>() / 100.0f, 0.0f, 1.25f);
            if (o.is_string()) {
                const auto& str = o.get_ref<const std::string&>();
                const double n = std::strtod(str.c_str(), nullptr);
                if (str.find('%') != std::string::npos) return std::clamp(static_cast<float>(n) / 100.0f, 0.0f, 1.25f);
                return std::clamp(static_cast<float>(n) / 100.0f, 0.0f, 1.25f);
            }
            return fallback;
        };
        float rIn = 0.0f, rOut = 1.02f;
        if (const Option* rad = s->getRaw("radius", true)) {
            if (rad->is_array() && rad->size() >= 2) {
                rIn = parseRad((*rad)[0], 0.0f) * 1.32f;
                rOut = parseRad((*rad)[1], 0.78f) * 1.32f;
            } else {
                rOut = parseRad(*rad, 0.78f) * 1.32f;
            }
        }
        if (rOut <= rIn + 0.05f) rOut = rIn + 0.55f;

        const float baseDepth = std::clamp(s->getFloat("depth", s->getFloat("height", 0.34f, true), true), 0.08f, 1.1f);
        const bool isRose = s->has("roseType", true) &&
            !(s->getRaw("roseType", true)->is_boolean() && !s->getRaw("roseType", true)->get<bool>());
        const float padRad = std::clamp(s->getFloat("padAngle", 1.5f, true), 0.0f, 12.0f) * kDegToRad;
        const float selOffset = std::clamp(s->getFloat("selectedOffset", 12.0f, true) * 0.012f, 0.04f, 0.35f);
        const std::string shading = s->getString("shading", "realistic", true);
        const auto lblM = s->getModel("label");
        const bool showLbl = lblM.getBool("show", true, true);
        const zr::Color lblCol = lblM.getColor("color", true).value_or(ctx.ecModel.textColor());
        const float lblSz = lblM.getFloat("fontSize", 10.0f, true);
        const bool showShadow = light.shadow || s->getBool("shadow", true, true);

        float curAng = s->getFloat("startAngle", 90.0f, true) * kDegToRad;
        for (std::size_t i = 0; i < s->data().count(); ++i) {
            const auto& it = s->data().item(i);
            if (it.filteredOut || !ctx.ecModel.isLegendSelected(it.name)) continue;
            const double val = (std::max)(0.0, it.primaryValue());
            if (val <= 1e-9) continue;

            const float sweep = static_cast<float>((val / total) * (2.0 * kPi)) * ctx.animProgress;
            const float a0 = curAng + padRad * 0.5f;
            const float a1 = curAng + sweep - padRad * 0.5f;
            curAng += sweep;
            if (a1 <= a0 + 0.01f) continue;

            const float midA = (a0 + a1) * 0.5f;
            const bool selected = ctx.ecModel.isPieSliceSelected(s->seriesIndex(), it.id);
            const bool hi = ctx.hovered && ctx.hovered->id == it.id;
            const float expR = selected ? selOffset : (hi ? selOffset * 0.45f : 0.0f);
            const float ox = std::cos(midA) * expR;
            const float oz = std::sin(midA) * expR;

            float sliceH = baseDepth;
            if (it.rawItem.is_object() && it.rawItem.contains("height") && it.rawItem["height"].is_number()) {
                sliceH = std::clamp(it.rawItem["height"].get<float>(), 0.08f, 1.2f);
            } else if (isRose) {
                sliceH = baseDepth * (0.45f + 0.95f * static_cast<float>(val / maxVal));
            }
            sliceH *= ctx.animProgress;

            const zr::Color col = it.visualColor.value_or(ctx.ecModel.getPaletteColor(i));
            const zr::Color border = util::liftColor(col, -0.22f);

            const int segs = std::clamp(static_cast<int>(std::ceil((a1 - a0) / (kPi / 14.0f))), 3, 28);
            std::vector<Vec3> topRing;
            topRing.reserve(static_cast<std::size_t>(segs * 2 + 2));

            for (int k = 0; k <= segs; ++k) {
                const float ang = a0 + (a1 - a0) * static_cast<float>(k) / static_cast<float>(segs);
                topRing.push_back({ox + std::cos(ang) * rOut, sliceH, oz + std::sin(ang) * rOut});
            }
            if (rIn > 0.02f) {
                for (int k = segs; k >= 0; --k) {
                    const float ang = a0 + (a1 - a0) * static_cast<float>(k) / static_cast<float>(segs);
                    topRing.push_back({ox + std::cos(ang) * rIn, sliceH, oz + std::sin(ang) * rIn});
                }
            } else {
                topRing.push_back({ox, sliceH, oz});
            }

            if (showShadow) {
                std::vector<Vec3> shPoly;
                shPoly.reserve(topRing.size());
                for (const auto& tp : topRing) shPoly.push_back({tp.x + 0.06f, 0.002f, tp.z + 0.06f});
                scene.addPoly(shPoly, zr::Color(0.0f, 0.0f, 0.0f, 0.12f), zr::Color(0, 0, 0, 0), 0.0f, 1);
            }

            // Outer curved cylinder wall
            for (int k = 0; k < segs; ++k) {
                const float ang0 = a0 + (a1 - a0) * static_cast<float>(k) / static_cast<float>(segs);
                const float ang1 = a0 + (a1 - a0) * static_cast<float>(k + 1) / static_cast<float>(segs);
                const float mAng = (ang0 + ang1) * 0.5f;
                const Vec3 n{std::cos(mAng), 0.0f, std::sin(mAng)};
                const Vec3 p0{ox + std::cos(ang0) * rOut, 0.0f, oz + std::sin(ang0) * rOut};
                const Vec3 p1{ox + std::cos(ang1) * rOut, 0.0f, oz + std::sin(ang1) * rOut};
                scene.addPoly({p0, p1, {p1.x, sliceH, p1.z}, {p0.x, sliceH, p0.z}},
                              shadeBlinnPhong(col, n, scene.viewDir, shading, hi, light),
                              zr::Color(0, 0, 0, 0), 0.0f, 2, true,
                              s->seriesIndex(), static_cast<int>(i), it.id, it.name, s->name(), val, col, true);
            }
            // Inner curved donut wall
            if (rIn > 0.02f) {
                for (int k = 0; k < segs; ++k) {
                    const float ang0 = a0 + (a1 - a0) * static_cast<float>(k) / static_cast<float>(segs);
                    const float ang1 = a0 + (a1 - a0) * static_cast<float>(k + 1) / static_cast<float>(segs);
                    const float mAng = (ang0 + ang1) * 0.5f;
                    const Vec3 n{-std::cos(mAng), 0.0f, -std::sin(mAng)};
                    const Vec3 p0{ox + std::cos(ang0) * rIn, 0.0f, oz + std::sin(ang0) * rIn};
                    const Vec3 p1{ox + std::cos(ang1) * rIn, 0.0f, oz + std::sin(ang1) * rIn};
                    scene.addPoly({p1, p0, {p0.x, sliceH, p0.z}, {p1.x, sliceH, p1.z}},
                                  shadeBlinnPhong(col, n, scene.viewDir, shading, hi, light),
                                  zr::Color(0, 0, 0, 0), 0.0f, 2, true,
                                  s->seriesIndex(), static_cast<int>(i), it.id, it.name, s->name(), val, col, true);
                }
            }
            // Start & end radial cut walls
            {
                const Vec3 i0{ox + std::cos(a0) * rIn, 0.0f, oz + std::sin(a0) * rIn};
                const Vec3 o0{ox + std::cos(a0) * rOut, 0.0f, oz + std::sin(a0) * rOut};
                const Vec3 n0{std::sin(a0), 0.0f, -std::cos(a0)};
                scene.addPoly({i0, o0, {o0.x, sliceH, o0.z}, {i0.x, sliceH, i0.z}},
                              shadeBlinnPhong(col, n0, scene.viewDir, shading, hi, light),
                              border, 0.45f, 2, true,
                              s->seriesIndex(), static_cast<int>(i), it.id, it.name, s->name(), val, col, true);

                const Vec3 i1{ox + std::cos(a1) * rIn, 0.0f, oz + std::sin(a1) * rIn};
                const Vec3 o1{ox + std::cos(a1) * rOut, 0.0f, oz + std::sin(a1) * rOut};
                const Vec3 n1{-std::sin(a1), 0.0f, std::cos(a1)};
                scene.addPoly({o1, i1, {i1.x, sliceH, i1.z}, {o1.x, sliceH, o1.z}},
                              shadeBlinnPhong(col, n1, scene.viewDir, shading, hi, light),
                              border, 0.45f, 2, true,
                              s->seriesIndex(), static_cast<int>(i), it.id, it.name, s->name(), val, col, true);
            }
            // Shaded top cap
            scene.addPoly(topRing,
                          shadeBlinnPhong(col, {0, 1, 0}, scene.viewDir, shading, hi, light),
                          border, 0.55f, 2, true,
                          s->seriesIndex(), static_cast<int>(i), it.id, it.name, s->name(), val, col, true);

            if (showLbl && !it.name.empty()) {
                const Vec3 edgeP{ox + std::cos(midA) * (rOut * 0.96f), sliceH, oz + std::sin(midA) * (rOut * 0.96f)};
                const Vec3 tipP{ox + std::cos(midA) * (rOut * 1.24f), sliceH + 0.14f, oz + std::sin(midA) * (rOut * 1.24f)};
                scene.addLine(edgeP, tipP, util::withAlpha(col, 0.85f), 1.1f, 4);
                const auto lp = cam.project(tipP);
                const float pct = static_cast<float>((val / total) * 100.0);
                const std::string ltxt = it.name + " " + util::formatNumber(pct, 0) + "%";
                scene.labels.push_back({ltxt, {lp.x + (lp.x >= ctx.width * 0.5f ? 6.0f : -6.0f), lp.y},
                                        lblCol, lblSz,
                                        lp.x >= ctx.width * 0.5f ? zr::TextAlign::Left : zr::TextAlign::Right});
            }
        }
    }

    if (!scene.items.empty()) {
        scene.emitToStorage(ctx, "ec-pie-3d", 2);
    }
}


} // namespace gChart::chart::detail3d
