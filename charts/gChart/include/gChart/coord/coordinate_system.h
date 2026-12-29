#pragma once

#include "gChart/model/global.h"
#include "gChart/scale/scale.h"
#include "gChart/util/geo_json.h"
#include "gChart/zrender/types.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gChart {

// Mirrors echarts/src/coord/Axis.ts
class Axis {
public:
    Axis() = default;
    Axis(std::string dim, std::shared_ptr<Scale> scale, std::pair<float, float> extent)
        : dim_(std::move(dim)), scale_(std::move(scale)), extent_(extent) {}

    const std::string& dim() const { return dim_; }
    Scale* scale() { return scale_.get(); }
    const Scale* scale() const { return scale_.get(); }
    AxisType type() const { return scale_ ? scale_->type() : AxisType::Value; }

    bool onBand = false; // category axis boundaryGap = true
    bool inverse = false;
    int axisIndex = 0;
    int gridIndex = 0;
    std::string position; // "bottom", "top", "left", "right"
    std::shared_ptr<ComponentModel> model;

    void setExtent(float r0, float r1) { extent_ = {r0, r1}; }
    std::pair<float, float> extent() const { return extent_; }

    float dataToCoord(double val) const;
    double coordToData(float coord) const;
    float getBandWidth() const;

    struct TickCoord {
        double value = 0.0;
        float coord = 0.0f;
        std::string label;
    };
    std::vector<TickCoord> getTicksCoords() const;

private:
    std::string dim_;
    std::shared_ptr<Scale> scale_;
    std::pair<float, float> extent_{0.0f, 100.0f};
};

// Mirrors echarts/src/coord/cartesian/Cartesian2D.ts & Grid.ts
struct CartesianGrid {
    int index = 0;
    zr::BoundingRect rect;
    std::shared_ptr<ComponentModel> model;
};

struct Cartesian2D {
    int gridIndex = 0;
    int xAxisIndex = 0;
    int yAxisIndex = 0;
    zr::BoundingRect rect;
    std::shared_ptr<Axis> xAxis;
    std::shared_ptr<Axis> yAxis;

    zr::Vec2 dataToPoint(double xVal, double yVal) const {
        return {xAxis ? xAxis->dataToCoord(xVal) : rect.x,
                yAxis ? yAxis->dataToCoord(yVal) : rect.bottom()};
    }

    // Determine which axis is the category/base axis (for horizontal vs vertical bar charts)
    bool isHorizontalBase() const {
        if (yAxis && yAxis->type() == AxisType::Category &&
            (!xAxis || xAxis->type() != AxisType::Category)) {
            return false; // horizontal bars (category on Y, value on X)
        }
        return true; // vertical bars (category on X, value on Y)
    }

    const Axis* getBaseAxis() const { return isHorizontalBase() ? xAxis.get() : yAxis.get(); }
    const Axis* getOtherAxis() const { return isHorizontalBase() ? yAxis.get() : xAxis.get(); }
};

// Mirrors echarts/src/coord/polar/Polar.ts
struct PolarCoord {
    int index = 0;
    float cx = 0.0f;
    float cy = 0.0f;
    float r0 = 0.0f;
    float r = 100.0f;
    float startAngle = -1.57079632679f; // 90 deg top in screen coords
    bool clockwise = true;
    std::shared_ptr<Axis> radiusAxis;
    std::shared_ptr<Axis> angleAxis;
    std::shared_ptr<ComponentModel> model;

    zr::Vec2 dataToPoint(double radiusVal, double angleVal) const;
};

// Mirrors echarts/src/coord/radar/Radar.ts
struct RadarIndicator {
    std::string name;
    double min = 0.0;
    double max = 100.0;
    std::optional<zr::Color> color;
};

struct RadarCoord {
    int index = 0;
    float cx = 0.0f;
    float cy = 0.0f;
    float radius = 100.0f;
    float startAngle = -1.57079632679f;
    int splitNumber = 5;
    std::string shape = "polygon"; // "polygon" or "circle"
    std::vector<RadarIndicator> indicators;
    std::shared_ptr<ComponentModel> model;

    float indicatorAngle(std::size_t idx) const;
    zr::Vec2 dataToPoint(std::size_t idx, double val) const;
};

// Mirrors echarts/src/coord/geo/Geo.ts
struct ProjectedRegion {
    std::string name;
    std::vector<std::vector<zr::Vec2>> polygons;
    zr::Vec2 centroid{0.0f, 0.0f};
};

struct GeoCoord {
    int index = 0;
    std::string mapName;
    zr::BoundingRect rect;
    zr::Vec2 projMin{0.0f, 0.0f};
    zr::Vec2 projMax{1.0f, 1.0f};
    float aspectScale = 0.75f;
    bool useMercator = false;
    float scale = 1.0f;
    zr::Vec2 offset{0.0f, 0.0f};
    std::vector<ProjectedRegion> regions;
    std::shared_ptr<ComponentModel> model;

    zr::Vec2 dataToPoint(double lonDeg, double latDeg) const;
    // Named points use the same projected centroid as the map label.
    std::optional<zr::Vec2> regionToPoint(const std::string& name) const;
    std::optional<zr::Vec2> pointToData(zr::Vec2 point) const;
    void buildFromMapData(const util::GeoMapData& mapData, const zr::BoundingRect& targetRect);
};

// Mirrors echarts/src/coord/single/Single.ts
struct SingleAxisCoord {
    int index = 0;
    std::string orient = "horizontal"; // "horizontal" or "vertical"
    zr::BoundingRect rect;
    std::shared_ptr<Axis> axis;
    std::shared_ptr<ComponentModel> model;

    zr::Vec2 dataToPoint(double val) const;
};

// Mirrors echarts/src/coord/parallel/Parallel.ts & ParallelAxis.ts
struct ParallelAxisItem {
    int dim = 0;
    std::string name;
    float pos = 0.0f; // X pos if horizontal parallel, Y pos if vertical parallel
    std::shared_ptr<Axis> axis;
    std::shared_ptr<ComponentModel> model;
};

struct ParallelCoord {
    int index = 0;
    std::string layout = "horizontal"; // "horizontal" (axes vertical, left-to-right) or "vertical"
    zr::BoundingRect rect;
    std::vector<ParallelAxisItem> axes;
    std::shared_ptr<ComponentModel> model;

    zr::Vec2 dataToPoint(std::size_t axisIdx, double val) const;
};

// Mirrors echarts/src/coord/calendar/Calendar.ts
struct CalendarCoord {
    int index = 0;
    std::string orient = "horizontal"; // "horizontal" or "vertical"
    zr::BoundingRect rect;
    float cellWidth = 18.0f;
    float cellHeight = 18.0f;
    int startEpochDay = 0; // days since 1970-01-01
    int endEpochDay = 0;
    int startWeekday = 0;  // 0=Sun..6=Sat
    int weekCount = 1;
    int startYear = 2025;
    int endYear = 2025;
    std::shared_ptr<ComponentModel> model;

    static std::optional<int> parseDateToEpochDay(const std::string& dateStr);
    static void epochDayToYmd(int epochDay, int& y, int& m, int& d, int& weekday);
    std::optional<zr::BoundingRect> dateToCell(int epochDay) const;
    std::optional<zr::BoundingRect> dateToCell(const std::string& dateStr) const;
    std::optional<zr::Vec2> dataToPoint(const std::string& dateStr) const;
};

// Mirrors echarts/src/coord/matrix/Matrix.ts (ECharts 6.1.0)
struct MatrixHeaderCell {
    std::string value;
    int level = 0;
    int leafStart = 0;
    int leafSpan = 1;
    zr::BoundingRect rect;
};

struct MatrixCoord {
    int index = 0;
    zr::BoundingRect rect;
    zr::BoundingRect cornerRect;
    zr::BoundingRect bodyRect;
    int xLevels = 1;
    int yLevels = 1;
    int colCount = 0;
    int rowCount = 0;
    std::vector<MatrixHeaderCell> xHeaders;
    std::vector<MatrixHeaderCell> yHeaders;
    std::vector<std::string> xLeafNames;
    std::vector<std::string> yLeafNames;
    std::vector<float> colX; // size = colCount + 1
    std::vector<float> rowY; // size = rowCount + 1
    std::shared_ptr<ComponentModel> model;

    int resolveCol(const Option& xKey) const;
    int resolveRow(const Option& yKey) const;
    std::optional<zr::BoundingRect> getCellRect(const Option& xKey, const Option& yKey) const;
    std::optional<zr::Vec2> dataToPoint(const Option& xKey, const Option& yKey) const;
};

// Mirrors echarts/src/core/CoordinateSystem.ts
class CoordinateSystemManager {
public:
    void create(GlobalModel& ecModel, float viewWidth, float viewHeight);

    const std::vector<CartesianGrid>& grids() const { return grids_; }
    const std::vector<std::shared_ptr<Axis>>& xAxes() const { return xAxes_; }
    const std::vector<std::shared_ptr<Axis>>& yAxes() const { return yAxes_; }
    const std::vector<PolarCoord>& polars() const { return polars_; }
    const std::vector<RadarCoord>& radars() const { return radars_; }
    const std::vector<GeoCoord>& geos() const { return geos_; }
    const std::vector<SingleAxisCoord>& singleAxes() const { return singleAxes_; }
    const std::vector<ParallelCoord>& parallels() const { return parallels_; }
    const std::vector<CalendarCoord>& calendars() const { return calendars_; }
    const std::vector<MatrixCoord>& matrices() const { return matrices_; }

    std::optional<Cartesian2D> getCartesian(int xAxisIndex, int yAxisIndex) const;
    const PolarCoord* getPolar(int idx) const;
    const RadarCoord* getRadar(int idx) const;
    const GeoCoord* getGeo(int idx) const;
    const SingleAxisCoord* getSingleAxis(int idx) const;
    const ParallelCoord* getParallel(int idx) const;
    const CalendarCoord* getCalendar(int idx) const;
    const MatrixCoord* getMatrix(int idx) const;

private:
    void createCartesian(GlobalModel& ecModel, float w, float h);
    void createPolar(GlobalModel& ecModel, float w, float h);
    void createRadar(GlobalModel& ecModel, float w, float h);
    void createGeo(GlobalModel& ecModel, float w, float h);
    void createSingleAxis(GlobalModel& ecModel, float w, float h);
    void createParallel(GlobalModel& ecModel, float w, float h);
    void createCalendar(GlobalModel& ecModel, float w, float h);
    void createMatrix(GlobalModel& ecModel, float w, float h);

    std::vector<CartesianGrid> grids_;
    std::vector<std::shared_ptr<Axis>> xAxes_;
    std::vector<std::shared_ptr<Axis>> yAxes_;
    std::vector<PolarCoord> polars_;
    std::vector<RadarCoord> radars_;
    std::vector<GeoCoord> geos_;
    std::vector<SingleAxisCoord> singleAxes_;
    std::vector<ParallelCoord> parallels_;
    std::vector<CalendarCoord> calendars_;
    std::vector<MatrixCoord> matrices_;
};

} // namespace gChart
