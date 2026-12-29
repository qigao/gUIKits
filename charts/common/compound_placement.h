#pragma once

#include <glayout/layered.h>
#if __has_include(<glayout/compound.h>)
#include <glayout/compound.h>
#endif
#include <stdexcept>
#include <utility>

namespace charts::detail {

// Both parser ASTs use nested linked lists. Process parent references first
// so an explicit child membership wins over inherited parent membership.
template<class Subgraph, class Index, class IsCluster>
glayout::Layout place_subgraphs(glayout::Graph graph, const glayout::Options& options,
                                const Subgraph* roots, const Index& index, IsCluster is_cluster) {
#if __has_include(<glayout/compound.h>)
    if (roots) {
        glayout::CompoundGraph input;
        input.graph = std::move(graph);
        input.node_cluster.assign(input.graph.nodes.size(), glayout::kNoCluster);
        const auto visit = [&](auto&& self, const Subgraph* group, std::size_t parent) -> void {
            for (; group; group = group->next) {
                auto owner = parent;
                if (is_cluster(*group)) {
                    owner = input.clusters.size();
                    input.clusters.push_back({"cluster-" + std::to_string(owner), parent});
                }
                for (auto* ref = group->node_refs; ref; ref = ref->next) {
                    const auto found = index.find(ref->id ? ref->id : "");
                    if (found != index.end() && owner != glayout::kNoCluster)
                        input.node_cluster[found->second] = owner;
                }
                if (group->children) self(self, group->children, owner);
            }
        };
        visit(visit, roots, glayout::kNoCluster);
        glayout::CompoundOptions settings;
        settings.layered = options;
        settings.forbid_node_cluster_id_collision = false;
        glayout::CompoundLayout result;
        const auto status = glayout::layout_compound_layered(input, result, settings);
        if (!status) throw std::invalid_argument("glayout: " + status.message);
        return std::move(result.layout);
    }
#else
    // The released 0.0.17 SDK predates compound placement.
    (void)roots;
    (void)index;
    (void)is_cluster;
#endif
    glayout::Layout result;
    const auto status = glayout::layout_layered(graph, result, options);
    if (!status) throw std::invalid_argument("glayout: " + status.message);
    return result;
}

} // namespace charts::detail
