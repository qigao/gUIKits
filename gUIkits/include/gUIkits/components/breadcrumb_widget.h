#ifndef GUIKITS_BREADCRUMB_WIDGET_H
#define GUIKITS_BREADCRUMB_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <functional>
#include <vector>
#include <string>

namespace gUIkits {

class GUIKITS_API RenderCommandList;

class GUIKITS_API BreadcrumbWidget : public Widget {
public:
    struct Item {
        std::string id;
        std::string label;
    };

    BreadcrumbWidget();

    // Widget interface
    void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
    bool handle_event(const Event& event, Element& elem) override;
    bool needs_frame_update(const Element&) const override { return false; }
    const char* type_name() const override { return "BreadcrumbWidget"; }

    // Items
    void set_items(const std::vector<Item>& items);
    const std::vector<Item>& items() const { return items_; }

    // Separator
    const std::string& separator() const { return separator_; }
    void set_separator(const std::string& sep);

    // Callback
    using ClickCallback = std::function<void(int index, const std::string& id)>;
    void set_click_callback(ClickCallback callback) { click_callback_ = std::move(callback); }

private:
    void build_semantic_tree() override;
    void sync_host_semantics() override;
    void changed();
    int walk(const Element& elem, RenderCommandList* out, float hit_x) const;

    std::vector<Item> items_;
    std::string separator_ = "/";
    int hovered_index_ = -1;

    ClickCallback click_callback_;
};

} // namespace gUIkits

#endif // GUIKITS_BREADCRUMB_WIDGET_H
