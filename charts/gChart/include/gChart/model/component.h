#pragma once

#include "gChart/model/model.h"

#include <string>

namespace gChart {

// Mirrors echarts/src/model/Component.ts
class ComponentModel : public Model {
public:
    ComponentModel() = default;
    ComponentModel(std::string mainType, std::string subType, int componentIndex,
                   const Option& opt, const Model* parent = nullptr)
        : Model(opt, parent),
          mainType_(std::move(mainType)),
          subType_(std::move(subType)),
          componentIndex_(componentIndex) {
        id_ = getString("id", mainType_ + "_" + std::to_string(componentIndex_), true);
        name_ = getString("name", "", true);
        zlevel_ = getInt("zlevel", 0, true);
        z_ = getInt("z", 2, true);
    }

    const std::string& mainType() const { return mainType_; }
    const std::string& subType() const { return subType_; }
    const std::string& id() const { return id_; }
    const std::string& name() const { return name_; }
    int componentIndex() const { return componentIndex_; }
    int zlevel() const { return zlevel_; }
    int z() const { return z_; }

protected:
    std::string mainType_;
    std::string subType_;
    std::string id_;
    std::string name_;
    int componentIndex_ = 0;
    int zlevel_ = 0;
    int z_ = 2;
};

} // namespace gChart
