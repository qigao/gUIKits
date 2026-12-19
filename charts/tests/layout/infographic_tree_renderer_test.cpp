#include <layout_renderer.h>
#include "tinytest.hpp"

#include <stdexcept>
#include <utility>
#include <vector>

using namespace flex::modules::infographic;

namespace {
UnifiedInfographic make_tree() {
    UnifiedInfographic info;
    auto root = DataItem::create("root");
    auto child = DataItem::create("child");
    auto grand = DataItem::create("grand");
    grand->children.push_back(DataItem::create("great"));
    child->children.push_back(std::move(grand));
    root->children.push_back(std::move(child));
    root->children.push_back(DataItem::create("sibling"));
    info.items.push_back(std::move(root));
    return info;
}
} // namespace

suite("Infographic tree rendering") {
    it("draws every edge, card and label using the computed layout") {
        const auto info = make_tree();
        auto layout = TreeLayoutEngine().compute(info, 780, 650, StyleConfig{});
        const std::vector<int> parents{-1, 0, 1, 2, 0};
        check(layout.parent_index == parents);
        flex::PlotScene scene(780, 650);
        auto* root = scene.scene()->root();
        LayoutRenderContext ctx{*scene.object_allocator(), root, 780, 650, &scene, &layout};
        TreeLayoutRenderer().render(info, ctx);
        const auto& children = root->children();
        using gUIkits::graphics::GeometryType;
        check(children.size() == 14);
        if (children.size() != 14) return;
        for (std::size_t i = 0; i < 4; ++i) {
            auto* edge = dynamic_cast<flex::Shape*>(children[i]);
            check(edge && edge->geometry_type() == GeometryType::Path && !edge->path().d.empty());
        }
        for (std::size_t i = 0; i < layout.nodes.size(); ++i) {
            const auto& node = layout.nodes[i];
            auto* card = dynamic_cast<flex::Shape*>(children[4 + 2 * i]);
            auto* text = dynamic_cast<flex::Text*>(children[5 + 2 * i]);
            check(card && card->geometry_type() == GeometryType::Rect);
            check(card && card->x() == node.bounds.x && card->y() == node.bounds.y);
            check(card && card->rect().width == node.bounds.width &&
                  card->rect().height == node.bounds.height);
            check(text && text->content() == node.item->label);
            check(text && text->x() == node.bounds.x + node.bounds.width / 2);
        }
    }

    it("rejects absent, inconsistent and truncated layouts before drawing any edge") {
        const auto info = make_tree();
        auto layout = TreeLayoutEngine().compute(info, 780, 650, StyleConfig{});
        flex::PlotScene scene(780, 650);
        auto* root = scene.scene()->root();
        LayoutRenderContext ctx{*scene.object_allocator(), root, 780, 650, &scene};
        TreeLayoutRenderer renderer;
        check_throws_as(renderer.render(info, ctx), std::invalid_argument);
        ctx.layout = &layout;
        layout.parent_index.back() = 1;
        check_throws_as(renderer.render(info, ctx), std::invalid_argument);
        layout.nodes.pop_back();
        layout.parent_index.pop_back();
        check_throws_as(renderer.render(info, ctx), std::invalid_argument);
        check(root->children().empty());
    }
}
