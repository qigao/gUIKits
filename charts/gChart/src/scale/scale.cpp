#include "gChart/scale/scale.h"
#include "gChart/util/format.h"
#include "gChart/util/number.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace gChart {

void Scale::setBreaks(std::vector<AxisBreak> breaks) {
    breaks_.clear();
    for (auto& b : breaks) {
        if (b.isExpanded) continue;
        if (b.end < b.start) std::swap(b.start, b.end);
        if (b.end > b.start) breaks_.push_back(b);
    }
    std::sort(breaks_.begin(), breaks_.end(),
              [](const AxisBreak& a, const AxisBreak& b) { return a.start < b.start; });
}

bool Scale::hasBreaks() const {
    for (const auto& b : breaks_) {
        if (!b.isExpanded && b.end > b.start && b.end > extent_[0] && b.start < extent_[1]) {
            return true;
        }
    }
    return false;
}

namespace {

struct BreakSegment {
    double dataStart = 0.0;
    double dataEnd = 0.0;
    double normStart = 0.0;
    double normEnd = 0.0;
    bool isBreak = false;
};

std::vector<BreakSegment> buildBreakSegments(double extMin, double extMax,
                                             const std::vector<AxisBreak>& breaks) {
    std::vector<BreakSegment> segs;
    if (extMax <= extMin) return segs;

    // Clamp active breaks to [extMin, extMax]
    struct ActiveBreak {
        double s, e, gapFrac;
    };
    std::vector<ActiveBreak> active;
    double totalRemoved = 0.0;
    for (const auto& b : breaks) {
        if (b.isExpanded) continue;
        const double s = (std::max)(extMin, b.start);
        const double e = (std::min)(extMax, b.end);
        if (e <= s) continue;
        if (!active.empty() && s < active.back().e) continue; // skip overlapping
        double gf = 0.04; // default 4% visual gap
        if (b.gapIsPercent) {
            gf = std::clamp(b.gap / 100.0, 0.005, 0.25);
        } else if (b.gap > 0.0) {
            gf = std::clamp(b.gap / (extMax - extMin), 0.005, 0.25);
        }
        active.push_back({s, e, gf});
        totalRemoved += (e - s);
    }
    if (active.empty()) return segs;

    double totalGapFrac = 0.0;
    for (const auto& ab : active) totalGapFrac += ab.gapFrac;
    if (totalGapFrac > 0.45) {
        const double scaleDown = 0.45 / totalGapFrac;
        for (auto& ab : active) ab.gapFrac *= scaleDown;
        totalGapFrac = 0.45;
    }

    const double remainingData = (std::max)(1e-9, (extMax - extMin) - totalRemoved);
    const double remainingNorm = 1.0 - totalGapFrac;

    double curData = extMin;
    double curNorm = 0.0;
    for (const auto& ab : active) {
        if (ab.s > curData) {
            const double dn = ((ab.s - curData) / remainingData) * remainingNorm;
            segs.push_back({curData, ab.s, curNorm, curNorm + dn, false});
            curNorm += dn;
        }
        segs.push_back({ab.s, ab.e, curNorm, curNorm + ab.gapFrac, true});
        curNorm += ab.gapFrac;
        curData = ab.e;
    }
    if (curData < extMax) {
        segs.push_back({curData, extMax, curNorm, 1.0, false});
    }
    return segs;
}

} // namespace

double Scale::normalize(double val) const {
    const double span = extent_[1] - extent_[0];
    if (!std::isfinite(span) || std::abs(span) < 1e-12) return 0.5;
    if (hasBreaks()) {
        const auto segs = buildBreakSegments(extent_[0], extent_[1], breaks_);
        if (!segs.empty()) {
            if (val <= extent_[0]) return 0.0;
            if (val >= extent_[1]) return 1.0;
            for (const auto& seg : segs) {
                if (val <= seg.dataEnd + 1e-12) {
                    const double ds = seg.dataEnd - seg.dataStart;
                    const double t = ds > 1e-12 ? (val - seg.dataStart) / ds : 0.0;
                    return seg.normStart + std::clamp(t, 0.0, 1.0) * (seg.normEnd - seg.normStart);
                }
            }
            return 1.0;
        }
    }
    return (val - extent_[0]) / span;
}

double Scale::scale(double normalized) const {
    if (hasBreaks()) {
        const auto segs = buildBreakSegments(extent_[0], extent_[1], breaks_);
        if (!segs.empty()) {
            if (normalized <= 0.0) return extent_[0];
            if (normalized >= 1.0) return extent_[1];
            for (const auto& seg : segs) {
                if (normalized <= seg.normEnd + 1e-12) {
                    const double ns = seg.normEnd - seg.normStart;
                    const double t = ns > 1e-12 ? (normalized - seg.normStart) / ns : 0.0;
                    return seg.dataStart + std::clamp(t, 0.0, 1.0) * (seg.dataEnd - seg.dataStart);
                }
            }
            return extent_[1];
        }
    }
    return extent_[0] + normalized * (extent_[1] - extent_[0]);
}

std::string Scale::getLabel(double val) const {
    return util::formatNumber(val, 2);
}

void IntervalScale::calcNiceExtent(int splitNumber,
                                   std::optional<double> fixedMin,
                                   std::optional<double> fixedMax,
                                   std::optional<double> fixedInterval) {
    if (splitNumber <= 0) splitNumber = 5;

    if (fixedMin) extent_[0] = *fixedMin;
    if (fixedMax) extent_[1] = *fixedMax;

    if (!std::isfinite(extent_[0]) || !std::isfinite(extent_[1]) || extent_[0] > extent_[1]) {
        extent_[0] = 0.0;
        extent_[1] = 1.0;
    }

    if (std::abs(extent_[1] - extent_[0]) < 1e-12) {
        const double pad = extent_[0] == 0.0 ? 1.0 : std::abs(extent_[0]) * 0.1;
        if (!fixedMin) extent_[0] = extent_[0] >= 0.0 ? 0.0 : extent_[0] - pad;
        if (!fixedMax) extent_[1] = extent_[1] + pad;
    }

    const double span = extent_[1] - extent_[0];
    if (fixedInterval && *fixedInterval > 0.0) {
        interval_ = *fixedInterval;
    } else {
        interval_ = util::nice(span / static_cast<double>(splitNumber), true);
        if (interval_ <= 0.0 || !std::isfinite(interval_)) interval_ = 1.0;
    }
    precision_ = util::getIntervalPrecision(interval_);

    const double niceMin = util::roundTo(std::floor(extent_[0] / interval_) * interval_, precision_);
    const double niceMax = util::roundTo(std::ceil(extent_[1] / interval_) * interval_, precision_);

    if (!fixedMin) extent_[0] = niceMin;
    if (!fixedMax) extent_[1] = niceMax;
    niceExtent_[0] = util::roundTo(std::ceil(extent_[0] / interval_) * interval_, precision_);
    niceExtent_[1] = util::roundTo(std::floor(extent_[1] / interval_) * interval_, precision_);
}

std::vector<ScaleTick> IntervalScale::getTicks() const {
    std::vector<ScaleTick> ticks;
    if (interval_ <= 0.0 || !std::isfinite(interval_)) return ticks;
    const double lo = niceExtent_[0];
    const double hi = niceExtent_[1];
    if (hi < lo - interval_ * 0.5) {
        ticks.push_back({extent_[0], getLabel(extent_[0])});
        ticks.push_back({extent_[1], getLabel(extent_[1])});
        return ticks;
    }
    constexpr int kSafeLimit = 200;
    int count = 0;
    for (double v = lo; v <= hi + interval_ * 0.001 && count < kSafeLimit; v += interval_, ++count) {
        const double rv = util::roundTo(v, precision_);
        // Prune normal ticks strictly inside an active axis break
        bool inBreak = false;
        for (const auto& b : breaks_) {
            if (!b.isExpanded && rv > b.start + 1e-9 && rv < b.end - 1e-9) {
                inBreak = true;
                break;
            }
        }
        if (!inBreak) {
            ticks.push_back({rv, getLabel(rv)});
        }
    }
    // Ensure axis break boundary values appear as ticks (mirrors ECharts 6.1.0 addBreaksToTicks)
    if (hasBreaks()) {
        for (const auto& b : breaks_) {
            if (b.isExpanded) continue;
            for (double bv : {b.start, b.end}) {
                if (bv < extent_[0] - 1e-9 || bv > extent_[1] + 1e-9) continue;
                const bool exists = std::any_of(ticks.begin(), ticks.end(), [&](const ScaleTick& tk) {
                    return std::abs(tk.value - bv) < 1e-6;
                });
                if (!exists) ticks.push_back({bv, getLabel(bv)});
            }
        }
        std::sort(ticks.begin(), ticks.end(),
                  [](const ScaleTick& a, const ScaleTick& b) { return a.value < b.value; });
    }
    return ticks;
}

double OrdinalScale::normalize(double val) const {
    const double span = extent_[1] - extent_[0];
    if (span <= 0.0) return 0.5;
    return (val - extent_[0]) / span;
}

double OrdinalScale::scale(double normalized) const {
    return extent_[0] + normalized * (extent_[1] - extent_[0]);
}

void OrdinalScale::calcNiceExtent(int /*splitNumber*/,
                                  std::optional<double> fixedMin,
                                  std::optional<double> fixedMax,
                                  std::optional<double> /*fixedInterval*/) {
    const double maxIdx = meta_->empty() ? 0.0 : static_cast<double>(meta_->size() - 1);
    extent_[0] = fixedMin.value_or(0.0);
    extent_[1] = fixedMax.value_or(maxIdx);
    if (extent_[0] > extent_[1]) std::swap(extent_[0], extent_[1]);
}

std::vector<ScaleTick> OrdinalScale::getTicks() const {
    std::vector<ScaleTick> ticks;
    if (meta_->empty()) return ticks;
    const int lo = (std::max)(0, static_cast<int>(std::floor(extent_[0])));
    const int hi = (std::min)(static_cast<int>(meta_->size()) - 1,
                              static_cast<int>(std::ceil(extent_[1])));
    for (int i = lo; i <= hi; ++i) {
        ticks.push_back({static_cast<double>(i), meta_->getCategory(i)});
    }
    return ticks;
}

std::string OrdinalScale::getLabel(double val) const {
    const int idx = static_cast<int>(std::llround(val));
    return meta_->getCategory(idx);
}

double LogScale::normalize(double val) const {
    if (val <= 0.0) return 0.0;
    const double lv = std::log(val) / std::log(logBase_);
    const double span = logExtent_[1] - logExtent_[0];
    if (std::abs(span) < 1e-12) return 0.5;
    return (lv - logExtent_[0]) / span;
}

double LogScale::scale(double normalized) const {
    const double lv = logExtent_[0] + normalized * (logExtent_[1] - logExtent_[0]);
    return std::pow(logBase_, lv);
}

void LogScale::calcNiceExtent(int /*splitNumber*/,
                              std::optional<double> fixedMin,
                              std::optional<double> fixedMax,
                              std::optional<double> /*fixedInterval*/) {
    double lo = fixedMin.value_or(extent_[0]);
    double hi = fixedMax.value_or(extent_[1]);
    if (!std::isfinite(lo) || lo <= 0.0) lo = 1.0;
    if (!std::isfinite(hi) || hi <= lo) hi = lo * logBase_;
    const double invLog = 1.0 / std::log(logBase_);
    logExtent_[0] = std::floor(std::log(lo) * invLog);
    logExtent_[1] = std::ceil(std::log(hi) * invLog);
    if (logExtent_[1] <= logExtent_[0]) logExtent_[1] = logExtent_[0] + 1.0;
    extent_[0] = std::pow(logBase_, logExtent_[0]);
    extent_[1] = std::pow(logBase_, logExtent_[1]);
}

std::vector<ScaleTick> LogScale::getTicks() const {
    std::vector<ScaleTick> ticks;
    const int lo = static_cast<int>(std::floor(logExtent_[0]));
    const int hi = static_cast<int>(std::ceil(logExtent_[1]));
    for (int e = lo; e <= hi && ticks.size() < 40; ++e) {
        const double v = std::pow(logBase_, static_cast<double>(e));
        ticks.push_back({v, getLabel(v)});
    }
    return ticks;
}

std::string TimeScale::getLabel(double val) const {
    // Support Unix ms timestamps or seconds
    const std::time_t secs = static_cast<std::time_t>(std::abs(val) > 1e11 ? (val / 1000.0) : val);
    std::tm tmBuf{};
#if defined(_WIN32)
    gmtime_s(&tmBuf, &secs);
#else
    gmtime_r(&secs, &tmBuf);
#endif
    char buf[32];
    const double span = extent_[1] - extent_[0];
    const double spanSecs = std::abs(extent_[1]) > 1e11 ? (span / 1000.0) : span;
    if (spanSecs < 86400.0 * 2.0) {
        std::snprintf(buf, sizeof(buf), "%02d:%02d", tmBuf.tm_hour, tmBuf.tm_min);
    } else if (spanSecs < 86400.0 * 365.0) {
        std::snprintf(buf, sizeof(buf), "%02d-%02d", tmBuf.tm_mon + 1, tmBuf.tm_mday);
    } else {
        std::snprintf(buf, sizeof(buf), "%04d-%02d", tmBuf.tm_year + 1900, tmBuf.tm_mon + 1);
    }
    return buf;
}

} // namespace gChart
