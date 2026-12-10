/*
 * Stun tree - Group Implementation
 */

#include <stun/tree/group.h>
#include <graphics/renderer.h>
#include <layout/flexbox.h>
#include <algorithm>
#include <cmath>
#include <iostream>
namespace stun::tree {

void Group::perform_layout() {
    stun::layout::layout_children(*this);
}

// ============================================================================
// Children Management
// ============================================================================

Node::SharedPtr Group::take_owned_child(Node::RawPtr child) {
    auto it = shared_children_.find(child);
    if (it == shared_children_.end()) {
        return nullptr;
    }

    auto retained = it->second;
    shared_children_.erase(it);
    return retained;
}

void Group::add_child(Node::RawPtr child) {
    if (!child) return;

    Node::SharedPtr retained_child;

    // Remove from previous parent
    if (child->parent_) {
        auto* prev_parent = dynamic_cast<Group*>(child->parent_);
        if (prev_parent) {
            retained_child = prev_parent->take_owned_child(child);
            prev_parent->remove_child(child);
        }
    }

    child->parent_ = this;
    children_.push_back(child);
    if (retained_child) {
        shared_children_[child] = std::move(retained_child);
    }

    mark_topology_changed();
    mark_dirty(DirtyFlags::Children | DirtyFlags::Layout | DirtyFlags::Bounds);
}

void Group::remove_child(Node::RawPtr child) {
    auto it = std::find(children_.begin(), children_.end(), child);

    if (it != children_.end()) {
        (*it)->parent_ = nullptr;
        shared_children_.erase(*it);
        children_.erase(it);
        mark_topology_changed();
        mark_dirty(DirtyFlags::Children | DirtyFlags::Layout | DirtyFlags::Bounds);
    }
}

void Group::remove_child_at(size_t index) {
    if (index < children_.size()) {
        Node::RawPtr child = children_[index];
        child->parent_ = nullptr;
        children_.erase(children_.begin() + index);
        shared_children_.erase(child);
        mark_topology_changed();
        mark_dirty(DirtyFlags::Children | DirtyFlags::Layout | DirtyFlags::Bounds);
    }
}

void Group::insert_child(Node::RawPtr child, size_t index) {
    if (!child) return;

    Node::SharedPtr retained_child;

    // Remove from previous parent
    if (child->parent_) {
        auto* prev_parent = dynamic_cast<Group*>(child->parent_);
        if (prev_parent) {
            retained_child = prev_parent->take_owned_child(child);
            prev_parent->remove_child(child);
        }
    }

    child->parent_ = this;
    if (index >= children_.size()) {
        children_.push_back(child);
    } else {
        children_.insert(children_.begin() + index, child);
    }
    if (retained_child) {
        shared_children_[child] = std::move(retained_child);
    }
    mark_topology_changed();
    mark_dirty(DirtyFlags::Children | DirtyFlags::Layout | DirtyFlags::Bounds);
}

void Group::clear_children() {
    if (children_.empty()) return;

    for (auto& child : children_) {
        child->parent_ = nullptr;
    }
    children_.clear();
    shared_children_.clear();
    mark_topology_changed();
    mark_dirty(DirtyFlags::Children | DirtyFlags::Layout | DirtyFlags::Bounds);
}

void Group::replace_children_prevalidated(const std::vector<Node::RawPtr>& next_children) {
    // Prepare the new storage and retain any shared children BEFORE touching
    // the live topology. A bad_alloc leaves the original tree unchanged.
    std::vector<Node::RawPtr> staged(next_children);
    std::unordered_map<Node::RawPtr, Node::SharedPtr> retained;
    retained.reserve(staged.size());
    for (Node::RawPtr child : staged) {
        const auto it = shared_children_.find(child);
        if (it != shared_children_.end()) {
            retained.emplace(child, it->second);
        }
    }

    // From here on there is no allocation: pointer updates and container
    // swaps commit all children as one topology revision.
    for (Node::RawPtr child : children_) child->parent_ = nullptr;
    for (Node::RawPtr child : staged) child->parent_ = this;
    children_.swap(staged);
    shared_children_.swap(retained);
    mark_topology_changed();
    mark_dirty(DirtyFlags::Children | DirtyFlags::Layout | DirtyFlags::Bounds);
}

Node::RawPtr Group::child_at(size_t index) const {
    if (index < children_.size()) {
        return children_[index];
    }
    return nullptr;
}

Node::RawPtr Group::find_child(const std::string& id) const {
    for (const auto& child : children_) {
        if (child->id() == id) {
            return child;
        }
    }
    return nullptr;
}

Node::RawPtr Group::find_child_recursive(const std::string& id) const {
    // Support nested path syntax: "parent/child/grandchild"
    auto slash_pos = id.find('/');
    if (slash_pos != std::string::npos) {
        // Split path into first component and remaining path
        std::string first = id.substr(0, slash_pos);
        std::string rest = id.substr(slash_pos + 1);

        // Find first component in direct children
        auto* parent = find_child(first);
        if (!parent) return nullptr;

        // Recursively find remaining path
        return parent->find(rest);
    }

    // No '/' -> original recursive search
    for (const auto& child : children_) {
        if (child->id() == id) {
            return child;
        }
        if (child->is_group()) {
            auto* group = static_cast<Group*>(child);
            auto* found = group->find_child_recursive(id);
            if (found) return found;
        }
    }
    return nullptr;
}

std::vector<Node::RawPtr> Group::find_by_tag(const std::string& tag) const {
    std::vector<Node::RawPtr> result;
    for (const auto& child : children_) {
        if (child->has_tag(tag)) {
            result.push_back(child);
        }
        if (child->is_group()) {
            auto* group = static_cast<Group*>(child);
            auto sub_result = group->find_by_tag(tag);
            result.insert(result.end(), sub_result.begin(), sub_result.end());
        }
    }
    return result;
}

void Group::mark_dirty(DirtyFlags flags) {
    // Basic marking for this node
    Node::mark_dirty(flags);

    // If transform changed, all children's world transforms are now invalid
    if (has_flag(flags, DirtyFlags::Transform)) {
        for (auto& child : children_) {
            child->mark_dirty(DirtyFlags::Transform);
        }
    }
}

// ============================================================================
// Bounds
// ============================================================================

Bounds Group::compute_bounds() const {
    Bounds b;
    b.x = 0;
    b.y = 0;

    // If clip is enabled, use clip dimensions
    if (clip_) {
        b.width = layout_width();
        b.height = layout_height();
        return b;
    }

    // Otherwise, union of all children's bounds (which are in their parent's space, i.e., our local space)
    if (children_.empty()) {
        b.width = layout_width();
        b.height = layout_height();
        return b;
    }

    float min_x = 0, min_y = 0;
    float max_x = 0, max_y = 0;
    bool first = true;

    for (const auto& child : children_) {
        if (!child->visible()) continue;

        // child->bounds() is now in child's local space.
        // We need the child's bounds in OUR local space.
        // For a simple group without rotation/scale, this is:
        // child_local_bounds + child_position.
        // But with Eigen, we could do full matrix transform of the bounds.
        // For now, let's use the child's local_transform to transform its local bounds 4 corners.

        Bounds cb = child->bounds();
        Transform ct = child->local_transform();

        // Transform the 4 corners of child's local bounds to our space
        Vec2 p1 = ct * Vec2(cb.x, cb.y);
        Vec2 p2 = ct * Vec2(cb.x + cb.width, cb.y);
        Vec2 p3 = ct * Vec2(cb.x, cb.y + cb.height);
        Vec2 p4 = ct * Vec2(cb.x + cb.width, cb.y + cb.height);

        float c_min_x = (std::min)({p1.x, p2.x, p3.x, p4.x});
        float c_min_y = (std::min)({p1.y, p2.y, p3.y, p4.y});
        float c_max_x = (std::max)({p1.x, p2.x, p3.x, p4.x});
        float c_max_y = (std::max)({p1.y, p2.y, p3.y, p4.y});


        if (first) {
            min_x = c_min_x; min_y = c_min_y;
            max_x = c_max_x; max_y = c_max_y;
            first = false;
        } else {
            min_x = (std::min)(min_x, c_min_x);
            min_y = (std::min)(min_y, c_min_y);
            max_x = (std::max)(max_x, c_max_x);
            max_y = (std::max)(max_y, c_max_y);
        }
    }

    b.x = min_x;
    b.y = min_y;
    b.width = max_x - min_x;
    b.height = max_y - min_y;

    // Ensure at least layout size
    b.width = (std::max)(b.width, layout_width());
    b.height = (std::max)(b.height, layout_height());

    return b;
}

// ============================================================================
// Rendering
// ============================================================================

void Group::render(Renderer& renderer) {
    if (!visible_) return;

    if (is_dirty(DirtyFlags::Layout)) {
        perform_layout();
    }

    renderer.save();

    if (position_mode() == PositionMode::Fixed) {
        renderer.reset_clip();
        renderer.set_transform(world_transform());
    } else {
        renderer.translate(x_, y_);
        if (rotation_ != 0.0f) renderer.rotate(rotation_);
        if (scale_x_ != 1.0f || scale_y_ != 1.0f) renderer.scale(scale_x_, scale_y_);
    }

    if (opacity_ < 1.0f) renderer.set_global_alpha(opacity_);
    if (clip_ && layout_width() > 0 && layout_height() > 0) {
        renderer.clip_rect(0, 0, layout_width(), layout_height());
    }

    // Render children with full frustum culling
    Bounds vp = renderer.viewport();
    for (const auto& child : children_) {
        if (child->cull(vp) == CullResult::Visible) {
            child->render(renderer);
        }
    }

    renderer.restore();
}
} // namespace stun::tree
