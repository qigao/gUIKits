#pragma once

#include "gChart/coord/coordinate_system.h"
#include "gChart/model/global.h"
#include "gChart/model/option_manager.h"
#include "gChart/theme/theme.h"
#include "gChart/util/geo_json.h"
#include "gChart/util/types.h"
#include "gChart/view/view.h"
#include "gChart/zrender/storage.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace gcanvas {
class Context;
class Image;
}
namespace gUIkits {
class RenderCommandList;
}

namespace gChart {

struct EventParams {
    std::string type;
    int seriesIndex = -1;
    int dataIndex = -1;
    std::string id;
    std::string name;
    std::string seriesName;
    double value = 0.0;
};

struct RenderOptions {
    bool showTitle = true;
    bool showLegend = true;
    bool animate = false;
    float animationDurationMs = 600.0f;
    std::string animationEasing = "cubicOut";
};

// Mirrors echarts/src/core/echarts.ts — main ECharts instance
class ECharts {
public:
    ECharts(float width = 800.0f, float height = 600.0f, const std::string& themeName = "default");
    ~ECharts();

    // Multi-chart connection group (mirrors echarts.connect / echartsInstance.group)
    void setGroup(const std::string& groupName);
    const std::string& connectGroup() const { return group_; }

    // Coordinate conversion (mirrors echartsInstance.convertToPixel / convertFromPixel)
    std::optional<zr::Vec2> convertToPixel(const Option& finder, const Option& value);
    std::optional<Option> convertFromPixel(const Option& finder, zr::Vec2 point);

    // Core ECharts API
    void setOption(const Option& option, bool notMerge = false);
    bool setOptionJson(std::string_view jsonText, std::string& error, bool notMerge = false);
    void appendData(int seriesIndex, const Option& data);
    void appendData(int seriesIndex, const Option& data, float transitionMs);
    void appendData(const Option& params);

    // Zero-JSON typed columnar data fast paths (for large / high-frequency numeric series)
    void setTypedSeriesData(int seriesIndex, TypedSeriesData data);
    void appendTypedData(int seriesIndex, const TypedSeriesData& data);
    void clearTypedSeriesData();

    // Custom C++ formatter callbacks (take precedence over JSON template strings)
    void setTooltipFormatter(TooltipFormatterFn fn);
    void setAxisLabelFormatter(AxisLabelFormatterFn fn);

    void clear();
    const Option& getOption() const { return optionManager_.getOption(); }

    void resize(float width, float height);
    float width() const { return width_; }
    float height() const { return height_; }

    void setTheme(const Option& themeOption);
    void setThemeName(const std::string& themeName);
    void setThemeOverrides(const ThemeOverrides& overrides);
    void setRenderOptions(const RenderOptions& opts);
    const RenderOptions& renderOptions() const { return renderOpts_; }

    // Selection & hover control
    void setSelection(std::optional<SelectionInfo> sel);
    const std::optional<SelectionInfo>& selection() const { return selected_; }
    const std::optional<HoverInfo>& hovered() const { return hovered_; }

    // Action dispatch (mirrors echartsInstance.dispatchAction)
    void dispatchAction(const Option& action);

    // Event listeners (click, mouseover, mouseout, legendselectchanged, datazoom)
    using EventHandler = std::function<void(const EventParams&)>;
    void on(const std::string& eventName, EventHandler handler);
    void off(const std::string& eventName);

    // Interactive pointer & wheel handling (local coordinates in [0..width, 0..height])
    bool handlePointerMove(float x, float y);
    bool handlePointerDown(float x, float y);
    bool handlePointerUp(float x, float y);
    bool handlePointerLeave();
    bool handleWheel(float x, float y, float deltaY);
    bool isRoamDragging() const { return draggingRoam_ && roamMoved_; }

    // Animation & timeline advancement
    bool needsFrameUpdate() const { return animActive_ || timelinePlaying_ || ecModel_.hasAnimated3DEffect(); }
    float animationProgress() const noexcept { return animProgress_; }
    // Supply an already eased presentation sample. The host schedules these frames.
    void setMotionProgress(float progress);
    void update(float deltaMs);
    void finishAnimation();
    int timelineIndex() const { return optionManager_.timelineIndex(); }
    std::string ariaLabel();

    // Hit testing
    std::optional<HoverInfo> hitTest(float x, float y);

    // Backend outputs (via ZRender)
    void paint(::gcanvas::Context& context);
    void paint(gUIkits::RenderCommandList& commands);
    std::string toSvg();

    // Model & metadata inspection
    const GlobalModel& globalModel() const { return ecModel_; }
    const CoordinateSystemManager& coordManager() const { return coordMgr_; }
    const zr::Storage& preparedStorage() {
        ensurePrepared();
        return storage_;
    }
    const zr::Storage& zrenderStorage() const { return storage_; }
    const std::vector<LegendItemInfo>& legendItems();

private:
    void ensurePrepared();
    void rebuildScene();
    void snapshotTransitionGeometry();
    void applyTransitionMorph();
    void emitEvent(const std::string& eventName, const EventParams& params);

    struct ElementSnapshot {
        zr::ElementType type = zr::ElementType::Rect;
        float a = 0.0f, b = 0.0f, c = 0.0f, d = 0.0f, e = 0.0f, f = 0.0f;
    };

    float width_ = 800.0f;
    float height_ = 600.0f;
    Option themeOption_;
    ThemeOverrides themeOverrides_;
    OptionManager optionManager_;
    GlobalModel ecModel_;
    CoordinateSystemManager coordMgr_;
    zr::Storage storage_;
    RenderOptions renderOpts_;

    bool modelDirty_ = true;
    bool sceneDirty_ = true;

    // Animation & universalTransition state
    bool animActive_ = false;
    float animElapsedMs_ = 0.0f;
    float animDurationMs_ = 600.0f;
    float animProgress_ = 1.0f;
    bool captureTransition_ = false;
    using SeriesGeometry = std::unordered_map<std::string, ElementSnapshot>;
    std::unordered_map<int, SeriesGeometry> prevTransitionGeom_;

    // Interactive state
    std::optional<HoverInfo> hovered_;
    std::optional<SelectionInfo> selected_;
    std::vector<LegendItemInfo> legendItems_;

    // DataZoom drag state
    int draggingZoomIdx_ = -1;
    int draggingZoomKind_ = 0; // 1=start, 2=end, 3=window
    bool draggingZoomVertical_ = false;
    float dragStartX_ = 0.0f;
    float dragStartY_ = 0.0f;
    double dragInitStart_ = 0.0;
    double dragInitEnd_ = 100.0;

    // VisualMap continuous range drag state
    int draggingVmIdx_ = -1;
    int draggingVmKind_ = 0; // 1=min, 2=max
    bool draggingVmVertical_ = true;
    float vmDragStartX_ = 0.0f;
    float vmDragStartY_ = 0.0f;
    double vmInitMin_ = 0.0;
    double vmInitMax_ = 100.0;

    // Interactive Brush drag state
    bool draggingBrush_ = false;
    float brushStartX_ = 0.0f;
    float brushStartY_ = 0.0f;

    // Interactive Roam (geo/graph) & 3D Orbit drag state
    bool draggingRoam_ = false;
    bool roamMoved_ = false;
    float roamDragStartX_ = 0.0f;
    float roamDragStartY_ = 0.0f;
    float roamInitPanX_ = 0.0f;
    float roamInitPanY_ = 0.0f;
    bool draggingOrbit3D_ = false;
    bool orbit3DMoved_ = false;
    float orbitStartX_ = 0.0f;
    float orbitStartY_ = 0.0f;
    float orbitInitAlpha_ = 26.0f;
    float orbitInitBeta_ = 34.0f;

    // Timeline playback state
    bool timelinePlaying_ = false;
    float timelineElapsedMs_ = 0.0f;
    float timelineIntervalMs_ = 2000.0f;

    // Connected chart group
    std::string group_;
    bool propagatingAction_ = false;

    std::unordered_map<std::string, std::vector<EventHandler>> listeners_;
    std::unordered_map<int, TypedSeriesData> typedSeriesData_;
    FormatterCallbacks formatters_;
    const ::gcanvas::Context* gcanvasRasterContext_ = nullptr;
    std::vector<::gcanvas::Image*> gcanvasRasterSlots_;
};

// Multi-chart linking & theme registration (mirrors echarts.connect / disconnect / registerTheme)
void connect(std::string_view groupName);
void connect(const std::vector<ECharts*>& instances);
void disconnect(std::string_view groupName);
void registerTheme(const std::string& name, const Option& themeOption);

// Parse JSON string into ECharts Option with error reporting
bool parse_option(std::string_view jsonText, Option& out, std::string& error);

// Factory helper mirroring echarts.init(...)
std::unique_ptr<ECharts> init(float width = 800.0f, float height = 600.0f,
                              const std::string& themeName = "default");

} // namespace gChart
