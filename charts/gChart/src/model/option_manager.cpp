#include "gChart/model/option_manager.h"

namespace gChart {

namespace {

bool isComponentArrayKey(const std::string& key) {
    return key == "series" || key == "xAxis" || key == "yAxis" || key == "grid" ||
           key == "title" || key == "legend" || key == "visualMap" || key == "dataZoom" ||
           key == "polar" || key == "radiusAxis" || key == "angleAxis" || key == "radar" ||
           key == "geo" || key == "singleAxis" || key == "parallel" || key == "parallelAxis" ||
           key == "calendar" || key == "matrix" || key == "dataset" || key == "thumbnail";
}

Option normalizeToArray(const Option& v) {
    if (v.is_array()) return v;
    if (v.is_object()) return Option::array({v});
    return Option::array();
}

} // namespace

Option OptionManager::mergeOption(const Option& base, const Option& patch) {
    if (!base.is_object() || !patch.is_object()) {
        return patch;
    }
    Option out = base;
    for (auto it = patch.begin(); it != patch.end(); ++it) {
        const auto& key = it.key();
        const auto& val = it.value();

        if (!out.contains(key)) {
            out[key] = val;
            continue;
        }

        if (isComponentArrayKey(key) && (out[key].is_array() || val.is_array())) {
            Option baseArr = normalizeToArray(out[key]);
            Option patchArr = normalizeToArray(val);
            for (std::size_t i = 0; i < patchArr.size(); ++i) {
                const auto& pItem = patchArr[i];
                int matchIdx = -1;
                if (pItem.is_object() && pItem.contains("id") && pItem["id"].is_string()) {
                    const auto& pid = pItem["id"].get_ref<const std::string&>();
                    for (std::size_t j = 0; j < baseArr.size(); ++j) {
                        if (baseArr[j].is_object() && baseArr[j].contains("id") &&
                            baseArr[j]["id"].is_string() && baseArr[j]["id"].get_ref<const std::string&>() == pid) {
                            matchIdx = static_cast<int>(j);
                            break;
                        }
                    }
                }
                if (matchIdx < 0 && i < baseArr.size()) {
                    matchIdx = static_cast<int>(i);
                }
                if (matchIdx >= 0) {
                    baseArr[static_cast<std::size_t>(matchIdx)] =
                        mergeOption(baseArr[static_cast<std::size_t>(matchIdx)], pItem);
                } else {
                    baseArr.push_back(pItem);
                }
            }
            out[key] = std::move(baseArr);
        } else if (out[key].is_object() && val.is_object()) {
            out[key] = mergeOption(out[key], val);
        } else {
            out[key] = val;
        }
    }
    return out;
}

void OptionManager::setOption(const Option& rawOption, bool notMerge) {
    const Option safeRaw = rawOption.is_object() ? rawOption : Option::object();
    // ECharts timeline format: { baseOption: { timeline: {...}, ... }, options: [ {...}, ... ] }
    Option incomingBase = safeRaw;
    if (safeRaw.contains("baseOption") && safeRaw["baseOption"].is_object()) {
        incomingBase = safeRaw["baseOption"];
        if (safeRaw.contains("timeline") && !incomingBase.contains("timeline")) {
            incomingBase["timeline"] = safeRaw["timeline"];
        }
    }

    if (notMerge || !mergedOption_.is_object() || mergedOption_.empty()) {
        mergedOption_ = incomingBase;
        timelineOptions_.clear();
        mediaList_.clear();
        timelineIndex_ = 0;
    } else {
        mergedOption_ = mergeOption(mergedOption_, incomingBase);
    }

    if (safeRaw.contains("options") && safeRaw["options"].is_array()) {
        timelineOptions_.clear();
        for (const auto& optItem : safeRaw["options"]) {
            if (optItem.is_object()) timelineOptions_.push_back(optItem);
        }
    }

    if (safeRaw.contains("media") && safeRaw["media"].is_array()) {
        mediaList_.clear();
        for (const auto& mItem : safeRaw["media"]) {
            if (mItem.is_object()) mediaList_.push_back(mItem);
        }
    }

    if (mergedOption_.contains("timeline") && mergedOption_["timeline"].is_object()) {
        const auto& tl = mergedOption_["timeline"];
        if (tl.contains("currentIndex") && tl["currentIndex"].is_number_integer()) {
            timelineIndex_ = tl["currentIndex"].get<int>();
        }
    }

    rebuildResolvedOption();
}

void OptionManager::setTimelineIndex(int idx) {
    int count = static_cast<int>(timelineOptions_.size());
    if (count == 0 && mergedOption_.contains("timeline") && mergedOption_["timeline"].is_object() &&
        mergedOption_["timeline"].contains("data") && mergedOption_["timeline"]["data"].is_array()) {
        count = static_cast<int>(mergedOption_["timeline"]["data"].size());
    }
    if (count > 0) {
        idx = ((idx % count) + count) % count;
    } else {
        idx = 0;
    }
    timelineIndex_ = idx;
    rebuildResolvedOption();
}

void OptionManager::appendSeriesData(int seriesIndex, const Option& data) {
    if (!mergedOption_.is_object() || !mergedOption_.contains("series")) return;
    Option* target = nullptr;
    auto& ser = mergedOption_["series"];
    if (ser.is_array()) {
        if (seriesIndex >= 0 && static_cast<std::size_t>(seriesIndex) < ser.size() &&
            ser[static_cast<std::size_t>(seriesIndex)].is_object()) {
            target = &ser[static_cast<std::size_t>(seriesIndex)];
        }
    } else if (ser.is_object() && seriesIndex == 0) {
        target = &ser;
    }
    if (!target) return;
    if (!target->contains("data") || !(*target)["data"].is_array()) {
        (*target)["data"] = Option::array();
    }
    if (data.is_array()) {
        for (const auto& item : data) (*target)["data"].push_back(item);
    } else if (!data.is_null()) {
        (*target)["data"].push_back(data);
    }
    rebuildResolvedOption();
}

void OptionManager::rebuildResolvedOption() {
    if (!timelineOptions_.empty()) {
        const int clamped = (timelineIndex_ >= 0 && timelineIndex_ < static_cast<int>(timelineOptions_.size()))
            ? timelineIndex_
            : 0;
        resolvedOption_ = mergeOption(mergedOption_, timelineOptions_[static_cast<std::size_t>(clamped)]);
    } else {
        resolvedOption_ = mergedOption_;
    }
}

Option OptionManager::getResolvedOptionForViewport(float width, float height) const {
    if (mediaList_.empty()) return resolvedOption_;

    const double w = static_cast<double>(width);
    const double h = static_cast<double>(height > 0.0f ? height : 1.0f);
    const double aspect = w / h;

    auto matchesQuery = [&](const Option& q) -> bool {
        if (!q.is_object()) return false;
        if (q.contains("minWidth") && q["minWidth"].is_number() && w < q["minWidth"].get<double>()) return false;
        if (q.contains("maxWidth") && q["maxWidth"].is_number() && w > q["maxWidth"].get<double>()) return false;
        if (q.contains("minHeight") && q["minHeight"].is_number() && h < q["minHeight"].get<double>()) return false;
        if (q.contains("maxHeight") && q["maxHeight"].is_number() && h > q["maxHeight"].get<double>()) return false;
        if (q.contains("minAspectRatio") && q["minAspectRatio"].is_number() && aspect < q["minAspectRatio"].get<double>()) return false;
        if (q.contains("maxAspectRatio") && q["maxAspectRatio"].is_number() && aspect > q["maxAspectRatio"].get<double>()) return false;
        return true;
    };

    Option out = resolvedOption_;
    bool matchedAny = false;
    const Option* defaultMediaOpt = nullptr;

    for (const auto& entry : mediaList_) {
        if (!entry.contains("option") || !entry["option"].is_object()) continue;
        if (!entry.contains("query") || !entry["query"].is_object() || entry["query"].empty()) {
            defaultMediaOpt = &entry["option"];
            continue;
        }
        if (matchesQuery(entry["query"])) {
            out = mergeOption(out, entry["option"]);
            matchedAny = true;
        }
    }
    if (!matchedAny && defaultMediaOpt) {
        out = mergeOption(out, *defaultMediaOpt);
    }
    return out;
}

} // namespace gChart
