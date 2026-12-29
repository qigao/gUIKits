/*
 * gUIkits - ToggleGroupWidget
 */

#ifndef GUIKITS_TOGGLE_GROUP_WIDGET_H
#define GUIKITS_TOGGLE_GROUP_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <functional>
#include <vector>
#include <string>

namespace gUIkits {

// Single or multiple selection. The item, selection, highlight and disabled parts share one row.
class GUIKITS_API ToggleGroupWidget : public Widget {
public:
    struct Option {
        std::string id;
        std::string label;
        bool disabled = false;
    };

    explicit ToggleGroupWidget(const std::vector<Option>& options = {});

    // Widget interface
    void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
    bool handle_event(const Event& event, Element& elem) override;
    bool needs_frame_update(const Element&) const override { return false; }
    const char* type_name() const override { return "ToggleGroupWidget"; }

    // Options
    void set_options(const std::vector<Option>& options);
    const std::vector<Option>& options() const { return options_; }

    // Selection (single select mode)
    int selected_index() const { return selected_index_; }
    void set_selected_index(int index);
    std::string selected_id() const;

    // Selection (multi select mode)
    const std::vector<int>& selected_indices() const { return selected_indices_; }
    void set_selected_indices(const std::vector<int>& indices);
    bool is_selected(int index) const;

    // Multi-select mode
    bool multi_select() const { return multi_select_; }
    void set_multi_select(bool multi);

    // Callback
    using ChangeCallback = std::function<void(int index, const std::string& id)>;
    void set_change_callback(ChangeCallback callback) { change_callback_ = std::move(callback); }

private:
    void build_semantic_tree() override;
    void sync_host_semantics() override;
    void selection_changed();
    int next_enabled(int from, int step) const;
    void activate(int index);

    std::vector<Option> options_;
    int selected_index_ = -1;
    std::vector<int> selected_indices_;
    bool multi_select_ = false;
    int hovered_index_ = -1;
    int focused_index_ = -1;

    ChangeCallback change_callback_;
};

} // namespace gUIkits

#endif // GUIKITS_TOGGLE_GROUP_WIDGET_H
