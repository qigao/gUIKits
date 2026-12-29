/*
 * gUIkits - ListViewWidget
 *
 * Virtual scrolling list - only renders visible items.
 * Handles thousands of items efficiently.
 * 
 * CSS Variables:
 *   --listview-item-height: 40px
 *   --listview-bg: #ffffff
 *   --listview-item-hover: #f5f5f5
 *   --listview-item-selected: #e3f2fd
 *   scrollbar-width / scrollbar-color
 */

#ifndef GUIKITS_LISTVIEW_WIDGET_H
#define GUIKITS_LISTVIEW_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/components/desktop_control.h>
#include <gUIkits/detail/widget_transition.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_layout.h>
#include <string>
#include <vector>
#include <functional>
#include <algorithm>
#include <cmath>

namespace gUIkits {

class GUIKITS_API ListViewWidget : public DesktopControl {
public:
    struct Item {
        std::string id;
        std::string text;
        std::string secondary;
        bool selected = false;
    };

    using RenderItemFn = std::function<void(const Item&, float x, float y, float w, float h,
                                            bool hover, bool selected, RenderCommandList&)>;

    ListViewWidget() = default;
    void set_scroll_reuse(bool enabled) { scroll_reuse_ = enabled; }
    void set_hover_delay(float ms) { hover_delay_.set_delay(ms); }
    bool needs_frame_update(const Element&) const override { return reorder_.active() || hover_delay_.pending(); }
    void update(float, Element& elem) override;

    void set_items(std::vector<Item> items) {
        if (items.size() == items_.size() && std::equal(items.begin(), items.end(), items_.begin(),
            [](const Item& a, const Item& b) {
                return a.id == b.id && a.text == b.text && a.secondary == b.secondary && a.selected == b.selected;
            })) return;
        hover_delay_.cancel();
        begin_reorder(items);
        items_ = std::move(items);
        sync_host_semantics();
        repaint();
    }
    std::vector<Item>& items() { return items_; }
    const std::vector<Item>& items() const { return items_; }

    void add_item(const std::string& id, const std::string& text, const std::string& secondary = "") {
        items_.push_back({id, text, secondary, false});
        sync_host_semantics();
    }

    void clear() {
        reorder_.finish();
        offsets_.clear();
        items_.clear();
        hover_delay_.cancel();
        hover_index_ = -1;
        scroll_y_ = 0;
        sync_host_semantics();
        repaint();
    }

    void emit_render_commands(const Element& elem, RenderCommandList& commands) override {
        const auto* style = &elem.computed_style();

        float w = elem.width();
        float h = elem.height();
        const float row_height = std::max(1.f, style->get_variable_float("--listview-item-height", 40.0f));
        if (row_height != item_h_ || view_height_ != h) reorder_.finish();
        item_h_ = row_height;
        bar_w_ = style->scrollbar_width.value_or(8.0f);

        Color bg = style->get_variable_color("--listview-bg", {0.15f, 0.17f, 0.2f, 1});
        Color hover_bg = style->get_variable_color("--listview-item-hover", {0.2f, 0.22f, 0.26f, 1});
        Color sel_bg = style->get_variable_color("--listview-item-selected", {0.25f, 0.35f, 0.5f, 1});
        Color bar_bg = style->scrollbar_track_color.value_or(Color{1, 1, 1, 0.1f});
        Color thumb_c = style->scrollbar_thumb_color.value_or(Color{1, 1, 1, 0.3f});

        // Background
        commands.draw_rect(0, 0, w, h, 0, Paint::solid(bg), Paint::none(), 0);

        // Calculate scroll
        float content_h = items_.size() * item_h_;
        float view_w = content_h > h ? w - bar_w_ : w;
        max_scroll_ = std::max(0.0f, content_h - h);
        scroll_y_ = std::clamp(scroll_y_, 0.0f, max_scroll_);

        // Visible range
        int first = static_cast<int>(scroll_y_ / item_h_);
        int last = static_cast<int>((scroll_y_ + h) / item_h_) + 1;
        first = std::max(0, first);
        last = std::min(static_cast<int>(items_.size()), last);

        // Clip content area
        commands.save();
        commands.clip_rect(0, 0, view_w, h);

        // Render visible items
        for (int i = first; i < last; ++i) {
            const float y = row_y(i);
            const auto& item = items_[i];
            
            // Background
            if (item.selected) {
                commands.draw_rect(0, y, view_w, item_h_, 0, Paint::solid(sel_bg), Paint::none(), 0);
            } else if (i == hover_index_) {
                commands.draw_rect(0, y, view_w, item_h_, 0, Paint::solid(hover_bg), Paint::none(), 0);
            }

            // Custom render or default
            if (render_item_) {
                render_item_(item, 0, y, view_w, item_h_, i == hover_index_, item.selected, commands);
            } else {
                render_default_item(commands, item, y, view_w, style);
            }
        }

        commands.restore();

        // Scrollbar
        if (content_h > h && bar_w_ > 0.0f) {
            float track_x = w - bar_w_;
            commands.draw_rect(track_x, 0, bar_w_, h, bar_w_ / 2, Paint::solid(bar_bg), Paint::none(), 0);

            float thumb_h = std::max(20.0f, h * h / content_h);
            float thumb_y = max_scroll_ > 0 ? (h - thumb_h) * scroll_y_ / max_scroll_ : 0;
            commands.draw_rect(track_x, thumb_y, bar_w_, thumb_h, bar_w_ / 2, Paint::solid(thumb_c), Paint::none(), 0);

            thumb_rect_ = {track_x, thumb_y, bar_w_, thumb_h};
            track_rect_ = {track_x, 0, bar_w_, h};
        }
        view_width_ = view_w;
        view_height_ = h;
    }

    bool handle_event(const Event& event, Element& elem) override {
        const gUIkits::graphics::Vec2 local_pos =
            detail::css_render_to_local(&elem, gUIkits::graphics::Vec2(event.x, event.y));
        float lx = local_pos.x;
        float ly = local_pos.y;

        if (event.type == EventType::MouseWheel) {
            const float next = std::clamp(scroll_y_ - event.delta_y * item_h_, 0.0f, max_scroll_);
            if (next != scroll_y_) {
                const float shift = next - scroll_y_;
                const bool reuse = scroll_reuse_ && !reorder_.active() && hover_index_ < 0;
                reorder_.finish();
                scroll_y_ = next;
                const int row = lx < view_width_ ? item_at(ly) : -1;
                if (scroll_reuse_ && hover_delay_.defer(row, -1)) {
                    hover_index_ = -1;
                } else {
                    hover_delay_.cancel();
                    hover_index_ = row;
                }
                if (reuse && hover_index_ < 0) repaint_scroll(shift, bar_w_);
                else repaint();
            }
            return true;
        }

        if (event.type == EventType::MouseDown && event.button == MouseButton::Left) {
            hover_delay_.cancel();
            // Scrollbar
            if (max_scroll_ > 0 && hit(lx, ly, track_rect_)) {
                reorder_.finish();
                if (hit(lx, ly, thumb_rect_)) {
                    dragging_ = true;
                    drag_start_ = ly;
                    drag_scroll_ = scroll_y_;
                } else {
                    scroll_y_ = std::clamp(ly / view_height_ * max_scroll_, 0.0f, max_scroll_);
                }
                sync_host_semantics();
                elem.mark_paint_dirty();
                return true;
            }

            // Item click
            int idx = item_at(ly);
            if (idx >= 0) {
                if (multi_select_) {
                    items_[idx].selected = !items_[idx].selected;
                } else {
                    for (auto& item : items_) item.selected = false;
                    items_[idx].selected = true;
                }
                if (on_select_) on_select_(idx, items_[idx]);
                sync_host_semantics();
                elem.mark_paint_dirty();
                return true;
            }
        }

        if (event.type == EventType::MouseMove) {
            if (dragging_) {
                float range = view_height_ - thumb_rect_.h;
                if (range > 0) {
                    const float next = std::clamp(drag_scroll_ + (ly - drag_start_) / range * max_scroll_, 0.0f, max_scroll_);
                    if (next != scroll_y_) {
                        scroll_y_ = next;
                        sync_host_semantics();
                        repaint();
                    }
                }
                return true;
            }

            const int row = lx < view_width_ ? item_at(ly) : -1;
            set_hover(hover_delay_.defer(row, hover_index_) ? -1 : row);
        } else if (event.type == EventType::MouseLeave) {
            hover_delay_.cancel();
            set_hover(-1);
        }

        if (event.type == EventType::MouseUp && dragging_) {
            dragging_ = false;
            return true;
        }

        return false;
    }

    bool wants_mouse_capture() const override { return dragging_; }
    void sync_host_semantics_for_layout(Element& elem) override {
        item_h_ = elem.computed_style().get_variable_float("--listview-item-height", 40.0f);
        const float content_h = static_cast<float>(items_.size()) * item_h_;
        max_scroll_ = std::max(0.0f, content_h - elem.height());
        sync_host_semantics();
    }

    // API
    void set_multi_select(bool v) {
        multi_select_ = v;
        sync_host_semantics();
    }
    void set_render_item(RenderItemFn fn) { render_item_ = std::move(fn); }

    int selected_index() const {
        for (size_t i = 0; i < items_.size(); ++i) {
            if (items_[i].selected) return static_cast<int>(i);
        }
        return -1;
    }

    std::vector<int> selected_indices() const {
        std::vector<int> result;
        for (size_t i = 0; i < items_.size(); ++i) {
            if (items_[i].selected) result.push_back(static_cast<int>(i));
        }
        return result;
    }

    void scroll_to_item(int index) {
        if (index < 0 || index >= static_cast<int>(items_.size())) return;
        reorder_.finish();
        hover_delay_.cancel();
        float item_y = index * item_h_;
        if (item_y < scroll_y_) scroll_y_ = item_y;
        else if (item_y + item_h_ > scroll_y_ + view_height_) scroll_y_ = item_y + item_h_ - view_height_;
        scroll_y_ = std::clamp(scroll_y_, 0.0f, max_scroll_);
        sync_host_semantics();
        repaint();
    }

    using SelectCallback = std::function<void(int index, const Item& item)>;
    void on_select(SelectCallback cb) { on_select_ = std::move(cb); }

    const char* type_name() const override { return "ListViewWidget"; }

protected:
    // Popup anchors and hit tests must use the same scrolled row geometry as painting.
    float row_top(int index) const { return row_y(index); }
    int hovered_row() const { return hover_index_; }
    int row_at(float y) const { return item_at(y); }

private:
    struct Rect { float x, y, w, h; };

    bool hit(float px, float py, const Rect& r) const {
        return px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h;
    }

    // O(1) damage for pointer motion, even in a long list.
    void set_hover(int index) {
        if (index == hover_index_) return;
        const int previous = hover_index_;
        hover_index_ = index;
        if (reorder_.active()) return repaint();
        for (int row : {previous, index}) {
            if (row < 0) continue;
            const float y = row_y(row);
            const float top = std::max(0.0f, y);
            const float bottom = std::min(view_height_, y + item_h_);
            if (bottom > top) repaint(0, top, view_width_, bottom - top);
        }
    }

    void begin_reorder(const std::vector<Item>& next);
    float row_y(int index) const {
        const int offset = index - first_moving_;
        const float y = index * item_h_ - scroll_y_;
        if (!reorder_.active() || offset < 0 || offset >= int(offsets_.size())) return y;
        return y + offsets_[offset] * (1 - reorder_.value());
    }

    int item_at(float ly) const {
        if (reorder_.active()) {
            // Rows are painted in index order. Pick the uppermost overlapping row.
            const int end = std::min(int(items_.size()), first_moving_ + int(offsets_.size()));
            for (int i = end - 1; i >= first_moving_; --i) {
                const float top = row_y(i);
                if (ly >= top && ly < top + item_h_) return i;
            }
            return -1;
        }
        float y = ly + scroll_y_;
        int idx = static_cast<int>(y / item_h_);
        return (idx >= 0 && idx < static_cast<int>(items_.size())) ? idx : -1;
    }

    void sync_host_semantics() override {
        set_host_attribute("role", "listbox");
        set_host_boolean_attribute("aria-multiselectable", multi_select_);
        const auto selected = selected_indices();
        set_host_attribute("data-state", selected.empty() ? "unselected" : "selected");
        set_host_attribute("data-selected-count", std::to_string(selected.size()));
        set_host_boolean_attribute("data-scroll-y", max_scroll_ > 0.0f);
        if (!selected.empty()) {
            const auto index = static_cast<size_t>(selected.front());
            if (index < items_.size()) {
                set_host_attribute("data-selected-id", items_[index].id);
                set_host_attribute("aria-activedescendant", items_[index].id);
            }
        } else {
            clear_host_attribute("data-selected-id");
            clear_host_attribute("aria-activedescendant");
        }
    }

    void render_default_item(RenderCommandList& commands, const Item& item, float y,
                             float w, const ComputedStyle* style) {
        Color text_c{0.9f, 0.9f, 0.9f, 1};
        Color sec_c{0.6f, 0.6f, 0.6f, 1};

        if (item.secondary.empty()) {
            draw_inline_text(commands, style, item.text, 12, y + item_h_ * 0.6f, 14.0f, false,
                             text_c);
        } else {
            draw_inline_text(commands, style, item.text, 12, y + item_h_ * 0.4f, 14.0f, false,
                             text_c);
            draw_inline_text(commands, style, item.secondary, 12, y + item_h_ * 0.75f, 11.0f,
                             false, sec_c);
        }
    }

    static ComputedStyle make_text_style(const ComputedStyle* base_style, float font_size,
                                         bool bold) {
        ComputedStyle style;
        if (base_style) {
            style = *base_style;
        }
        style.font_size = font_size;
        style.font_weight = bold ? FontWeight::Bold : FontWeight::Normal;
        return style;
    }

    static float draw_inline_text(RenderCommandList& commands, const ComputedStyle* base_style,
                                  const std::string& text, float x, float baseline_y,
                                  float font_size, bool bold, const Color& color) {
        const auto text_style = make_text_style(base_style, font_size, bold);
        return emit_segmented_text_line(commands, &text_style, text, x,
                                                       baseline_y, color, bold);
    }

    std::vector<Item> items_;
    detail::WidgetTransition reorder_;
    int first_moving_ = 0;
    std::vector<float> offsets_;
    float scroll_y_ = 0;
    float max_scroll_ = 0;
    float item_h_ = 40;
    float bar_w_ = 8;
    float view_width_ = 0;
    float view_height_ = 0;
    bool scroll_reuse_ = false;
    RowHoverDelay hover_delay_;
    int hover_index_ = -1;
    bool multi_select_ = false;
    bool dragging_ = false;
    float drag_start_ = 0;
    float drag_scroll_ = 0;
    Rect thumb_rect_{}, track_rect_{};
    RenderItemFn render_item_;
    SelectCallback on_select_;
};

} // namespace gUIkits

#endif
