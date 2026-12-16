#include "application.hpp"
#include <gUIkits/widgets/checkbox_widget.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/widgets/slider_widget.h>
#include <gUIkits/widgets/tabs_widget.h>
#include <gUIkits/widgets/splitter_widget.h>

namespace toadstudio {
namespace {

void require(bool okay, const char *reason) {
  if (!okay)
    throw std::runtime_error(reason);
}

void verify(GCanvasWindowHost &host, App &app, Project &project, const fs::path &preferences,
            const fs::path &project_path) {
  const auto pump = [&] {
    app.frame(Clock::now());
    if (const auto frame = host.pump_once(0); !frame)
      throw std::runtime_error(frame.error.message);
    app.after_frame(Clock::now());
    if (const auto frame = host.pump_once(0); !frame)
      throw std::runtime_error(frame.error.message);
  };
  const auto dispatch = [&](Event event) {
    require(static_cast<bool>(host.application().dispatch_event(event)), "Native input failed");
  };
  const auto click = [&](float x, float y) {
    dispatch(Event::mouse_move(x, y));
    dispatch(Event::mouse_down(x, y));
    dispatch(Event::mouse_up(x, y));
    pump();
  };
  const auto fill = [&](Field field, std::string text, bool select = false) {
    const auto r = app.view.fields()[field].area;
    require(r.w > 0, "Expected field is hidden");
    click(r.x + 7, r.y + 8);
    if (select)
      dispatch(Event::key_down(KeyCode::A, static_cast<int>(KeyMod::Control)));
    dispatch(Event::text_input(std::move(text)));
    pump();
  };

  pump();
  require(app.view.fields()[CodePane].area.w == 0 && project.state.selection.id == "sld_1" &&
              app.view.fields()[PaletteSearch].area.w > 0, "Visual workspace did not mount");
  require(project.state.live && !app.preview_box(), "Startup preview opened before the workbench rendered");
  pump();
  require(app.preview_box(), "Startup preview did not open after layout");
  auto *slider = app.preview_box()->get_by_id("sld_1");
  auto *check = app.preview_box()->get_by_id("vsync");
  require(slider && slider->widget_as<SliderWidget>() && slider->widget_as<SliderWidget>()->value() == 50 &&
              check && check->widget_as<CheckboxWidget>(), "Game Settings controls did not mount");
  project.toggle_live();
  pump();
  require(!app.preview_box(), "Startup preview did not close");
  auto &box = host.application().box();
  const auto canvas_bounds = [&]() -> Rect {
    RenderCommandList commands(box.renderer_capabilities());
    app.paint(*box.get_by_id("workbench"), commands);
    for (const auto &command : commands.commands()) {
      if (const auto *rect = std::get_if<DrawRectCommand>(&command);
          rect && rect->stroke.type == Paint::Type::Solid && rect->stroke.color == rgb(0x333941))
        return {rect->x, rect->y, rect->width, rect->height};
    }
    throw std::runtime_error("The design canvas did not paint");
  };
  const auto selection_bounds = [&]() -> Rect {
    RenderCommandList commands(box.renderer_capabilities());
    app.paint(*box.get_by_id("workbench"), commands);
    for (const auto &command : commands.commands()) {
      if (const auto *rect = std::get_if<DrawRectCommand>(&command);
          rect && rect->stroke.type == Paint::Type::Solid && rect->stroke.color == rgb(cyan) &&
          std::abs(rect->stroke_width - 1.6f) < .01f)
        return {rect->x, rect->y, rect->width, rect->height};
    }
    throw std::runtime_error("The selected widget did not paint its outline");
  };
  const auto canvas_text = [&](std::string_view caption, float min_y = 0) -> DrawTextCommand {
    RenderCommandList commands(box.renderer_capabilities());
    app.paint(*box.get_by_id("workbench"), commands);
    for (const auto &command : commands.commands()) {
      const auto *text = std::get_if<DrawTextCommand>(&command);
      if (text && text->text == caption && text->y >= min_y)
        return *text;
    }
    throw std::runtime_error("Missing caption " + std::string(caption));
  };
  const auto click_caption = [&](std::string_view caption, float min_y = 0) {
    const auto label = canvas_text(caption, min_y);
    click(label.x + 3, label.y + label.size / 2);
  };
  // Allow native fields to lay out after the preview hands back the canvas.
  pump();
  const auto game = canvas_bounds();
  {
    // The last child in a flex column has no "after" sibling. It must still move on blank canvas.
    const auto before = selection_bounds();
    const auto source = project.active().source;
    const float x = before.x + 40, y = before.y + before.h / 2;
    dispatch(Event::mouse_down(x, y));
    dispatch(Event::mouse_move(x + 96, y + 80));
    pump();
    const auto ghost = selection_bounds();
    require(project.active().source == source && std::abs(ghost.x - before.x - 96) < 1 &&
            std::abs(ghost.y - before.y - 80) < 1, "Drag preview did not follow the pointer");
    dispatch(Event::mouse_up(x + 96, y + 80));
    pump();
    const auto moved = selection_bounds();
    require(std::abs(moved.x - before.x - 96) <= 1 && std::abs(moved.y - before.y - 80) <= 1 &&
            std::abs(moved.w - before.w) < 1 && std::abs(moved.h - before.h) < 1,
            "Dropping Volume onto blank Game Settings canvas did not move the slider");
    const auto saved = project.active().source;
    Project reopened(project.snapshot());
    Preview player(reopened, {}, false);
    if (const auto error = player.open(reopened.state.selection.doc); !error.empty()) throw std::runtime_error(error);
    if (const auto error = player.pump(0); !error.empty()) throw std::runtime_error(error);
    auto &runtime = *player.box();
    auto *volume = runtime.get_by_id("sld_1");
    const auto track = gUIkits::detail::css_render_world_bounds(volume);
    require(std::abs(track.x - volume->absolute_x() - 96) < 1 &&
            std::abs(track.y - volume->absolute_y() - 80) < 1,
            "The F9 preview lost the widget offset on reopening");
    auto down = Event::mouse_down(track.x + track.width * .75f, track.y + track.height / 2);
    auto up = Event::mouse_up(down.x, down.y);
    runtime.dispatch_event(down);
    runtime.dispatch_event(up);
    require(std::abs(volume->widget_as<SliderWidget>()->value() - 75) < 1,
            "F9 hit testing did not follow the translated slider");
    player.close();
    project.state.zoom = 90;
    app.repaint();
    pump();
    const auto zoomed = selection_bounds();
    const auto sx = zoomed.x + 30, sy = zoomed.y + 10;
    dispatch(Event::mouse_down(sx, sy));
    dispatch(Event::mouse_move(sx + 27, sy));
    dispatch(Event::mouse_up(sx + 27, sy));
    pump();
    require(widget_offset(project.selected()).x == 126 &&
            std::abs(selection_bounds().x - zoomed.x - 27) < 1 &&
            project.restore(true) && project.active().source == saved,
            "Re-dragging the moved widget at 90% zoom used the wrong coordinate space");
    project.state.zoom = 100;
    app.view.synchronize_selection();
    app.repaint();
    pump();
    fill(WidgetX, "60");
    dispatch(Event::key_down(KeyCode::Enter));
    pump();
    fill(WidgetY, "300");
    dispatch(Event::key_down(KeyCode::Enter));
    pump();
    const auto positioned = selection_bounds();
    require(std::abs(positioned.x - game.x - 1 - 60) < 1 &&
            std::abs(positioned.y - game.y - 33 - 300) < 1, "Inspector X/Y did not position the widget");
    click_caption("Reset position");
    const auto reset = selection_bounds();
    require(!project.selected().attribute("offsetX") && !project.selected().attribute("offsetY") &&
            std::abs(reset.x - before.x) < 1 && std::abs(reset.y - before.y) < 1,
            "Reset position did not restore the flex slot");
    require(project.restore(true) && project.restore(true) && project.restore(true) &&
            project.active().source == saved, "Inspector undo did not restore the drag");
    require(project.restore(true) && project.active().source == source, "Widget move did not undo");
    app.view.synchronize_selection();
    app.repaint();
    pump();
  }
  fill(WidgetWidth, "280");
  require(box.focused_element() == box.get_by_id("widget-width"),
          "Widget width did not receive focus");
  dispatch(Event::key_down(KeyCode::Enter));
  pump();
  require(std::string(widget_classes(project.selected())).find("w-[280px]") != std::string::npos,
          "Inspector dimensions did not resize the slider");
  click_caption("Show value");
  require(prop(project.selected(), "showValue") == "false", "Show value did not update XML");
  fill(PropertyValue, "Sound level", true);
  dispatch(Event::key_down(KeyCode::Enter));
  pump();
  require(prop(project.selected(), "text") == "Sound level", "Slider rename failed");
  click_caption("Code");
  require(app.view.fields()[CodePane].area.w > 0 && app.view.code_text().find("Sound level") != std::string::npos,
          "Code mode did not reflect the edited slider");
  click_caption("Visual");
  const auto button = canvas_text("Button");
  dispatch(Event::mouse_down(button.x + 2, button.y + 5));
  dispatch(Event::mouse_move(game.x + 90, game.bottom() - 100));
  dispatch(Event::mouse_up(game.x + 90, game.bottom() - 100));
  pump();
  require(widget_kind(project.selected()) == "Button" && project.restore(true),
          "Dragging a palette button onto Game Settings failed");
  {
    // Exercise the catalog and inspector through the same paths as pointer input.
    const auto game_doc = project.state.selection.doc;
    require(game_doc == "GameSettings.ui.xml", "Wrong starting fixture for the catalog test");
    const auto before_catalog = project.active().source;
    const auto header_point = [&](const char *name, int index = -1) {
      const auto shell = canvas_bounds();
      const auto zoom = project.state.zoom / 100.f;
      const auto scale = std::clamp(shell.w / zoom / 720.f, .76f, 1.f) * zoom;
      RenderCommandList commands(box.renderer_capabilities());
      DesignSurface design;
      auto &layout = design.draw(project, game_doc, 0, 0, (shell.w - 2 * zoom) / scale,
                                 (shell.h - 34 * zoom) / scale, scale, commands);
      auto *element = layout.get_by_id(name);
      require(element && element->is_visible(), "Header is missing from the canvas");
      float offset = element->width() / 2;
      if (index >= 0) {
        const auto widths = element->widget_as<TabsWidget>()->header_widths(*element);
        offset = widths.at(index) / 2;
        for (int i = 0; i < index; ++i) offset += widths[i];
      }
      return std::make_pair(shell.x + zoom + (element->absolute_x() + offset) * scale,
                            shell.y + 33 * zoom + (element->absolute_y() + element->height() / 2) * scale);
    };
    project.select(game_doc, "main");
    app.view.synchronize_selection();
    click_caption("DaisyUI");
    require(project.state.catalog == Catalog::Daisy, "DaisyUI catalog did not activate");
    click_caption("Button");
    require(widget_catalog(project.selected()) == Catalog::Daisy, "DaisyUI button lost its kit");
    click_caption("primary  ›");
    click_caption("md  ›");
    click_caption("dark  ›");
    require(std::string_view(project.selected().attribute("variant").value()) == "secondary" &&
            std::string_view(project.selected().attribute("size").value()) == "lg" &&
            document_theme(project.root(game_doc), Catalog::Daisy) == "light",
            "Theme, button variant or size did not reach XML");
    click_caption("shadcn");
    click_caption("Tabs");
    require(widget_kind(project.selected()) == "Tabs", "Tabs insertion failed");
    click_caption("Set start");
    require(project.active_page(project.selected(), false) == project.node(game_doc, "tabsPage2"),
            "Inspector did not set the initial page");
    click_caption("Tab 2", 100);
    require(project.state.selection.id == "tabsPage2", "Inspector did not select the second tab");
    project.state.zoom = 90;
    app.repaint();
    pump();
    const auto [first_x, first_y] = header_point("tabs__bar", 0);
    const auto before_navigation = project.revision;
    click(first_x, first_y);
    require(project.state.selection.id == "tabsPage1" && project.revision == before_navigation &&
            project.active_page(project.selected().parent(), false) == project.node(game_doc, "tabsPage2"),
            "Canvas tab click changed the saved start page or missed its zoomed target");
    const auto [second_x, second_y] = header_point("tabs__bar", 1);
    const auto source = canvas_text("Button");
    dispatch(Event::mouse_down(source.x + 2, source.y + 4));
    dispatch(Event::mouse_move(second_x, second_y));
    dispatch(Event::mouse_up(second_x, second_y));
    pump();
    require(widget_catalog(project.selected()) == Catalog::Shadcn &&
                project.selected().parent() == project.node(game_doc, "tabsPage2"),
            "Nested insertion did not preserve the selected page");
    auto fixture = project.snapshot();
    for (int i = 0; i < 7; ++i) require(project.restore(true), "Catalog undo failed");
    require(before_catalog == project.active().source, "Catalog changes did not undo cleanly");
    project.state.zoom = 100;
    project.select(game_doc, "main");
    app.view.synchronize_selection();
    app.repaint();
    pump();
    click_caption("Accordion");
    const auto [section_x, section_y] = header_point("accordionPage2__toggle");
    click(section_x, section_y);
    require(project.state.selection.id == "accordionPage2", "Accordion header did not select its page");
    project.select(game_doc, "main");
    require(project.active_page(project.node(game_doc, "accordion"), true) ==
                project.node(game_doc, "accordionPage2") && project.restore(true),
            "Leaving an accordion reset its visible section");
    project.select(game_doc, "sld_1");
    app.view.synchronize_selection();
    click_caption("Native");

    Project trial(std::move(fixture));
    const auto nested_id = trial.state.selection.id;
    const auto add = [&](Catalog kit, std::string kind, std::string parent) {
      trial.state.catalog = kit;
      for (const auto &group : trial.catalog())
        for (const auto &entry : group.at("items"))
          if (entry.value("kind", "") == kind) {
            require(trial.insert(entry, {game_doc, parent}), "Could not insert catalog item");
            return trial.state.selection.id;
          }
      throw std::runtime_error("Missing catalog item " + kind);
    };
    DesignSurface designer;
    RenderCommandList frame(box.renderer_capabilities());
    auto &mounted = designer.draw(trial, game_doc, 0, 0, 760, 480, 1, frame);
    auto *nested = mounted.get_by_id(nested_id);
    require(nested && nested->width() > 0 && nested->height() > 0 &&
            mounted.get_by_id("tabs__bar")->widget_as<TabsWidget>()->active_index() == 1 &&
            mounted.get_by_id("button")->has_class("btn-secondary") &&
            !frame.commands().empty(), "Canvas did not mount the saved mixed catalog tree");
    const auto split = add(Catalog::Native, "SplitView", "main");
    const auto accordion = add(Catalog::Shadcn, "Accordion", split + "Page1");
    const auto collapsible = add(Catalog::Daisy, "Collapsible", split + "Page2");
    const auto dialog = add(Catalog::Shadcn, "Dialog", "main");
    const auto drawer = add(Catalog::Daisy, "Drawer", "main");
    const auto scroll = add(Catalog::Native, "ScrollArea", "main");
    for (const auto kit : {Catalog::Daisy, Catalog::Shadcn})
      for (auto kind : {"Label", "Badge", "Alert", "Progress", "Input", "Checkbox", "Slider",
                        "Switch", "Select", "Card", "Sidebar", "GroupBox", "Grid"})
        add(kit, kind, scroll);
    for (const auto kit : {Catalog::Daisy, Catalog::Shadcn}) {
      for (const auto kind : {"SettingRow", "SectionHeader", "SignInForm", "ActionRow", "LoadingState"}) {
        const auto previous = trial.active().source;
        const auto id = add(kit, kind, scroll);
        auto children = widgets(trial.selected());
        require(children.size() == (std::string_view(kind) == "SignInForm" ? 3 : 2),
                "Starter block has the wrong number of controls");
        for (auto child : children)
          require(widget_catalog(child) == kit && child.attribute("id"), "Unthemed or unnamed block child");
        require(trial.restore(true) && trial.active().source == previous && trial.restore(false) &&
                trial.node(game_doc, id), "Starter block was not one undoable change");
      }
    }
    Preview preview(trial, {}, false);
    if (const auto error = preview.open(game_doc); !error.empty()) throw std::runtime_error(error);
    if (const auto error = preview.pump(0); !error.empty()) throw std::runtime_error(error);
    auto &runtime = *preview.box();
    const auto get = [&](const std::string &id) {
      auto *element = runtime.get_by_id(id);
      if (!element) throw std::runtime_error("Missing preview element " + id);
      return element;
    };
    require(get("button")->has_class("btn-secondary") && get("button")->has_class("btn-lg") &&
            get(nested_id)->attribute("data-slot") && *get(nested_id)->attribute("data-slot") == "button",
            "Mixed kit styles did not survive preview");
    auto *row = get(split);
    require(row->child_count() == 3 && row->child_at(1)->widget_as<SplitterWidget>() &&
            row->child_at(1)->width() > 0 && row->child_at(1)->height() > 0,
            "Splitter did not mount between two panes");
    auto *bar = row->child_at(1);
    const auto before_drag = row->child_at(0)->width();
    const auto x = bar->absolute_x() + 2, y = bar->absolute_y() + 4;
    bar->widget->handle_event(Event::mouse_down(x, y), *bar);
    bar->widget->handle_event(Event::mouse_move(x + 30, y), *bar);
    bar->widget->handle_event(Event::mouse_up(x + 30, y), *bar);
    runtime.update();
    require(row->child_at(0)->width() > before_drag + 20, "Splitter drag did not resize the first pane");
    require(get(scroll)->is_scroll_container(), "Scroll area was not scrollable");
    auto *tabs = get("tabs__bar")->widget_as<TabsWidget>();
    require(tabs && tabs->active_index() == 1 && !get("tabsPage1")->visible(),
            "F9 ignored the authored start page");
    tabs->set_active_index(0);
    require(get("tabsPage1")->visible() && !get("tabsPage2")->visible(), "Tab did not switch pages");
    get(accordion + "Page2__toggle")->click_callback()();
    require(!get(accordion + "Page1")->visible() && get(accordion + "Page2")->visible(),
            "Accordion did not switch sections");
    get(collapsible + "__toggle")->click_callback()();
    require(!get(collapsible + "__body")->visible(), "Collapsible did not fold");
    for (const auto &id : {dialog, drawer}) {
      require(!get(id + "__overlay")->visible(), "Overlay was open on startup");
      get(id + "__show")->click_callback()();
      runtime.update();
      require(get(id + "__overlay")->is_visible() && get(id)->width() > 0 &&
              get(id)->height() > 0 && runtime.focused_element() == get(id + "__close"),
              "Overlay did not open and receive keyboard focus");
      get(id + "__close")->click_callback()();
      require(!get(id + "__overlay")->visible(), "Overlay did not close");
    }
    preview.close();
    trial.select("ControlCenter.ui.xml", "preferences");
    auto &demo = designer.draw(trial, trial.state.selection.doc, 0, 0, 760, 480, 1, frame);
    auto *demo_tabs = demo.get_by_id("preferences__bar");
    auto *actions = demo.get_by_id("actionRow");
    auto *save = demo.get_by_id("saveChanges");
    require(demo_tabs && demo_tabs->widget_as<TabsWidget>()->active_index() == 1 &&
            actions && save && std::abs(save->absolute_x() + save->width() -
                                       actions->absolute_x() - actions->width()) < 2,
            "Control Center did not open on Audio with right-aligned actions");
    trial.select("ControlCenter.ui.xml", "reduceMotion");
    auto &access = designer.draw(trial, trial.state.selection.doc, 0, 0, 760, 480, 1, frame);
    require(access.get_by_id("accessPage")->is_visible() && access.get_by_id("motionPage")->is_visible() &&
            !access.get_by_id("audioPage")->is_visible() && !access.get_by_id("captionsPage")->is_visible(),
            "Nested accordion selection did not reveal its enclosing tab");
    if (const auto error = preview.open("ControlCenter.ui.xml"); !error.empty()) throw std::runtime_error(error);
    if (const auto error = preview.pump(0); !error.empty()) throw std::runtime_error(error);
    auto &center = *preview.box();
    auto *headers = center.get_by_id("preferences__bar");
    auto *pages = headers->widget_as<TabsWidget>();
    require(pages->active_index() == 1, "Design selection leaked into Control Center preview");
    const auto widths = pages->header_widths(*headers);
    const auto click_runtime = [&](float x, float y) {
      auto down = Event::mouse_down(x, y), up = Event::mouse_up(x, y);
      center.dispatch_event(down);
      center.dispatch_event(up);
      center.update();
    };
    click_runtime(headers->absolute_x() + widths.at(0) + widths.at(1) + widths.at(2) / 2,
                  headers->absolute_y() + headers->height() / 2);
    auto *motion = center.get_by_id("motionPage__toggle");
    require(pages->active_index() == 2 && motion && motion->height() > 0,
            "Control Center preview did not reveal Accessibility");
    click_runtime(motion->absolute_x() + motion->width() / 2, motion->absolute_y() + motion->height() / 2);
    require(center.get_by_id("motionPage")->is_visible() && !center.get_by_id("captionsPage")->is_visible(),
            "Control Center preview did not switch to the Motion section");
    preview.close();
    trial.select("ControlCenter.ui.xml", "audioPage");
    require(trial.rename("soundPage") &&
            trial.active_page(trial.selected().parent(), false) == trial.selected(),
            "Page rename lost the start page");
    require(trial.remove() && !trial.selected().attribute("initialPage") &&
            trial.active_page(trial.selected(), false) == trial.node("ControlCenter.ui.xml", "videoPage"),
            "Removing the start page did not fall back to the first page");
    std::cout << "Native, DaisyUI and shadcn catalogs, canvas and container preview passed\n";
  }

  project.select(user_page, "btnSync");
  project.state.tab = WorkbenchState::Tab::Style;
  project.state.palette = false;
  project.state.tray = true;
  app.view.synchronize_selection();
  click_caption("Split");
  require(app.view.fields()[CodePane].area.w > 0, "Split did not show source");
  const auto default_canvas = canvas_bounds();
  const auto handle_x = default_canvas.right() + 6;
  const auto handle_y = default_canvas.y + default_canvas.h * 0.46f + 20;
  box.set_focus(box.get_by_id("workbench"));
  dispatch(Event::mouse_down(handle_x, handle_y));
  box.set_focus(nullptr);
  dispatch(Event::mouse_move(handle_x - 45, handle_y));
  require(std::abs(canvas_bounds().w - default_canvas.w) < .1f && !box.capturing_element(),
          "Losing focus left canvas resizing active");
  pump();
  click_caption("+", 450);
  const auto zoomed_canvas = canvas_bounds();
  require(project.state.zoom == 110 && std::abs(zoomed_canvas.w - default_canvas.w * 1.1f) < .1f &&
              std::abs(zoomed_canvas.h - default_canvas.h * 1.1f) < .1f,
          "Canvas zoom did not scale both dimensions");

  GCanvasApplicationInputRouter native_input(host.application());
  const auto native = [](GCanvasApplicationInputResult result) {
    require(static_cast<bool>(result), "Native zoom input failed");
  };
  native(native_input.mouse_move({700, 300}));
  native(native_input.key({gcanvas::KEY_LEFT_CONTROL, 0, gcanvas::ACTION_PRESS,
                           gcanvas::KEY_MOD_CONTROL, {}}));
  native(native_input.scroll({0, 4}));
  native(native_input.key({gcanvas::KEY_LEFT_CONTROL, 0, gcanvas::ACTION_RELEASE,
                           static_cast<gcanvas::keyboard_mod>(0), {}}));
  pump();
  const auto wheel_canvas = canvas_bounds();
  require(project.state.zoom == 150 &&
              std::abs((700 - wheel_canvas.x) / wheel_canvas.w -
                       (700 - zoomed_canvas.x) / zoomed_canvas.w) < .001f &&
              std::abs((300 - wheel_canvas.y) / wheel_canvas.h -
                       (300 - zoomed_canvas.y) / zoomed_canvas.h) < .001f,
          "Ctrl+wheel did not keep the canvas point under the pointer");
  native(native_input.scroll({0, -1}));
  pump();
  const auto scrolled_canvas = canvas_bounds();
  require(project.state.zoom == 150 && scrolled_canvas.y < wheel_canvas.y,
          "Releasing Ctrl did not restore vertical scrolling");
  dispatch(Event::mouse_down(700, 300, MouseButton::Middle));
  dispatch(Event::mouse_move(636, 324));
  dispatch(Event::mouse_up(636, 324, MouseButton::Middle));
  pump();
  const auto panned_canvas = canvas_bounds();
  require(std::abs(panned_canvas.x - scrolled_canvas.x + 64) < .1f &&
              std::abs(panned_canvas.y - scrolled_canvas.y - 24) < .1f,
          "Middle-drag did not pan the zoomed canvas on both axes");
  native(native_input.scroll({-10, 0}));
  pump();
  RenderCommandList panned_commands(box.renderer_capabilities());
  app.paint(*box.get_by_id("workbench"), panned_commands);
  const auto &visible_commands = panned_commands.commands();
  const auto edit_label = std::find_if(visible_commands.begin(), visible_commands.end(),
                                       [](const RenderCommand &command) {
    const auto *text = std::get_if<DrawTextCommand>(&command);
    return text && text->text == "编辑用户";
  });
  require(edit_label != visible_commands.end(), "Zoomed canvas lost its right-hand button");
  const auto &edit_position = std::get<DrawTextCommand>(*edit_label);
  click(edit_position.x + edit_position.size / 2, edit_position.y + edit_position.size / 2);
  require(project.state.selection.id == "btnEdit", "Canvas hit testing did not follow the pan");
  click_caption("Fit");
  require(project.state.zoom == 100 && std::abs(canvas_bounds().x - default_canvas.x) < .1f,
          "Fit did not return the canvas to the available viewport");
  click_caption("−", 450);
  require(project.state.zoom == 90, "Zoom out did not change the canvas scale");
  click_caption("90%");
  require(project.state.zoom == 100, "Clicking the percentage did not reset the canvas");

  const auto frame_before = canvas_bounds();
  const auto frame_revision = project.revision;
  const float title_x = frame_before.x + 82, title_y = frame_before.y + 15;
  const auto moved_by = [](Rect before, Rect after, float dx, float dy) {
    return std::abs(after.x - before.x - dx) < .1f &&
           std::abs(after.y - before.y - dy) < .1f &&
           std::abs(after.w - before.w) < .1f && std::abs(after.h - before.h) < .1f;
  };
  dispatch(Event::mouse_down(title_x, title_y));
  dispatch(Event::mouse_move(title_x + 48, title_y + 31));
  pump();
  require(moved_by(frame_before, canvas_bounds(), 48, 31),
          "The design frame did not follow its title bar");
  dispatch(Event::key_down(KeyCode::Escape));
  dispatch(Event::mouse_up(title_x + 48, title_y + 31));
  pump();
  require(moved_by(frame_before, canvas_bounds(), 0, 0) && !box.capturing_element(),
          "Escape did not cancel the frame movement and release capture");
  dispatch(Event::mouse_down(title_x, title_y));
  dispatch(Event::mouse_move(title_x + 48, title_y + 31));
  dispatch(Event::mouse_up(title_x + 48, title_y + 31));
  pump();
  const auto moved_frame = canvas_bounds();
  require(moved_by(frame_before, moved_frame, 48, 31) && project.revision == frame_revision,
          "Releasing the frame moved its XML or changed its canvas placement");
  const auto moved_button = canvas_text("编辑用户");
  click(moved_button.x + moved_button.size / 2, moved_button.y + moved_button.size / 2);
  require(project.state.selection.id == "btnEdit", "Control hit testing did not follow the frame");

  const float anchor_x = moved_frame.x + moved_frame.w * .45f;
  const float anchor_y = moved_frame.y + moved_frame.h * .30f;
  auto zoom = Event::mouse_wheel(anchor_x, anchor_y, 0, 1);
  zoom.mods = static_cast<int>(KeyMod::Control);
  dispatch(zoom);
  pump();
  const auto moved_and_zoomed = canvas_bounds();
  require(project.state.zoom == 110 &&
              std::abs((anchor_x - moved_and_zoomed.x) / moved_and_zoomed.w - .45f) < .001f &&
              std::abs((anchor_y - moved_and_zoomed.y) / moved_and_zoomed.h - .30f) < .001f,
          "Zoom lost its pointer anchor after moving the frame");
  const float zoomed_title_x = moved_and_zoomed.x + 82;
  const float zoomed_title_y = moved_and_zoomed.y + 15;
  dispatch(Event::mouse_down(zoomed_title_x, zoomed_title_y));
  dispatch(Event::mouse_move(zoomed_title_x - 27, zoomed_title_y - 13));
  dispatch(Event::mouse_up(zoomed_title_x - 27, zoomed_title_y - 13));
  pump();
  require(moved_by(moved_and_zoomed, canvas_bounds(), -27, -13),
          "A zoomed frame changed position when its title bar was released");
  click_caption("Fit");
  require(project.state.zoom == 100 && moved_by(frame_before, canvas_bounds(), 0, 0),
          "Fit did not restore the original frame placement");

  const auto sync = canvas_text("立即同步");
  const auto before_drag = project.active().source;
  const auto revision = project.revision;
  const auto edit_target = canvas_text("编辑用户");
  const float drop_x = edit_target.x + edit_target.size * 3.2f;
  const float drop_y = edit_target.y + edit_target.size / 2;
  dispatch(Event::mouse_down(sync.x + 4, sync.y + 5));
  dispatch(Event::mouse_move(drop_x, drop_y));
  require(project.active().source == before_drag, "Dragging mutated XML before release");
  dispatch(Event::key_down(KeyCode::Escape));
  require(!box.capturing_element(), "Cancelling a widget drag did not release pointer capture");
  dispatch(Event::mouse_up(drop_x, drop_y));
  require(project.revision == revision, "Cancelling a widget drag changed the project");
  pump();
  dispatch(Event::mouse_down(sync.x + 4, sync.y + 5));
  dispatch(Event::mouse_move(drop_x, drop_y));
  dispatch(Event::mouse_up(drop_x, drop_y));
  require(project.node(user_page, "btnSync").previous_sibling("widget") ==
              project.node(user_page, "btnEdit") && project.revision == revision + 1 &&
              project.state.selection.id == "btnSync",
          "Dropping a button after its sibling did not reorder it in XML");
  require(project.restore(true) && project.active().source == before_drag,
          "Widget reordering did not undo as one edit");
  app.repaint();
  pump();

  const auto search_target = canvas_text("搜索姓名、部门或工号");
  const float search_x = search_target.x + search_target.size / 2;
  const float search_y = search_target.y + search_target.size / 2;
  dispatch(Event::mouse_down(sync.x + 4, sync.y + 5));
  dispatch(Event::mouse_move(search_x, search_y));
  dispatch(Event::mouse_up(search_x, search_y));
  require(project.node(user_page, "btnSync").parent() == project.node(user_page, "leftFilters") &&
              project.active().source.find("sender=\"btnSync\"") != std::string::npos,
          "Dragging to another layout lost the control or its signal");
  require(project.restore(true) && project.active().source == before_drag &&
              !project.can_move_widget({user_page, "filterBar"}, {user_page, "leftFilters"},
                                       WidgetDrop::Inside),
          "The move failed to undo or allowed a recursive layout");

  project.select(user_page, "btnSync");
  app.view.synchronize_selection();
  app.repaint();
  pump();

  const auto design_fonts = [&] {
    constexpr std::array captions{"工号", "编辑用户", "搜索姓名、部门或工号"};
    std::array<float, captions.size()> sizes{};
    RenderCommandList commands(box.renderer_capabilities());
    app.paint(*box.get_by_id("workbench"), commands);
    for (const auto &command : commands.commands()) {
      if (const auto *text = std::get_if<DrawTextCommand>(&command)) {
        for (size_t i = 0; i < captions.size(); ++i) {
          if (text->text == captions[i])
            sizes[i] = text->size;
        }
      }
    }
    require(std::all_of(sizes.begin(), sizes.end(), [](float size) { return size > 0; }),
            "Expected design labels are missing");
    return sizes;
  };
  const auto original_source = project.active().source;
  const auto default_design_fonts = design_fonts();
  click_caption("Aa");
  require(project.state.font_settings_open, "Font settings did not open");
  for (int size = FontSettings::default_ui; size < FontSettings::max_ui; ++size)
    click(900, 382);
  click(900, 430);
  click(900, 478);
  const FontSettings larger{FontSettings::max_ui, FontSettings::default_editor + 1,
                            FontSettings::default_gap + 1};
  require(project.state.fonts == larger, "Font controls did not update all three values");
  require(load_font_settings(preferences) == larger, "Font settings did not persist");
  click(887, 644);
  require(!project.state.font_settings_open, "Done did not close font settings");
  const auto &changed_source = *box.get_by_id("source-editor")->computed_style;
  const auto &changed_input = *box.get_by_id("tree-search")->computed_style;
  require(changed_source.font_size == larger.editor && changed_input.font_size == larger.ui &&
              resolve_line_height(&changed_source) == larger.editor_line_height(),
          "Updated font settings did not reach the native fields");
  const auto larger_design_fonts = design_fonts();
  for (size_t i = 0; i < larger_design_fonts.size(); ++i) {
    require(std::abs(larger_design_fonts[i] - default_design_fonts[i] -
                     (larger.ui - FontSettings::default_ui)) < 0.01f,
            "The design canvas did not adopt the interface font size");
  }
  require(project.active().source == original_source, "Font settings rewrote the design XML");
  click_caption("Aa");
  click(573, 644);
  dispatch(Event::key_down(KeyCode::Escape));
  pump();
  require(!project.state.font_settings_open && project.state.fonts == FontSettings{} &&
              load_font_settings(preferences) == FontSettings{},
          "Reset did not restore the original typography");
  require(design_fonts() == default_design_fonts, "Reset did not restore design fonts");

  const auto area = app.view.fields()[CodePane].area;
  auto *source_viewport = box.get_by_id("source-editor");
  auto *source_editor = source_viewport->widget_as<studio_editor::EditorWidget>();
  require(source_editor && source_editor->document() &&
              source_editor->document()->state.languageId == "xml",
          "Source pane did not mount the NED XML editor");
  const auto require_highlight = [&](ThemeSlot slot, const char *message) {
    const auto deadline = Clock::now() + 3s;
    do {
      const auto &document = *source_editor->document();
      for (int row = 0; row < document.state.lineCount(); ++row) {
        const auto &spans = document.highlight.spansForLine(row);
        if (std::any_of(spans.begin(), spans.end(), [&](const ColorSpan &span) {
              return span.slot == slot;
            }))
          return;
      }
      pump();
      std::this_thread::sleep_for(5ms);
    } while (Clock::now() < deadline);
    throw std::runtime_error(message);
  };
  require_highlight(ThemeSlot::Property, "NED did not highlight XML attributes");
  require(std::abs(source_viewport->width() - area.w) < 0.1f &&
              std::abs(source_viewport->height() - area.h) < 0.1f,
          "Source viewport exceeds its panel");
  dispatch(Event::mouse_wheel(area.x + 20, area.y + 20, -1, 0));
  dispatch(Event::mouse_wheel(area.x + 20, area.y + 20, 0, -1));
  pump();
  require(source_editor->document()->scroll_x > 0 && source_editor->document()->scroll_y > 0,
          "NED could not scroll the source in both directions");
  const auto ctrl = static_cast<int>(KeyMod::Control);
  box.set_focus(source_viewport);
  dispatch(Event::key_down(KeyCode::Home, ctrl));
  pump();

  for (const auto *id : {"source-editor", "classes"}) {
    auto *field = box.get_by_id(id);
    require(field && field->computed_style, "Code field did not mount");
    const auto &style = *field->computed_style;
    const bool source = std::string_view(id) == "source-editor";
    require(style.font_size >= (source ? 16 : 14) &&
                resolve_line_height(&style) >= (source ? 25 : 21),
            "Code typography is too small");
    const auto measure = [&](const std::string &text) {
      stun::graphics::TextMetrics metrics;
      require(box.measure_text(text, style.font_family, style.font_size, false, metrics),
              "Code font could not be measured");
      return metrics.width;
    };
    const float column = style.font_size * 0.5f;
    for (const auto *text : {"iiii", "WWWW", "    ", "中文"}) {
      require(std::abs(measure(text) - 4 * column) < 0.01f, "Code font broke column alignment");
    }

    if (source)
      continue;
    auto *editor = field->widget_as<TextAreaWidget>();
    const auto original = editor->text_value();
    const int cursor = editor->cursor_position();
    editor->set_text("iW \t中");
    const auto caret_x = [&](int byte) {
      editor->set_cursor_position(byte);
      float x = 0, y = 0, width = 0, height = 0;
      editor->get_caret_rect(*field, x, y, width, height);
      return x;
    };
    const float start = caret_x(0);
    const std::array<int, 5> bytes{1, 2, 3, 4, 7};
    const std::array<int, 5> columns{1, 2, 3, 5, 7};
    for (size_t i = 0; i < bytes.size(); ++i) {
      require(std::abs(caret_x(bytes[i]) - start - columns[i] * column) < 0.01f,
              "Code caret drifted from the font columns");
    }
    editor->set_text(original);
    editor->set_cursor_position(cursor);
  }
  const auto valid = project.active().source;
  {
    Project validation(project.snapshot());
    validation.select(user_page, "actRefresh");
    const auto before = validation.active().source;
    require(!validation.property("id", "btnSync") && validation.active().source == before,
            "Inspector admitted a duplicate ID");
    require(validation.property("id", "actReload") &&
                prop(validation.node(user_page, "btnSync"), "action") == "actReload",
            "Action rename left a dangling reference");
    require(validation.remove() && prop(validation.node(user_page, "btnSync"), "action").empty(),
            "Action deletion left a dangling reference");
    validation.select(user_page, "btnSync");
    require(validation.duplicate() &&
                validation.root(user_page).child("connections")
                    .find_child_by_attribute("connection", "sender", validation.state.selection.id.c_str()),
            "Duplicate lost its outgoing connection");
    require(!validation.property("action", "missingAction") &&
                prop(validation.node(user_page, validation.state.selection.id), "action").empty(),
            "Inspector committed an unresolved action");
  }
  fill(CodePane, "<ui>" + std::string(300, 'x') + "\niW \t中", true);
  require(!project.active().error.empty(), "Malformed XML did not show a diagnostic");
  require(static_cast<bool>(project.node(user_page, "btnSync")),
          "Invalid XML lost the last valid canvas");
  dispatch(Event::key_down(KeyCode::Home, ctrl));
  dispatch(Event::key_down(KeyCode::End));
  require(source_editor->document()->scroll_x > 0, "NED did not reveal the edited long line");
  dispatch(Event::key_down(KeyCode::End, ctrl));
  dispatch(Event::key_down(KeyCode::Home));
  const auto caret_x = [&] {
    float x = 0, y = 0, w = 0, h = 0;
    source_editor->get_caret_rect(*source_viewport, x, y, w, h);
    require(h == project.state.fonts.editor_line_height(), "NED did not adopt the source line height");
    return x;
  };
  const float start = caret_x();
  for (int column : {1, 2, 3, 4, 6}) {
    dispatch(Event::key_down(KeyCode::Right));
    require(std::abs(caret_x() - start - column * project.state.fonts.editor * 0.5f) < 0.01f,
            "NED caret drifted from the code font columns");
  }
  dispatch(Event::key_down(KeyCode::Z, ctrl));
  pump();
  require(project.active().source == valid && project.active().error.empty(),
          "NED undo did not restore valid XML and clear the diagnostic");

  project.state.code = WorkbenchState::Code::Types;
  pump();
  const auto generated = source_editor->text();
  require(!generated.empty() && source_editor->document()->read_only &&
              source_editor->document()->state.languageId == "toad",
          "Generated types did not open as read-only ToadScript");
  dispatch(Event::text_input("not persisted"));
  pump();
  require(source_editor->text() == generated, "NED allowed editing generated declarations");

  project.state.code = WorkbenchState::Code::Controller;
  pump();
  const auto controller = project.controller();
  require(source_editor->text() == controller && !source_editor->document()->read_only &&
              source_editor->document()->state.languageId == "toad",
          "Controller did not open as editable ToadScript");
  const auto edited_controller = controller + "\n// Edited in NED\n";
  fill(CodePane, edited_controller, true);
  require(project.controller() == edited_controller, "NED did not sync the controller edit");
  require_highlight(ThemeSlot::Comment, "NED did not highlight the ToadScript controller");
  dispatch(Event::key_down(KeyCode::S, ctrl));
  {
    std::ifstream file(project_path);
    Project saved(Json::parse(file));
    require(saved.controller() == edited_controller, "Ctrl+S did not save the controller");
  }
  dispatch(Event::key_down(KeyCode::Z, ctrl));
  pump();
  require(project.controller() == controller, "NED undo did not restore the controller");
  project.state.code = WorkbenchState::Code::Xml;
  pump();

  click(sync.x + 4, sync.y + 5);
  click(sync.x + 4, sync.y + 5);
  require(app.view.fields()[InlineText].area.w > 0, "Double-click did not open inline editing");
  require(app.view.fields()[InlineText].font_size > 0 &&
              box.get_by_id("inline-text")->computed_style->font_size ==
                  app.view.fields()[InlineText].font_size,
          "Inline editing did not adopt the canvas font size");
  fill(InlineText, "立即同步成员", true);
  dispatch(Event::key_down(KeyCode::Enter));
  pump();
  require(prop(project.node(user_page, "btnSync"), "text") == "立即同步成员",
          "Inline editing did not update the XML");
  fill(Rename, "btnRefresh", true);
  dispatch(Event::key_down(KeyCode::Enter));
  pump();
  require(static_cast<bool>(project.node(user_page, "btnRefresh")),
          "Native renaming did not update XML");
  require(project.active().source.find("sender=\"btnRefresh\"") != std::string::npos,
          "Renaming broke its signal connection");
  click(207, 60);
  require(project.state.quick, "Quick insert did not open");
  fill(QuickSearch, "PanelRow");
  if (project.state.quick) {
    fill(QuickSearch, "Flex Row", true);
    dispatch(Event::key_down(KeyCode::Enter));
    pump();
  }
  require(!project.state.quick && project.state.selection.id == "panelRow",
          "Quick insert did not update the tree");
  require(project.active().source.find("panelRow") != std::string::npos,
          "Inserted component absent from XML");
  require(project.duplicate() && project.move(-1) && project.remove(),
          "Structural editing did not reach the document");
  require(project.restore(true) && project.restore(false),
          "Designer history could not restore edits");
  project.select(user_page, "btnRefresh");
  require(project.property("text", "同步成员") && project.binding("enabled", "!userApi.isPending"),
          "Inspector properties could not update the document");
  project.state.variant = "hover";
  require(project.set_style_group("background", "bg-indigo-500"), "Variant is not editable");
  require(project.active().source.find("custom-keep") != std::string::npos,
          "Editing Tailwind slots discarded an unrelated class");
  project.edit_controller(R"(
    function handlePressed(event) {
      return map {mutations: list(map {type: "set_text", target: event.target, text: "连接已执行"})};
    };
    export("handlePressed");
  )");
  require(!project.connect("imaginarySignal", "missingReceiver", "unknown()") &&
              !project.connect("onClick", "$controller", "unknown()") &&
              project.connect("onClick", "$controller", "handlePressed()"),
          "Signal connection not added");
  require(project.controller().find("function handlePressed") != std::string::npos &&
              project.types().find("btnRefresh: Native.Button") != std::string::npos,
          "Generated scaffolds do not reflect XML edits");
  {
    pugi::xml_document authored;
    require(static_cast<bool>(authored.load_string(project.active().source.c_str())),
            "Could not load the ToadStudio test document");
    auto root = first_widget(authored.document_element());
    auto button = root.append_child("button");
    button.append_attribute("id") = "htmlButton";
    button.text() = "Native XML button";
    auto select = root.append_child("select");
    select.append_attribute("id") = "htmlSelect";
    auto option = select.append_child("option");
    option.append_attribute("value") = "html";
    option.append_attribute("selected") = "selected";
    option.text() = "Native option";
    std::ostringstream source;
    authored.save(source);
    require(project.edit_source(source.str()) && visual_widget(project.node(user_page, "htmlButton")),
            "The designer did not admit an HTML-style button");
    project.select(user_page, "htmlButton");
    require(project.property("text", "Edited in designer") &&
                project.active().source.find("<button id=\"htmlButton\">Edited in designer</button>") !=
                    std::string::npos,
            "Editing a native button changed its XML shape");
    project.select(user_page, "btnRefresh");
  }
  app.view.synchronize_selection();
  app.repaint();
  pump();

  box.set_focus(source_viewport);
  dispatch(Event::key_down(KeyCode::F9));
  pump();
  require(project.state.live && app.preview_box(), "Native gUIkits preview did not open");
  const auto runtime_box = [&]() -> Box & {
    if (auto *runtime = app.preview_box()) return *runtime;
    throw std::runtime_error("gUIkits preview closed during the test: " + project.state.notice);
  };
  const auto require_split_in_preview = [&](std::string_view prefix = {}) {
    const auto *table = runtime_box().get_by_id(std::string(prefix) + "userTable");
    const auto *detail = runtime_box().get_by_id(std::string(prefix) + "detailCard");
    require(table && detail && table->width() > 0 && detail->width() > 0 &&
                table->parent_elem() == detail->parent_elem() &&
                std::abs(table->absolute_y() - detail->absolute_y()) < 1.0f &&
                detail->absolute_x() >= table->absolute_x() + table->width() - 1.0f &&
                std::abs(table->width() - 2.0f * detail->width()) <= 2.0f,
            "The preview did not keep the table and detail card in their authored 8/4 split");
  };
  require_split_in_preview();
  const auto *native_button = runtime_box().get_by_id("htmlButton");
  require(native_button && native_button->tag() == "button" &&
              native_button->text() == "Edited in designer",
          "The preview lost the native XML button");
  const auto *native_select = runtime_box().get_by_id("htmlSelect");
  const auto *select_widget = native_select ? native_select->widget_as<SelectWidget>() : nullptr;
  require(select_widget && select_widget->selected_value() == "html",
          "The preview lost the native select option value");
  const auto preview_font = [&](const char *id) {
    const auto *element = runtime_box().get_by_id(id);
    require(element && element->computed_style &&
                element->computed_style->font_family == "studio-cjk",
            "Preview widget did not inherit the bundled CJK font");
    const auto &style = *element->computed_style;
    stun::graphics::TextMetrics metrics;
    require(runtime_box().measure_text("编辑用户", style.font_family, 24,
                                      style.font_weight >= FontWeight::Bold, metrics) &&
                std::abs(metrics.width - 96.0f) < 1.0f && metrics.height > 0,
            "Preview renderer did not measure the bundled CJK glyphs");
  };
  const auto preview_click = [&](const char *id) {
    auto &runtime = runtime_box();
    auto *element = runtime.get_by_id(id);
    require(element && element->width() > 0 && element->height() > 0, "Preview widget did not mount");
    const auto x = element->absolute_x() + element->width() / 2;
    const auto y = element->absolute_y() + element->height() / 2;
    auto down = Event::mouse_down(x, y), up = Event::mouse_up(x, y);
    runtime.dispatch_event(down);
    runtime.dispatch_event(up);
    pump();
  };
  preview_font("btnRefresh");
  preview_font("searchInput");
  preview_font("userTable");
  preview_click("btnRefresh");
  require(runtime_box().get_by_id("btnRefresh")->text() == "连接已执行",
          "Authored Toad slot did not run on the renamed native button");
  auto *search = runtime_box().get_by_id("searchInput");
  auto *table = runtime_box().get_by_id("userTable");
  require(search && table, "Native data entry and table did not mount");
  runtime_box().set_focus(search);
  auto search_text = Event::text_input(project.users.front().id);
  runtime_box().dispatch_event(search_text);
  require(table->attribute("data-row-count") && *table->attribute("data-row-count") == "1" &&
              table->attribute("data-column-count") && *table->attribute("data-column-count") == "5",
          "Authored onChange connection did not filter the native table");
  preview_click("btnEdit");
  auto *role = runtime_box().get_by_id("inpEditRole");
  require(role && role->widget_as<InputWidget>(), "Preview route did not open the employee form");
  preview_font("inpEditRole");
  preview_font("btnModalSave");
  role->widget_as<InputWidget>()->set_text_value("资深架构师");
  preview_click("btnModalSave");
  require(runtime_box().get_by_id("btnRefresh") &&
              project.users.front().role == "资深架构师",
          "Native modal slot did not commit and return to the calling page");
  require(app.save(true), "Project could not be saved");
  std::ifstream project_file(project_path);
  Project reopened(Json::parse(project_file));
  require(reopened.active().source == project.active().source &&
              reopened.controller() == project.controller() &&
              reopened.users.front().role == project.users.front().role,
          "Reopening a project lost XML, controller source or edited data");
  require(!reopened.edit_source("<ui>"), "Invalid XML was accepted");
  Project recovered(reopened.snapshot());
  require(recovered.active().source == "<ui>" && !recovered.active().error.empty() &&
              static_cast<bool>(recovered.node(user_page, "btnRefresh")),
          "The saved draft or last valid designer tree was lost");
  project.toggle_live();
  pump();
  project.select("LoginWindow.ui.xml");
  project.toggle_live();
  pump();
  preview_click("btnLoginSubmit");
  require(runtime_box().get_by_id("contentHost__userTable") &&
              runtime_box().get_by_id("btnShellLogout"),
          "Project routing or the default Viewport page was not mounted");
  require_split_in_preview("contentHost__");
  preview_click("btnShellLogout");
  require(runtime_box().get_by_id("btnLoginSubmit"),
          "The referenced logout Action did not return to the login page");

  project.toggle_live();
  pump();
  auto chart_item = Json{};
  for (const auto& group : project.palette)
    for (const auto& item : group.at("items"))
      if (item.value("kind", "") == "Chart") chart_item = item;
  require(!chart_item.empty() && project.insert(chart_item, project.state.selection),
          "RAD chart palette item could not be inserted");
  const auto chart_id = project.state.selection.id;
  project.edit_controller(project.controller() + R"(
    function handleChart(event) {
      if (!event.item_present || event.series_id != "Retail" || event.item_value != 35) {
        throw "Unexpected chart selection";
      };
      return map {mutations: list(map {type: "set_attribute", target: event.target,
                                      name: "data-chart-selection", value: event.item_id})};
    };
    export("handleChart");
  )");
  require(project.connect("onSelect(point)", "$controller", "handleChart()"),
          "RAD chart selection signal could not be linked to Toad");
  project.toggle_live();
  pump();
  auto& chart_box = runtime_box();
  auto* chart = chart_box.get_by_id(chart_id);
  require(chart && chart->widget, "RAD chart did not mount in the native preview");
  std::optional<Event> january;
  for (float y = 1; y < chart->height() && !january; y += 3) {
    for (float x = 1; x < chart->width(); x += 3) {
      auto mouse = Event::mouse_up(chart->absolute_x() + x, chart->absolute_y() + y);
      const auto item = chart->widget->activated_item(*chart, mouse);
      if (item && item->id == "jan") {
        january = mouse;
        break;
      }
    }
  }
  require(january.has_value(), "RAD chart did not render the authored bar");
  auto down = Event::mouse_down(january->x, january->y);
  chart_box.dispatch_event(down);
  chart_box.dispatch_event(*january);
  const auto* selected = chart->attribute("data-chart-selection");
  require(selected && *selected == "jan", "RAD chart selection did not run the authored Toad slot");

  project.toggle_live();
  project.select(user_page, "btnRefresh");
  project.state.dock = WorkbenchState::Dock::Hidden;
  project.state.zoom = 100;
  app.view.synchronize_selection();
  app.repaint();
  pump();
  const auto geometry_source = project.active().source;
  const auto geometry_revision = project.revision;
  const auto frame = canvas_bounds();
  const float corner_x = frame.right() + 9, corner_y = frame.bottom() + 9;
  dispatch(Event::mouse_down(corner_x, corner_y));
  dispatch(Event::mouse_move(corner_x + 46, corner_y + 34));
  pump();
  const auto frame_preview = canvas_bounds();
  require(std::abs(frame_preview.x - frame.x) < .1f && std::abs(frame_preview.y - frame.y) < .1f &&
              std::abs(frame_preview.w - frame.w - 46) < .1f &&
              std::abs(frame_preview.h - frame.h - 34) < .1f,
          "The frame corner did not resize both axes around its top-left corner");
  dispatch(Event::key_down(KeyCode::Escape));
  dispatch(Event::mouse_up(corner_x + 46, corner_y + 34));
  pump();
  require(moved_by(frame, canvas_bounds(), 0, 0) && !box.capturing_element(),
          "Cancelling a frame resize did not restore its size or release capture");

  dispatch(Event::mouse_down(corner_x, corner_y));
  dispatch(Event::mouse_move(corner_x - 36, corner_y + 24));
  dispatch(Event::mouse_up(corner_x - 36, corner_y + 24));
  pump();
  const auto resized_frame = canvas_bounds();
  require(std::abs(resized_frame.x - frame.x) < .1f && std::abs(resized_frame.y - frame.y) < .1f &&
              std::abs(resized_frame.w - frame.w + 36) < .1f &&
              std::abs(resized_frame.h - frame.h - 24) < .1f && project.revision == geometry_revision,
          "The resized frame jumped on release or changed the project XML");

  const auto resize_selected = [&](float dx, float dy) {
    const auto before = selection_bounds();
    const auto original_classes = std::string(widget_classes(project.selected()));
    const auto revision = project.revision;
    dispatch(Event::mouse_down(before.right(), before.bottom()));
    dispatch(Event::mouse_move(before.right() + dx, before.bottom() + dy));
    pump();
    const auto preview = selection_bounds();
    require(std::abs(preview.w - before.w) > 8 && std::abs(preview.h - before.h) > 8 &&
                project.active().source == geometry_source,
            "Dragging a widget corner did not preview its size without editing XML");
    dispatch(Event::mouse_up(before.right() + dx, before.bottom() + dy));
    pump();
    const auto classes = std::string(widget_classes(project.selected()));
    const auto actual = selection_bounds();
    require(classes != original_classes && classes.find("w-[") != std::string::npos &&
                classes.find("h-[") != std::string::npos && project.revision == revision + 1 &&
                moved_by(preview, actual, 0, 0) && !box.capturing_element(),
            "Releasing the widget resize did not commit both dimensions as one edit");
    require(project.restore(true) && project.active().source == geometry_source,
            "Undo did not restore the previous widget dimensions in one step");
    app.view.synchronize_selection();
    app.repaint();
    pump();
  };

  const auto original_widget = selection_bounds();
  dispatch(Event::mouse_down(original_widget.right(), original_widget.bottom()));
  dispatch(Event::mouse_move(original_widget.right() - 30, original_widget.bottom() + 16));
  dispatch(Event::key_down(KeyCode::Escape));
  dispatch(Event::mouse_up(original_widget.right() - 30, original_widget.bottom() + 16));
  pump();
  require(moved_by(original_widget, selection_bounds(), 0, 0) &&
              project.revision == geometry_revision && !box.capturing_element(),
          "Escaping a widget resize changed its dimensions or left capture active");
  resize_selected(-30, 16);
  project.select(user_page, "leftFilters");
  project.state.zoom = 110;
  app.view.synchronize_selection();
  app.repaint();
  pump();
  resize_selected(-28, 42);

  // A selected panel can be moved from its overlay even when children fill its body.
  RenderCommandList selection_commands(box.renderer_capabilities());
  app.paint(*box.get_by_id("workbench"), selection_commands);
  const auto &commands = selection_commands.commands();
  const auto overlay = std::find_if(commands.begin(), commands.end(), [](const auto &command) {
    const auto *rect = std::get_if<DrawRectCommand>(&command);
    return rect && rect->fill.type == Paint::Type::Solid && rect->fill.color == rgb(cyan) &&
           rect->stroke.type == Paint::Type::Solid && rect->stroke.color == rgb(0x099f7b);
  });
  require(overlay != commands.end(), "Selected panel did not paint its mouse move handle");
  const auto &panel_overlay = std::get<DrawRectCommand>(*overlay);
  const auto panel_drop = canvas_text("编辑用户");
  dispatch(Event::mouse_down(panel_overlay.x + 12, panel_overlay.y + 12));
  dispatch(Event::mouse_move(panel_drop.x + panel_drop.size / 2, panel_drop.y + panel_drop.size / 2));
  dispatch(Event::mouse_up(panel_drop.x + panel_drop.size / 2, panel_drop.y + panel_drop.size / 2));
  require(project.node(user_page, "leftFilters").parent() == project.node(user_page, "btnGroup") &&
              project.restore(true) && project.active().source == geometry_source,
          "Dragging the selected panel from its move handle did not move and undo the panel");
  std::cout << "ToadStudio native XML round trip, components, styles, bindings, signals and "
               "runtime preview, and frame/widget resizing passed\n";
}

struct TemporaryFile {
  fs::path path;

  ~TemporaryFile() {
    std::error_code error;
    fs::remove(path, error);
  }
};

} // namespace
} // namespace toadstudio

int main(int, char **argv) {
  using namespace toadstudio;
  try {
    const auto asset = fs::absolute(argv[0]).parent_path() / "toadstudio-project.json";
    const TemporaryFile preferences{fs::temp_directory_path() /
        ("toadstudio-fonts-" + std::to_string(Clock::now().time_since_epoch().count()) + ".json")};
    const TemporaryFile project_file{fs::path(preferences.path.string() + ".project")};
    with_application(asset, preferences.path, project_file.path, true, false,
                     [&](auto &host, auto &editor, auto &project) {
      verify(host, editor, project, preferences.path, project_file.path);
      require(static_cast<bool>(host.request_close()), "Workbench close failed");
      require(static_cast<bool>(host.pump_once(0)), "Workbench shutdown failed");
    });
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "ToadStudio tests: " << error.what() << '\n';
    return 1;
  }
}
