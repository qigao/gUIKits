#pragma once

#include "gChart/util/color.h"
#include "gChart/util/number.h"
#include "gChart/util/types.h"

#include <initializer_list>
#include <string>
#include <string_view>

namespace gChart {

// Mirrors echarts/src/model/Model.ts — hierarchical option wrapper with parent fallback
class Model {
public:
    Model() = default;
    explicit Model(const Option& opt, const Model* parent = nullptr)
        : option_(opt), parent_(parent) {}

    const Option& option() const { return option_; }
    Option& mutableOption() { return option_; }
    const Model* parent() const { return parent_; }
    void setParent(const Model* p) { parent_ = p; }

    const Option* getRaw(std::string_view key, bool ignoreParent = false) const {
        if (option_.is_object()) {
            const std::string k(key);
            if (option_.contains(k) && !option_[k].is_null()) {
                return &option_[k];
            }
        }
        if (!ignoreParent && parent_) {
            return parent_->getRaw(key, false);
        }
        return nullptr;
    }

    const Option* getPath(std::initializer_list<std::string_view> path, bool ignoreParent = false) const {
        const Option* cur = &option_;
        bool found = true;
        for (auto seg : path) {
            if (!cur || !cur->is_object()) { found = false; break; }
            const std::string k(seg);
            if (!cur->contains(k) || (*cur)[k].is_null()) { found = false; break; }
            cur = &(*cur)[k];
        }
        if (found && cur) return cur;
        if (!ignoreParent && parent_) return parent_->getPath(path, false);
        return nullptr;
    }

    bool has(std::string_view key, bool ignoreParent = false) const {
        return getRaw(key, ignoreParent) != nullptr;
    }

    std::string getString(std::string_view key, std::string fallback = "", bool ignoreParent = false) const {
        if (const auto* v = getRaw(key, ignoreParent)) {
            if (v->is_string()) return v->get<std::string>();
        }
        return fallback;
    }

    double getNumber(std::string_view key, double fallback = 0.0, bool ignoreParent = false) const {
        if (const auto* v = getRaw(key, ignoreParent)) {
            if (auto n = util::tryToNumber(*v)) return *n;
        }
        return fallback;
    }

    float getFloat(std::string_view key, float fallback = 0.0f, bool ignoreParent = false) const {
        return static_cast<float>(getNumber(key, static_cast<double>(fallback), ignoreParent));
    }

    int getInt(std::string_view key, int fallback = 0, bool ignoreParent = false) const {
        if (const auto* v = getRaw(key, ignoreParent)) {
            if (v->is_number_integer()) return v->get<int>();
            if (v->is_number()) return static_cast<int>(v->get<double>());
        }
        return fallback;
    }

    bool getBool(std::string_view key, bool fallback = false, bool ignoreParent = false) const {
        if (const auto* v = getRaw(key, ignoreParent)) {
            if (v->is_boolean()) return v->get<bool>();
        }
        return fallback;
    }

    std::optional<zr::Color> getColor(std::string_view key, bool ignoreParent = false) const {
        if (const auto* v = getRaw(key, ignoreParent)) {
            if (v->is_string()) return util::parseColor(v->get_ref<const std::string&>());
        }
        return std::nullopt;
    }

    Model getModel(std::string_view key) const {
        const Option* sub = getRaw(key, true);
        if (sub && sub->is_object()) {
            return Model(*sub, nullptr);
        }
        return Model(Option::object(), nullptr);
    }

protected:
    Option option_ = Option::object();
    const Model* parent_ = nullptr;
};

} // namespace gChart
