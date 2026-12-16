#pragma once

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace gChart {

// Mirrors echarts/src/data/DataDiffer.ts — keyed diff between old and new data sequences
class DataDiffer {
public:
    using KeyGetter = std::function<std::string(std::size_t)>;

    DataDiffer(std::size_t oldCount, std::size_t newCount,
               KeyGetter oldKey, KeyGetter newKey)
        : oldCount_(oldCount), newCount_(newCount),
          oldKey_(std::move(oldKey)), newKey_(std::move(newKey)) {}

    DataDiffer& add(std::function<void(std::size_t newIdx)> cb) {
        onAdd_ = std::move(cb);
        return *this;
    }

    DataDiffer& update(std::function<void(std::size_t newIdx, std::size_t oldIdx)> cb) {
        onUpdate_ = std::move(cb);
        return *this;
    }

    DataDiffer& remove(std::function<void(std::size_t oldIdx)> cb) {
        onRemove_ = std::move(cb);
        return *this;
    }

    void execute() const {
        std::unordered_map<std::string, std::vector<std::size_t>> oldMap;
        oldMap.reserve(oldCount_);
        for (std::size_t i = 0; i < oldCount_; ++i) {
            oldMap[oldKey_(i)].push_back(i);
        }
        std::vector<bool> oldUsed(oldCount_, false);
        std::unordered_map<std::string, std::size_t> cursors;

        for (std::size_t ni = 0; ni < newCount_; ++ni) {
            const std::string key = newKey_(ni);
            auto it = oldMap.find(key);
            if (it != oldMap.end()) {
                std::size_t& cur = cursors[key];
                if (cur < it->second.size()) {
                    const std::size_t oi = it->second[cur++];
                    oldUsed[oi] = true;
                    if (onUpdate_) onUpdate_(ni, oi);
                    continue;
                }
            }
            if (onAdd_) onAdd_(ni);
        }
        for (std::size_t oi = 0; oi < oldCount_; ++oi) {
            if (!oldUsed[oi] && onRemove_) onRemove_(oi);
        }
    }

private:
    std::size_t oldCount_ = 0;
    std::size_t newCount_ = 0;
    KeyGetter oldKey_;
    KeyGetter newKey_;
    std::function<void(std::size_t)> onAdd_;
    std::function<void(std::size_t, std::size_t)> onUpdate_;
    std::function<void(std::size_t)> onRemove_;
};

} // namespace gChart
