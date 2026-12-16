#pragma once

#include "gChart/data/series_data.h"
#include "gChart/model/component.h"

#include <string>

namespace gChart {

// Mirrors echarts/src/model/Series.ts
class SeriesModel : public ComponentModel {
public:
    SeriesModel() = default;
    SeriesModel(int seriesIndex, const Option& opt, const Model* parent = nullptr)
        : ComponentModel("series", opt.value("type", std::string("line")), seriesIndex, opt, parent),
          seriesIndex_(seriesIndex) {
        if (name_.empty()) {
            name_ = "series" + std::to_string(seriesIndex);
        }
        coordinateSystem_ = getString("coordinateSystem", defaultCoordinateSystem(subType_), true);
        stack_ = getString("stack", "", true);
        colorBy_ = getString("colorBy", defaultColorBy(subType_), true);
        xAxisIndex_ = getInt("xAxisIndex", 0, true);
        yAxisIndex_ = getInt("yAxisIndex", 0, true);
        polarIndex_ = getInt("polarIndex", 0, true);
        radarIndex_ = getInt("radarIndex", 0, true);
        geoIndex_ = getInt("geoIndex", 0, true);
        singleAxisIndex_ = getInt("singleAxisIndex", 0, true);
        parallelIndex_ = getInt("parallelIndex", 0, true);
        calendarIndex_ = getInt("calendarIndex", 0, true);
        matrixIndex_ = getInt("matrixIndex", 0, true);
        datasetIndex_ = getInt("datasetIndex", 0, true);
        z_ = getInt("z", 2, true);
    }

    static std::string defaultCoordinateSystem(const std::string& type) {
        if (type == "bar" || type == "line" || type == "scatter" || type == "effectScatter" ||
            type == "boxplot" || type == "candlestick" || type == "k" || type == "ohlc" ||
            type == "heatmap" || type == "custom" || type == "pictorialBar") {
            return "cartesian2d";
        }
        if (type == "bar3D" || type == "scatter3D" || type == "line3D" || type == "surface" ||
            type == "voxel3D" || type == "heatmap3D") {
            return "cartesian3D";
        }
        if (type == "map3D" || type == "lines3D" || type == "polygons3D") return "geo3D";
        if (type == "radar") return "radar";
        if (type == "map" || type == "lines") return "geo";
        if (type == "parallel") return "parallel";
        if (type == "themeRiver") return "singleAxis";
        return "none";
    }

    static std::string defaultColorBy(const std::string& type) {
        if (type == "pie" || type == "pie3D" || type == "funnel" || type == "treemap" ||
            type == "sunburst" || type == "sankey" || type == "graph" ||
            type == "chord" || type == "tree" || type == "themeRiver") {
            return "data";
        }
        return "series";
    }

    int seriesIndex() const { return seriesIndex_; }
    const std::string& coordinateSystem() const { return coordinateSystem_; }
    const std::string& stack() const { return stack_; }
    const std::string& colorBy() const { return colorBy_; }
    int xAxisIndex() const { return xAxisIndex_; }
    int yAxisIndex() const { return yAxisIndex_; }
    int polarIndex() const { return polarIndex_; }
    int radarIndex() const { return radarIndex_; }
    int geoIndex() const { return geoIndex_; }
    int singleAxisIndex() const { return singleAxisIndex_; }
    int parallelIndex() const { return parallelIndex_; }
    int calendarIndex() const { return calendarIndex_; }
    int matrixIndex() const { return matrixIndex_; }
    int datasetIndex() const { return datasetIndex_; }

    SeriesData& data() { return data_; }
    const SeriesData& data() const { return data_; }

    bool visible = true;

private:
    int seriesIndex_ = 0;
    std::string coordinateSystem_;
    std::string stack_;
    std::string colorBy_;
    int xAxisIndex_ = 0;
    int yAxisIndex_ = 0;
    int polarIndex_ = 0;
    int radarIndex_ = 0;
    int geoIndex_ = 0;
    int singleAxisIndex_ = 0;
    int parallelIndex_ = 0;
    int calendarIndex_ = 0;
    int matrixIndex_ = 0;
    int datasetIndex_ = 0;
    SeriesData data_;
};

} // namespace gChart
