#include <gUIkits/ui_core.h>
#include <cmeta/data_reflect.h>

#include <limits.h>
#include <math.h>

cmeta_reflect_data(ui_runtime_state, "stun.ui.runtime_state",
    cmeta_field(float, viewport_width)
    cmeta_field(float, viewport_height)
    cmeta_field(int, scroll_row)
    cmeta_field(int, focused_index)
);

const cmeta_data_desc *ui_runtime_state_data(void) {
    return cmeta_reflected_data(ui_runtime_state);
}

cmeta_status ui_runtime_state_borrow(
    ui_runtime_state *state, cmeta_object_ref *out) {
    if (!state || !out) return CMETA_INVALID_ARGUMENT;
    return cmeta_object_borrow(out, state,
                               ui_runtime_state_data(), NULL);
}

static bool valid_viewport(float width, float height) {
    return isfinite(width) && isfinite(height) && width > 0 && height > 0;
}

ui_status ui_runtime_state_init(
    ui_runtime_state *state, float width, float height) {
    if (!state || !valid_viewport(width, height))
        return UI_INVALID_ARGUMENT;
    *state = (ui_runtime_state){
        .viewport_width = width,
        .viewport_height = height,
        .scroll_row = 0,
        .focused_index = -1,
        .revision = 1u
    };
    return UI_OK;
}

static ui_status advance_revision(ui_runtime_state *state) {
    if (state->revision == UINT64_MAX) return UI_CAPACITY_EXCEEDED;
    ++state->revision;
    return UI_OK;
}

ui_status ui_runtime_state_set_viewport(
    ui_runtime_state *state, float width, float height) {
    if (!state || !valid_viewport(width, height))
        return UI_INVALID_ARGUMENT;
    if (state->viewport_width == width && state->viewport_height == height)
        return UI_OK;
    const ui_status status = advance_revision(state);
    if (status != UI_OK) return status;
    state->viewport_width = width;
    state->viewport_height = height;
    return UI_OK;
}

ui_status ui_runtime_state_set_scroll(
    ui_runtime_state *state, int scroll_row) {
    if (!state || scroll_row < 0) return UI_INVALID_ARGUMENT;
    if (state->scroll_row == scroll_row) return UI_OK;
    const ui_status status = advance_revision(state);
    if (status != UI_OK) return status;
    state->scroll_row = scroll_row;
    return UI_OK;
}

ui_status ui_runtime_state_set_focus(
    ui_runtime_state *state, int focused_index) {
    if (!state || focused_index < -1) return UI_INVALID_ARGUMENT;
    if (state->focused_index == focused_index) return UI_OK;
    const ui_status status = advance_revision(state);
    if (status != UI_OK) return status;
    state->focused_index = focused_index;
    return UI_OK;
}

ui_status ui_rect_view_validate(
    const ui_rect_view *view, size_t max_nodes) {
    if (!view || !view->nodes || !view->count)
        return UI_INVALID_ARGUMENT;
    if (!max_nodes || view->count > max_nodes || view->count > UINT32_MAX)
        return UI_CAPACITY_EXCEEDED;
    for (size_t i = 0; i < view->count; ++i) {
        const ui_rect *node = &view->nodes[i];
        if (!node->stable_id ||
            (i == 0 ? node->parent_index != UI_PARENT_NONE
                    : node->parent_index >= i) ||
            !isfinite(node->x) || !isfinite(node->y) ||
            !isfinite(node->width) || !isfinite(node->height) ||
            node->width < 0 || node->height < 0)
            return UI_INVALID_ARGUMENT;
        for (size_t j = 0; j < i; ++j) {
            if (view->nodes[j].stable_id == node->stable_id)
                return UI_INVALID_ARGUMENT;
        }
    }
    return UI_OK;
}
