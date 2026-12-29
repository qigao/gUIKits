#include <gUIkits/components/button_widget.h>
#include <gUIkits/components/command_bar_widget.h>
#include <gUIkits/components/popup_menu_widget.h>
#include <gUIkits/components/toolbar_dock.h>
#include <gUIkits/components/desktop_commands.h>
#include <gUIkits/components/dialog_widget.h>
#include <gUIkits/components/listview_widget.h>
#include <gUIkits/components/menu_widget.h>
#include <gUIkits/components/registry.h>
#include <gUIkits/components/splitter_widget.h>
#include <gUIkits/components/status_bar_widget.h>
#include <gUIkits/components/tabs_widget.h>
#include <gUIkits/components/toolbar_widget.h>
#include <gUIkits/components/tree_widget.h>
#include <gUIkits/components/virtual_tree_widget.h>
#include <gUIkits/components/virtualized_list_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>
#include <gUIkits/core/presentation.h>
#include <gUIkits/core/widget_registry.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <gUIkits/style_program.h>
#include <gUIkits/ui_document.h>
#include <gUIkits/ui_xml.h>
#include <tinytest.hpp>

using namespace gUIkits;

namespace {
template<class Control>
struct MotionFixture {
  Box box{nullptr};
  Element* host;
  Control* widget;

  template<class... Args>
  explicit MotionFixture(const char* tag, Args&&... args) {
    using namespace gUIkits::style;
    auto* root = box.create("div", "root");
    host = box.create_widget<Control>(tag, "subject", std::forward<Args>(args)...);
    widget = host->widget_as<Control>();
    root->append(host);
    box.set_root(root);
    box.set_viewport(320, 200);
    StyleLayerSpec styles;
    styles.rule({id("root")}).set({{"width", "100%"}, {"height", "100%"}});
    styles.rule({id("subject")}).set({{"width", "240px"}, {"height", "120px"},
                                     {"transition", "motion-progress 200ms linear"}});
    styles.rule({id("subject"), child_part("arrow")}).set("transition", "motion-progress 200ms linear");
    styles.rule({id("subject"), child_part("indicator")}).set("transition", "motion-progress 200ms linear");
    box.load_style_layer(styles);
    box.update();
  }

  void tick(float ms) {
    box.update_time(ms);
    box.update();
  }

  float overlay_alpha() {
    RenderCommandList out(graphics::RendererCapabilities{});
    widget->emit_overlay_commands(*host, out);
    for (const auto& cmd : out.commands())
      if (const auto* alpha = std::get_if<SetGlobalAlphaCommand>(&cmd)) return alpha->alpha;
    return 1;
  }
};
} // namespace

spec("Desktop controls") {
  group("Cascading popup menus") {
    it("builds three levels lazily, returns focus one level at a time and dismisses before invocation") {
      Box box(nullptr);
      auto* view = box.create("div", "view");
      box.set_root(view);
      view->set_layout_bounds(0, 0, 740, 400);
      auto make_menu = [&](const char* id) {
        return view->append(box.create_widget<PopupMenuWidget>("menu", id))->widget_as<PopupMenuWidget>();
      };
      auto* first = make_menu("first");
      auto* second = make_menu("second");
      auto* third = make_menu("third");
      first->set_submenu(*second);
      second->set_submenu(*third);
      int builds = 0, invoked = 0;
      bool dismissed = false;
      first->dismissed = [&] { dismissed = true; };
      DesktopCommands commands;
      commands.define("save", {"Save", [&] { if (dismissed) ++invoked; }});
      PopupMenu menu;
      menu.submenu("File", [&] {
        ++builds;
        PopupMenu file;
        file.submenu("Export", [] {
          PopupMenu export_menu;
          export_menu.command("Save", "Ctrl+S", "save");
          return export_menu;
        });
        return file;
      });
      auto* origin = view->append(box.create_widget<ButtonWidget>("button", "trigger"));
      box.set_focus(origin);
      first->open(std::move(menu), *view, 685, 360, &commands);
      auto key = [&](KeyCode code) {
        auto* target = box.focused_element();
        return target && target->widget->handle_event(Event::key_down(code), *target);
      };
      check_equal(builds, 0);
      check(key(KeyCode::Right));
      check_equal(builds, 1);
      check(box.focused_element() == box.get_by_id("second"));
      check(std::stof(*box.get_by_id("second")->custom_property("--menu-x")) <
            std::stof(*box.get_by_id("first")->custom_property("--menu-x")));
      check(key(KeyCode::Enter));
      check(box.focused_element() == box.get_by_id("third"));
      check(key(KeyCode::Left));
      check(box.focused_element() == box.get_by_id("second"));
      check(key(KeyCode::Right));
      commands.set_enabled("save", false);
      check(key(KeyCode::Enter));
      check(!dismissed && !invoked);
      commands.set_enabled("save", true);
      check(key(KeyCode::Enter));
      check_equal(invoked, 1);
      check(box.focused_element() == origin);
      check_equal(first->open_index(), -1);
      check(box.get_by_id("third")->has_attribute("hidden"));
    }
  }

  group("Toolbar docking") {
    it("snaps to each edge and restores a floating drag on cancel") {
      Box box(nullptr);
      auto* view = box.create("div");
      box.set_root(view);
      view->set_layout_bounds(0, 0, 800, 600);
      auto host = [&] { return view->append(box.create("div")); };
      ToolbarDockLayout docks{*view, *host(), *host(), *host(), *host(), *host(), 26, 24};
      for (auto* dock : {&docks.top, &docks.bottom, &docks.left, &docks.right}) dock->add_class("hidden");
      auto* bar = docks.floating.append(box.create("div"));
      ToolbarPlacement state;
      state.detach();
      state.float_width = 180;
      state.float_height = 32;
      ToolbarDrag drag;
      drag.begin(*view, *bar, state, 15, 10);
      auto side = [&](float x, float y) { return docks.preview(*bar, state, drag, x, y).dock; };
      check(side(300, 32) == ToolbarDock::Top);
      check(side(300, 572) == ToolbarDock::Bottom);
      check(side(12, 250) == ToolbarDock::Left);
      check(side(788, 250) == ToolbarDock::Right);
      check(side(400, 300) == ToolbarDock::Floating);
      state.float_x = 350;
      state.float_y = 210;
      drag.cancel(state);
      check_equal(state.float_x, 36.f);
      check_equal(state.float_y, 96.f);
    }

    it("restores the exact slot when two contextual toolbars float and return in reverse order") {
      Box box(nullptr);
      auto* view = box.create("div");
      box.set_root(view);
      auto host = [&] { return view->append(box.create("div")); };
      ToolbarDockLayout docks{*view, *host(), *host(), *host(), *host(), *host()};
      auto* owner = host();
      auto* a = owner->append(box.create("div"));
      auto* b = owner->append(box.create("div"));
      auto* c = owner->append(box.create("div"));
      ToolbarPlacement first, second;
      first.home = second.home = owner;
      first.detach();
      second.detach();
      docks.place(*a, first);
      docks.place(*b, second);
      check_equal(docks.floating.child_count(), size_t(2));
      second.dock_back();
      docks.place(*b, second);
      first.dock_back();
      docks.place(*a, first);
      check_equal(owner->child_count(), size_t(3));
      check(owner->child_at(0) == a && owner->child_at(1) == b && owner->child_at(2) == c);
    }
  }

  group("Child command controls") {
    it("navigates interactive status labels without taking keys from a nested editor") {
      MotionFixture<StatusBarWidget> h("status", StatusBarWidget::ChildControls{});
      auto* group = h.host->append(h.box.create("div", "group"));
      for (auto id : {"first", "hidden", "disabled", "last"})
        group->append(h.box.create_widget<StatusItemWidget>("item", id, id))->focusable = true;
      auto* other = h.host->append(h.box.create("div", "editor"));
      other->focusable = true;
      h.box.get_by_id("hidden")->set_attribute("hidden", "true");
      h.box.get_by_id("disabled")->add_state("disabled");
      h.box.update();
      float w, height;
      check(!h.widget->measure_intrinsic_size(*h.host, 100, 100, w, height));
      check(!h.widget->add_field({"extra", "Text"}));
      auto key = [&](KeyCode code) { return h.widget->handle_event(Event::key_down(code), *h.host); };
      auto* first = h.box.get_by_id("first");
      auto* last = h.box.get_by_id("last");
      h.box.set_focus(first);
      check(key(KeyCode::Right) && h.box.focused_element() == last);
      check(key(KeyCode::Home) && h.box.focused_element() == first);
      check(key(KeyCode::Left) && h.box.focused_element() == last);
      h.box.set_focus(other);
      check(!key(KeyCode::Home) && h.box.focused_element() == other);
    }

    it("navigates nested vertical toolbar buttons and skips disabled or hidden items") {
      auto table = std::make_shared<DesktopCommands>();
      MotionFixture<CommandBarWidget> h("tools", CommandBarWidget::ChildControls{}, table);
      h.host->set_attribute("aria-orientation", "vertical");
      auto* group = h.host->append(h.box.create("div", "items"));
      for (auto id : {"first", "disabled", "hidden", "last"}) {
        group->append(h.box.create_widget<ButtonWidget>("button", id));
        table->define(id, {id, [] {}});
      }
      h.box.get_by_id("hidden")->set_attribute("hidden", "true");
      table->set_enabled("disabled", false);
      h.box.update();
      check(h.box.get_by_id("disabled")->widget_as<ButtonWidget>()->is_disabled());
      auto* first = h.box.get_by_id("first");
      auto* last = h.box.get_by_id("last");
      h.box.set_focus(first);
      check(!h.widget->handle_event(Event::key_down(KeyCode::Right), *h.host));
      check(h.widget->handle_event(Event::key_down(KeyCode::Down), *h.host));
      check(h.box.focused_element() == last);
      check(h.widget->handle_event(Event::key_down(KeyCode::Down), *h.host));
      check(h.box.focused_element() == first);
      table->set_enabled("disabled", true);
      check(h.widget->handle_event(Event::key_down(KeyCode::Down), *h.host));
      check(h.box.focused_element() == h.box.get_by_id("disabled"));
    }

    it("opens a child menu heading once on Down and preserves modified shortcuts") {
      auto table = std::make_shared<DesktopCommands>();
      MotionFixture<MenuBarWidget> h("menu", CommandBarWidget::ChildControls{}, table);
      auto* file = h.host->append(h.box.create_widget<ButtonWidget>("button", "file"));
      int opens = 0;
      table->define("file", {"File", [&] { ++opens; }});
      h.box.update();
      h.box.set_focus(file);
      auto key = Event::key_down(KeyCode::Down);
      check(h.widget->handle_event(key, *h.host));
      key.repeat = true;
      check(h.widget->handle_event(key, *h.host));
      key.mods = int(KeyMod::Control);
      check(!h.widget->handle_event(key, *h.host));
      check_equal(opens, 1);
    }
  }

  it("retargets a virtual disclosure without restarting on text refresh or animating hidden nodes") {
    MotionFixture<VirtualTreeWidget> h("desktop-virtual-tree");
    auto& tree = *h.widget;
    tree.set_nodes({{"root", "Root"}, {"child", "Child", 1}, {"leaf", "Leaf", 2}});
    auto stem = [&] {
      RenderCommandList out(graphics::RendererCapabilities{});
      tree.emit_render_commands(*h.host, out);
      for (const auto& cmd : out.commands())
        if (const auto* r = std::get_if<DrawRectCommand>(&cmd); r && r->width == 1.5f && r->y < 24)
          return r->height;
      return 0.f;
    };
    check_equal(stem(), 8.f);
    check(tree.set_expanded("child", true));
    check(!tree.needs_frame_update(*h.host));
    check(tree.set_expanded("root", true));
    check_equal(tree.visible_count(), 3);
    check(h.box.needs_animation_frame());
    h.tick(100);
    check_equal(stem(), 4.f);
    tree.set_label("root", "Updated");
    check(tree.set_expanded("root", false));
    check_equal(tree.visible_count(), 1);
    check_equal(stem(), 4.f);
    h.tick(100);
    check_equal(stem(), 6.f);
    h.tick(100);
    check_equal(stem(), 8.f);
    check(!tree.needs_frame_update(*h.host) && !h.box.needs_animation_frame());
    motion::set_reduced_motion(h.box, true);
    tree.set_expanded("root", true);
    check_equal(stem(), 0.f);
    check(!tree.needs_frame_update(*h.host));
  }

  it("uses the styled tree arrow track for both pointer and programmatic expansion") {
    MotionFixture<TreeWidget> h("tree");
    auto root = h.widget->add_node("root", "Root");
    h.widget->add_node("child", "Child", root.get());
    h.widget->expand("root");
    h.tick(100);
    RenderCommandList out(graphics::RendererCapabilities{});
    h.widget->emit_render_commands(*h.host, out);
    float angle = 0;
    for (const auto& cmd : out.commands())
      if (const auto* r = std::get_if<RotateCommand>(&cmd)) angle = r->degrees;
    check_equal(angle, 45.f);
    h.widget->handle_event(Event::mouse_down(12, 10), *h.host);
    check(!root->expanded && h.widget->needs_frame_update(*h.host));
    h.widget->remove_node("root");
    h.tick(200);
    check(!h.widget->needs_frame_update(*h.host) && !h.box.needs_animation_frame());
  }

  it("centers command and popup text within the clickable row") {
    auto table = std::make_shared<DesktopCommands>();
    table->define("run", {"Run", [] {}});
    using Item = CommandBarWidget::Item;
    MotionFixture<MenuBarWidget> h("desktop-menubar", table, std::vector<Item>{Item::popup("File", {"run"})});
    RenderCommandList out(graphics::RendererCapabilities{});
    h.widget->emit_render_commands(*h.host, out);
    h.widget->handle_event(Event::mouse_down(10, 8), *h.host);
    h.tick(200);
    h.widget->emit_overlay_commands(*h.host, out);
    int rows = 0;
    for (const auto& cmd : out.commands()) {
      if (const auto* text = std::get_if<DrawTextCommand>(&cmd)) {
        const float mid = text->text == "File" ? 60.f : 120.f + 4 + 16;
        check_equal(text->y + text->size / 2, mid);
        ++rows;
      }
    }
    check_equal(rows, 2);
  }

  it("fades the popup once and releases input immediately when dismissed") {
    auto table = std::make_shared<DesktopCommands>();
    table->define("run", {"Run", [] {}});
    using Item = CommandBarWidget::Item;
    MotionFixture<MenuBarWidget> h("desktop-menubar", table, std::vector<Item>{Item::popup("File", {"run"})});
    h.widget->handle_event(Event::mouse_down(10, 8), *h.host);
    check(h.widget->has_overlay() && h.widget->needs_frame_update(*h.host));
    h.tick(100);
    check_equal(h.overlay_alpha(), .5f);
    check_equal(h.overlay_alpha(), .5f);
    h.widget->handle_event(Event::key_down(KeyCode::Escape), *h.host);
    check(!h.widget->wants_mouse_capture() && !h.widget->needs_frame_update(*h.host));
    h.tick(10);
    check(!h.box.needs_animation_frame());
  }

  it("finishes a dialog reveal on reduced motion while retaining modal input") {
    MotionFixture<DialogWidget> h("desktop-dialog");
    h.widget->show();
    h.tick(50);
    check_equal(h.overlay_alpha(), .25f);
    h.widget->show();
    h.tick(50);
    check_equal(h.overlay_alpha(), .5f);
    motion::set_reduced_motion(h.box, true);
    h.tick(1);
    check_equal(h.overlay_alpha(), 1.f);
    check(!h.box.needs_animation_frame() && h.box.capturing_element() == h.host);
    h.widget->hide();
    check(!h.box.capturing_element());
  }

  it("stops toolbar hover motion at rest and ignores repeated pointer moves") {
    auto table = std::make_shared<DesktopCommands>();
    table->define("run", {"Run", [] {}});
    using Item = CommandBarWidget::Item;
    MotionFixture<CommandBarWidget> h("desktop-toolbar", table, std::vector<Item>{Item::button("run")});
    h.widget->handle_event(Event::mouse_move(10, 10), *h.host);
    h.tick(100);
    check(h.widget->needs_frame_update(*h.host));
    h.widget->handle_event(Event::mouse_move(11, 10), *h.host);
    h.tick(100);
    check(!h.widget->needs_frame_update(*h.host) && !h.box.needs_animation_frame());
  }

  it("uses the same overlay transition for standalone menus and toolbar dropdowns") {
    MotionFixture<MenuWidget> menu("menu");
    menu.widget->add_item("open", "Open");
    menu.widget->show(10, 10);
    menu.tick(100);
    check_equal(menu.overlay_alpha(), .5f);
    menu.widget->hide();
    menu.tick(1);
    check(!menu.box.needs_animation_frame());

    MotionFixture<ToolbarWidget> tools("toolbar");
    tools.widget->add_dropdown("file", "File", {{"save", "Save"}});
    RenderCommandList out(graphics::RendererCapabilities{});
    tools.widget->emit_render_commands(*tools.host, out);
    tools.widget->set_open_dropdown("file");
    tools.tick(100);
    check_equal(tools.overlay_alpha(), .5f);
    tools.widget->set_open_dropdown("");
    tools.tick(1);
    check(!tools.box.needs_animation_frame());
  }

  it("retargets a desktop tab indicator and settles on the last tab") {
    MotionFixture<TabsWidget> h("tabs");
    auto& tabs = *h.widget;
    tabs.add_tab("One", "one");
    tabs.add_tab("Two", "two");
    auto indicator = [&] {
      RenderCommandList out(graphics::RendererCapabilities{});
      tabs.emit_render_commands(*h.host, out);
      float x = -1;
      for (const auto& cmd : out.commands())
        if (const auto* r = std::get_if<DrawRectCommand>(&cmd); r && r->height == 3) x = r->x;
      return x;
    };
    const auto left = indicator();
    check(left >= 0 && !tabs.needs_frame_update(*h.host));
    tabs.set_active_index(1);
    (void)indicator();
    h.tick(100);
    const float middle = indicator();
    check(middle > left);
    tabs.set_active_index(0);
    check_equal(indicator(), middle);
    h.tick(100);
    check(indicator() > left && indicator() < middle);
    h.tick(100);
    check_equal(indicator(), left);
    check(!h.box.needs_animation_frame());
  }

  it("delays only transient list highlights and cancels stale rows") {
    MotionFixture<ListViewWidget> h("desktop-list");
    auto& list = *h.widget;
    list.set_hover_delay(30);
    list.set_items({{"a", "A"}, {"b", "B"}, {"c", "C"}, {"d", "D"}});
    std::string hovered;
    list.set_render_item([&](const auto& item, float, float, float, float,
                             bool hover, bool, RenderCommandList&) { if (hover) hovered = item.id; });
    auto paint = [&] {
      hovered.clear();
      RenderCommandList out(graphics::RendererCapabilities{});
      list.emit_render_commands(*h.host, out);
      return hovered;
    };
    auto move = [&](float y) { list.handle_event(Event::mouse_move(10, y), *h.host); };
    paint();
    move(10);
    h.tick(1000);
    check(paint().empty());
    move(50);
    h.tick(16);
    move(55);
    h.tick(16);
    check(paint().empty());
    h.tick(16);
    check(paint() == "b" && !list.needs_frame_update(*h.host));
    move(90);
    check(paint().empty());
    Event leave{};
    leave.type = EventType::MouseLeave;
    list.handle_event(leave, *h.host);
    h.tick(50);
    check(paint().empty() && !list.needs_frame_update(*h.host));
    move(10);
    list.handle_event(Event::mouse_wheel(10, 10, 0, -1), *h.host);
    check(paint() == "b" && !list.needs_frame_update(*h.host));
    move(50);
    list.handle_event(Event::mouse_down(10, 50), *h.host);
    check_equal(list.selected_index(), 2);
    check(!list.needs_frame_update(*h.host));
  }

  it("keeps list scrolling immediate and skips offscreen reorder motion") {
    MotionFixture<ListViewWidget> h("desktop-list");
    auto& list = *h.widget;
    std::vector<ListViewWidget::Item> rows{{"a", "A"}, {"b", "B"}, {"c", "C"}, {"d", "D"}, {"e", "E"}};
    list.set_items(rows);
    RenderCommandList out(graphics::RendererCapabilities{});
    list.emit_render_commands(*h.host, out);
    std::swap(rows[3], rows[4]);
    list.set_items(rows);
    check(!list.needs_frame_update(*h.host));
    std::swap(rows[0], rows[1]);
    list.set_items(rows);
    check(list.needs_frame_update(*h.host));
    list.handle_event(Event::mouse_wheel(10, 10, 0, -1), *h.host);
    h.tick(1);
    check(!list.needs_frame_update(*h.host) && !h.box.needs_animation_frame());
  }

  it("picks moving list rows, retargets from their painted positions and skips text-only refresh") {
    MotionFixture<ListViewWidget> h("desktop-list");
    auto& list = *h.widget;
    float a_y = -1;
    list.set_render_item([&](const ListViewWidget::Item& item, float, float y, float, float,
                             bool, bool, RenderCommandList&) { if (item.id == "a") a_y = y; });
    auto paint = [&] {
      RenderCommandList out(graphics::RendererCapabilities{});
      list.emit_render_commands(*h.host, out);
      return a_y;
    };
    list.set_items({{"a", "A"}, {"b", "B"}, {"c", "C"}});
    check_equal(paint(), 0.f);
    list.set_items({{"b", "B"}, {"a", "A"}, {"c", "C"}});
    h.tick(50);
    check_equal(paint(), 10.f);
    list.handle_event(Event::mouse_down(10, 15), *h.host);
    check_equal(list.selected_index(), 1);
    list.set_items({{"b", "B"}, {"a", "New A"}, {"c", "C"}});
    h.tick(50);
    check_equal(paint(), 20.f);
    list.set_items({{"a", "New A"}, {"b", "B"}, {"c", "C"}});
    check_equal(paint(), 20.f);
    h.tick(100);
    check_equal(paint(), 10.f);
    h.tick(100);
    check_equal(paint(), 0.f);
    check(!h.box.needs_animation_frame());
    list.set_items({{"d", "D"}, {"b", "B"}, {"c", "C"}});
    check(!list.needs_frame_update(*h.host));
  }

  it("preflights all desktop tags before changing a registry") {
    auto registry = components::standard_registry();
    check(!registry.contains("desktop-toolbar"));
    check(!registry.register_element("desktop-splitter"));
    auto error = components::register_desktop_controls(registry);
    check(error.code == WidgetRegistryErrorCode::DuplicateTag);
    check(!registry.contains("desktop-toolbar") && !registry.contains("desktop-field"));
    check(registry.contains("tree") && registry.contains("desktop-splitter"));
  }

  it("mounts one host per desktop control using typed XML model children") {
    auto registry = components::standard_registry();
    auto table = std::make_shared<DesktopCommands>();
    int saves = 0;
    table->define("save", {"Save", [&] { ++saves; }});
    check(!components::register_desktop_controls(registry, table));
    check(registry.contains("desktop-popup-menu") && registry.contains("desktop-toolbar-grip"));
    const auto compiled = compile_ui_xml(R"(
      <ui name="Desktop"><main>
        <desktop-menubar id="menu"><desktop-menu label="File">
          <desktop-action command="save"/>
        </desktop-menu></desktop-menubar>
        <desktop-toolbar id="tools"><desktop-action command="save"/></desktop-toolbar>
        <desktop-command-bar id="commands"><desktop-action command="save"/></desktop-command-bar>
        <desktop-menu id="popup" label="File"><desktop-action command="save"/></desktop-menu>
        <desktop-rebar id="bands"><desktop-band name="edit" size="180">
          <desktop-action command="save"/></desktop-band></desktop-rebar>
        <desktop-virtual-tree id="files" value="code" row-height="20">
          <desktop-node value="src"><desktop-node value="code" label="code.cpp"/></desktop-node>
        </desktop-virtual-tree>
        <desktop-splitter id="divider" orientation="vertical" target="next"/>
        <desktop-virtual-list id="list" row-height="18"/>
        <desktop-list id="changes"><desktop-list-item value="a" selected="true"/>
          <desktop-list-item value="b" label="Other"/></desktop-list>
        <desktop-dialog id="confirm" title="Save changes?" type="confirm"/>
        <desktop-status id="status"><desktop-field name="message" label="Ready"/>
          <desktop-field name="count" size="64"/></desktop-status>
      </main></ui>)", registry, {});
    check(static_cast<bool>(compiled));
    if (!compiled) return;
    Box box(nullptr);
    auto mounted = UiDocumentInstantiator::instantiate(box, *compiled.program, registry);
    check(static_cast<bool>(mounted));
    if (!mounted) return;
    auto* tools = box.get_by_id("tools");
    auto* bar = tools->widget_as<CommandBarWidget>();
    check(bar && &bar->commands() == table.get());
    check_equal(tools->child_count(), size_t(0));
    check(box.get_by_id("commands")->widget_as<CommandBarWidget>() != nullptr);
    auto* menu = box.get_by_id("menu");
    check(menu && menu->widget);
    check_equal(std::string(menu->widget->type_name()), std::string("MenuBarWidget"));
    check(menu->widget_as<MenuBarWidget>() != nullptr);
    check(box.get_by_id("popup")->widget_as<MenuBarWidget>() != nullptr);
    check_equal(box.get_by_id("bands")->widget_as<ReBarWidget>()->bands()[0].width, 180.f);
    auto* tree = box.get_by_id("files")->widget_as<VirtualTreeWidget>();
    check_equal(tree->visible_count(), 2);
    check_equal(tree->selection(), std::string("code"));
    check(box.get_by_id("divider")->widget_as<SplitterWidget>() != nullptr);
    check(box.get_by_id("list")->widget_as<VirtualizedListWidget>() != nullptr);
    auto* changes = box.get_by_id("changes")->widget_as<ListViewWidget>();
    check(changes && changes->selected_index() == 0);
    auto* dialog = box.get_by_id("confirm")->widget_as<DialogWidget>();
    check(dialog && !dialog->is_visible());
    box.set_focus(tools);
    std::string answer;
    dialog->on_action([&](const std::string& id) { answer = id; });
    dialog->show();
    check(box.capturing_element() == box.get_by_id("confirm"));
    auto enter = Event::key_down(KeyCode::Enter);
    box.dispatch_event(enter);
    check_equal(answer, std::string("ok"));
    check(!dialog->is_visible() && !box.capturing_element());
    check(box.focused_element() == tools);
    auto* status = box.get_by_id("status")->widget_as<StatusBarWidget>();
    check_equal(status->fields()[1].width, 64.f);
    check(!status->set_text("message", "Ready"));
    check(status->set_text("message", "Saved"));
    check(!status->add_field({"count", "Duplicate"}));
    tools->set_layout_bounds(0, 0, 300, 32);
    bar->handle_event(Event::mouse_down(5, 15), *tools);
    table->set_enabled("save", false);
    bar->handle_event(Event::mouse_up(5, 15), *tools);
    check_equal(saves, 0);
    table->set_enabled("save", true);
    bar->handle_event(Event::mouse_down(5, 15), *tools);
    bar->handle_event(Event::mouse_up(5, 15), *tools);
    check_equal(saves, 1);
    auto* menus = menu->widget_as<MenuBarWidget>();
    menus->handle_event(Event::key_down(KeyCode::Down), *menu);
    check(menus->has_overlay());
    menus->handle_event(Event::key_down(KeyCode::Enter), *menu);
    check_equal(saves, 2);
    check(!menus->has_overlay());
  }

  it("rejects malformed model children, unknown selection and duplicate fields") {
    auto registry = WidgetRegistry::elements();
    check(!components::register_desktop_controls(registry));
    check(!compile_ui_xml(R"(<ui name="Bad"><desktop-toolbar><desktop-field name="bad"/>
        </desktop-toolbar></ui>)", registry, {}));
    check(!compile_ui_xml(R"(<ui name="Bad"><desktop-menu label="File"><desktop-action/>
        </desktop-menu></ui>)", registry, {}));
    check(!compile_ui_xml(R"(<ui name="Bad"><desktop-virtual-tree row-height="wrong"/>
        </ui>)", registry, {}));
    UiNodeDefinition model;
    model.tag = "desktop-virtual-tree";
    model.properties["value"] = std::string("absent");
    check(!registry.create(model));
    model.tag = "desktop-status";
    model.properties.clear();
    UiNodeDefinition field;
    field.tag = "desktop-field";
    field.properties["name"] = std::string("same");
    model.children = {field, field};
    check(!registry.create(model));
  }

  it("binds a bounded pool of list rows, refreshes it and can clear an empty list") {
    Box box(nullptr);
    auto* host = box.create_widget<VirtualizedListWidget>("desktop-virtual-list", "list");
    host->set_layout_bounds(0, 0, 200, 60);
    auto* list = host->widget_as<VirtualizedListWidget>();
    int created = 0, bound = 0, last = -1;
    list->set_create_row_fn([&] { ++created; return box.create("div"); });
    list->set_bind_row_fn([&](Element*, int index) { ++bound; last = index; });
    list->set_row_height(20);
    list->set_item_count(50000);
    RenderCommandList out(graphics::RendererCapabilities{});
    list->emit_render_commands(*host, out);
    check_equal(created, 4);
    check_equal(bound, 4);
    list->scroll_to(25000);
    list->emit_render_commands(*host, out);
    check_equal(last, 25003);
    check_equal(created, 4);
    list->refresh();
    list->emit_render_commands(*host, out);
    check_equal(bound, 12);
    list->set_item_count(0);
    list->scroll_to(1);
    list->emit_render_commands(*host, out);
    check_equal(host->child_count(), size_t(0));
  }

  it("navigates popups, skips separators and disabled actions, and closes on outside press") {
    auto table = std::make_shared<DesktopCommands>();
    int hits = 0;
    table->define("disabled", {"Disabled", [&] { hits += 100; }, false});
    table->define("run", {"Run", [&] { ++hits; }});
    using Item = CommandBarWidget::Item;
    Element host(Symbol("main"));
    host.set_layout_bounds(0, 0, 300, 32);
    MenuBarWidget menu(table, {Item::popup("File", {"disabled", "", "run"}),
                               Item::popup("Other", {"run"})});
    menu.bind_host_element(&host);
    menu.handle_event(Event::key_down(KeyCode::Down), host);
    menu.handle_event(Event::key_down(KeyCode::Enter), host);
    check_equal(hits, 1);
    menu.handle_event(Event::key_down(KeyCode::Down), host);
    menu.handle_event(Event::key_down(KeyCode::Right), host);
    table->set_enabled("run", false);
    menu.handle_event(Event::key_down(KeyCode::Enter), host);
    check_equal(hits, 1);
    menu.handle_event(Event::key_down(KeyCode::Escape), host);
    check(!menu.wants_mouse_capture());
    table->set_enabled("run", true);
    menu.handle_event(Event::mouse_down(6, 8), host);
    menu.handle_event(Event::mouse_up(6, 8), host);
    check(menu.wants_mouse_capture());
    RenderCommandList out(graphics::RendererCapabilities{});
    menu.emit_overlay_commands(host, out);
    menu.handle_event(Event::mouse_down(8, 90), host);
    menu.handle_event(Event::mouse_up(8, 90), host);
    check_equal(hits, 2);
    check(!menu.has_overlay());
    menu.handle_event(Event::mouse_down(6, 8), host);
    menu.handle_event(Event::mouse_down(450, 220), host);
    check(!menu.wants_mouse_capture());
  }

  it("captures band drag, reorder and resize independently of command clicks") {
    auto table = std::make_shared<DesktopCommands>();
    int hits = 0;
    table->define("run", {"Run", [&] { ++hits; }});
    Element host(Symbol("main"));
    host.set_layout_bounds(0, 0, 400, 32);
    ReBarWidget rebar(table);
    rebar.bind_host_element(&host);
    auto run = CommandBarWidget::Item::button("run");
    check(rebar.add_band({"a", {run}, 120}));
    check(rebar.add_band({"b", {run}, 120}));
    check(!rebar.add_band({"a", {run}, 120}));
    rebar.handle_event(Event::mouse_down(4, 8), host);
    check(rebar.wants_mouse_capture());
    rebar.handle_event(Event::mouse_up(180, 8), host);
    check_equal(rebar.bands()[0].id, std::string("b"));
    rebar.handle_event(Event::mouse_down(118, 8), host);
    rebar.handle_event(Event::mouse_move(148, 8), host);
    rebar.handle_event(Event::mouse_up(148, 8), host);
    check_equal(rebar.bands()[0].width, 150.f);
    check_equal(hits, 0);
    rebar.handle_event(Event::mouse_down(20, 8), host);
    rebar.handle_event(Event::mouse_up(20, 8), host);
    check_equal(hits, 1);
    check(!rebar.wants_mouse_capture());
    ReBarWidget lower(table);
    check(rebar.dock_band(0, lower));
    check_equal(lower.bands()[0].id, std::string("b"));
    check_equal(lower.bands()[0].width, 150.f);
    check_equal(rebar.bands().size(), size_t(1));
  }

  it("respects focused input, view overrides, disabled state and single press shortcuts") {
    int saves = 0;
    DesktopCommands window, view;
    const auto ctrl = int(KeyMod::Control);
    DesktopCommands::Command save{"Save", [&] { ++saves; }, true, false, {KeyCode::S, ctrl, "Ctrl+S"}};
    check(window.define("save", save));
    check(!window.define("other", save));
    check(!window.define("save", {"Copy", [] {}}));
    check(view.define("save", {"Save view", [&] { saves += 10; }, false}));
    auto event = Event::key_down(KeyCode::S, ctrl);
    check(window.dispatch_shortcut(event, &view));
    check(event.handled);
    check_equal(saves, 0);
    check(!window.dispatch_shortcut(event));
    view.set_enabled("save", true);
    event = Event::key_down(KeyCode::S, ctrl);
    check(window.dispatch_shortcut(event, &view));
    check_equal(saves, 10);
    event = Event::key_down(KeyCode::S, ctrl, true);
    check(window.dispatch_shortcut(event));
    check_equal(saves, 10);
    event = Event::key_down(KeyCode::S, ctrl | int(KeyMod::CapsLock));
    check(window.dispatch_shortcut(event));
    check_equal(saves, 11);
  }

  it("indexes only expanded nodes and paints just the scrolled viewport") {
    VirtualTreeWidget tree;
    Element host(Symbol("main"));
    host.set_layout_bounds(0, 0, 300, 72);
    tree.bind_host_element(&host);
    std::vector<VirtualTreeWidget::Node> nodes{{"root", "Root", 0, true}};
    for (int n = 0; n < 10000; ++n) nodes.push_back({std::to_string(n), "File", 1});
    check(tree.set_nodes(std::move(nodes)));
    check(!tree.set_nodes({{"bad", "Bad", 1}}));
    check(!tree.set_nodes({{"a", "A"}, {"a", "B"}}));
    check_equal(tree.visible_count(), 10001);
    int paints = 0;
    std::string first;
    tree.set_row_painter([&](const Element&, RenderCommandList&, const VirtualTreeWidget::Row& r) {
      if (paints++ == 0) first = r.node.id;
    });
    RenderCommandList out(graphics::RendererCapabilities{});
    tree.handle_event(Event::mouse_wheel(10, 10, 0, -9000), host);
    tree.emit_render_commands(host, out);
    check_equal(paints, 3);
    check_equal(first, std::string("8999"));
    tree.handle_event(Event::key_down(KeyCode::End), host);
    check_equal(tree.selection(), std::string("9999"));
    check(tree.set_expanded("root", false));
    check_equal(tree.visible_count(), 1);
    check_equal(tree.selection(), std::string("root"));
    check_equal(tree.scroll_y(), 0.f);
    tree.handle_event(Event::key_down(KeyCode::Right), host);
    tree.handle_event(Event::key_down(KeyCode::Right), host);
    check_equal(tree.selection(), std::string("0"));
  }
}
