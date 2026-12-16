#include "gChart/processor/processors.h"

#include <cmath>
#include <map>
#include <string>
#include <utility>

namespace gChart::processor {

void runDataFilter(GlobalModel& ecModel) {
    for (auto& s : ecModel.series()) {
        const auto& st = s->subType();
        if (st == "pie" || st == "funnel") {
            s->visible = true;
            for (auto& it : s->data().items()) {
                it.filteredOut = !it.name.empty() && !ecModel.isLegendSelected(it.name);
            }
        } else {
            s->visible = ecModel.isLegendSelected(s->name());
            for (auto& it : s->data().items()) {
                it.filteredOut = !s->visible;
            }
        }
    }
}

void runDataStack(GlobalModel& ecModel) {
    // Key: (stackName, xAxisIndex, yAxisIndex) -> map<categoryKey, (negSum, posSum)>
    struct StackKey {
        std::string stack;
        int xIdx = 0;
        int yIdx = 0;
        bool operator<(const StackKey& o) const {
            if (stack != o.stack) return stack < o.stack;
            if (xIdx != o.xIdx) return xIdx < o.xIdx;
            return yIdx < o.yIdx;
        }
    };

    std::map<StackKey, std::map<std::string, std::pair<double, double>>> accum;

    for (auto& s : ecModel.series()) {
        if (!s->visible || s->stack().empty()) continue;
        if (s->coordinateSystem() != "cartesian2d") continue;
        const auto& st = s->subType();
        if (st != "bar" && st != "line") continue;

        StackKey key{s->stack(), s->xAxisIndex(), s->yAxisIndex()};
        auto& buckets = accum[key];

        for (std::size_t i = 0; i < s->data().count(); ++i) {
            auto& item = s->data().item(i);
            if (item.filteredOut || item.values.size() < 2) continue;
            const double val = item.values[1];
            if (!std::isfinite(val)) continue;
            const std::string catKey = !item.name.empty() ? item.name : std::to_string(i);
            auto& [negSum, posSum] = buckets[catKey];
            item.isStacked = true;
            if (val < 0.0) {
                item.stackBase = negSum;
                negSum += val;
                item.stackResult = negSum;
            } else {
                item.stackBase = posSum;
                posSum += val;
                item.stackResult = posSum;
            }
        }
    }
}

} // namespace gChart::processor
