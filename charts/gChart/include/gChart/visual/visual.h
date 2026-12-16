#pragma once

#include "gChart/model/global.h"
#include "gChart/zrender/types.h"

#include <optional>
#include <vector>

namespace gChart::visual {

// Mirrors echarts/src/visual/VisualMapping.ts (continuous & piecewise visualMap encoding)
class VisualMapping {
public:
    enum class Mode { Continuous, Piecewise };

    struct Piece {
        double min = -1e18;
        double max = 1e18;
        std::string label;
        zr::Color color{0.31f, 0.44f, 0.87f, 1.0f};
    };

    void initFromModel(const ComponentModel& vmModel, const GlobalModel& ecModel);

    Mode mode = Mode::Continuous;
    double minVal = 0.0;
    double maxVal = 100.0;
    int dimension = -1; // -1 = last dimension
    std::vector<zr::Color> colors;
    std::vector<Piece> pieces;
    std::optional<zr::Color> outOfRangeColor;
    std::optional<std::pair<float, float>> symbolSizeRange;

    zr::Color mapColor(double value) const;
    std::optional<float> mapSymbolSize(double value) const;
    int findPieceIndex(double value) const;
};

// Mirrors echarts/src/visual/style.ts + symbol.ts + visualSolution.ts
void runVisualPipeline(GlobalModel& ecModel);

} // namespace gChart::visual
