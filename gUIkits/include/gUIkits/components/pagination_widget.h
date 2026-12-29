#ifndef GUIKITS_PAGINATION_WIDGET_H
#define GUIKITS_PAGINATION_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <functional>

namespace gUIkits {

class GUIKITS_API PaginationWidget : public Widget {
public:
    PaginationWidget(int total_pages = 1, int current_page = 1);

    // Widget interface
    void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
    bool handle_event(const Event& event, Element& elem) override;
    const char* type_name() const override { return "PaginationWidget"; }

    bool needs_frame_update(const Element&) const override { return false; }

    // Properties
    int total_pages() const { return total_pages_; }
    void set_total_pages(int pages);

    int current_page() const { return current_page_; }
    void set_current_page(int page);

    int visible_pages() const { return visible_pages_; }
    void set_visible_pages(int count);

    bool show_prev_next() const { return show_prev_next_; }
    void set_show_prev_next(bool show);

    // Callback
    using PageChangeCallback = std::function<void(int page)>;
    void set_page_change_callback(PageChangeCallback callback) { page_change_callback_ = std::move(callback); }

private:
    void build_semantic_tree() override;
    void sync_host_semantics() override;
    void pages_changed();

    // State
    int total_pages_ = 1;
    int current_page_ = 1;
    int visible_pages_ = 5;
    bool show_prev_next_ = true;
    int hovered_index_ = -1;

    PageChangeCallback page_change_callback_;
};

} // namespace gUIkits

#endif // GUIKITS_PAGINATION_WIDGET_H
