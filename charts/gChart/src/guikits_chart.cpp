#include "gChart/guikits_chart.h"

#include "gChart/core/echarts.h"
#include "gChart/util/color.h"
#include "gChart/util/format.h"

#include <charts/ui/chart_frame.h>
#include <gUIkits/box.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/element.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_value_widget.h>
#include <gUIkits/widget.h>
#include <gUIkits/widget_registry.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gChart::api {

namespace {

constexpr float kMinPlotExtent = 1.0f;
constexpr float kDefaultDurationMs = 350.0f;

bool parseBoolAttr(const std::string* attr, bool fallback) {
    if (!attr) return fallback;
    if (*attr == "true" || *attr == "1" || *attr == "yes") return true;
    if (*attr == "false" || *attr == "0" || *attr == "no") return false;
    return fallback;
}

float parseDurationAttr(const std::string* attr, float fallback) {
    if (!attr || attr->empty()) return fallback;
    return std::max(0.0f, std::stof(*attr));
}

class EChartsPlotWidget final : public gUIkits::Widget, public gUIkits::TextValueWidget {
public:
    using Element = gUIkits::Element;

    EChartsPlotWidget(Option option, float width, float height, bool standalone,
                      bool animateDefault = false, float durationDefaultMs = kDefaultDurationMs,
                      std::string themeName = "default", std::string groupName = {})
        : viewWidth_(width),
          viewHeight_(height),
          width_(width),
          height_(height),
          standalone_(standalone),
          animateDefault_(animateDefault),
          durationDefaultMs_(durationDefaultMs),
          themeName_(themeName.empty() ? std::string("default") : std::move(themeName)),
          groupName_(std::move(groupName)),
          echarts_(width, height, themeName_) {
        RenderOptions ro;
        ro.showTitle = standalone_;
        ro.showLegend = standalone_;
        ro.animate = animateDefault_ && durationDefaultMs_ > 0.0f;
        ro.animationDurationMs = durationDefaultMs_;
        echarts_.setRenderOptions(ro);
        if (!groupName_.empty()) {
            echarts_.setGroup(groupName_);
            gChart::connect(groupName_);
        }
        if (option.is_object() && !option.empty()) {
            echarts_.setOption(option, true);
        }
    }

    const std::string& text_value() const override { return boundValue_; }

    /// Routes `bind:value="$cmd"` JSON objects directly to ECharts option / append / action / theme / group / clear.
    /// Fails fast on invalid JSON or non-object payloads.
    void set_text_value(const std::string& value) override {
        if (value == boundValue_) return;
        boundValue_ = value;
        if (value.empty()) return;

        const Option obj = Option::parse(value);
        if (!obj.is_object()) {
            throw std::invalid_argument("<chart> bind:value requires a JSON object");
        }
        const bool isEnvelope =
            obj.contains("option") || obj.contains("append") ||
            obj.contains("action") || obj.contains("actions") ||
            obj.contains("theme") || obj.contains("group") ||
            obj.contains("clear");
        if (!isEnvelope) {
            set_host_attribute("data-chart-option", value);
            return;
        }
        if (obj.contains("theme") && obj["theme"].is_string()) {
            set_host_attribute("data-chart-theme", obj["theme"].get_ref<const std::string&>());
        }
        if (obj.contains("group") && obj["group"].is_string()) {
            set_host_attribute("data-chart-group", obj["group"].get_ref<const std::string&>());
        }
        if (obj.contains("clear") && obj["clear"].is_boolean() && obj["clear"].get<bool>()) {
            const std::string seq = obj.contains("seq") ? obj["seq"].dump() : std::string("1");
            set_host_attribute("data-chart-clear", seq);
        }
        if (obj.contains("option") && obj["option"].is_object()) {
            Option wrapped = Option::object();
            wrapped["option"] = obj["option"];
            if (obj.contains("notMerge") && obj["notMerge"].is_boolean()) {
                wrapped["notMerge"] = obj["notMerge"];
            }
            if (obj.contains("seq")) wrapped["seq"] = obj["seq"];
            set_host_attribute("data-chart-option", wrapped.dump());
        }
        if (obj.contains("append") && obj["append"].is_object()) {
            Option ap = obj["append"];
            if (obj.contains("seq") && !ap.contains("seq")) ap["seq"] = obj["seq"];
            set_host_attribute("data-chart-append", ap.dump());
        }
        if (obj.contains("action") && (obj["action"].is_object() || obj["action"].is_array())) {
            Option act = obj["action"];
            if (act.is_object() && obj.contains("seq") && !act.contains("seq")) act["seq"] = obj["seq"];
            set_host_attribute("data-chart-action", act.dump());
        } else if (obj.contains("actions") && obj["actions"].is_array()) {
            set_host_attribute("data-chart-action", obj["actions"].dump());
        }
    }

    gUIkits::TextValueObserverId add_edit_observer(EditObserver) override { return 0; }
    bool remove_edit_observer(gUIkits::TextValueObserverId) override { return false; }

    const std::vector<LegendItemInfo>& legendItems() { return echarts_.legendItems(); }

    const char* type_name() const override { return "ChartPlotWidget"; }

    bool needs_frame_update(const Element&) const override {
        return echarts_.needsFrameUpdate();
    }

    void update(float deltaMs, Element& element) override {
        if (deltaMs <= 0.0f) return;
        if (echarts_.needsFrameUpdate()) {
            echarts_.update(deltaMs);
            element.mark_paint_dirty();
        }
    }

    bool handle_event(const gUIkits::Event& event, Element& element) override {
        const float lx = event.x - element.absolute_x();
        const float ly = event.y - element.absolute_y();

        if (event.type == gUIkits::EventType::MouseDown) {
            lastClickedDatum_.reset();
            if (echarts_.handlePointerDown(lx, ly)) {
                element.mark_paint_dirty();
                return true;
            }
            return false;
        }
        if (event.type == gUIkits::EventType::MouseUp) {
            const auto clickedDatum = hitTest(element, event.x, event.y);
            const bool consumed = echarts_.handlePointerUp(lx, ly);
            if (consumed) element.mark_paint_dirty();
            if (clickedDatum) {
                lastClickedDatum_ = CachedClick{event.x, event.y, *clickedDatum};
                return false;
            }
            lastClickedDatum_.reset();
            return consumed;
        }
        if (event.type == gUIkits::EventType::MouseMove) {
            lastClickedDatum_.reset();
            const bool dirty = echarts_.handlePointerMove(lx, ly);
            const auto& h = echarts_.hovered();
            if (h) {
                publishHoverAttributes(gUIkits::UiActivatedItem{h->id, h->seriesName, h->value});
            } else {
                publishHoverAttributes(std::nullopt);
            }
            if (dirty) element.mark_paint_dirty();
            return false;
        }
        if (event.type == gUIkits::EventType::MouseLeave) {
            publishHoverAttributes(std::nullopt);
            if (echarts_.handlePointerLeave()) element.mark_paint_dirty();
            return false;
        }
        if (event.type == gUIkits::EventType::MouseWheel) {
            if (echarts_.handleWheel(lx, ly, event.delta_y)) {
                element.mark_paint_dirty();
                return true;
            }
        }
        return false;
    }

    bool measure_intrinsic_size(const Element&, float, float, float& width, float& height) const override {
        width = viewWidth_;
        height = viewHeight_;
        return true;
    }

    void emit_render_commands(const Element& element, gUIkits::RenderCommandList& commands) override {
        refresh(element);
        commands.save();
        commands.clip_rect(0.0f, 0.0f, element.width(), element.height());
        echarts_.paint(commands);
        commands.restore();
    }

    std::optional<gUIkits::UiActivatedItem> activated_item(
        const Element& element, const gUIkits::Event& event) const override {
        if (lastClickedDatum_ &&
            std::abs(lastClickedDatum_->x - event.x) < 0.5f &&
            std::abs(lastClickedDatum_->y - event.y) < 0.5f) {
            auto item = lastClickedDatum_->item;
            lastClickedDatum_.reset();
            return item;
        }
        return hitTest(element, event.x, event.y);
    }

    void sync_host_semantics_for_layout(Element& element) override {
        refresh(element);
    }

private:
    struct CachedClick {
        float x = 0.0f;
        float y = 0.0f;
        gUIkits::UiActivatedItem item;
    };
    mutable std::optional<CachedClick> lastClickedDatum_;

    void publishHoverAttributes(const std::optional<gUIkits::UiActivatedItem>& hit) {
        if (hit) {
            set_host_attribute("data-chart-hover", hit->id);
            if (!hit->series.empty()) set_host_attribute("data-chart-hover-series", hit->series);
            else clear_host_attribute("data-chart-hover-series");
            set_host_attribute("data-chart-hover-value", util::formatNumber(hit->value, 4));
        } else {
            clear_host_attribute("data-chart-hover");
            clear_host_attribute("data-chart-hover-series");
            clear_host_attribute("data-chart-hover-value");
        }
    }

    std::optional<gUIkits::UiActivatedItem> hitTest(const Element& element, float absX, float absY) const {
        const float lx = absX - element.absolute_x();
        const float ly = absY - element.absolute_y();
        const auto hit = echarts_.hitTest(lx, ly);
        if (!hit) return std::nullopt;
        return gUIkits::UiActivatedItem{hit->id, hit->seriesName, hit->value};
    }

    void refresh(const Element& element) {
        if (element.width() <= 0.0f || element.height() <= 0.0f) return;

        // 1. Selection
        if (const auto* selId = element.attribute("data-chart-selection"); selId && !selId->empty()) {
            const auto* selSer = element.attribute("data-chart-selection-series");
            echarts_.setSelection(SelectionInfo{*selId, selSer ? *selSer : std::string{}});
        } else {
            echarts_.setSelection(std::nullopt);
        }

        // 2. Resize
        const float w = (std::max)(element.width(), kMinPlotExtent);
        const float h = (std::max)(element.height(), kMinPlotExtent);
        if (std::abs(w - width_) > 0.01f || std::abs(h - height_) > 0.01f) {
            width_ = w;
            height_ = h;
            echarts_.resize(width_, height_);
        }

        // 3. Theme & connect group
        if (const auto* themeAttr = element.attribute("data-chart-theme")) {
            const std::string nextTheme = themeAttr->empty() ? std::string("default") : *themeAttr;
            if (nextTheme != themeName_) {
                themeName_ = nextTheme;
                echarts_.setThemeName(themeName_);
                if (themeName_ != "default") {
                    echarts_.setThemeOverrides(ThemeOverrides{});
                } else {
                    ThemeOverrides ov;
                    ov.accent = accentColor_;
                    ov.axisColor = axisColor_;
                    ov.textColor = titleColor_;
                    ov.fontFamily = fontFamily_;
                    echarts_.setThemeOverrides(ov);
                }
            }
        }
        if (const auto* groupAttr = element.attribute("data-chart-group")) {
            if (*groupAttr != groupName_) {
                groupName_ = *groupAttr;
                echarts_.setGroup(groupName_);
                if (!groupName_.empty()) gChart::connect(groupName_);
            }
        }

        // 4. CSS variables -> ECharts theme sync (when using default theme)
        zr::Color nextAccent = accentColor_;
        zr::Color nextAxis = axisColor_;
        zr::Color nextTitle = titleColor_;
        std::string nextFont = fontFamily_;
        if (const auto* style = element.computed_style) {
            nextAccent = style->get_variable_color(gUIkits::graphics::Symbol("--chart-accent"),
                                                   zr::Color(0.314f, 0.439f, 0.867f, 1.0f));
            nextAxis = style->get_variable_color(gUIkits::graphics::Symbol("--chart-axis-color"),
                                                 zr::Color(0.329f, 0.333f, 0.353f, 1.0f));
            nextTitle = style->text_color;
            if (!style->font_family.empty()) nextFont = style->font_family;
        }
        if (nextAccent != accentColor_ || nextAxis != axisColor_ ||
            nextTitle != titleColor_ || nextFont != fontFamily_) {
            accentColor_ = nextAccent;
            axisColor_ = nextAxis;
            titleColor_ = nextTitle;
            fontFamily_ = nextFont;
            if (themeName_ == "default") {
                ThemeOverrides ov;
                ov.accent = accentColor_;
                ov.axisColor = axisColor_;
                ov.textColor = titleColor_;
                ov.fontFamily = fontFamily_;
                echarts_.setThemeOverrides(ov);
            }
        }

        // 5. clear()
        if (const auto* clearAttr = element.attribute("data-chart-clear");
            clearAttr && !clearAttr->empty() && *clearAttr != attemptedClear_) {
            attemptedClear_ = *clearAttr;
            echarts_.clear();
        }

        // 6. setOption(option, notMerge) — fail fast on malformed JSON
        const bool animEnabled = parseBoolAttr(element.attribute("data-chart-animate"), animateDefault_);
        const float durationMs = element.attribute("data-chart-duration")
            ? parseDurationAttr(element.attribute("data-chart-duration"), durationDefaultMs_)
            : durationDefaultMs_;
        const std::string easing = element.attribute("data-chart-easing")
            ? *element.attribute("data-chart-easing")
            : std::string("cubicOut");

        if (const auto* optAttr = element.attribute("data-chart-option");
            optAttr && !optAttr->empty() && *optAttr != attemptedOption_) {
            attemptedOption_ = *optAttr;
            const Option parsed = Option::parse(*optAttr);
            if (!parsed.is_object()) {
                throw std::invalid_argument("data-chart-option must be a JSON object");
            }
            const Option* optObj = &parsed;
            std::optional<bool> explicitNotMerge;
            if (parsed.contains("option") && parsed["option"].is_object()) {
                optObj = &parsed["option"];
                if (parsed.contains("notMerge") && parsed["notMerge"].is_boolean()) {
                    explicitNotMerge = parsed["notMerge"].get<bool>();
                }
            }
            const bool notMerge = explicitNotMerge.has_value()
                ? *explicitNotMerge
                : (element.attribute("data-chart-not-merge")
                       ? parseBoolAttr(element.attribute("data-chart-not-merge"), false)
                       : optObj->contains("series"));
            RenderOptions ro = echarts_.renderOptions();
            ro.animate = animEnabled && durationMs > 0.0f;
            ro.animationDurationMs = durationMs;
            ro.animationEasing = easing;
            echarts_.setRenderOptions(ro);
            echarts_.setOption(*optObj, notMerge);
        }

        // 7. appendData({seriesIndex, data}) — fail fast on malformed JSON
        if (const auto* appendAttr = element.attribute("data-chart-append");
            appendAttr && !appendAttr->empty() && *appendAttr != attemptedAppend_) {
            attemptedAppend_ = *appendAttr;
            const Option parsed = Option::parse(*appendAttr);
            if (!parsed.is_object() || !parsed.contains("data") || !parsed["data"].is_array()) {
                throw std::invalid_argument("data-chart-append requires an object with array 'data'");
            }
            echarts_.appendData(parsed.value("seriesIndex", 0), parsed["data"]);
        }

        // 8. dispatchAction(action | actions[]) — fail fast on malformed JSON
        if (const auto* actionAttr = element.attribute("data-chart-action");
            actionAttr && !actionAttr->empty() && *actionAttr != attemptedAction_) {
            attemptedAction_ = *actionAttr;
            const Option parsed = Option::parse(*actionAttr);
            if (parsed.is_object()) {
                echarts_.dispatchAction(parsed);
            } else if (parsed.is_array()) {
                for (const auto& act : parsed) {
                    if (!act.is_object()) {
                        throw std::invalid_argument("data-chart-action array entries must be objects");
                    }
                    echarts_.dispatchAction(act);
                }
            } else {
                throw std::invalid_argument("data-chart-action must be a JSON object or array");
            }
        }
    }

    float viewWidth_ = 480.0f, viewHeight_ = 280.0f;
    float width_ = 480.0f, height_ = 280.0f;
    bool standalone_ = true;
    bool animateDefault_ = false;
    float durationDefaultMs_ = kDefaultDurationMs;
    std::string boundValue_;
    std::string attemptedOption_;
    std::string attemptedAction_;
    std::string attemptedAppend_;
    std::string attemptedClear_;
    std::string themeName_ = "default";
    std::string groupName_;

    zr::Color accentColor_{0.314f, 0.439f, 0.867f, 1.0f};
    zr::Color axisColor_{0.329f, 0.333f, 0.353f, 1.0f};
    zr::Color titleColor_{0.235f, 0.235f, 0.255f, 1.0f};
    std::string fontFamily_ = "sans-serif";

    mutable ECharts echarts_;
};

const std::string& propStr(const gUIkits::UiNodeDefinition& node, const char* name) {
    static const std::string kEmpty;
    auto it = node.properties.find(name);
    if (it == node.properties.end()) return kEmpty;
    const auto* val = std::get_if<std::string>(&it->second);
    return val ? *val : kEmpty;
}

bool propBool(const gUIkits::UiNodeDefinition& node, const char* name, bool fallback) {
    auto it = node.properties.find(name);
    if (it == node.properties.end()) return fallback;
    if (const auto* b = std::get_if<bool>(&it->second)) return *b;
    if (const auto* s = std::get_if<std::string>(&it->second)) return parseBoolAttr(s, fallback);
    return fallback;
}

float propNum(const gUIkits::UiNodeDefinition& node, const char* name, float fallback) {
    auto it = node.properties.find(name);
    if (it == node.properties.end()) return fallback;
    if (const auto* f = std::get_if<float>(&it->second)) return *f;
    if (const auto* s = std::get_if<std::string>(&it->second)) return parseDurationAttr(s, fallback);
    return fallback;
}

gUIkits::WidgetRegistryError register_chart_widget_impl(gUIkits::WidgetRegistry& registry,
                                                        ChartSpecResolver resolve) {
    gUIkits::UiNodeDescriptor schema;
    schema.kind = gUIkits::UiNodeKind::Widget;
    schema.content = gUIkits::UiContentModel::Empty;
    schema.properties = {
        {"spec", gUIkits::UiPropertyKind::String, false},
        {"option", gUIkits::UiPropertyKind::String, false},
        {"theme", gUIkits::UiPropertyKind::String, false},
        {"group", gUIkits::UiPropertyKind::String, false},
        {"animate", gUIkits::UiPropertyKind::Boolean, false},
        {"duration", gUIkits::UiPropertyKind::Number, false}
    };
    return registry.register_widget("chart",
        [resolve = std::move(resolve)](const gUIkits::UiNodeDefinition& node) {
            Option initOption = Option::object();
            const auto& name = propStr(node, "spec");
            const auto& inlineOpt = propStr(node, "option");
            if (!name.empty()) {
                const auto spec = resolve ? resolve(name) : nullptr;
                if (!spec || !spec->is_object()) {
                    throw std::invalid_argument("Unknown chart specification: " + name);
                }
                initOption = *spec;
            } else if (!inlineOpt.empty()) {
                initOption = Option::parse(inlineOpt);
                if (!initOption.is_object()) {
                    throw std::invalid_argument("Inline chart option must be a JSON object");
                }
            }
            const bool animate = propBool(node, "animate", false);
            const float duration = propNum(node, "duration", kDefaultDurationMs);
            const auto& themeProp = propStr(node, "theme");
            const auto& groupProp = propStr(node, "group");
            return std::make_unique<EChartsPlotWidget>(
                std::move(initOption), 480.0f, 280.0f, true, animate, duration,
                themeProp.empty() ? std::string("default") : themeProp, groupProp);
        }, std::move(schema));
}

} // namespace

gUIkits::WidgetRegistryError register_chart_widget(gUIkits::WidgetRegistry& registry,
                                                  ChartSpecResolver resolve) {
    if (!resolve) {
        return {gUIkits::WidgetRegistryErrorCode::InvalidFactory,
                "Chart requires a host specification resolver"};
    }
    return register_chart_widget_impl(registry, std::move(resolve));
}

gUIkits::WidgetRegistryError register_chart_widget(gUIkits::WidgetRegistry& registry) {
    return register_chart_widget_impl(registry, ChartSpecResolver{});
}

std::unique_ptr<gUIkits::Widget> create_guikits_chart_plot(
    const gChart::Option& option, float width, float height) {
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.0f || height <= 0.0f) {
        throw std::invalid_argument("gChart view dimensions must be finite and positive");
    }
    if (!option.is_object()) {
        throw std::invalid_argument("gChart option must be a JSON object");
    }
    return std::make_unique<EChartsPlotWidget>(option, width, height, true);
}

GuiKitsChartResult create_guikits_chart(
    gUIkits::Box& box, const gChart::Option& option, const ChartViewOptions& options) {
    if (!std::isfinite(options.width) || !std::isfinite(options.height) ||
        options.width <= 0.0f || options.height <= 0.0f) {
        return {nullptr, nullptr, "gChart view dimensions must be finite and positive"};
    }
    if (options.accessible_label.empty()) {
        return {nullptr, nullptr, "gChart accessible label must not be empty"};
    }
    if (!option.is_object()) {
        return {nullptr, nullptr, "gChart option must be a JSON object"};
    }

    auto plot = std::make_unique<EChartsPlotWidget>(option, options.width, options.height, false);
    std::vector<charts::ui::ChartLegendEntry> legends;
    for (const auto& li : plot->legendItems()) {
        std::string val = util::colorToHex(li.color);
        if (legends.empty()) val = "var(--chart-accent, " + val + ")";
        legends.push_back({li.name, li.name, std::move(val)});
    }

    std::string titleText;
    if (option.contains("title")) {
        if (option["title"].is_object()) titleText = option["title"].value("text", std::string{});
        else if (option["title"].is_array() && !option["title"].empty() && option["title"][0].is_object()) {
            titleText = option["title"][0].value("text", std::string{});
        }
    }

    charts::ui::ChartFrameOptions frameOptions;
    frameOptions.title = std::move(titleText);
    frameOptions.chart_id = options.chart_id;
    frameOptions.accessible_label = options.accessible_label;
    const auto assembled = charts::ui::create_chart_frame_with_plot(
        box, frameOptions, legends, std::move(plot),
        options.width, options.height, "gChart");
    return {assembled.frame.root, assembled.plot, {}};
}

} // namespace gChart::api
