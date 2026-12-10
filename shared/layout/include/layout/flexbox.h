#pragma once

#include <layout/types.h>

#include <algorithm>
#include <cmath>
#include <type_traits>
#include <vector>

namespace stun::layout {
namespace detail {

// Resolve a dimension that might be a percentage
inline float resolve_dimension(float value, bool is_percent, float container_size) {
    if (is_percent && value > 0) {
        return container_size * (value / 100.0f);
    }
    return value;
}

struct IntrinsicSize {
    float width = 0.0f;
    float height = 0.0f;
};

template<class Container, class Node>
IntrinsicSize measure_node_intrinsic_size(Node* node, float container_w, float container_h);

template<class Container, class Node>
IntrinsicSize measure_group_intrinsic_size(Container* group, float container_w, float container_h) {
    IntrinsicSize size;
    if (!group) {
        return size;
    }

    const float resolved_w =
        resolve_dimension(group->layout_width(), group->width_is_percent(), container_w);
    const float resolved_h =
        resolve_dimension(group->layout_height(), group->height_is_percent(), container_h);

    if (group->layout() == LayoutMode::None || group->children().empty()) {
        const auto bounds = group->bounds();
        size.width = resolved_w > 0.0f ? resolved_w : bounds.width;
        size.height = resolved_h > 0.0f ? resolved_h : bounds.height;
        return size;
    }

    const bool is_row = group->flex_direction() == FlexDirection::Row ||
                        group->flex_direction() == FlexDirection::RowReverse;
    const bool wraps = group->flex_wrap() == FlexWrap::Wrap;
    const float gap = group->gap();

    const float padding_left = group->padding_left();
    const float padding_right = group->padding_right();
    const float padding_top = group->padding_top();
    const float padding_bottom = group->padding_bottom();
    const float horizontal_padding = padding_left + padding_right;
    const float vertical_padding = padding_top + padding_bottom;

    const float available_w =
        resolved_w > 0.0f ? (std::max)(resolved_w - horizontal_padding, 0.0f) : container_w;
    const float available_h =
        resolved_h > 0.0f ? (std::max)(resolved_h - vertical_padding, 0.0f) : container_h;
    const float main_limit = is_row ? available_w : available_h;

    float current_line_main = 0.0f;
    float current_line_cross = 0.0f;
    float max_line_main = 0.0f;
    float total_cross = 0.0f;
    bool has_line = false;

    auto flush_line = [&]() {
        if (!has_line) {
            return;
        }
        max_line_main = (std::max)(max_line_main, current_line_main);
        if (total_cross > 0.0f) {
            total_cross += gap;
        }
        total_cross += current_line_cross;
        current_line_main = 0.0f;
        current_line_cross = 0.0f;
        has_line = false;
    };

    for (auto* child : group->children()) {
        if (!child || !child->visible() || child->position_absolute()) {
            continue;
        }

        const IntrinsicSize child_intrinsic =
            measure_node_intrinsic_size<Container>(child, available_w, available_h);
        float child_w =
            resolve_dimension(child->layout_width(), child->width_is_percent(), available_w);
        float child_h =
            resolve_dimension(child->layout_height(), child->height_is_percent(), available_h);
        if (child_w <= 0.0f) {
            child_w = child_intrinsic.width;
        }
        if (child_h <= 0.0f) {
            child_h = child_intrinsic.height;
        }

        const float child_main =
            (is_row ? child_w : child_h) + (is_row ? child->margin_left() + child->margin_right()
                                                   : child->margin_top() + child->margin_bottom());
        const float child_cross =
            (is_row ? child_h : child_w) + (is_row ? child->margin_top() + child->margin_bottom()
                                                   : child->margin_left() + child->margin_right());

        const bool should_wrap =
            wraps && has_line && main_limit > 0.0f && current_line_main + gap + child_main > main_limit + 0.001f;
        if (should_wrap) {
            flush_line();
        }

        if (has_line) {
            current_line_main += gap;
        }
        current_line_main += child_main;
        current_line_cross = (std::max)(current_line_cross, child_cross);
        has_line = true;
    }
    flush_line();

    float intrinsic_w = 0.0f;
    float intrinsic_h = 0.0f;
    if (is_row) {
        intrinsic_w = max_line_main;
        intrinsic_h = total_cross;
    } else {
        intrinsic_w = total_cross;
        intrinsic_h = max_line_main;
    }

    size.width = resolved_w > 0.0f ? resolved_w : intrinsic_w + horizontal_padding;
    size.height = resolved_h > 0.0f ? resolved_h : intrinsic_h + vertical_padding;
    return size;
}

template<class Container, class Node>
IntrinsicSize measure_node_intrinsic_size(Node* node, float container_w, float container_h) {
    if (!node) {
        return {};
    }

    if (auto* group = dynamic_cast<Container*>(node)) {
        return measure_group_intrinsic_size<Container, Node>(group, container_w, container_h);
    }

    const auto bounds = node->bounds();
    return {bounds.width, bounds.height};
}

template<class Container, class Node>
IntrinsicSize resolve_child_content_size(Node* child, float container_main, float container_cross,
                                         bool is_row) {
    IntrinsicSize size = measure_node_intrinsic_size<Container>(
        child, is_row ? container_main : container_cross,
        is_row ? container_cross : container_main);
    const float resolved_w = resolve_dimension(child->layout_width(), child->width_is_percent(),
                                               is_row ? container_main : container_cross);
    const float resolved_h = resolve_dimension(child->layout_height(), child->height_is_percent(),
                                               is_row ? container_cross : container_main);
    if (resolved_w > 0.0f) {
        size.width = resolved_w;
    }
    if (resolved_h > 0.0f) {
        size.height = resolved_h;
    }
    return size;
}

// Get the content size (excluding margin) for a child
template<class Container, class Node>
float get_child_content_main(Node* child, FlexDirection direction, float container_main, float container_cross) {
    bool is_row = (direction == FlexDirection::Row || direction == FlexDirection::RowReverse);
    IntrinsicSize size = resolve_child_content_size<Container>(child, container_main, container_cross, is_row);
    float w = size.width;
    float h = size.height;
    return is_row ? w : h;
}

template<class Container, class Node>
float get_child_content_cross(Node* child, FlexDirection direction, float container_main, float container_cross) {
    bool is_row = (direction == FlexDirection::Row || direction == FlexDirection::RowReverse);
    IntrinsicSize size = resolve_child_content_size<Container>(child, container_main, container_cross, is_row);
    float w = size.width;
    float h = size.height;
    return is_row ? h : w;
}

template<class Node>
Node* find_root_ancestor(Node* node) {
    if (!node) {
        return nullptr;
    }

    Node* root = node;
    while (root->parent()) {
        root = root->parent();
    }
    return root;
}

template<class Node>
float resolve_viewport_extent(Node* root, bool width_axis, float fallback) {
    if (!root) {
        return fallback;
    }

    float extent = width_axis ? root->layout_width() : root->layout_height();
    return extent > 0.0f ? extent : fallback;
}

} // namespace detail

// Lays out the container's immediate children in its local coordinate space.
// The caller owns the tree, intrinsic bounds, and recursion into nested containers.
template<class Container>
void layout_children(Container& container) {
    using ChildPointer = typename std::decay_t<decltype(container.children())>::value_type;
    using Node = std::remove_pointer_t<ChildPointer>;

    const auto& children = container.children();
    const auto direction = container.flex_direction();
    const auto align_items = container.align_items();
    const float gap = container.gap();

    if (children.empty()) {
        container.clear_dirty(DirtyFlags::Layout);
        return;
    }

    // Determine main and cross axis based on direction
    bool is_row = (direction == FlexDirection::Row || direction == FlexDirection::RowReverse);
    bool is_reverse = (direction == FlexDirection::RowReverse || direction == FlexDirection::ColumnReverse);

    // Get container size
    float container_w = container.layout_width();
    float container_h = container.layout_height();
    float container_main = is_row ? container_w : container_h;
    float container_cross = is_row ? container_h : container_w;

    // Subtract padding for content area
    float padding_main_start = is_row ? container.padding_left() : container.padding_top();  // left : top
    float padding_main_end = is_row ? container.padding_right() : container.padding_bottom();    // right : bottom
    float padding_cross_start = is_row ? container.padding_top() : container.padding_left(); // top : left
    float padding_cross_end = is_row ? container.padding_bottom() : container.padding_right();   // bottom : right

    float available_main = container_main - padding_main_start - padding_main_end;
    float available_cross = container_cross - padding_cross_start - padding_cross_end;

    // ========================================================================
    // Phase 1: Layout absolute/fixed positioned children
    // ========================================================================
    for (auto* child : children) {
        if (!child->visible()) continue;

        PositionMode pm = child->position_mode();
        if (pm != PositionMode::Absolute && pm != PositionMode::Fixed) continue;

        float cb_w = container_w;
        float cb_h = container_h;
        if (pm == PositionMode::Fixed) {
            Node* root = detail::find_root_ancestor(static_cast<Node*>(&container));
            cb_w = detail::resolve_viewport_extent(root, true, container_w);
            cb_h = detail::resolve_viewport_extent(root, false, container_h);
        }

        // Resolve child size against the selected containing block
        float child_w = detail::resolve_dimension(child->layout_width(), child->width_is_percent(), cb_w);
        float child_h = detail::resolve_dimension(child->layout_height(), child->height_is_percent(), cb_h);

        float top = child->position_top();
        float right = child->position_right();
        float bottom = child->position_bottom();
        float left = child->position_left();

        // If both left and right specified but no width, stretch
        if (!std::isnan(left) && !std::isnan(right) && child_w <= 0) {
            child_w = cb_w - left - right;
        }
        // If both top and bottom specified but no height, stretch
        if (!std::isnan(top) && !std::isnan(bottom) && child_h <= 0) {
            child_h = cb_h - top - bottom;
        }

        // Calculate position
        float x = 0, y = 0;
        if (!std::isnan(left)) {
            x = left;
        } else if (!std::isnan(right)) {
            x = cb_w - right - child_w;
        }

        if (!std::isnan(top)) {
            y = top;
        } else if (!std::isnan(bottom)) {
            y = cb_h - bottom - child_h;
        }

        // Set position and size
        child->set_position(x, y);
        if (child_w > 0) child->set_layout_width(child_w);
        if (child_h > 0) child->set_layout_height(child_h);
    }

    // ========================================================================
    // Phase 2: Flex layout for normal flow children
    // ========================================================================
    if (container.layout() == LayoutMode::None) {
        container.clear_dirty(DirtyFlags::Layout);
        return;
    }

    // Collect flex items (exclude absolute/fixed)
    struct ChildLayout {
        Node* node;
        float base_main;    // Base main axis size (content only)
        float cross;        // Cross axis size (content only)
        float margin_main_start;
        float margin_main_end;
        float margin_cross_start;
        float margin_cross_end;
        float final_main;   // After flex grow/shrink
        float main_pos;     // Final position
        float cross_pos;    // Final position
    };

    std::vector<ChildLayout> items;
    float total_base_main = 0;
    float total_flex_grow = 0;
    float total_flex_shrink = 0;

    for (auto* child : children) {
        if (!child->visible()) continue;
        if (child->position_absolute()) continue;  // Skip positioned elements

        ChildLayout item;
        item.node = child;

        // Get margins
        if (is_row) {
            item.margin_main_start = child->margin_left();
            item.margin_main_end = child->margin_right();
            item.margin_cross_start = child->margin_top();
            item.margin_cross_end = child->margin_bottom();
        } else {
            item.margin_main_start = child->margin_top();
            item.margin_main_end = child->margin_bottom();
            item.margin_cross_start = child->margin_left();
            item.margin_cross_end = child->margin_right();
        }

        // Get base size (flex_basis or content size)
        if (!child->flex_basis_auto()) {
            item.base_main = child->flex_basis();
        } else {
            item.base_main = detail::get_child_content_main<Container>(child, direction, available_main, available_cross);
        }

        item.cross = detail::get_child_content_cross<Container>(child, direction, available_main, available_cross);
        item.final_main = item.base_main;

        total_base_main += item.base_main + item.margin_main_start + item.margin_main_end;
        total_flex_grow += child->flex_grow();
        total_flex_shrink += child->flex_shrink();

        items.push_back(item);
    }

    if (container.flex_wrap() == FlexWrap::Wrap) {
        struct FlexLineLayout {
            std::vector<ChildLayout*> items;
            float total_base_main = 0.0f;
            float total_flex_grow = 0.0f;
            float total_flex_shrink = 0.0f;
            float cross_size = 0.0f;
        };

        std::vector<FlexLineLayout> lines;
        FlexLineLayout current_line;

        auto push_line = [&]() {
            if (!current_line.items.empty()) {
                lines.push_back(current_line);
                current_line = FlexLineLayout{};
            }
        };

        for (auto& item : items) {
            const float item_total_main =
                item.base_main + item.margin_main_start + item.margin_main_end;
            const float projected_main =
                current_line.items.empty()
                    ? item_total_main
                    : current_line.total_base_main + gap + item_total_main;

            if (!current_line.items.empty() &&
                projected_main > available_main + 0.001f) {
                push_line();
            }

            current_line.items.push_back(&item);
            current_line.total_base_main =
                current_line.items.size() == 1
                    ? item_total_main
                    : current_line.total_base_main + gap + item_total_main;
            current_line.total_flex_grow += item.node->flex_grow();
            current_line.total_flex_shrink += item.node->flex_shrink();
            current_line.cross_size = (std::max)(
                current_line.cross_size,
                item.cross + item.margin_cross_start + item.margin_cross_end);
        }
        push_line();

        float current_cross = padding_cross_start;
        for (auto& line : lines) {
            float remaining = available_main - line.total_base_main;
            if (remaining > 0.0f && line.total_flex_grow > 0.0f) {
                for (auto* item : line.items) {
                    const float grow = item->node->flex_grow();
                    if (grow > 0.0f) {
                        item->final_main += remaining * grow / line.total_flex_grow;
                    }
                }
            } else if (remaining < 0.0f && line.total_flex_shrink > 0.0f) {
                const float shrink_amount = -remaining;
                for (auto* item : line.items) {
                    const float shrink = item->node->flex_shrink();
                    if (shrink > 0.0f) {
                        item->final_main -=
                            shrink_amount * shrink / line.total_flex_shrink;
                        item->final_main = (std::max)(0.0f, item->final_main);
                    }
                }
            }

            float used_main = 0.0f;
            for (const auto* item : line.items) {
                used_main += item->final_main + item->margin_main_start +
                             item->margin_main_end;
            }
            if (line.items.size() > 1) {
                used_main += gap * static_cast<float>(line.items.size() - 1);
            }

            const float free_space = available_main - used_main;
            float main_start = padding_main_start;
            float item_gap = gap;

            switch (container.justify_content()) {
                case JustifyContent::Start:
                    break;
                case JustifyContent::End:
                    main_start += free_space;
                    break;
                case JustifyContent::Center:
                    main_start += free_space / 2.0f;
                    break;
                case JustifyContent::SpaceBetween:
                    if (line.items.size() > 1) {
                        item_gap =
                            (available_main - used_main + gap * (line.items.size() - 1)) /
                            static_cast<float>(line.items.size() - 1);
                    }
                    break;
                case JustifyContent::SpaceAround:
                    if (!line.items.empty()) {
                        const float space = free_space / static_cast<float>(line.items.size());
                        main_start += space / 2.0f;
                        item_gap = gap + space;
                    }
                    break;
                case JustifyContent::SpaceEvenly:
                    if (!line.items.empty()) {
                        const float space =
                            free_space / static_cast<float>(line.items.size() + 1);
                        main_start += space;
                        item_gap = gap + space;
                    }
                    break;
            }

            float current_main = main_start;
            for (auto* item : line.items) {
                current_main += item->margin_main_start;
                item->main_pos = current_main;

                AlignItems align = align_items;
                if (item->node->align_self() != AlignSelf::Auto) {
                    align =
                        static_cast<AlignItems>(static_cast<int>(item->node->align_self()) - 1);
                }

                float item_cross = item->cross;
                switch (align) {
                    case AlignItems::Start:
                        item->cross_pos = current_cross + item->margin_cross_start;
                        break;
                    case AlignItems::End:
                        item->cross_pos = current_cross + line.cross_size - item_cross -
                                          item->margin_cross_end;
                        break;
                    case AlignItems::Center:
                        item->cross_pos =
                            current_cross + (line.cross_size - item_cross) / 2.0f;
                        break;
                    case AlignItems::Stretch:
                        item->cross_pos = current_cross + item->margin_cross_start;
                        item_cross = line.cross_size - item->margin_cross_start -
                                     item->margin_cross_end;
                        break;
                }

                current_main += item->final_main + item->margin_main_end + item_gap;
                item->cross = item_cross;
            }

            if (is_reverse) {
                for (auto* item : line.items) {
                    item->main_pos =
                        available_main - item->main_pos - item->final_main + padding_main_start;
                }
            }

            for (const auto* item : line.items) {
                float x, y;
                if (is_row) {
                    x = item->main_pos;
                    y = item->cross_pos;
                } else {
                    x = item->cross_pos;
                    y = item->main_pos;
                }

                if (item->node->position_mode() == PositionMode::Relative) {
                    if (!std::isnan(item->node->position_left())) {
                        x += item->node->position_left();
                    } else if (!std::isnan(item->node->position_right())) {
                        x -= item->node->position_right();
                    }
                    if (!std::isnan(item->node->position_top())) {
                        y += item->node->position_top();
                    } else if (!std::isnan(item->node->position_bottom())) {
                        y -= item->node->position_bottom();
                    }
                }

                item->node->set_position(x, y);
                if (is_row) {
                    item->node->set_layout_width(item->final_main);
                    if ((align_items == AlignItems::Stretch &&
                         item->node->align_self() == AlignSelf::Auto) ||
                        item->node->align_self() == AlignSelf::Stretch) {
                        item->node->set_layout_height(item->cross);
                    }
                } else {
                    item->node->set_layout_height(item->final_main);
                    if ((align_items == AlignItems::Stretch &&
                         item->node->align_self() == AlignSelf::Auto) ||
                        item->node->align_self() == AlignSelf::Stretch) {
                        item->node->set_layout_width(item->cross);
                    }
                }
            }

            current_cross += line.cross_size + gap;
        }

        container.clear_dirty(DirtyFlags::Layout);
        return;
    }

    // Add gaps
    float total_gaps = gap * (std::max)(0, static_cast<int>(items.size()) - 1);
    total_base_main += total_gaps;

    // Calculate flex grow/shrink
    float remaining = available_main - total_base_main;

    if (remaining > 0 && total_flex_grow > 0) {
        // Distribute extra space
        for (auto& item : items) {
            float grow = item.node->flex_grow();
            if (grow > 0) {
                item.final_main += (remaining * grow / total_flex_grow);
            }
        }
    } else if (remaining < 0 && total_flex_shrink > 0) {
        // Shrink items
        float shrink_amount = -remaining;
        for (auto& item : items) {
            float shrink = item.node->flex_shrink();
            if (shrink > 0) {
                item.final_main -= (shrink_amount * shrink / total_flex_shrink);
                item.final_main = (std::max)(0.0f, item.final_main);
            }
        }
    }

    // Calculate main axis positions based on justify_content
    float used_main = 0;
    for (const auto& item : items) {
        used_main += item.final_main + item.margin_main_start + item.margin_main_end;
    }
    used_main += total_gaps;

    float free_space = available_main - used_main;
    float main_start = padding_main_start;
    float item_gap = gap;

    switch (container.justify_content()) {
        case JustifyContent::Start:
            break;
        case JustifyContent::End:
            main_start += free_space;
            break;
        case JustifyContent::Center:
            main_start += free_space / 2;
            break;
        case JustifyContent::SpaceBetween:
            if (items.size() > 1) {
                item_gap = (available_main - used_main + total_gaps) / (items.size() - 1);
            }
            break;
        case JustifyContent::SpaceAround:
            if (!items.empty()) {
                float space = free_space / items.size();
                main_start += space / 2;
                item_gap = gap + space;
            }
            break;
        case JustifyContent::SpaceEvenly:
            if (!items.empty()) {
                float space = free_space / (items.size() + 1);
                main_start += space;
                item_gap = gap + space;
            }
            break;
    }

    // Position items
    float current_main = main_start;
    for (auto& item : items) {
        // Add margin before
        current_main += item.margin_main_start;
        item.main_pos = current_main;

        // Calculate cross axis position based on align_items / align_self
        AlignItems align = align_items;
        if (item.node->align_self() != AlignSelf::Auto) {
            align = static_cast<AlignItems>(static_cast<int>(item.node->align_self()) - 1);
        }

        float item_cross = item.cross;
        switch (align) {
            case AlignItems::Start:
                item.cross_pos = padding_cross_start + item.margin_cross_start;
                break;
            case AlignItems::End:
                item.cross_pos = padding_cross_start + available_cross - item_cross - item.margin_cross_end;
                break;
            case AlignItems::Center:
                item.cross_pos = padding_cross_start + (available_cross - item_cross) / 2;
                break;
            case AlignItems::Stretch:
                item.cross_pos = padding_cross_start + item.margin_cross_start;
                item_cross = available_cross - item.margin_cross_start - item.margin_cross_end;
                break;
        }

        current_main += item.final_main + item.margin_main_end + item_gap;

        // Store computed cross size for stretch
        item.cross = item_cross;
    }

    // Handle reverse
    if (is_reverse) {
        for (auto& item : items) {
            item.main_pos = available_main - item.main_pos - item.final_main + padding_main_start;
        }
    }

    // Apply relative offset and set final positions
    for (const auto& item : items) {
        float x, y;
        if (is_row) {
            x = item.main_pos;
            y = item.cross_pos;
        } else {
            x = item.cross_pos;
            y = item.main_pos;
        }

        // Apply relative positioning offset
        if (item.node->position_mode() == PositionMode::Relative) {
            if (!std::isnan(item.node->position_left())) {
                x += item.node->position_left();
            } else if (!std::isnan(item.node->position_right())) {
                x -= item.node->position_right();
            }
            if (!std::isnan(item.node->position_top())) {
                y += item.node->position_top();
            } else if (!std::isnan(item.node->position_bottom())) {
                y -= item.node->position_bottom();
            }
        }

        // Set position and layout size
        item.node->set_position(x, y);

        // Update layout size
        if (is_row) {
            item.node->set_layout_width(item.final_main);
            if ((align_items == AlignItems::Stretch && item.node->align_self() == AlignSelf::Auto) ||
                item.node->align_self() == AlignSelf::Stretch) {
                item.node->set_layout_height(item.cross);
            }
        } else {
            item.node->set_layout_height(item.final_main);
            if ((align_items == AlignItems::Stretch && item.node->align_self() == AlignSelf::Auto) ||
                item.node->align_self() == AlignSelf::Stretch) {
                item.node->set_layout_width(item.cross);
            }
        }
    }

    // Clear layout dirty flag
    container.clear_dirty(DirtyFlags::Layout);
}

} // namespace stun::layout
