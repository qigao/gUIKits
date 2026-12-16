#pragma once

#include "gChart/model/component.h"
#include "gChart/model/model.h"
#include "gChart/model/series.h"
#include "gChart/theme/theme.h"
#include "gChart/util/types.h"
#include "gChart/zrender/types.h"

#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace gChart {

struct ThemeOverrides {
    std::optional<zr::Color> accent;
    std::optional<zr::Color> axisColor;
    std::optional<zr::Color> textColor;
    std::optional<std::string> fontFamily;
};

// Mirrors echarts/src/model/Global.ts
class GlobalModel : public Model {
public:
    GlobalModel() = default;

    void init(const Option& mergedOption, const Option& themeOpt,
              const ThemeOverrides& overrides = {});

    const Option& theme() const { return theme_; }
    bool isDarkMode() const { return darkMode_; }

    // Palette access (supports CSS accent override if supplied via theme)
    const std::vector<zr::Color>& palette() const { return palette_; }
    zr::Color getPaletteColor(std::size_t index) const;

    std::optional<zr::Color> backgroundColor() const { return backgroundColor_; }
    zr::Color textColor() const { return textColor_; }
    zr::Color axisLineColor() const { return axisLineColor_; }
    zr::Color axisLabelColor() const { return axisLabelColor_; }
    zr::Color splitLineColor() const { return splitLineColor_; }
    std::string fontFamily() const { return fontFamily_; }

    // Components by mainType ("title", "legend", "grid", "xAxis", "yAxis", "polar", "radiusAxis",
    // "angleAxis", "radar", "geo", "singleAxis", "tooltip", "visualMap", "dataZoom", "dataset", "graphic")
    const std::vector<std::shared_ptr<ComponentModel>>& getComponents(const std::string& mainType) const;
    std::shared_ptr<ComponentModel> getComponent(const std::string& mainType, int index = 0) const;

    const std::vector<std::shared_ptr<SeriesModel>>& series() const { return series_; }
    std::shared_ptr<SeriesModel> getSeriesByIndex(int idx) const;

    // Resolved dataset sources (after applying dataset.transform filter/sort)
    const Option* getDatasetSource(int datasetIndex) const;

    // Legend selection state (name -> visible)
    std::map<std::string, bool>& legendSelected() { return legendSelected_; }
    const std::map<std::string, bool>& legendSelected() const { return legendSelected_; }
    bool isLegendSelected(const std::string& name) const;
    void toggleLegend(const std::string& name);
    int legendScrollIndex() const { return legendScrollIndex_; }
    void setLegendScrollIndex(int idx) { legendScrollIndex_ = (std::max)(0, idx); }

    // DataZoom window state (0..100 percent per dataZoom index)
    struct ZoomWindow {
        double start = 0.0;
        double end = 100.0;
    };
    std::vector<ZoomWindow>& zoomWindows() { return zoomWindows_; }
    const std::vector<ZoomWindow>& zoomWindows() const { return zoomWindows_; }

    // Brush areas state (mirrors ECharts brush action areas)
    struct BrushArea {
        std::string brushType = "rect"; // "rect", "polygon", "lineX", "lineY"
        zr::BoundingRect rect;          // screen-space or coord-resolved rect
        std::vector<zr::Vec2> polygon;
        bool coordSpace = false;
        double rangeX0 = 0.0, rangeX1 = 0.0;
        double rangeY0 = 0.0, rangeY1 = 0.0;
    };
    std::vector<BrushArea>& brushAreas() { return brushAreas_; }
    const std::vector<BrushArea>& brushAreas() const { return brushAreas_; }

    // Toolbox interactive state
    std::string magicTypeOverride() const { return magicTypeOverride_; }
    void setMagicTypeOverride(std::string t) { magicTypeOverride_ = std::move(t); }
    bool dataViewVisible() const { return dataViewVisible_; }
    void setDataViewVisible(bool v) { dataViewVisible_ = v; }

    // Interactive roam (zoom & pan) state for geo / graph views
    struct RoamState {
        float zoom = 1.0f;
        float panX = 0.0f;
        float panY = 0.0f;
    };
    RoamState& roamState() { return roamState_; }
    const RoamState& roamState() const { return roamState_; }
    bool isRoamEnabled() const;

    // Treemap drill-down root per seriesIndex
    std::string treemapRootId(int seriesIdx) const;
    void setTreemapRootId(int seriesIdx, const std::string& nodeId);
    void clearTreemapRoots() { treemapRootIds_.clear(); }

    // Sunburst drill-down root per seriesIndex
    std::string sunburstRootId(int seriesIdx) const;
    void setSunburstRootId(int seriesIdx, const std::string& nodeId);
    void clearSunburstRoots() { sunburstRootIds_.clear(); }

    // Tree node interactive collapse/expand overrides ("seriesIdx:nodeId" -> collapsed)
    std::optional<bool> treeNodeCollapsed(int seriesIdx, const std::string& nodeId) const;
    void setTreeNodeCollapsed(int seriesIdx, const std::string& nodeId, bool collapsed);
    void clearTreeCollapsed() { treeNodeCollapsed_.clear(); }

    // VisualMap interactive range & piecewise selection state
    struct VisualMapState {
        double rangeMin = 0.0;
        double rangeMax = 100.0;
        bool hasRange = false;
        std::unordered_map<int, bool> pieceSelected;
    };
    std::vector<VisualMapState>& visualMapStates() { return visualMapStates_; }
    const std::vector<VisualMapState>& visualMapStates() const { return visualMapStates_; }
    bool isVisualMapPieceSelected(int vmIdx, int pieceIdx) const;
    void toggleVisualMapPiece(int vmIdx, int pieceIdx);
    void clearVisualMapStates();

    // Pie slice interactive selection state ("seriesIdx:itemId" -> selected)
    bool isPieSliceSelected(int seriesIdx, const std::string& itemId) const;
    void setPieSliceSelected(int seriesIdx, const std::string& itemId, bool selected, bool singleMode = false);
    void clearPieSelected() { pieSelected_.clear(); }

    // Interactive 3D camera state for ECharts-GL scenes (grid3D / geo3D / globe)
    struct View3DState {
        float alpha = 26.0f;           // pitch elevation (deg)
        float beta = 34.0f;            // yaw azimuth (deg)
        float distance = 3.85f;        // perspective distance
        float minAlpha = -75.0f;       // viewControl.minAlpha
        float maxAlpha = 85.0f;        // viewControl.maxAlpha
        float minDistance = 1.8f;      // viewControl.minDistance
        float maxDistance = 8.5f;      // viewControl.maxDistance
        float panX = 0.0f;             // screen-space camera center offset X (px)
        float panY = 0.0f;             // screen-space camera center offset Y (px)
        bool orthographic = false;     // viewControl.projection == "orthographic"
        float orthographicSize = 100.0f;
        bool autoRotate = false;       // viewControl.autoRotate
        float autoRotateSpeed = 10.0f; // deg / sec
        float autoRotateDir = 1.0f;    // +1 cw, -1 ccw
        float effectPhase = 0.0f;      // [0..1) animated pulse phase for lines3D/flowGL
        bool initialized = false;
    };
    View3DState& view3DState() { return view3DState_; }
    const View3DState& view3DState() const { return view3DState_; }
    bool has3DScene() const;
    bool hasAnimated3DEffect() const;
    void resetView3D() { view3DState_ = View3DState{}; }

    // Accessibility (aria) & decal pattern settings
    bool ariaEnabled() const { return ariaEnabled_; }
    bool decalEnabled() const { return decalEnabled_; }
    std::string generateAriaLabel() const;

    // Animation settings from global option
    bool animationEnabled() const { return animation_; }
    float animationDuration() const { return animationDuration_; }
    float animationDurationUpdate() const { return animationDurationUpdate_; }
    const std::string& animationEasing() const { return animationEasing_; }

private:
    void initDatasets();
    void collectComponents(const std::string& mainType, const Option& opt);

    Option theme_;
    bool darkMode_ = false;
    std::vector<zr::Color> palette_;
    std::optional<zr::Color> backgroundColor_;
    zr::Color textColor_{0.24f, 0.24f, 0.25f, 1.0f};
    zr::Color axisLineColor_{0.33f, 0.33f, 0.35f, 1.0f};
    zr::Color axisLabelColor_{0.33f, 0.33f, 0.35f, 1.0f};
    zr::Color splitLineColor_{0.86f, 0.87f, 0.89f, 1.0f};
    std::string fontFamily_ = "sans-serif";

    bool animation_ = true;
    float animationDuration_ = 600.0f;
    float animationDurationUpdate_ = 350.0f;
    std::string animationEasing_ = "cubicOut";

    bool ariaEnabled_ = false;
    bool decalEnabled_ = false;
    std::string magicTypeOverride_;
    bool dataViewVisible_ = false;

    std::unordered_map<std::string, std::vector<std::shared_ptr<ComponentModel>>> components_;
    std::vector<std::shared_ptr<SeriesModel>> series_;
    std::vector<Option> resolvedDatasets_;
    std::map<std::string, bool> legendSelected_;
    int legendScrollIndex_ = 0;
    std::vector<ZoomWindow> zoomWindows_;
    std::vector<BrushArea> brushAreas_;
    RoamState roamState_;
    std::unordered_map<int, std::string> treemapRootIds_;
    std::unordered_map<int, std::string> sunburstRootIds_;
    std::unordered_map<std::string, bool> treeNodeCollapsed_;
    std::vector<VisualMapState> visualMapStates_;
    std::unordered_map<std::string, bool> pieSelected_;
    View3DState view3DState_;
};

} // namespace gChart
