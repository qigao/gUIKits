#include "gChart/model/global.h"
#include "gChart/theme/tokens.h"
#include "gChart/util/color.h"
#include "gChart/util/number.h"

#include <algorithm>

namespace gChart {

namespace {

const Option* resolveDatasetField(const Option& row, const Option& dimSpec,
                                  const std::vector<std::string>& headers) {
    if (row.is_object() && dimSpec.is_string()) {
        const auto& k = dimSpec.get_ref<const std::string&>();
        return row.contains(k) ? &row[k] : nullptr;
    }
    if (row.is_array()) {
        if (dimSpec.is_number_integer()) {
            const int i = dimSpec.get<int>();
            return (i >= 0 && static_cast<std::size_t>(i) < row.size())
                ? &row[static_cast<std::size_t>(i)] : nullptr;
        }
        if (dimSpec.is_string()) {
            const auto& k = dimSpec.get_ref<const std::string&>();
            for (std::size_t c = 0; c < headers.size(); ++c) {
                if (headers[c] == k && c < row.size()) return &row[c];
            }
        }
    }
    return nullptr;
}

bool evaluateFilterCondition(const Option& row, const Option& cond,
                             const std::vector<std::string>& headers) {
    if (!cond.is_object()) return true;
    if (cond.contains("and") && cond["and"].is_array()) {
        for (const auto& sub : cond["and"]) {
            if (!evaluateFilterCondition(row, sub, headers)) return false;
        }
        return true;
    }
    if (cond.contains("or") && cond["or"].is_array()) {
        for (const auto& sub : cond["or"]) {
            if (evaluateFilterCondition(row, sub, headers)) return true;
        }
        return false;
    }
    if (cond.contains("not") && cond["not"].is_object()) {
        return !evaluateFilterCondition(row, cond["not"], headers);
    }
    if (!cond.contains("dimension")) return true;
    const Option* valPtr = resolveDatasetField(row, cond["dimension"], headers);
    if (!valPtr) return false;
    const auto& v = *valPtr;

    auto cmpEq = [&](const Option& rhs) { return v == rhs; };
    if (cond.contains("value") && !cmpEq(cond["value"])) return false;
    if (cond.contains("=") && !cmpEq(cond["="])) return false;
    if (cond.contains("eq") && !cmpEq(cond["eq"])) return false;
    if (cond.contains("!=") && cmpEq(cond["!="])) return false;
    if (cond.contains("ne") && cmpEq(cond["ne"])) return false;

    auto checkNum = [&](const char* op1, const char* op2, auto fn) -> bool {
        const Option* rhs = cond.contains(op1) ? &cond[op1]
                          : (cond.contains(op2) ? &cond[op2] : nullptr);
        if (!rhs) return true;
        auto a = util::tryToNumber(v);
        auto b = util::tryToNumber(*rhs);
        return a && b && fn(*a, *b);
    };
    if (!checkNum(">", "gt", [](double a, double b) { return a > b; })) return false;
    if (!checkNum(">=", "gte", [](double a, double b) { return a >= b; })) return false;
    if (!checkNum("<", "lt", [](double a, double b) { return a < b; })) return false;
    if (!checkNum("<=", "lte", [](double a, double b) { return a <= b; })) return false;
    return true;
}

Option applyDatasetTransform(const Option& source, const Option& transformOpt) {
    if (!source.is_array() || !transformOpt.is_object()) return source;
    const std::string type = transformOpt.value("type", std::string{});
    const Option config = transformOpt.contains("config") ? transformOpt["config"] : Option::object();

    // Detect 2D array header row
    std::vector<std::string> headers;
    std::size_t startRow = 0;
    if (!source.empty() && source[0].is_array()) {
        bool allStr = true;
        for (const auto& cell : source[0]) {
            if (!cell.is_string()) { allStr = false; break; }
        }
        if (allStr) {
            for (const auto& cell : source[0]) headers.push_back(cell.get<std::string>());
            startRow = 1;
        }
    }

    if (type == "filter" && config.is_object()) {
        Option out = Option::array();
        if (startRow == 1) out.push_back(source[0]);
        for (std::size_t r = startRow; r < source.size(); ++r) {
            if (evaluateFilterCondition(source[r], config, headers)) {
                out.push_back(source[r]);
            }
        }
        return out;
    }

    if (type == "sort" && config.is_object() && config.contains("dimension")) {
        const auto& dimSpec = config["dimension"];
        const bool desc = config.value("order", std::string("asc")) == "desc";
        Option out = source;
        auto& outArr = out.as_array();
        auto beginIt = outArr.begin() + static_cast<std::ptrdiff_t>(startRow);
        std::stable_sort(beginIt, outArr.end(), [&](const Option& a, const Option& b) {
            const Option* pa = resolveDatasetField(a, dimSpec, headers);
            const Option* pb = resolveDatasetField(b, dimSpec, headers);
            if (!pa || !pb) return false;
            auto na = util::tryToNumber(*pa);
            auto nb = util::tryToNumber(*pb);
            if (na && nb) return desc ? (*na > *nb) : (*na < *nb);
            return desc ? (*pa > *pb) : (*pa < *pb);
        });
        return out;
    }

    return source;
}

} // namespace

void GlobalModel::init(const Option& mergedOption, const Option& themeOpt,
                       const ThemeOverrides& overrides) {
    option_ = mergedOption.is_object() ? mergedOption : Option::object();
    theme_ = themeOpt.is_object() ? themeOpt : theme::defaultLightTheme();

    darkMode_ = option_.value("darkMode", theme_.value("darkMode", false));

    // Palette: option.color > theme.color > ECharts 6.1.0 v6 default tokens
    palette_.clear();
    const Option* colorArr = nullptr;
    if (option_.contains("color") && option_["color"].is_array() && !option_["color"].empty()) {
        colorArr = &option_["color"];
    } else if (theme_.contains("color") && theme_["color"].is_array() && !theme_["color"].empty()) {
        colorArr = &theme_["color"];
    }
    if (colorArr) {
        for (const auto& c : *colorArr) {
            if (c.is_string()) {
                if (auto parsed = util::parseColor(c.get_ref<const std::string&>())) {
                    palette_.push_back(*parsed);
                }
            }
        }
    }
    if (palette_.empty()) {
        for (const auto& hex : theme::lightTokens().palette) {
            if (auto parsed = util::parseColor(hex)) palette_.push_back(*parsed);
        }
    }
    if (overrides.accent && !palette_.empty()) {
        palette_[0] = *overrides.accent;
    }

    // Background color
    backgroundColor_.reset();
    if (option_.contains("backgroundColor") && option_["backgroundColor"].is_string()) {
        auto bg = util::parseColor(option_["backgroundColor"].get_ref<const std::string&>());
        if (bg && bg->a > 0.0f) backgroundColor_ = *bg;
    } else if (theme_.contains("backgroundColor") && theme_["backgroundColor"].is_string()) {
        auto bg = util::parseColor(theme_["backgroundColor"].get_ref<const std::string&>());
        if (bg && bg->a > 0.0f) backgroundColor_ = *bg;
    }

    // Theme tokens
    const auto& tokens = darkMode_ ? theme::darkTokens() : theme::lightTokens();
    textColor_ = util::parseColor(tokens.primary).value_or(zr::Color::Black);
    axisLineColor_ = util::parseColor(theme_.value("axisLineColor", tokens.axisLine)).value_or(textColor_);
    axisLabelColor_ = util::parseColor(theme_.value("axisLabelColor", tokens.axisLabel)).value_or(textColor_);
    splitLineColor_ = util::parseColor(theme_.value("splitLineColor", tokens.axisSplitLine))
        .value_or(zr::Color(0.86f, 0.87f, 0.89f, 1.0f));

    if (theme_.contains("textStyle") && theme_["textStyle"].is_object()) {
        const auto& ts = theme_["textStyle"];
        if (ts.contains("color") && ts["color"].is_string()) {
            if (auto c = util::parseColor(ts["color"].get_ref<const std::string&>())) textColor_ = *c;
        }
        fontFamily_ = ts.value("fontFamily", fontFamily_);
    }
    if (option_.contains("textStyle") && option_["textStyle"].is_object()) {
        const auto& ts = option_["textStyle"];
        if (ts.contains("color") && ts["color"].is_string()) {
            if (auto c = util::parseColor(ts["color"].get_ref<const std::string&>())) textColor_ = *c;
        }
        fontFamily_ = ts.value("fontFamily", fontFamily_);
    }
    if (overrides.axisColor) {
        axisLineColor_ = *overrides.axisColor;
        axisLabelColor_ = *overrides.axisColor;
    }
    if (overrides.textColor) textColor_ = *overrides.textColor;
    if (overrides.fontFamily && !overrides.fontFamily->empty()) fontFamily_ = *overrides.fontFamily;

    animation_ = option_.value("animation", true);
    animationDuration_ = option_.value("animationDuration", 600.0f);
    animationDurationUpdate_ = option_.value("animationDurationUpdate", 350.0f);
    animationEasing_ = option_.value("animationEasing", std::string("cubicOut"));

    // Collect all component models
    components_.clear();
    static const char* kComponentTypes[] = {
        "title", "legend", "grid", "xAxis", "yAxis", "polar", "radiusAxis", "angleAxis",
        "radar", "geo", "singleAxis", "parallel", "parallelAxis", "calendar", "matrix",
        "grid3D", "xAxis3D", "yAxis3D", "zAxis3D", "geo3D", "globe",
        "tooltip", "axisPointer", "visualMap", "dataZoom", "dataset", "graphic",
        "toolbox", "timeline", "brush", "aria", "thumbnail"
    };
    for (const char* mainType : kComponentTypes) {
        if (option_.contains(mainType)) {
            collectComponents(mainType, option_[mainType]);
        }
    }

    // Parse aria & decal flags
    ariaEnabled_ = false;
    decalEnabled_ = false;
    if (auto aria = getComponent("aria", 0)) {
        ariaEnabled_ = aria->getBool("enabled", aria->getBool("show", false, true), true);
        if (ariaEnabled_) {
            const auto decalModel = aria->getModel("decal");
            decalEnabled_ = decalModel.getBool("show", false, true);
        }
    }

    // Initialize datasets (including transforms)
    initDatasets();

    // Collect series models (applying optional toolbox magicType override)
    series_.clear();
    if (option_.contains("series")) {
        const auto& sOpt = option_["series"];
        auto addSeries = [&](const Option& rawItem) {
            if (!rawItem.is_object()) return;
            Option item = rawItem;
            if (!magicTypeOverride_.empty()) {
                const std::string curType = item.value("type", std::string("line"));
                if (curType == "line" || curType == "bar") {
                    if (magicTypeOverride_ == "line" || magicTypeOverride_ == "bar") {
                        item["type"] = magicTypeOverride_;
                    } else if (magicTypeOverride_ == "stack") {
                        item["stack"] = "__ec_magic_stack__";
                    } else if (magicTypeOverride_ == "tiled") {
                        item.erase("stack");
                    }
                }
            }
            const int idx = static_cast<int>(series_.size());
            auto model = std::make_shared<SeriesModel>(idx, item, this);
            const Option* ds = getDatasetSource(model->datasetIndex());
            const Option* xCats = nullptr;
            const Option* yCats = nullptr;
            std::string xAxisType;
            std::string yAxisType;
            if (auto xa = getComponent("xAxis", model->xAxisIndex())) {
                xAxisType = xa->getString("type", "", true);
                if (const auto* d = xa->getRaw("data", true); d && d->is_array()) xCats = d;
            } else if (auto xa3 = getComponent("xAxis3D", 0)) {
                xAxisType = xa3->getString("type", "", true);
                if (const auto* d = xa3->getRaw("data", true); d && d->is_array()) xCats = d;
            }
            if (auto ya = getComponent("yAxis", model->yAxisIndex())) {
                yAxisType = ya->getString("type", "", true);
                if (const auto* d = ya->getRaw("data", true); d && d->is_array()) yCats = d;
            } else if (auto ya3 = getComponent("yAxis3D", 0)) {
                yAxisType = ya3->getString("type", "", true);
                if (const auto* d = ya3->getRaw("data", true); d && d->is_array()) yCats = d;
            }
            Option itemForInit = item;
            itemForInit["__seriesIndex"] = idx;
            if (!xAxisType.empty()) itemForInit["__xAxisType"] = xAxisType;
            if (!yAxisType.empty()) itemForInit["__yAxisType"] = yAxisType;
            if (auto dsComp = getComponent("dataset", model->datasetIndex())) {
                if (const auto* dims = dsComp->getRaw("dimensions", true)) {
                    itemForInit["__datasetDimensions"] = *dims;
                }
                if (const auto* sh = dsComp->getRaw("sourceHeader", true)) {
                    itemForInit["__datasetSourceHeader"] = *sh;
                }
            }
            model->data().initFromOption(itemForInit, ds, xCats, yCats);
            series_.push_back(std::move(model));
        };
        if (sOpt.is_array()) {
            for (const auto& item : sOpt) addSeries(item);
        } else if (sOpt.is_object()) {
            addSeries(sOpt);
        }
    }

    // Auto-create default grid if cartesian series or xAxis/yAxis exist without explicit grid
    const bool hasCartesian = !getComponents("xAxis").empty() || !getComponents("yAxis").empty() ||
        std::any_of(series_.begin(), series_.end(), [](const auto& s) {
            return s->coordinateSystem() == "cartesian2d";
        });
    if (hasCartesian && getComponents("grid").empty()) {
        collectComponents("grid", Option::object());
    }
    if (hasCartesian && getComponents("xAxis").empty()) {
        collectComponents("xAxis", Option{{"type", "category"}});
    }
    if (hasCartesian && getComponents("yAxis").empty()) {
        collectComponents("yAxis", Option{{"type", "value"}});
    }

    // Auto-create default singleAxis if themeRiver or singleAxis series exists
    const bool hasSingleAxis = !getComponents("singleAxis").empty() ||
        std::any_of(series_.begin(), series_.end(), [](const auto& s) {
            return s->coordinateSystem() == "singleAxis";
        });
    if (hasSingleAxis && getComponents("singleAxis").empty()) {
        collectComponents("singleAxis", Option{{"type", "value"}});
    }

    // Auto-create default parallel container if parallelAxis or parallel series exists
    const bool hasParallel = !getComponents("parallelAxis").empty() ||
        std::any_of(series_.begin(), series_.end(), [](const auto& s) {
            return s->coordinateSystem() == "parallel";
        });
    if (hasParallel && getComponents("parallel").empty()) {
        collectComponents("parallel", Option::object());
    }

    // Sync initial legend selected map if legend.selected is provided
    if (auto leg = getComponent("legend", 0)) {
        if (const auto* sel = leg->getRaw("selected", true); sel && sel->is_object()) {
            for (auto it = sel->begin(); it != sel->end(); ++it) {
                if (it.value().is_boolean() && legendSelected_.find(it.key()) == legendSelected_.end()) {
                    legendSelected_[it.key()] = it.value().get<bool>();
                }
            }
        }
    }

    // Sync initial dataZoom windows
    const auto& dzComps = getComponents("dataZoom");
    if (zoomWindows_.size() != dzComps.size()) {
        zoomWindows_.resize(dzComps.size());
        for (std::size_t i = 0; i < dzComps.size(); ++i) {
            zoomWindows_[i].start = dzComps[i]->getNumber("start", 0.0, true);
            zoomWindows_[i].end = dzComps[i]->getNumber("end", 100.0, true);
        }
    }

    // Sync initial visualMap states
    const auto& vmComps = getComponents("visualMap");
    if (visualMapStates_.size() != vmComps.size()) {
        visualMapStates_.clear();
        visualMapStates_.resize(vmComps.size());
        for (std::size_t i = 0; i < vmComps.size(); ++i) {
            const double mn = vmComps[i]->getNumber("min", 0.0, true);
            const double mx = vmComps[i]->getNumber("max", 100.0, true);
            visualMapStates_[i].rangeMin = mn;
            visualMapStates_[i].rangeMax = mx > mn ? mx : mn + 100.0;
            if (const auto* rg = vmComps[i]->getRaw("range", true); rg && rg->is_array() && rg->size() >= 2) {
                if ((*rg)[0].is_number() && (*rg)[1].is_number()) {
                    visualMapStates_[i].rangeMin = (*rg)[0].get<double>();
                    visualMapStates_[i].rangeMax = (*rg)[1].get<double>();
                    visualMapStates_[i].hasRange = true;
                }
            }
        }
    }

    // Sync initial pie / pie3D slice selected flags from data[].selected
    for (const auto& s : series_) {
        if (s->subType() != "pie" && s->subType() != "pie3D") continue;
        for (const auto& it : s->data().items()) {
            if (it.rawItem.is_object() && it.rawItem.contains("selected") && it.rawItem["selected"].is_boolean()) {
                const std::string key = std::to_string(s->seriesIndex()) + ":" + it.id;
                if (pieSelected_.find(key) == pieSelected_.end()) {
                    pieSelected_[key] = it.rawItem["selected"].get<bool>();
                }
            }
        }
    }

    // Sync initial 3D camera viewControl (alpha, beta, distance)
    if (!view3DState_.initialized && has3DScene()) {
        std::shared_ptr<ComponentModel> host3d = getComponent("grid3D", 0);
        if (!host3d) host3d = getComponent("globe", 0);
        if (!host3d) host3d = getComponent("geo3D", 0);
        if (host3d) {
            const auto vc = host3d->getModel("viewControl");
            view3DState_.minAlpha = std::clamp(vc.getFloat("minAlpha", -75.0f, true), -85.0f, 80.0f);
            view3DState_.maxAlpha = std::clamp(vc.getFloat("maxAlpha", 85.0f, true), view3DState_.minAlpha + 1.0f, 89.0f);
            auto normDist = [](float d) {
                return d > 20.0f ? std::clamp(d / 48.0f, 1.4f, 12.0f) : std::clamp(d, 1.4f, 12.0f);
            };
            if (vc.has("minDistance", true)) view3DState_.minDistance = normDist(vc.getFloat("minDistance", 1.8f, true));
            if (vc.has("maxDistance", true)) view3DState_.maxDistance = (std::max)(view3DState_.minDistance + 0.3f, normDist(vc.getFloat("maxDistance", 8.5f, true)));

            // Support named camera presets ("isometric" / "top" / "front" / "side")
            float defAlpha = host3d->mainType() == "globe" ? 18.0f : 26.0f;
            float defBeta = host3d->mainType() == "globe" ? -20.0f : 34.0f;
            bool defOrtho = false;
            const std::string preset = vc.getString("preset", "", true);
            if (preset == "isometric") { defAlpha = 35.264f; defBeta = 45.0f; defOrtho = true; }
            else if (preset == "top") { defAlpha = 82.0f; defBeta = 0.0f; }
            else if (preset == "front") { defAlpha = 4.0f; defBeta = 0.0f; }
            else if (preset == "side") { defAlpha = 4.0f; defBeta = 90.0f; }

            view3DState_.alpha = std::clamp(vc.getFloat("alpha", defAlpha, true), view3DState_.minAlpha, view3DState_.maxAlpha);
            view3DState_.beta = vc.getFloat("beta", defBeta, true);
            const float rawDist = vc.getFloat("distance", 0.0f, true);
            if (rawDist > 0.0f) {
                view3DState_.distance = std::clamp(normDist(rawDist), view3DState_.minDistance, view3DState_.maxDistance);
            }
            if (vc.has("panX", true)) view3DState_.panX = vc.getFloat("panX", 0.0f, true);
            if (vc.has("panY", true)) view3DState_.panY = vc.getFloat("panY", 0.0f, true);
            if (const auto* ctr = vc.getRaw("center", true); ctr && ctr->is_array() && ctr->size() >= 2 &&
                (*ctr)[0].is_number() && (*ctr)[1].is_number()) {
                view3DState_.panX = (*ctr)[0].get<float>();
                view3DState_.panY = (*ctr)[1].get<float>();
            }
            view3DState_.orthographic = vc.has("projection", true)
                ? (vc.getString("projection", "perspective", true) == "orthographic")
                : defOrtho;
            view3DState_.orthographicSize = std::clamp(vc.getFloat("orthographicSize", 100.0f, true), 30.0f, 320.0f);
            view3DState_.autoRotate = vc.getBool("autoRotate", false, true);
            view3DState_.autoRotateSpeed = vc.getFloat("autoRotateSpeed", 10.0f, true);
            view3DState_.autoRotateDir = (vc.getString("autoRotateDirection", "cw", true) == "ccw") ? -1.0f : 1.0f;
        }
        view3DState_.initialized = true;
    }
}

void GlobalModel::collectComponents(const std::string& mainType, const Option& opt) {
    auto& vec = components_[mainType];
    auto addOne = [&](const Option& item) {
        if (!item.is_object()) return;
        const int idx = static_cast<int>(vec.size());
        const std::string subType = item.value("type", mainType);
        vec.push_back(std::make_shared<ComponentModel>(mainType, subType, idx, item, this));
    };
    if (opt.is_array()) {
        for (const auto& item : opt) addOne(item);
    } else if (opt.is_object()) {
        addOne(opt);
    }
}

void GlobalModel::initDatasets() {
    resolvedDatasets_.clear();
    const auto& dsComps = getComponents("dataset");
    resolvedDatasets_.resize(dsComps.size());
    for (std::size_t i = 0; i < dsComps.size(); ++i) {
        const auto& opt = dsComps[i]->option();
        if (opt.contains("source") && opt["source"].is_array()) {
            resolvedDatasets_[i] = opt["source"];
        } else if (opt.contains("transform")) {
            const int fromIdx = opt.value("fromDatasetIndex", 0);
            Option base = (fromIdx >= 0 && static_cast<std::size_t>(fromIdx) < i)
                ? resolvedDatasets_[static_cast<std::size_t>(fromIdx)]
                : Option::array();
            if (opt["transform"].is_array()) {
                for (const auto& tr : opt["transform"]) {
                    base = applyDatasetTransform(base, tr);
                }
            } else {
                base = applyDatasetTransform(base, opt["transform"]);
            }
            resolvedDatasets_[i] = std::move(base);
        }
    }
}

zr::Color GlobalModel::getPaletteColor(std::size_t index) const {
    if (palette_.empty()) return zr::Color(0.31f, 0.44f, 0.87f, 1.0f);
    return palette_[index % palette_.size()];
}

const std::vector<std::shared_ptr<ComponentModel>>& GlobalModel::getComponents(
    const std::string& mainType) const {
    static const std::vector<std::shared_ptr<ComponentModel>> kEmpty;
    auto it = components_.find(mainType);
    return it != components_.end() ? it->second : kEmpty;
}

std::shared_ptr<ComponentModel> GlobalModel::getComponent(const std::string& mainType, int index) const {
    const auto& vec = getComponents(mainType);
    if (index < 0 || static_cast<std::size_t>(index) >= vec.size()) return nullptr;
    return vec[static_cast<std::size_t>(index)];
}

std::shared_ptr<SeriesModel> GlobalModel::getSeriesByIndex(int idx) const {
    if (idx < 0 || static_cast<std::size_t>(idx) >= series_.size()) return nullptr;
    return series_[static_cast<std::size_t>(idx)];
}

const Option* GlobalModel::getDatasetSource(int datasetIndex) const {
    if (datasetIndex < 0 || static_cast<std::size_t>(datasetIndex) >= resolvedDatasets_.size()) {
        return nullptr;
    }
    const auto& src = resolvedDatasets_[static_cast<std::size_t>(datasetIndex)];
    return src.is_array() ? &src : nullptr;
}

bool GlobalModel::isLegendSelected(const std::string& name) const {
    auto it = legendSelected_.find(name);
    return it == legendSelected_.end() ? true : it->second;
}

void GlobalModel::toggleLegend(const std::string& name) {
    if (auto leg = getComponent("legend", 0)) {
        if (const auto* sm = leg->getRaw("selectedMode", true)) {
            if (sm->is_boolean() && !sm->get<bool>()) return;
            if (sm->is_string() && *sm == "single") {
                for (const auto& s : series_) {
                    legendSelected_[s->name()] = (s->name() == name);
                }
                for (auto& kv : legendSelected_) {
                    kv.second = (kv.first == name);
                }
                legendSelected_[name] = true;
                return;
            }
        }
    }
    const bool cur = isLegendSelected(name);
    legendSelected_[name] = !cur;
}

bool GlobalModel::has3DScene() const {
    if (!getComponents("grid3D").empty() || !getComponents("geo3D").empty() || !getComponents("globe").empty()) {
        return true;
    }
    for (const auto& s : series_) {
        const auto& t = s->subType();
        if (t == "bar3D" || t == "scatter3D" || t == "line3D" ||
            t == "surface" || t == "lines3D" || t == "map3D" ||
            t == "graph3D" || t == "graphGL" || t == "flowGL" ||
            t == "polygons3D" || t == "pie3D" || t == "voxel3D" || t == "heatmap3D") {
            return true;
        }
    }
    return false;
}

bool GlobalModel::hasAnimated3DEffect() const {
    if (view3DState_.autoRotate) return true;
    for (const auto& s : series_) {
        if (!s->visible) continue;
        if (s->subType() == "lines3D" && s->getModel("effect").getBool("show", false, true)) {
            return true;
        }
        if (s->subType() == "flowGL" && s->getBool("animate", true, true)) {
            return true;
        }
    }
    return false;
}

bool GlobalModel::isRoamEnabled() const {
    auto checkRoam = [](const Model& m) {
        if (const auto* r = m.getRaw("roam", true)) {
            if (r->is_boolean()) return r->get<bool>();
            if (r->is_string()) return !r->get_ref<const std::string&>().empty() && *r != "false";
        }
        return false;
    };
    for (const auto& g : getComponents("geo")) {
        if (checkRoam(*g)) return true;
    }
    for (const auto& s : series_) {
        if ((s->subType() == "map" || s->subType() == "graph") && checkRoam(*s)) return true;
    }
    return false;
}

std::string GlobalModel::treemapRootId(int seriesIdx) const {
    auto it = treemapRootIds_.find(seriesIdx);
    return it == treemapRootIds_.end() ? std::string{} : it->second;
}

void GlobalModel::setTreemapRootId(int seriesIdx, const std::string& nodeId) {
    if (nodeId.empty()) treemapRootIds_.erase(seriesIdx);
    else treemapRootIds_[seriesIdx] = nodeId;
}

std::string GlobalModel::sunburstRootId(int seriesIdx) const {
    auto it = sunburstRootIds_.find(seriesIdx);
    return it == sunburstRootIds_.end() ? std::string{} : it->second;
}

void GlobalModel::setSunburstRootId(int seriesIdx, const std::string& nodeId) {
    if (nodeId.empty()) sunburstRootIds_.erase(seriesIdx);
    else sunburstRootIds_[seriesIdx] = nodeId;
}

std::optional<bool> GlobalModel::treeNodeCollapsed(int seriesIdx, const std::string& nodeId) const {
    const std::string key = std::to_string(seriesIdx) + ":" + nodeId;
    auto it = treeNodeCollapsed_.find(key);
    if (it == treeNodeCollapsed_.end()) return std::nullopt;
    return it->second;
}

void GlobalModel::setTreeNodeCollapsed(int seriesIdx, const std::string& nodeId, bool collapsed) {
    const std::string key = std::to_string(seriesIdx) + ":" + nodeId;
    treeNodeCollapsed_[key] = collapsed;
}

bool GlobalModel::isVisualMapPieceSelected(int vmIdx, int pieceIdx) const {
    if (vmIdx < 0 || static_cast<std::size_t>(vmIdx) >= visualMapStates_.size()) return true;
    const auto& mp = visualMapStates_[static_cast<std::size_t>(vmIdx)].pieceSelected;
    auto it = mp.find(pieceIdx);
    return it == mp.end() ? true : it->second;
}

void GlobalModel::toggleVisualMapPiece(int vmIdx, int pieceIdx) {
    if (vmIdx < 0 || static_cast<std::size_t>(vmIdx) >= visualMapStates_.size()) return;
    auto& mp = visualMapStates_[static_cast<std::size_t>(vmIdx)].pieceSelected;
    const bool cur = isVisualMapPieceSelected(vmIdx, pieceIdx);
    mp[pieceIdx] = !cur;
}

void GlobalModel::clearVisualMapStates() {
    visualMapStates_.clear();
}

bool GlobalModel::isPieSliceSelected(int seriesIdx, const std::string& itemId) const {
    const std::string key = std::to_string(seriesIdx) + ":" + itemId;
    auto it = pieSelected_.find(key);
    return it == pieSelected_.end() ? false : it->second;
}

void GlobalModel::setPieSliceSelected(int seriesIdx, const std::string& itemId, bool selected, bool singleMode) {
    const std::string prefix = std::to_string(seriesIdx) + ":";
    if (singleMode && selected) {
        for (auto& kv : pieSelected_) {
            if (kv.first.rfind(prefix, 0) == 0) kv.second = false;
        }
    }
    pieSelected_[prefix + itemId] = selected;
}

std::string GlobalModel::generateAriaLabel() const {
    if (auto aria = getComponent("aria", 0)) {
        const auto lbl = aria->getModel("label");
        const std::string customDesc = lbl.getString("description", "", true);
        if (!customDesc.empty()) return customDesc;
    }
    std::string out = "This is a chart";
    if (auto title = getComponent("title", 0)) {
        const std::string t = title->getString("text", "", true);
        if (!t.empty()) out += " about \"" + t + "\"";
    }
    out += ". ";
    if (!series_.empty()) {
        out += "It contains " + std::to_string(series_.size()) + " series: ";
        for (std::size_t i = 0; i < series_.size(); ++i) {
            if (i > 0) out += "; ";
            const auto& s = series_[i];
            out += s->name() + " (" + s->subType() + ", " +
                   std::to_string(s->data().count()) + " items)";
        }
        out += ".";
    }
    return out;
}

} // namespace gChart
