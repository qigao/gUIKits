#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace gChart {

// Mirrors echarts/src/data/OrdinalMeta.ts
class OrdinalMeta {
public:
    OrdinalMeta() = default;
    explicit OrdinalMeta(std::vector<std::string> categories) {
        for (auto& cat : categories) {
            parseAndCollect(cat);
        }
    }

    int parseAndCollect(const std::string& category) {
        auto it = indexMap_.find(category);
        if (it != indexMap_.end()) return it->second;
        const int idx = static_cast<int>(categories_.size());
        categories_.push_back(category);
        indexMap_.emplace(category, idx);
        return idx;
    }

    int getOrdinal(const std::string& category) const {
        auto it = indexMap_.find(category);
        return it != indexMap_.end() ? it->second : -1;
    }

    const std::string& getCategory(int index) const {
        static const std::string empty;
        if (index < 0 || static_cast<std::size_t>(index) >= categories_.size()) return empty;
        return categories_[static_cast<std::size_t>(index)];
    }

    std::size_t size() const { return categories_.size(); }
    bool empty() const { return categories_.empty(); }
    const std::vector<std::string>& categories() const { return categories_; }

private:
    std::vector<std::string> categories_;
    std::unordered_map<std::string, int> indexMap_;
};

} // namespace gChart
