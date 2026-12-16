#pragma once

#include "gChart/model/global.h"

namespace gChart::processor {

// Mirrors echarts/src/processor/dataFilter.ts (legend filtering)
void runDataFilter(GlobalModel& ecModel);

// Mirrors echarts/src/processor/dataStack.ts (positive/negative cumulative series stacking)
void runDataStack(GlobalModel& ecModel);

} // namespace gChart::processor
