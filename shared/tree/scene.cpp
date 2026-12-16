/*
 * Scene Implementation
 */

#include <stun/tree/scene.h>
#include <graphics/renderer.h>

namespace stun::tree {

Scene::Scene(float width, float height, ArenaAllocator& arena)
    : width_(width)
    , height_(height)
    , root_(Group::create(arena))
{
    root_->set_id("root");
    root_->set_layout_size(width, height);
}

void Scene::render(Renderer& renderer) {
    // Note: Don't clear here - parent (gUIkits or demo) handles clearing
    // This allows Scene to be rendered as part of a larger UI

    // Render scene graph
    root_->render(renderer);
}

} // namespace stun::tree
