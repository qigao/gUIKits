#pragma once

#include "gChart/data/ordinal_meta.h"
#include "gChart/util/types.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gChart {

// Mirrors echarts/src/scale/break.ts — ECharts 6.1.0 Axis Break definition
struct AxisBreak {
    double start = 0.0;
    double end = 0.0;
    double gap = 0.0;         // visual gap in data-equivalent units or ratio (if gapIsPercent)
    bool gapIsPercent = false;
    bool isExpanded = false;
};

// Mirrors echarts/src/scale/Scale.ts + Interval.ts + Ordinal.ts + Log.ts + Time.ts
class Scale {
public:
    virtual ~Scale() = default;

    virtual AxisType type() const = 0;

    void setExtent(double minVal, double maxVal) {
        extent_[0] = minVal;
        extent_[1] = maxVal;
    }

    double min() const { return extent_[0]; }
    double max() const { return extent_[1]; }
    bool isBlank() const { return !std::isfinite(extent_[0]) || !std::isfinite(extent_[1]); }

    void setBreaks(std::vector<AxisBreak> breaks);
    const std::vector<AxisBreak>& breaks() const { return breaks_; }
    bool hasBreaks() const;

    void unionExtent(double minVal, double maxVal) {
        if (std::isfinite(minVal)) {
            if (!std::isfinite(extent_[0]) || minVal < extent_[0]) extent_[0] = minVal;
        }
        if (std::isfinite(maxVal)) {
            if (!std::isfinite(extent_[1]) || maxVal > extent_[1]) extent_[1] = maxVal;
        }
    }

    virtual double normalize(double val) const;
    virtual double scale(double normalized) const;

    virtual void calcNiceExtent(int splitNumber,
                                std::optional<double> fixedMin = std::nullopt,
                                std::optional<double> fixedMax = std::nullopt,
                                std::optional<double> fixedInterval = std::nullopt) = 0;

    virtual std::vector<ScaleTick> getTicks() const = 0;
    virtual std::string getLabel(double val) const;

protected:
    double extent_[2] = {
        std::numeric_limits<double>::infinity(),
        -std::numeric_limits<double>::infinity()
    };
    std::vector<AxisBreak> breaks_;
};

class IntervalScale : public Scale {
public:
    AxisType type() const override { return AxisType::Value; }

    void calcNiceExtent(int splitNumber,
                        std::optional<double> fixedMin = std::nullopt,
                        std::optional<double> fixedMax = std::nullopt,
                        std::optional<double> fixedInterval = std::nullopt) override;

    std::vector<ScaleTick> getTicks() const override;

    double interval() const { return interval_; }

protected:
    double interval_ = 1.0;
    int precision_ = 2;
    double niceExtent_[2] = {0.0, 1.0};
};

class OrdinalScale : public Scale {
public:
    explicit OrdinalScale(std::shared_ptr<OrdinalMeta> meta = nullptr)
        : meta_(meta ? std::move(meta) : std::make_shared<OrdinalMeta>()) {}

    AxisType type() const override { return AxisType::Category; }

    OrdinalMeta& meta() { return *meta_; }
    const OrdinalMeta& meta() const { return *meta_; }

    double normalize(double val) const override;
    double scale(double normalized) const override;

    void calcNiceExtent(int splitNumber,
                        std::optional<double> fixedMin = std::nullopt,
                        std::optional<double> fixedMax = std::nullopt,
                        std::optional<double> fixedInterval = std::nullopt) override;

    std::vector<ScaleTick> getTicks() const override;
    std::string getLabel(double val) const override;

private:
    std::shared_ptr<OrdinalMeta> meta_;
};

class LogScale : public Scale {
public:
    explicit LogScale(double base = 10.0) : logBase_(base > 1.0 ? base : 10.0) {}

    AxisType type() const override { return AxisType::Log; }

    double normalize(double val) const override;
    double scale(double normalized) const override;

    void calcNiceExtent(int splitNumber,
                        std::optional<double> fixedMin = std::nullopt,
                        std::optional<double> fixedMax = std::nullopt,
                        std::optional<double> fixedInterval = std::nullopt) override;

    std::vector<ScaleTick> getTicks() const override;

private:
    double logBase_ = 10.0;
    double logExtent_[2] = {0.0, 1.0};
};

class TimeScale : public IntervalScale {
public:
    AxisType type() const override { return AxisType::Time; }
    std::string getLabel(double val) const override;
};

} // namespace gChart
