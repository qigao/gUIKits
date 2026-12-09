#ifndef WINDOWS_LEAN_AND_MEAN
#define WINDOWS_LEAN_AND_MEAN
#endif

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <flexUI.h>
#include "glfw_app.h"
#include <flex/bridge/renderer.h>
#include <flexUI/box.h>
#include <flexUI/element.h>
#include <flexUI/shadcn_ir.h>
#include <flexUI/widgets/button_widget.h>
#include <flexUI/widgets/label_widget.h>
#include <flexUI/widgets/input_widget.h>
#include <flexUI/widgets/checkbox_widget.h>
#include <flexUI/widgets/slider_widget.h>
#include <flexUI/widgets/progressbar_widget.h>
#include <flexUI/widgets/switch_widget.h>
#include <flexUI/widgets/badge_widget.h>
#include <flexUI/widgets/spinner_widget.h>
#include <flexUI/widgets/divider_widget.h>
#include <flexUI/widgets/toast_widget.h>
#include <flexUI/widgets/dropdown_widget.h>
#include <flexUI/widgets/tabs_widget.h>
#include <flexUI/widgets/accordion_widget.h>
#include <flexUI/widgets/modal_widget.h>
#include <flexUI/widgets/calendar_widget.h>
#include <flexUI/widgets/table_widget.h>
#include <flexUI/widgets/tree_widget.h>
#include <flexUI/widgets/colorpicker_widget.h>
#include <flexUI/widgets/tooltip_widget.h>
#include <flexUI/widgets/image_widget.h>
#include <flexUI/widgets/select_widget.h>
#include <flexUI/widgets/toggle_group_widget.h>
#include <flexUI/widgets/avatar_widget.h>
#include <flexUI/widgets/card_widget.h>
#include <flexUI/widgets/breadcrumb_widget.h>
#include <flexUI/widgets/pagination_widget.h>
#include <flexUI/widgets/stepper_widget.h>
#include <flexUI/widgets/textarea_widget.h>
#include <algorithm>
#include <cctype>
#include <iostream>
#include <memory>
#include <filesystem>
#include <initializer_list>
#include <string_view>
#include "demo_styles.h"
#include "host_input_bridge.h"
#include "renderer_capability_label.h"

using namespace flexUI;

namespace {

std::string demo_asset_path(const char* relative_path) {
    const auto root = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    return (root / relative_path).string();
}

void add_utilities(flexUI::Element* elem,
                   std::initializer_list<const char*> utilities) {
    if (!elem) {
        return;
    }
    for (const char* utility : utilities) {
        if (utility && *utility) {
            elem->add_utility(utility);
        }
    }
}

} // namespace

class VisualDemo : public ::flex::GlfwApp {
public:
    VisualDemo() : ::flex::GlfwApp("flexUI Visual Demo", 1200, 900) {}

protected:
    bool on_init() override {
        // Try multiple paths for the font file
        const char* font_paths[] = {
            "fonts/NotoSansSC-Regular.ttf",
            "C:/Windows/Fonts/msyh.ttc",
            "C:/Windows/Fonts/arial.ttf",
         };

        bool loaded = false;
        for (const char* path : font_paths) {
            if (load_font("NotoSansSC", path)) {
                loaded = true;
                break;
            }
        }
        if (!loaded) {
            std::cerr << "Warning: Could not load NotoSansSC font." << std::endl;
        }

        if (!load_font("Consolas", "C:/Windows/Fonts/consola.ttf")) {
            std::cerr << "Warning: Could not load Consolas font." << std::endl;
        }

        box_ = std::make_unique<flexUI::Box>(renderer());
        box_->set_viewport((float)width(), (float)height());
        box_->load_css(examples::DEMO_CSS);
        box_->load_css(examples::DEMO_STATE_CSS);

        auto* root = box_->create("div", "root");
        add_utilities(root, {"bg-background"});
        box_->set_root(root);

        // Sidebar
        auto* sidebar = box_->create("div", "sidebar");
        add_utilities(sidebar, {"bg-muted", "shadow-lg"});
        root->append(sidebar);

        auto* brand = box_->create("div");
        brand->add_class("brand");
        add_utilities(brand, {"text-2xl", "text-foreground"});
        auto* brand_label = box_->create_widget<LabelWidget>("span", "", "flexUI");
        brand_label->focusable = false;
        brand->append(brand_label);
        sidebar->append(brand);

        const char* menu_items[] = {"Gallery", "Calendar", "Data", "Tabs"};
        for (int i = 0; i < 4; ++i) {
            auto* btn = box_->create_widget<ButtonWidget>("button", "", menu_items[i]);
            btn->add_class("nav-item");
            add_utilities(btn, {"rounded-lg", "bg-transparent", "text-muted-foreground"});
            btn->on_click([this, i] { switch_view(i); });
            if (i == active_view_) {
                btn->add_class("active");
                btn->set_attribute("aria-current", "page");
            }
            
            nav_buttons_[i] = btn;
            sidebar->append(btn);
        }

        auto* divider = box_->create("divider", "");
        add_utilities(divider, {"bg-border"});
        sidebar->append(divider);

        // Main Content
        auto* main = box_->create("div", "main-content");
        add_utilities(main, {"bg-background"});
        root->append(main);

        // Header
        auto* header = box_->create("header", "view-header");

        title_label_ = box_->create_widget<LabelWidget>("h1", "view-title", "Component Gallery");
        title_label_->focusable = false;
        add_utilities(title_label_, {"text-2xl", "text-foreground"});
        header->append(title_label_);

        backend_label_ = box_->create_widget<LabelWidget>(
            "label", "backend-status",
            std::string("Renderer ") +
                flexui_examples::renderer_capability_label(box_->renderer_capabilities()));
        backend_label_->focusable = false;
        add_utilities(backend_label_, {"text-[11px]",
                                     "text-muted-foreground", "overflow-hidden",
                                     "whitespace-nowrap"});
        header->append(backend_label_);
        
        search_ = box_->create_widget<InputWidget>("input", "search-box");
        search_->set_attribute("aria-label", "Filter gallery components");
        auto* search = search_->widget_as<InputWidget>();
        search->set_placeholder("Filter components...");
        search->set_change_callback([this](const std::string& text) { filter_gallery(text); });
        header->append(search_);
        main->append(header);

        // View Container
        auto* container = box_->create("div", "view-container");
        main->append(container);

        // Build all views
        views_[0] = build_gallery_view();
        views_[1] = build_calendar_view();
        views_[2] = build_data_view();
        views_[3] = build_tabs_view();

        for (int i = 0; i < 4; ++i) {
            container->append(views_[i]);
            if (i > 0) views_[i]->add_class("hidden");
        }

        return true;
    }

    void switch_view(int index) {
        if (index < 0 || index >= 4 || index == active_view_) return;
        for (auto* focused = box_->focused_element(); focused; focused = focused->parent_elem()) {
            if (focused == views_[active_view_] || focused == search_) {
                flexui_examples::clear_focus_and_capture(box_.get());
                break;
            }
        }
        active_view_ = index;
        
        static const char* titles[] = {"Component Gallery", "Calendar & Scheduling", "Data Management", "Interface Tabs"};
        static_cast<LabelWidget*>(title_label_->widget)->set_text(titles[index]);
        search_->toggle_class("hidden", index != 0);

        for (int i = 0; i < 4; ++i) {
            views_[i]->toggle_class("hidden", i != index);
            nav_buttons_[i]->toggle_class("active", i == index);
            if (i == index) nav_buttons_[i]->set_attribute("aria-current", "page");
            else nav_buttons_[i]->remove_attribute("aria-current");
        }
        box_->get_by_id("main-content")->set_scroll_offset(0, 0);
        box_->invalidate();
    }

    void on_update(float dt) override {
        box_->update_time(dt * 1000.0f);
        sync_ime_caret();
    }

    void on_render() override {
        box_->update();
    }

    void on_resize(int w, int h) override {
        ::flex::GlfwApp::on_resize(w, h);
        if (box_ && w > 0 && h > 0) box_->set_viewport((float)w, (float)h);
    }

    void on_mouse_button(int button, int action, int mods) override {
        float x = 0.0f;
        float y = 0.0f;
        cursor_position(x, y);
        auto e = (action == GLFW_PRESS)
            ? Event::mouse_down(x, y, glfw_to_button(button))
            : Event::mouse_up(x, y, glfw_to_button(button));
        box_->dispatch_event(e);
    }

    void on_cursor_pos(double x, double y) override {
        auto e = Event::mouse_move((float)x, (float)y);
        box_->dispatch_event(e);
    }

    void on_key(int key, int action, int mods) override {
        const int modifiers = glfw_to_mods(mods);
        if (action == GLFW_PRESS && modifiers == 0 && key >= GLFW_KEY_1 && key <= GLFW_KEY_4 &&
            !flexui_examples::box_wants_text_input(box_.get())) {
            switch_view(key - GLFW_KEY_1);
            return;
        }
        auto e = (action == GLFW_PRESS || action == GLFW_REPEAT)
            ? Event::key_down(glfw_to_keycode(key), modifiers, action == GLFW_REPEAT)
            : Event::key_up(glfw_to_keycode(key), modifiers);
        box_->dispatch_event(e);
    }

    void on_scroll(double dx, double dy) override {
        float x = 0.0f;
        float y = 0.0f;
        cursor_position(x, y);
        auto e = flexUI::Event::mouse_wheel(x, y, (float)dx, (float)dy);
        if (glfwGetKey(window(), GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
            glfwGetKey(window(), GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS) {
            e.mods |= static_cast<int>(KeyMod::Shift);
        }
        box_->dispatch_event(e);
    }

    void on_char(unsigned int codepoint) override {
        if (codepoint > 0x10ffff || (codepoint >= 0xd800 && codepoint <= 0xdfff)) return;

        std::string utf8;
        if (codepoint < 0x80) utf8 += (char)codepoint;
        else if (codepoint < 0x800) {
            utf8 += (char)(0xc0 | (codepoint >> 6));
            utf8 += (char)(0x80 | (codepoint & 0x3f));
        } else if (codepoint < 0x10000) {
            utf8 += (char)(0xe0 | (codepoint >> 12));
            utf8 += (char)(0x80 | ((codepoint >> 6) & 0x3f));
            utf8 += (char)(0x80 | (codepoint & 0x3f));
        } else {
            utf8 += (char)(0xf0 | (codepoint >> 18));
            utf8 += (char)(0x80 | ((codepoint >> 12) & 0x3f));
            utf8 += (char)(0x80 | ((codepoint >> 6) & 0x3f));
            utf8 += (char)(0x80 | (codepoint & 0x3f));
        }
        flexui_examples::dispatch_text_input_if_focused(box_.get(), utf8);
    }

private:
    struct TaskItem {
        std::string key;
        std::string label;
        bool complete = false;
    };

    flexUI::Box* ime_box() override { return box_.get(); }
    bool should_render_frame() const override {
        return box_ && width() > 0 && height() > 0 && box_->is_dirty();
    }
    Element* create_view_pane() {
        auto* view = box_->create("div");
        view->add_class("view-pane");
        return view;
    }

    void filter_gallery(std::string query) {
        std::transform(query.begin(), query.end(), query.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        const bool show_controls = std::string_view{
            "ui components primary secondary button checkbox push status switch power textarea text area ime avatar"
        }.find(query) != std::string_view::npos;
        const bool show_metrics = std::string_view{
            "system metrics progress bar badge system ok high load"
        }.find(query) != std::string_view::npos;
        gallery_controls_->toggle_class("hidden", !show_controls);
        gallery_metrics_->toggle_class("hidden", !show_metrics);
        search_empty_->toggle_class("hidden", show_controls || show_metrics);
    }

    Element* create_card(const char* title) {
        auto* card = box_->create("div");
        card->add_class("card");
        add_utilities(card, {"rounded-xl", "bg-card", "shadow-md"});

        auto* heading = box_->create("div");
        heading->add_class("card-title");
        add_utilities(heading, {"text-base",
                              "text-muted-foreground"});
        heading->append(box_->create_widget<LabelWidget>("span", "", title));
        card->append(heading);
        return card;
    }

    Element* create_card_row() {
        auto* row = box_->create("div");
        row->add_class("card-row");
        return row;
    }

    Element* create_avatar_row() {
        auto* row = box_->create("div");
        row->add_class("avatar-row");
        return row;
    }

    Element* create_tab_page(const char* id, const char* title) {
        auto* page = box_->create("div", id);
        page->add_class("tab-page");
        add_utilities(page, {"rounded-xl", "bg-card", "shadow-md"});
        page->append(box_->create_widget<LabelWidget>("h2", "", title));
        return page;
    }

    Element* create_section_heading(const char* text) {
        auto* heading = box_->create_widget<LabelWidget>("h2", "", text);
        heading->focusable = false;
        add_utilities(heading, {"text-2xl", "text-foreground", "h-[40px]"});
        return heading;
    }

    Element* build_gallery_view() {
        auto* view = create_view_pane();
        view->add_class("gallery-grid");

        auto* card1 = create_card("UI Components");

        auto* r1 = create_card_row();
        r1->append(box_->create_widget<ButtonWidget>("button", "", "Primary"));
        auto* g = box_->create_widget<ButtonWidget>("button", "", "Secondary");
        g->add_class("ghost");
        r1->append(g);
        card1->append(r1);

        auto* r2 = create_card_row();
        r2->append(box_->create_widget<CheckboxWidget>("checkbox", "", "Push Status", true));
        r2->append(box_->create_widget<SwitchWidget>("switch", "", "Power", true));
        card1->append(r2);
        
        auto* r3 = create_card_row();
        auto* text_input = box_->create_widget<TextAreaWidget>("textarea", "");
        auto* taw = static_cast<TextAreaWidget*>(text_input->widget);
        taw->set_placeholder("Type with IME here...");
        add_utilities(text_input, {"w-full", "h-[80px]"});
        r3->append(text_input);
        card1->append(r3);

        auto* r4 = create_avatar_row();
        auto* a1 = box_->create_widget<AvatarWidget>("avatar", "",
                                                     "Alice Smith",
                                                     demo_asset_path("assets/undraw/svgs/profile-image.svg"));
        static_cast<AvatarWidget*>(a1->widget)->set_status(AvatarWidget::Status::Online);
        r4->append(a1);

        auto* a2 = box_->create_widget<AvatarWidget>("avatar", "", "Bob Jones");
        static_cast<AvatarWidget*>(a2->widget)->set_status(AvatarWidget::Status::Away);
        r4->append(a2);

        auto* a3 = box_->create_widget<AvatarWidget>("avatar", "",
                                                     "Charlie Brown",
                                                     demo_asset_path("assets/undraw/svgs/account.svg"));
        static_cast<AvatarWidget*>(a3->widget)->set_status(AvatarWidget::Status::Busy);
        r4->append(a3);
        card1->append(r4);

        gallery_controls_ = card1;
        view->append(card1);

        auto* card2 = create_card("System Metrics");

        progress_elem_ = box_->create_widget<ProgressBarWidget>("progressbar", "");
        static_cast<ProgressBarWidget*>(progress_elem_->widget)->set_value(65.0f);
        card2->append(progress_elem_);

        auto* badges = create_card_row();
        auto* b1 = box_->create_widget<BadgeWidget>("badge", "", "System OK"); b1->add_class("success");
        badges->append(b1);
        auto* b2 = box_->create_widget<BadgeWidget>("badge", "", "High Load"); b2->add_class("danger");
        badges->append(b2);
        card2->append(badges);
        gallery_metrics_ = card2;
        view->append(card2);

        search_empty_ = box_->create_widget<LabelWidget>("p", "gallery-empty", "No matching components.");
        search_empty_->focusable = false;
        search_empty_->set_attribute("role", "status");
        add_utilities(search_empty_, {"text-muted-foreground"});
        search_empty_->add_class("hidden");
        view->append(search_empty_);

        return view;
    }

    Element* build_calendar_view() {
        auto* view = create_view_pane();
        view->append(create_section_heading("Monthly Schedule"));
        view->append(box_->create_widget<CalendarWidget>("calendar", ""));
        return view;
    }

    Element* build_data_view() {
        auto* view = create_view_pane();
        view->append(create_section_heading("User Database"));
        auto* table = box_->create_widget<TableWidget>("table", "data-table");
        auto* tw = static_cast<TableWidget*>(table->widget);
        tw->add_column("ID", 60.0f);
        tw->add_column("Name", 200.0f);
        tw->add_column("Department", 150.0f);
        tw->add_column("Status", 120.0f);
        
        tw->add_row({"001", "Alice Smith", "Engineering", "Active"});
        tw->add_row({"002", "Bob Jones", "Design", "On Leave"});
        tw->add_row({"003", "Charlie Brown", "Product", "Active"});
        tw->add_row({"004", "Diana Prince", "Security", "Active"});
        tw->add_row({"005", "Edward Norton", "HR", "Active"});
        
        view->append(table);

        auto* task_header = box_->create("div");
        add_utilities(task_header, {"flex", "flex-wrap", "items-center", "gap-2",
                                  "justify-between", "w-full"});
        auto* task_title = box_->create_widget<LabelWidget>("h2", "", "Keyed Live Tasks");
        task_title->focusable = false;
        add_utilities(task_title, {"text-foreground"});
        task_header->append(task_title);

        auto* task_actions = box_->create("div");
        add_utilities(task_actions, {"flex", "flex-wrap", "items-center", "gap-2"});
        auto* rotate = box_->create_widget<ButtonWidget>("button", "", "Rotate");
        auto* clear = box_->create_widget<ButtonWidget>("button", "", "Clear");
        auto* restore = box_->create_widget<ButtonWidget>("button", "", "Restore");
        rotate->on_click([this] { rotate_tasks(); });
        clear->on_click([this] {
            tasks_.clear();
            reconcile_tasks();
        });
        restore->on_click([this] {
            tasks_ = initial_tasks_;
            reconcile_tasks();
        });
        task_actions->append(rotate);
        task_actions->append(clear);
        task_actions->append(restore);
        task_header->append(task_actions);
        view->append(task_header);

        task_list_ = box_->create("div", "live-task-list");
        add_utilities(task_list_, {"flex", "flex-col", "w-full", "gap-2"});
        view->append(task_list_);
        task_repeater_ = std::make_unique<UiKeyedRepeater>(*box_, *task_list_);
        tasks_ = initial_tasks_;
        reconcile_tasks();
        return view;
    }

    void reconcile_tasks() {
        if (!task_repeater_) return;
        task_repeater_->reconcile(
            tasks_, [](const TaskItem& item) { return item.key; },
            [this](Box& box, const TaskItem& item) {
                auto* row = box.create_widget<ButtonWidget>(
                    "button", "task-" + item.key, item.label);
                row->add_class("live-task-row");
                add_utilities(row, {"flex", "flex-row", "items-center",
                                   "w-full", "h-[40px]", "px-3", "py-2",
                                  "rounded-md", "bg-card", "text-sm"});
                row->on_click([this, key = item.key] { toggle_task(key); });
                return row;
            },
            [](Element& row, const TaskItem& item) {
                row.set_text(item.label);
                row.set_attribute("data-state", item.complete ? "complete" : "open");
                row.toggle_class("opacity-50", item.complete);
            });
        box_->invalidate();
    }

    void rotate_tasks() {
        if (tasks_.size() > 1) {
            std::rotate(tasks_.begin(), tasks_.begin() + 1, tasks_.end());
            reconcile_tasks();
        }
    }

    void toggle_task(const std::string& key) {
        const auto task = std::find_if(
            tasks_.begin(), tasks_.end(),
            [&](const TaskItem& item) { return item.key == key; });
        if (task == tasks_.end()) return;
        task->complete = !task->complete;
        reconcile_tasks();
    }

    Element* build_tabs_view() {
        auto* view = box_->create("div");
        view->add_class("tabs-view");
        
        auto* tabs_elem = box_->create_widget<TabsWidget>("tabs", "");
        auto* tw = static_cast<TabsWidget*>(tabs_elem->widget);
        
        auto* page1 = create_tab_page("tab-page-1", "Selectable Content");
        
        auto* selectable_text = box_->create_widget<TextAreaWidget>("textarea", "");
        auto* taw = static_cast<TextAreaWidget*>(selectable_text->widget);
        taw->set_text("This text is rendered using a TextAreaWidget set to read-only mode.\n\n"
                      "Unlike static labels, you can click and drag to SELECT this text.\n"
                      "This demonstrates how to achieve selectable content in flexUI.");
        taw->set_readonly(true);
        add_utilities(selectable_text, {"w-full", "h-[300px]", "bg-transparent"});
        page1->append(selectable_text);
        
        auto* page2 = create_tab_page("tab-page-2", "Advanced Components");
        auto* page3 = create_tab_page("tab-page-3", "Network Config");
        page3->append(box_->create_widget<LabelWidget>("p", "", "Manage connections and proxy settings."));

        tw->add_tab("Selectable Text", "gen", page1);
        tw->add_tab("Advanced", "adv", page2);
        tw->add_tab("Network", "net", page3);

        view->append(tabs_elem);
        
        auto* content = box_->create("div", "tab-content");
        content->add_class("tab-content");
        content->append(page1);
        content->append(page2);
        content->append(page3);
        view->append(content);

        return view;
    }

    std::unique_ptr<Box> box_;
    int active_view_ = 0;
    Element* progress_elem_ = nullptr;
    Element* title_label_ = nullptr;
    Element* backend_label_ = nullptr;
    Element* search_ = nullptr;
    Element* search_empty_ = nullptr;
    Element* gallery_controls_ = nullptr;
    Element* gallery_metrics_ = nullptr;
    Element* task_list_ = nullptr;
    Element* nav_buttons_[4] = {nullptr};
    Element* views_[4] = {nullptr};
    const std::vector<TaskItem> initial_tasks_ = {
        {"layout", "Rectangle tree owns layout", true},
        {"style", "CSS and Tailwind own visual style", false},
        {"state", "C++ and MIR own dynamic state", false},
    };
    std::vector<TaskItem> tasks_;
    std::unique_ptr<UiKeyedRepeater> task_repeater_;
};

int main() {
    VisualDemo demo;
    if (!demo.init()) return 1;
    demo.run();
    return 0;
}
