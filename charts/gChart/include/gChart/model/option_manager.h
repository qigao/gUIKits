#pragma once

#include "gChart/util/types.h"

namespace gChart {

// Mirrors echarts/src/model/OptionManager.ts (baseOption + timeline options[] + responsive media[])
class OptionManager {
public:
    OptionManager() = default;

    void setOption(const Option& rawOption, bool notMerge = false);
    void appendSeriesData(int seriesIndex, const Option& data);
    const Option& getOption() const { return mergedOption_; }
    const Option& getResolvedOption() const { return resolvedOption_; }
    Option getResolvedOptionForViewport(float width, float height) const;

    // Timeline support (baseOption + options[currentIndex])
    bool hasTimeline() const { return !timelineOptions_.empty(); }
    int timelineCount() const { return static_cast<int>(timelineOptions_.size()); }
    int timelineIndex() const { return timelineIndex_; }
    void setTimelineIndex(int idx);

    // Responsive media queries (mirrors echarts media: [{query:{...}, option:{...}}])
    bool hasMedia() const { return !mediaList_.empty(); }

    void clear() {
        mergedOption_ = Option::object();
        resolvedOption_ = Option::object();
        timelineOptions_.clear();
        mediaList_.clear();
        timelineIndex_ = 0;
    }

    // Recursive ECharts-style merge (objects deep-merged, arrays merged by id/index when component array)
    static Option mergeOption(const Option& base, const Option& patch);

private:
    void rebuildResolvedOption();

    Option mergedOption_ = Option::object();
    Option resolvedOption_ = Option::object();
    std::vector<Option> timelineOptions_;
    std::vector<Option> mediaList_;
    int timelineIndex_ = 0;
};

} // namespace gChart
