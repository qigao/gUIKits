#pragma once

#include "gChart/util/types.h"
#include "gChart/zrender/types.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gChart {

// Mirrors echarts/src/data/Tree.ts (for Treemap & Sunburst)
struct TreeNode {
    std::string id;
    std::string name;
    double value = 0.0;
    int depth = 0;
    int dataIndex = 0;
    Option rawItem;
    std::optional<zr::Color> color;
    TreeNode* parent = nullptr;
    std::vector<std::shared_ptr<TreeNode>> children;

    // Computed layouts
    zr::BoundingRect rect; // Treemap rect
    float r0 = 0.0f, r = 0.0f, startAngle = 0.0f, endAngle = 0.0f; // Sunburst sector
    float x = 0.0f, y = 0.0f; // Tree node center
    bool collapsed = false;

    bool isLeaf() const { return children.empty(); }

    double computeSum() {
        if (children.empty()) {
            return value > 0.0 ? value : 0.0;
        }
        double sum = 0.0;
        for (auto& ch : children) sum += ch->computeSum();
        if (value <= 0.0) value = sum;
        return value;
    }

    int maxDepth() const {
        int m = depth;
        for (const auto& ch : children) {
            const int d = ch->maxDepth();
            if (d > m) m = d;
        }
        return m;
    }
};

class Tree {
public:
    static std::shared_ptr<TreeNode> fromOption(const Option& dataArray) {
        auto root = std::make_shared<TreeNode>();
        root->name = "__root__";
        root->depth = 0;
        int idx = 0;
        if (dataArray.is_array()) {
            for (const auto& item : dataArray) {
                if (auto child = parseNode(item, root.get(), 1, idx)) {
                    root->children.push_back(std::move(child));
                }
            }
        }
        root->computeSum();
        return root;
    }

private:
    static std::shared_ptr<TreeNode> parseNode(const Option& obj, TreeNode* parent, int depth, int& idx) {
        if (!obj.is_object()) return nullptr;
        auto node = std::make_shared<TreeNode>();
        node->parent = parent;
        node->depth = depth;
        node->dataIndex = idx++;
        node->rawItem = obj;
        node->name = obj.value("name", std::string{});
        node->id = obj.contains("id") && obj["id"].is_string()
            ? obj["id"].get<std::string>()
            : (node->name.empty() ? ("node_" + std::to_string(node->dataIndex)) : node->name);
        if (obj.contains("value") && obj["value"].is_number()) {
            node->value = obj["value"].get<double>();
        }
        node->collapsed = obj.value("collapsed", false);
        if (obj.contains("children") && obj["children"].is_array()) {
            for (const auto& ch : obj["children"]) {
                if (auto childNode = parseNode(ch, node.get(), depth + 1, idx)) {
                    node->children.push_back(std::move(childNode));
                }
            }
        }
        return node;
    }
};

} // namespace gChart
