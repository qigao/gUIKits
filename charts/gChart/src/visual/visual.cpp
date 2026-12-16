#include "gChart/visual/visual.h"
#include "gChart/util/color.h"
#include "gChart/util/number.h"

#include <algorithm>
#include <cmath>

namespace gChart::visual {

void VisualMapping::initFromModel(const ComponentModel& vmModel, const GlobalModel& ecModel) {
    const std::string t = vmModel.getString("type", "continuous", true);
    mode = (t == "piecewise") ? Mode::Piecewise : Mode::Continuous;
    minVal = vmModel.getNumber("min", 0.0, true);
    maxVal = vmModel.getNumber("max", 100.0, true);
    if (maxVal <= minVal) maxVal = minVal + 100.0;
    dimension = vmModel.getInt("dimension", -1, true);

    colors.clear();
    outOfRangeColor.reset();
    if (const auto* outRange = vmModel.getRaw("outOfRange", true); outRange && outRange->is_object()) {
        if (outRange->contains("color")) {
            const auto& oc = (*outRange)["color"];
            if (oc.is_string()) {
                outOfRangeColor = util::parseColor(oc.get_ref<const std::string&>());
            } else if (oc.is_array() && !oc.empty() && oc[0].is_string()) {
                outOfRangeColor = util::parseColor(oc[0].get_ref<const std::string&>());
            }
        }
    }
    if (const auto* inRange = vmModel.getRaw("inRange", true); inRange && inRange->is_object()) {
        if (inRange->contains("color") && (*inRange)["color"].is_array()) {
            for (const auto& c : (*inRange)["color"]) {
                if (c.is_string()) {
                    if (auto parsed = util::parseColor(c.get_ref<const std::string&>())) {
                        colors.push_back(*parsed);
                    }
                }
            }
        }
        if (inRange->contains("symbolSize") && (*inRange)["symbolSize"].is_array() &&
            (*inRange)["symbolSize"].size() >= 2) {
            symbolSizeRange = {(*inRange)["symbolSize"][0].get<float>(),
                               (*inRange)["symbolSize"][1].get<float>()};
        }
    }
    if (colors.empty()) {
        if (const auto* col = vmModel.getRaw("color", true); col && col->is_array()) {
            for (const auto& c : *col) {
                if (c.is_string()) {
                    if (auto parsed = util::parseColor(c.get_ref<const std::string&>())) {
                        colors.push_back(*parsed);
                    }
                }
            }
        }
    }
    if (colors.empty()) {
        // Default ECharts continuous visualMap gradient
        colors = {
            util::parseColor("#f6efa6").value(),
            util::parseColor("#d88273").value(),
            util::parseColor("#bf444c").value()
        };
    }

    pieces.clear();
    if (mode == Mode::Piecewise) {
        if (const auto* ps = vmModel.getRaw("pieces", true); ps && ps->is_array()) {
            for (std::size_t i = 0; i < ps->size(); ++i) {
                const auto& p = (*ps)[i];
                if (!p.is_object()) continue;
                Piece piece;
                piece.min = p.value("min", p.value("gt", p.value("gte", -1e18)));
                piece.max = p.value("max", p.value("lt", p.value("lte", 1e18)));
                if (p.contains("value") && p["value"].is_number()) {
                    piece.min = piece.max = p["value"].get<double>();
                }
                piece.label = p.value("label", std::string{});
                if (p.contains("color") && p["color"].is_string()) {
                    piece.color = util::parseColor(p["color"].get_ref<const std::string&>())
                        .value_or(ecModel.getPaletteColor(i));
                } else {
                    const float tNorm = ps->size() > 1
                        ? static_cast<float>(i) / static_cast<float>(ps->size() - 1)
                        : 0.5f;
                    const double v = minVal + (maxVal - minVal) * tNorm;
                    piece.color = mapColor(v);
                }
                pieces.push_back(std::move(piece));
            }
        } else {
            const int split = (std::max)(2, vmModel.getInt("splitNumber", 5, true));
            const double step = (maxVal - minVal) / static_cast<double>(split);
            for (int i = 0; i < split; ++i) {
                Piece piece;
                piece.min = minVal + i * step;
                piece.max = minVal + (i + 1) * step;
                const double mid = (piece.min + piece.max) * 0.5;
                mode = Mode::Continuous;
                piece.color = mapColor(mid);
                mode = Mode::Piecewise;
                pieces.push_back(std::move(piece));
            }
        }
    }
}

zr::Color VisualMapping::mapColor(double value) const {
    if (mode == Mode::Piecewise && !pieces.empty()) {
        for (const auto& p : pieces) {
            if (value >= p.min && value <= p.max) return p.color;
        }
        return outOfRangeColor.value_or(pieces.front().color);
    }
    if (outOfRangeColor && (value < minVal || value > maxVal)) {
        return *outOfRangeColor;
    }
    if (colors.empty()) return zr::Color(0.31f, 0.44f, 0.87f, 1.0f);
    if (colors.size() == 1) return colors[0];
    const float t = static_cast<float>(std::clamp((value - minVal) / (maxVal - minVal), 0.0, 1.0));
    const float scaled = t * static_cast<float>(colors.size() - 1);
    const std::size_t idx = (std::min)(colors.size() - 2, static_cast<std::size_t>(std::floor(scaled)));
    const float frac = scaled - static_cast<float>(idx);
    return util::lerpColor(colors[idx], colors[idx + 1], frac);
}

std::optional<float> VisualMapping::mapSymbolSize(double value) const {
    if (!symbolSizeRange) return std::nullopt;
    const float t = static_cast<float>(std::clamp((value - minVal) / (maxVal - minVal), 0.0, 1.0));
    return symbolSizeRange->first + (symbolSizeRange->second - symbolSizeRange->first) * t;
}

int VisualMapping::findPieceIndex(double value) const {
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        if (value >= pieces[i].min && value <= pieces[i].max) return static_cast<int>(i);
    }
    return -1;
}

void runVisualPipeline(GlobalModel& ecModel) {
    // 1. Assign palette color, symbol, and per-item itemStyle overrides
    std::size_t globalColorIdx = 0;
    for (auto& s : ecModel.series()) {
        zr::Color sColor = ecModel.getPaletteColor(globalColorIdx);
        if (const auto* is = s->getRaw("itemStyle", true); is && is->is_object() &&
            is->contains("color") && (*is)["color"].is_string()) {
            if (auto parsed = util::parseColor((*is)["color"].get_ref<const std::string&>())) {
                sColor = *parsed;
            }
        } else if (const auto* ls = s->getRaw("lineStyle", true); ls && ls->is_object() &&
                   ls->contains("color") && (*ls)["color"].is_string()) {
            if (auto parsed = util::parseColor((*ls)["color"].get_ref<const std::string&>())) {
                sColor = *parsed;
            }
        }
        s->data().seriesColor = sColor;
        s->data().seriesSymbol = s->getString("symbol", s->subType() == "scatter" ? "circle" : "emptyCircle", true);
        s->data().seriesSymbolSize = s->getFloat("symbolSize", s->subType() == "scatter" ? 10.0f : 6.0f, true);

        const bool colorByData = (s->colorBy() == "data");
        if (!colorByData) ++globalColorIdx;

        for (std::size_t i = 0; i < s->data().count(); ++i) {
            auto& it = s->data().item(i);
            if (colorByData) {
                it.visualColor = ecModel.getPaletteColor(i);
            } else {
                it.visualColor = sColor;
            }
            // Per-item itemStyle.color override
            if (it.rawItem.is_object()) {
                if (it.rawItem.contains("itemStyle") && it.rawItem["itemStyle"].is_object()) {
                    const auto& iStyle = it.rawItem["itemStyle"];
                    if (iStyle.contains("color") && iStyle["color"].is_string()) {
                        if (auto parsed = util::parseColor(iStyle["color"].get_ref<const std::string&>())) {
                            it.visualColor = *parsed;
                        }
                    }
                }
                if (it.rawItem.contains("symbol") && it.rawItem["symbol"].is_string()) {
                    it.visualSymbol = it.rawItem["symbol"].get<std::string>();
                }
                if (it.rawItem.contains("symbolSize") && it.rawItem["symbolSize"].is_number()) {
                    it.visualSize = it.rawItem["symbolSize"].get<float>();
                }
            }
        }
    }

    // 2. Apply visualMap components to target series (including interactive range & piecewise selection)
    const auto& vmComps = ecModel.getComponents("visualMap");
    const auto& vmStates = ecModel.visualMapStates();
    for (std::size_t vmIdx = 0; vmIdx < vmComps.size(); ++vmIdx) {
        const auto& vm = vmComps[vmIdx];
        VisualMapping mapping;
        mapping.initFromModel(*vm, ecModel);
        const bool hasState = vmIdx < vmStates.size();
        const bool hasActiveRange = hasState && vmStates[vmIdx].hasRange;
        const double activeMin = hasActiveRange ? vmStates[vmIdx].rangeMin : mapping.minVal;
        const double activeMax = hasActiveRange ? vmStates[vmIdx].rangeMax : mapping.maxVal;

        std::vector<int> targetIndices;
        if (const auto* si = vm->getRaw("seriesIndex", true)) {
            if (si->is_number_integer()) {
                targetIndices.push_back(si->get<int>());
            } else if (si->is_array()) {
                for (const auto& v : *si) {
                    if (v.is_number_integer()) targetIndices.push_back(v.get<int>());
                }
            }
        }
        for (auto& s : ecModel.series()) {
            if (!targetIndices.empty() &&
                std::find(targetIndices.begin(), targetIndices.end(), s->seriesIndex()) == targetIndices.end()) {
                continue;
            }
            for (auto& it : s->data().items()) {
                if (it.values.empty()) continue;
                const std::size_t dim = (mapping.dimension >= 0 &&
                                         static_cast<std::size_t>(mapping.dimension) < it.values.size())
                    ? static_cast<std::size_t>(mapping.dimension)
                    : (it.values.size() - 1);
                const double val = it.values[dim];
                if (!std::isfinite(val)) continue;

                if (mapping.mode == VisualMapping::Mode::Piecewise && !mapping.pieces.empty()) {
                    const int pIdx = mapping.findPieceIndex(val);
                    if (pIdx >= 0 && !ecModel.isVisualMapPieceSelected(static_cast<int>(vmIdx), pIdx)) {
                        it.filteredOut = true;
                        continue;
                    }
                } else if (hasActiveRange && (val < activeMin || val > activeMax)) {
                    if (mapping.outOfRangeColor) {
                        it.visualColor = *mapping.outOfRangeColor;
                    } else {
                        it.filteredOut = true;
                    }
                    continue;
                }

                // Only override if item didn't specify an explicit itemStyle.color
                const bool hasExplicitItemColor = it.rawItem.is_object() &&
                    it.rawItem.contains("itemStyle") && it.rawItem["itemStyle"].is_object() &&
                    it.rawItem["itemStyle"].contains("color");
                if (!hasExplicitItemColor) {
                    it.visualColor = mapping.mapColor(val);
                }
                if (auto sz = mapping.mapSymbolSize(val)) {
                    it.visualSize = *sz;
                }
            }
        }
    }
}

} // namespace gChart::visual
