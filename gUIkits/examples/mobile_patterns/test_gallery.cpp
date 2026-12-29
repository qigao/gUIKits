#include <gUIkits/core/presentation.h>
#include <gUIkits/detail/motion_access.h>
#include "gallery.h"
#include "../../modules/mobile/lifecycle.h"
#include <cmath>
#include <gUIkits/backdrop.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/detail/css_render_transform.h>
#include <gUIkits/render_command.h>
#include <gUIkits/components/button_widget.h>
#include <gUIkits/components/mobile_widgets.h>
#include <gUIkits/components/tabs_widget.h>
#include <gUIkits/components/data_table_widget.h>
#include <gUIkits/components/dropzone_widget.h>
#include <gUIkits/components/picker_widgets.h>
#include <gUIkits/components/progressbar_widget.h>
#include <gUIkits/components/tooltip_widget.h>
#include <gUIkits/components/toast_widget.h>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace patterns {
using namespace gUIkits;

struct BoardTest {
  static void lifecycle() {
    using Life = mobile::Lifecycle;
    using Phase = Life::Phase;
    auto require = [](bool ok, const char *message) {
      if (!ok) throw std::runtime_error(message);
    };
    Life life;
    life.resume();
    require(!life.running() && life.phase() == Phase::Suspended, "No drawable on resume");
    life.surface(true);
    auto first = life.begin_frame(1000000, 1000000);
    require(first.resumed && first.motion_ms == 0 && first.elapsed_ms == 0, "First frame starts the clocks");
    auto live = life.begin_frame(17000000, 17000000);
    require(!live.waking && live.motion_ms == 16, "Normal display cadence");
    life.idle();
    auto timer = life.begin_frame(1017000000, 1017000000);
    require(timer.waking && !timer.resumed && timer.motion_ms == 0 && timer.elapsed_ms == 1000,
            "Timer wake advances deadlines only");
    life.pause();
    require(!life.running() && life.phase() == Phase::Inactive, "Paused with surviving surface");
    require(life.begin_frame(1100000000, 1100000000).elapsed_ms == 0, "Ignore stale frame callback");
    life.resume();
    life.resume();
    auto awake = life.begin_frame(1033000000, 3601017000000LL);
    require(awake.resumed && awake.motion_ms == 0 && awake.elapsed_ms == 3600000,
            "Deep sleep counts once, independent of the display clock");
    auto next = life.begin_frame(1049000000, 3601033000000LL);
    require(next.motion_ms == 16 && next.elapsed_ms == 16, "Resume resets the display baseline");
    life.surface(false);
    life.pause();
    life.background();
    life.surface(true);
    require(life.phase() == Phase::Background && !life.running(), "Surface alone cannot restart a scene");
    life.resume();
    require(life.begin_frame(2000000000, 3602033000000LL).resumed, "Surface restored before resume");
    life.surface(false);
    life.surface(true);
    require(life.begin_frame(3000000000, 3603033000000LL).motion_ms == 0,
            "Surface replacement starts a fresh frame");

    Gallery ui;
    auto built = ui.builder().build();
    require(bool(built), "Create lifecycle board");
    auto &app = *built.application;
    auto &box = app.box();
    box.set_viewport(390, 760);
    ui.mount(box, false);
    ui.advance(0, false);
    box.update();
    auto &scroll = *box.get_by_id("scroll");
    scroll.set_scroll_offset(0, 340);
    ui.open_detail(Explore, 2);
    ui.advance(70, false);
    auto progress = ui.detail_.transition.position;
    ui.locking_ = 800;
    ui.playing_ = true;
    const float playback = ui.played_;
    ui.resume_after(awake.elapsed_ms);
    require(progress == ui.detail_.transition.position && ui.played_ == playback,
            "Resume freezes motion and simulated playback");
    require(ui.locked_ && ui.clock_ == 3600070.f, "Business deadlines include suspended time");
    ui.advance(16, true);
    ui.pinch(195, 380, 3.f, 35, 0);
    ui.seat_ = 3;
    ui.confirmed_ = true;
    auto &flights = *ui.get(Flights).widget_as<DataTableWidget>();
    flights.sort_by(3, true);
    flights.set_text_value("NV 318");
    const auto saved = ui.save_view();
    require(saved.scroll > 0 && saved.camera.zoom == 3.f && saved.image == 2, "Capture photo state");
    app.request_close();
    app.shutdown();

    Gallery restored;
    auto second = restored.builder().build();
    require(bool(second), "Recreate application");
    auto &fresh = second.application->box();
    fresh.set_viewport(390, 760);
    restored.mount(fresh, false);
    restored.restore_view(saved);
    restored.advance(0, false, true);
    fresh.update();
    require(restored.detail_.photo() && restored.detail_.transition.position == 1 &&
            restored.detail_.camera.zoom == 3 && restored.detail_.image == 2 &&
            restored.detail_.camera.panX == saved.camera.panX &&
            fresh.get_by_id("scroll")->scroll_y() == saved.scroll, "Restore photo and board position");
    require(restored.seat_ == 3 && restored.confirmed_ && restored.flight_number() == "NV 318",
            "Restore selected seat and sorted flight");
    restored.resume_after(86400000.);
    require(restored.clock_ >= 8074000.f && restored.detail_.camera.zoom == 3,
            "Long suspension expires countdown without altering the camera");
    restored.close_detail();
    restored.advance(0, true);
    restored.open_detail(Pass);
    restored.detail_.pass = 2;
    auto ticket = restored.save_view();
    restored.close_detail();
    restored.advance(0, true);
    restored.restore_view(ticket);
    require(restored.detail_.origin == Pass && restored.detail_.pass == 2 &&
            restored.detail_.highlighted == 2 && restored.detail_.selected.position == 1,
            "Restore the expanded boarding pass without replaying the opening transition");
    second.application->request_close();
    second.application->shutdown();
  }

  static void exercise(float width, float height, bool check_schedule = false) {
    Gallery ui;
    auto built = ui.builder().build();
    if (!built)
      throw std::runtime_error(built.error.message + " " + built.error.ui_error.message);
    auto &app = *built.application;
    auto &box = app.box();
    box.set_viewport(width, height);
    ui.mount(box);
    auto &scroll = *box.get_by_id("scroll");
    auto check = [&](bool ok, const std::string &why) {
      if (!ok)
        throw std::runtime_error(std::to_string(int(width)) + "px: " + why);
    };
    auto frame = [&](float ms = 16, bool reduce = false) {
      auto delivery = app.frame(ms / 1000.);
      check(bool(delivery), delivery.error.message);
      const int next = ui.advance(ms, reduce);
      box.update_time(ms);
      box.update();
      return next;
    };
    auto send = [&](Event e) {
      auto result = app.dispatch_event(e);
      check(bool(result), result.error.message);
      frame();
    };
    auto &splash = *box.get_by_id("splash");
    frame(0, width == 320);
    if (width == 320) {
      check(!splash.is_effectively_visible(), "Reduced motion starts on the board");
    } else {
      check(splash.is_effectively_visible() && std::abs(splash.width() - width) < 1 &&
                std::abs(splash.height() - height) < 1, "Launch covers the viewport");
      graphics::RendererCapabilities caps;
      caps.path_drawing = caps.rounded_clip = true;
      auto &plane = *box.get_by_id("takeoff");
      auto mark = [&] {
        RenderCommandList out(caps);
        ui.paint_splash(plane, out);
        out.validate_snapshot();
        return out.signature();
      };
      auto first = mark();
      check(box.needs_animation_frame(), "Launch requests the next display frame");
      frame(270);
      check(motion::progress(plane) == 0, "Plane waits for the title");
      frame(350);
      check(first != mark() && motion::progress(plane) > 0 && motion::progress(plane) < 1,
            "Native geometry samples the style track");
      if (width == 390) {
        auto &button = *box.get_by_id("trip-open");
        const float x = button.absolute_x() + button.width() / 2;
        const float y = button.absolute_y() + button.height() / 2;
        send(Event::mouse_down(x, y));
        send(Event::mouse_up(x, y));
        check(!ui.trip_open() && box.bindings().inputs().boolean("launch_hidden"),
              "Skip without activating the button underneath");
      } else if (width == 430) {
        check(ui.can_go_back() && ui.back(), "Back dismisses the launch");
        frame();
      } else if (width == 760) {
        frame(1, true);
      } else {
        frame(280);
        check(box.needs_animation_frame(), "Wake for Toad completion");
        frame(0);
      }
      check(!splash.is_effectively_visible() && !ui.dismiss_splash(), "Launch finishes once");
    }
    check(!ui.can_go_back() && !ui.back() && !ui.begin_back_preview(false),
          "The board leaves system navigation in control");
    auto reveal = [&](Tile t) {
      constexpr float inset[4] = {6, 6, 6, 6};
      scroll.scroll_descendant_into_view(&ui.get(t), inset, inset);
      frame();
    };
    auto tap = [&](Tile t, float x, float y, MouseButton button = MouseButton::Left) {
      reveal(t);
      auto &el = ui.get(t);
      x = el.absolute_x() + ui.scale_[t] * x;
      y = el.absolute_y() + ui.scale_[t] * y;
      check(x > 0 && x < width && y > 0 && y < height, std::string("Cannot reach ") + el.element_id_text());
      send(Event::mouse_move(x, y));
      send(Event::mouse_down(x, y, button));
      send(Event::mouse_up(x, y, button));
    };
    auto drag = [&](Tile tile, float x, float y, float dx, float dy) {
      reveal(tile);
      float s = ui.scale_[tile];
      x = ui.get(tile).absolute_x() + x * s;
      y = ui.get(tile).absolute_y() + y * s;
      check(ui.gestures_at(x, y), "Gesture routing");
      send(Event::mouse_down(x, y));
      send(Event::mouse_move(x + dx * s, y + dy * s));
      frame(80);
      if (tile == Itinerary && dy < 0)
        check(ui.itinerary_.shifts_[0].position > 0, "Make room for the dragged item");
      send(Event::mouse_up(x + dx * s, y + dy * s));
      frame(16, true);
    };
    for (int i = 0; i < Count; ++i) {
      const auto &el = ui.get(Tile(i));
      check(el.width() > 0 && el.height() > 0 && el.absolute_x() >= 0 &&
                el.absolute_x() + el.width() <= width + .5f,
            el.element_id_text() + " bounds");
      for (int j = 0; j < i; ++j) {
        auto &other = ui.get(Tile(j));
        check(el.absolute_x() >= other.absolute_x() + other.width() ||
                  other.absolute_x() >= el.absolute_x() + el.width() ||
                  el.absolute_y() >= other.absolute_y() + other.height() ||
                  other.absolute_y() >= el.absolute_y() + el.height(),
              el.element_id_text() + " overlaps " + other.element_id_text());
      }
    }
    if (width == 1448)
      check(scroll.max_scroll_y() < 1, "Desktop overview should fit");
    auto element = [&](const char *id) -> Element & { return *box.get_by_id(id); };
    auto press = [&](const char *id) {
      auto &el = element(id);
      float x = el.absolute_x() + el.width() / 2, y = el.absolute_y() + el.height() / 2;
      check(x > 0 && x < box.viewport_width() && y > 0 && y < box.viewport_height(),
            std::string("Unreachable ") + id);
      send(Event::mouse_move(x, y));
      send(Event::mouse_down(x, y));
      send(Event::mouse_up(x, y));
    };
    if (check_schedule) {
      std::vector<std::string> warmed;
      ui.sample_cover = [&](const std::string &src) {
        warmed.push_back(src);
        return Gallery::Mesh::Palette{};
      };
      reveal(Explore);
      ui.prepare_idle_photo();
      check(warmed == std::vector<std::string>{"dunes.jpg"}, "Prepare just the next photo per idle timer");
      tap(Seats, 288, 225);
      ui.prepare_idle_photo();
      check(warmed.size() == 1, "Skip speculative uploads outside the viewport");
      reveal(Explore);
      check(ui.notices_.count() == 1 && !ui.in_view(Phone), "Offscreen notice starts on the board");
      check(frame() > 0, "Clipped notices do not request continuous frames");
      press("trip-open");
      check(ui.board_covered_, "Quote covers notices");
      ui.prepare_idle_photo();
      check(warmed.size() == 1, "Skip the covered carousel");
      for (int i = 0; i < 120; ++i)
        check(frame(1000.f / 60) > 0, "Covered notices must not wake the next display frame");
      check(ui.notices_.count() == 3, "Hidden notifications still advance their business state");
      press("trip-where");
      check(element("trip-phone").has_attribute("inert"), "Picker owns the quote");
      check(ui.back() && ui.back(), "Dismiss picker and quote before the next display frame");
      frame();
      check(!ui.trip_open() && !scroll.has_attribute("inert"), "Board accepts input");
      ui.prepare_idle_photo();
      ui.prepare_idle_photo();
      check(warmed.size() == 2 && warmed[1] == "island.jpg" && ui.palettes_[1] && ui.palettes_[2],
            "Prepare both neighboring photos once and retain their player palettes");
      press("trip-open");
      check(!element("trip-phone").has_attribute("inert"), "Reopened quote accepts input");
      press("trip-plus");
      check(element("trip-count").text() == "3", "Guest count changes after consecutive Back events");
      check(ui.back(), "Return to the board");
      frame();
      reveal(Phone);
      check(!ui.deferred_paint_[Phone], "Flush the hidden card on re-entry");
      ui.notify();
      check(frame() == 0, "Visible notifications wake the display");
      motion::set_reduced_motion(box, true);
      ui.notify();
      check(frame(16, true) > 0 && ui.notices_.count() == 3, "Reduced motion shows the final stack immediately");
      check(frame(9300, true) > 0 && !ui.notices_.count(), "Reduced motion preserves expiry");
      app.request_close();
      app.shutdown();
      return;
    }
    auto &nav = element("board-nav");
    auto *tabs = nav.widget_as<TabsWidget>();
    auto choose = [&](Element &bar, int index, int count) {
      const float x = bar.absolute_x() + bar.width() * (index + .5f) / count;
      const float y = bar.absolute_y() + bar.height() / 2;
      send(Event::mouse_down(x, y));
      send(Event::mouse_up(x, y));
    };
    check(nav.is_effectively_visible() == (width < 650), "Only the single-column board has a bar");
    if (width < 650) {
      check(std::abs(nav.absolute_x() * 2 + nav.width() - width) < 1 &&
                scroll.height() <= nav.absolute_y() && nav.height() >= 44 &&
                nav.absolute_y() + nav.height() <= height &&
                tabs->header_widths(nav).at(0) >= 44, "Reachable navigation");
      choose(nav, 2, 4);
      check(tabs->active_id() == "nav-stay" && std::abs(ui.get(Route).absolute_y() - 16) < 1,
            "Jump to the local map");
      box.set_focus(&nav);
      send(Event::key_down(KeyCode::End));
      check(tabs->active_id() == "nav-tools" && std::abs(ui.get(Options).absolute_y() - 16) < 1,
            "Jump to tools from the keyboard");
      scroll.set_scroll_offset(0, scroll.max_scroll_y());
      frame();
      check(ui.get(Review).absolute_y() + ui.get(Review).height() <= nav.absolute_y(),
            "Last card clears navigation");
      scroll.set_scroll_offset(0, ui.section_offsets_[1] + 42);
      frame();
      check(tabs->active_id() == "nav-flight", "Scroll tracks the current section");
      choose(nav, 1, 4);
      check(std::abs(ui.get(Seats).absolute_y() - 16) < 1, "Repeat tap returns to section start");
      choose(nav, 0, 4);
      check(scroll.scroll_y() < 1, "Return to the board start");
    }
    reveal(Explore);
    auto &modes = element("appearance-mode");
    auto settle_appearance = [&] {
      frame(0);
      check(ui.showing_detail() && element("appearance-card").has_attribute("inert"),
            "Exit keeps the scrim but disables controls");
      frame(70);
      check(modes.is_effectively_visible() && box.bindings().inputs().boolean("choosing_appearance"),
            "Keep the panel mounted until the last frame");
      frame(70);
      frame(0);
      check(!box.bindings().inputs().boolean("choosing_appearance"), "Toad finishes exit");
    };
    auto set_system_dark = [&](bool dark) {
      auto media = box.media_environment();
      media.prefers_dark_scheme = dark;
      box.set_media_environment(media);
    };
    auto &board_mode = element("board-appearance");
    auto check_board = [&](bool dark) {
      frame();
      const auto &colors = ui.palette();
      check(ui.dark_surface() == dark && colors.dark == dark && (colors.ink > 0x808080) == dark &&
                (colors.surface < 0x808080) == dark, "Board canvas follows the app palette");
      check((scroll.computed_style().background_color.r < .3f) == dark &&
                (element("otp").computed_style().text_color.r > .8f) == dark,
            "The viewport and OTP inherit the app palette");
      if (nav.is_effectively_visible())
        check((nav.computed_style().background_color.r < .3f) == dark, "Navigation theme");
      graphics::RendererCapabilities caps;
      caps.shadow = caps.path_drawing = true;
      RenderCommandList board(caps);
      check((element("flights").computed_style().background_color.r < .3f) == dark,
            "The data table inherits the board surface");
      ui.paint(Help, board);
      const auto card = std::find_if(board.commands().begin(), board.commands().end(),
          [](const auto &cmd) { return std::holds_alternative<DrawRectCommand>(cmd); });
      check(card != board.commands().end() &&
                (std::get<DrawRectCommand>(*card).fill.color.r < .3f) == dark,
            "Canvas emits matching card surfaces");
    };
    check_board(false);
    set_system_dark(true);
    check_board(true);
    check(board_mode.width() >= 44 && board_mode.height() >= 44 &&
              board_mode.absolute_x() + board_mode.width() <= element("trip-open").absolute_x(),
          "Board appearance has its own touch target");
    const float board_offset = scroll.scroll_y();
    press("board-appearance");
    check(!ui.trip_open() && ui.showing_detail() && !ui.board_covered_ && scroll.has_attribute("inert") &&
              !nav.is_effectively_visible() && box.focused_element() == &modes,
          "Open appearance without entering the quote");
    choose(modes, 1, 3);
    check_board(false);
    check(ui.back(), "Back dismisses the shared chooser on the board");
    settle_appearance();
    check_board(false);
    check(!ui.showing_detail() && !scroll.has_attribute("inert") && box.focused_element() == &board_mode &&
              std::abs(scroll.scroll_y() - board_offset) < 1, "Restore appearance trigger and board offset");
    press("board-appearance");
    choose(modes, 0, 3);
    press("appearance-done");
    settle_appearance();
    check_board(true);
    set_system_dark(false);
    check_board(false);
    press("trip-open");
    frame();
    check(ui.showing_detail() && ui.board_covered_, "Open Toad trip");
    auto &sheet = element("trip-sheet");
    auto &photos = element("trip-photos");
    auto &total = element("trip-total");
    check(std::abs(element("trip-phone").absolute_x() * 2 + photos.width() - width) < 1,
          "Center the quote at all viewport widths");
    check(scroll.has_attribute("inert") && element("trip-plus").is_effectively_visible(),
          "Keep board controls out of the focus order");
    check(total.text() == "7920" && element("trip-title").text() == "雪山漫游",
          "Initial trip price " + total.text());
    check(std::abs(sheet.height() - height * .52f) < 1, "Sheet initial height");
    check(!nav.is_effectively_visible(), "Hide navigation behind the trip");
    auto &appearance = element("trip-appearance");
    check(appearance.absolute_x() >= element("trip-back").absolute_x() + element("trip-back").width() &&
              appearance.absolute_x() + appearance.width() <= element("trip-where").absolute_x(),
          "Appearance fits between back and destination");
    auto &open_photo = element("trip-enlarge");
    auto &panorama = element("trip-panorama");
    auto &chrome = element("trip-chrome");
    check(appearance.absolute_x() + appearance.width() <= open_photo.absolute_x() &&
              open_photo.absolute_x() + open_photo.width() <= element("trip-where").absolute_x(),
          "Photo action has room on the compact toolbar");
    auto bounds = [](Element &node) { return detail::css_render_world_bounds(&node); };
    auto same_box = [](const auto &a, const auto &b) {
      return std::abs(a.x - b.x) < .1f && std::abs(a.y - b.y) < .1f &&
             std::abs(a.width - b.width) < .1f && std::abs(a.height - b.height) < .1f;
    };
    auto &dots = element("trip-index");
    const auto cover = bounds(photos);
    const auto initial_dots = bounds(dots);
    press("trip-enlarge");
    check(!photos.is_effectively_visible() && panorama.is_effectively_visible() &&
              chrome.has_attribute("inert") && box.focused_element() == &element("trip-shrink"),
          "Transfer input and focus to the full-screen photo");
    check(same_box(cover, bounds(panorama)) && same_box(initial_dots, bounds(dots)),
          "Full photo and page indicator start at the displayed cover");
    frame(105);
    const auto midway = bounds(panorama);
    const auto midway_dots = bounds(dots);
    check(midway_dots.y > initial_dots.y, "Page indicator follows the expanding cover");
    const float sheet_y = bounds(sheet).y;
    check(midway.height > cover.height && midway.height < height && sheet_y > height * .55f,
          "Photo grows as sheet leaves " + std::to_string(cover.height) + "/" +
              std::to_string(midway.height) + "/" + std::to_string(height) +
              " sheet " + std::to_string(sheet_y) + " chrome " +
              std::to_string(chrome.y()) + " " + std::to_string(chrome.layout_transform().y));
    check(ui.back(), "Back interrupts the photo handoff");
    frame(33); // Android advances the clock before committing this route change.
    check(same_box(midway, bounds(photos)) && same_box(midway_dots, bounds(dots)) &&
              std::abs(sheet_y - bounds(sheet).y) < .1f,
          "Back reverses from both visible rectangles");
    frame(360);
    check(box.focused_element() == &open_photo && !chrome.has_attribute("inert") &&
              same_box(cover, bounds(photos)) && !box.needs_animation_frame(),
          "Restore cover, focus and frame scheduling");
    press("trip-enlarge");
    frame(400);
    frame(0);
    check(std::abs(bounds(panorama).height - height) < 1 && bounds(sheet).y >= height - 1,
          "Full screen owns the image");
    box.set_focus(&panorama);
    send(Event::key_down(KeyCode::Right));
    check(box.bindings().inputs().string("page") == "1" && element("photo-place").text() == "沙漠观星",
          "Full-screen navigation shares the Toad selection");
    frame(650);
    check(element("trip-dot-1").width() > element("trip-dot-0").width() &&
              bounds(dots).bottom_left.y < element("photo-caption").absolute_y(),
          "Selected page is visible above the caption");
    auto &guide = element("guide-scroll");
    auto &meter = element("guide-meter");
    const auto board_y = scroll.scroll_y();
    press("guide-open");
    auto &first_stop = element("guide-stop-first");
    auto &last_stop = element("guide-stop-third");
    const auto first_y = bounds(first_stop).y;
    frame(180);
    check(bounds(first_stop).y < first_y && bounds(last_stop).y > last_stop.absolute_y() + 11,
          "Guide cover precedes staggered stop labels");
    frame(170);
    frame(0);
    check(guide.can_scroll_y() && element("guide-title").text() == "沙漠观星" &&
              box.focused_element() == &guide && element("trip-viewer").has_attribute("inert") &&
              !ui.gestures_at(width / 2, 200), "Open the selected guide above the carousel");
    check(!box.needs_animation_frame(), "The reader is idle after entry");
    auto &guide_cover = element("guide-cover");
    const auto viewer_at_top = bounds(panorama);
    check(guide_cover.widget_as<CarouselWidget>()->index() == 1, "Guide shows the selected landscape");
    const auto photo_at_top = bounds(guide_cover);
    const auto half = guide.max_scroll_y() * .5f;
    guide.set_scroll_offset(0, half);
    frame(0);
    const auto half_meter = bounds(meter).width;
    const auto photo_half = bounds(guide_cover);
    check(std::abs(half_meter - meter.width() * .5f) < 1 && photo_half.width > photo_at_top.width &&
              !box.needs_animation_frame(), "The photo and reading progress follow different ranges " +
              std::to_string(half_meter) + "/" + std::to_string(meter.width()) + " photo " +
              std::to_string(photo_half.width) + "/" + std::to_string(photo_at_top.width));
    send(Event::key_down(KeyCode::End));
    check(std::abs(bounds(meter).width - meter.width()) < 1 && scroll.scroll_y() == board_y &&
              bounds(element("guide-kit")).bottom_left.y < height, "End reaches the packing note");
    guide.scroll_by(0, -half);
    frame(0);
    check(same_box(bounds(guide_cover), photo_half) && std::abs(bounds(meter).width - half_meter) < 1,
          "Reversing the scroll revisits the same sample");
    if (width == 760) {
      box.set_viewport(width, 384);
      frame();
      frame(400);
      check(element("guide-spacer").height() == 184 && guide.max_scroll_y() > 600,
            "Landscape uses the short cover");
      guide.set_scroll_offset(0, 184);
      frame(0);
      check(std::abs(bounds(guide_cover).width - guide_cover.width() * 1.16f) < 1 &&
                std::abs(bounds(meter).width / meter.width() - 184.f / guide.max_scroll_y()) < .001f,
            "Cover and reading ranges respond to the rotated viewport");
      box.set_viewport(width, height);
      frame();
      frame(400);
    }
    auto &layer = element("guide-gesture");
    auto &slide = element("guide-slide");
    const float sx = layer.absolute_x() + 54, sy = 265, extent = layer.width();
    auto down_swipe = [&] {
      check(ui.gestures_at(sx, sy), "Article edge accepts a horizontal swipe");
      send(Event::mouse_down(sx, sy));
      check(ui.horizontal_drag() && box.capturing_element() == &layer, "Reader owns the swipe");
    };
    auto move_swipe = [&](float distance) { send(Event::mouse_move(sx + extent * distance, sy)); };
    auto up_swipe = [&](float distance) { send(Event::mouse_up(sx + extent * distance, sy)); };
    const auto reading_position = guide.scroll_y();
    auto preview = [&](bool right, float progress) {
      check(ui.can_go_back() && ui.begin_back_preview(right), "System Back starts a preview");
      check(!ui.begin_back_preview(!right) && !ui.gestures_at(sx, sy), "One gesture owner");
      ui.update_back_preview(progress);
      frame();
      const float travel = (right ? -extent : extent) * progress;
      check(std::abs(bounds(slide).x - layer.absolute_x() - travel) < .2f &&
                guide.scroll_y() == reading_position && !box.needs_animation_frame(),
            "System Back follows the requested edge without autonomous playback");
    };
    preview(true, .86f);
    ui.finish_back_preview(false);
    ui.finish_back_preview(true);
    frame(16);
    const auto catch_at = bounds(slide);
    check(ui.begin_back_preview(false), "System can interrupt a return");
    ui.update_back_preview(0);
    frame(16);
    check(same_box(catch_at, bounds(slide)), "Changing edge mid-return preserves the visible position");
    ui.cancel_drag();
    frame(600);
    frame(0);
    check(guide.is_effectively_visible() && guide.scroll_y() == reading_position &&
              std::abs(bounds(slide).x - layer.absolute_x()) < .1f && !box.needs_animation_frame(),
          "System cancellation keeps the article after a long pull");
    down_swipe();
    move_swipe(.2f);
    const auto takeover = bounds(slide);
    check(ui.begin_back_preview(false) && !box.capturing_element(), "System takes over touch capture");
    ui.update_back_preview(0);
    frame();
    check(same_box(takeover, bounds(slide)), "System takeover does not jump");
    ui.finish_back_preview(false);
    send(Event::mouse_up(-1, -1));
    frame(600);
    down_swipe();
    move_swipe(.54f);
    check(std::abs(bounds(slide).x - layer.absolute_x() - extent * .54f) < .2f &&
              guide.scroll_y() == reading_position && element("trip-viewer").has_attribute("inert"),
          "Page follows the finger without losing the reading position");
    send(Event::mouse_move(sx + extent * .25f, sy + 165));
    check(ui.horizontal_drag() && std::abs(bounds(slide).x - layer.absolute_x() - extent * .25f) < .2f,
          "Curved reversal stays on the horizontal axis after locking");
    frame(90);
    up_swipe(.25f);
    const auto returning = bounds(slide);
    check(returning.x > layer.absolute_x() && returning.x < layer.absolute_x() + .25f * extent,
          "Short release returns to the article");
    down_swipe();
    check(same_box(returning, bounds(slide)), "Catch the returning page without jumping");
    move_swipe(.55f);
    ui.cancel_drag();
    send(Event::mouse_up(-1, -1));
    frame(550);
    check(!box.capturing_element() && !ui.horizontal_drag() && guide.scroll_y() == reading_position &&
              std::abs(bounds(slide).x - layer.absolute_x()) < .1f && !box.needs_animation_frame(),
          "Interrupted gesture cannot pop the reader");
    down_swipe();
    send(Event::mouse_move(sx + 1, sy - 45));
    send(Event::mouse_up(sx + 1, sy - 45));
    frame(100);
    check(!ui.horizontal_drag() && !box.capturing_element() &&
              ui.scroll_viewport() == &guide, "Vertical movement releases the edge");
    check(ui.back(), "Back closes only the guide");
    frame();
    check(element("guide-page").has_attribute("inert"), "The guide cannot be activated during exit");
    frame(200);
    frame(0);
    check(box.focused_element() == &element("guide-open") && !element("trip-viewer").has_attribute("inert") &&
              !guide.is_effectively_visible() && same_box(bounds(panorama), viewer_at_top),
          "Guide returns to the full photo");
    press("guide-open");
    frame(60);
    check(guide.scroll_y() == 0, "A new guide starts at the cover");
    press("guide-back");
    frame(210);
    frame(0);
    check(!guide.is_effectively_visible(), "Closing during entrance removes the guide");
    press("guide-open");
    frame(350);
    frame(0);
    down_swipe();
    move_swipe(.65f);
    frame(92);
    up_swipe(.65f);
    check(element("guide-page").has_attribute("inert") && !ui.scroll_viewport(),
          "Commit disables both routes during handoff");
    frame(550);
    frame(0);
    check(!guide.is_effectively_visible() && box.focused_element() == &element("guide-open") &&
              panorama.is_effectively_visible() && box.bindings().inputs().string("page") == "1" &&
              !box.needs_animation_frame(), "Swipe commits once and preserves the selected photo");
    check(!ui.begin_back_preview(false), "The photo viewer uses ordinary Back");
    press("guide-open");
    frame(360);
    frame(0);
    guide.set_scroll_offset(0, reading_position);
    frame(0);
    preview(false, .08f);
    ui.finish_back_preview(true);
    ui.update_back_preview(.9f);
    frame();
    check(!ui.scroll_viewport() && !ui.begin_back_preview(true), "System owns the commit");
    frame(600);
    frame(0);
    check(!guide.is_effectively_visible() && box.focused_element() == &element("guide-open") &&
              panorama.is_effectively_visible() && box.bindings().inputs().string("page") == "1" &&
              !box.needs_animation_frame(), "A short system commit returns to the same photo once");
    press("photo-quote");
    frame(400);
    check(photos.widget_as<CarouselWidget>()->index() == 1 && total.text() == "6920" &&
              box.focused_element() == &open_photo, "Return to the selected quote " + total.text());
    box.set_focus(&photos);
    send(Event::key_down(KeyCode::Left));
    frame(650);
    motion::set_reduced_motion(box, true);
    press("trip-enlarge");
    check(std::abs(bounds(panorama).height - height) < 1 && !box.needs_animation_frame(),
          "Reduced motion enters directly " + std::to_string(bounds(panorama).height) +
              " wake " + std::to_string(box.needs_animation_frame()));
    press("guide-open");
    frame(0);
    auto still = bounds(guide_cover);
    guide.scroll_by(0, 225);
    frame(0);
    check(guide.scroll_y() > 0 && same_box(still, bounds(guide_cover)) && !box.needs_animation_frame(),
          "Reduced motion keeps the text scrollable and the cover still");
    check(ui.begin_back_preview(true), "Reduced motion accepts system Back");
    ui.update_back_preview(.72f);
    frame(16, true);
    check(std::abs(bounds(slide).x - layer.absolute_x()) < .1f,
          "Reduced motion keeps system preview stationary");
    ui.finish_back_preview(false);
    frame(0, true);
    down_swipe();
    move_swipe(.65f);
    check(std::abs(bounds(slide).x - layer.absolute_x()) < .1f,
          "Reduced motion keeps the outgoing reader stationary");
    frame(90, true);
    up_swipe(.65f);
    frame(0, true);
    frame(0, true);
    check(!guide.is_effectively_visible(), "Reduced motion still commits the guide exit");
    press("trip-shrink");
    frame(0);
    check(!panorama.is_effectively_visible() && !chrome.has_attribute("inert") &&
              !box.needs_animation_frame(), "Reduced motion closes directly");
    motion::set_reduced_motion(box, false);
    frame(0);
    auto check_theme = [&](bool dark) {
      frame();
      const auto& surface = sheet.computed_style();
      auto *title = &element("trip-title").computed_style();
      check(ui.dark_surface() == dark && (surface.background_color.r < .3f) == dark &&
                (title->text_color.r > .8f) == dark, "Theme reaches both the sheet and title");
      check(total.text() == "7920", "Appearance keeps the quote");
    };
    check_theme(false);
    set_system_dark(true);
    check_theme(true);
    press("trip-appearance");
    frame();
    check(box.focused_element() == &modes && element("trip-phone").has_attribute("inert") &&
              modes.absolute_y() + modes.height() < height, "Focus appearance choices");
    choose(modes, 1, 3);
    check_theme(false);
    set_system_dark(false);
    set_system_dark(true);
    check_theme(false);
    send(Event::key_down(KeyCode::Right));
    check_theme(true);
    check(box.bindings().inputs().string("appearance") == "dark", "Toad receives the selected mode");
    set_system_dark(false);
    check_theme(true);
    check(ui.back(), "Back applies the mode");
    settle_appearance();
    check(!modes.is_effectively_visible() && box.focused_element() == &appearance,
          "Return focus to appearance");
    press("trip-appearance");
    choose(modes, 0, 3);
    check_theme(false);
    press("appearance-done");
    settle_appearance();
    check(!modes.is_effectively_visible() && !element("trip-phone").has_attribute("inert"),
          "Done restores quote controls");
    if (width == 320 || width == 760) {
      box.set_viewport(width, width == 320 ? 568 : 384);
      frame();
      frame();
      auto &plus = element("trip-plus");
      check(plus.absolute_y() + plus.height() < element("trip-footer").absolute_y() &&
                plus.absolute_x() > element("trip-title").absolute_x(),
            "Short viewport keeps party controls clear of the footer");
      auto &launch = element("trip-extras");
      check(launch.absolute_y() + launch.height() <= element("trip-footer").absolute_y(),
            "Short viewport keeps the flight and proof button reachable");
      press("trip-extras");
      frame();
      auto &zone = element("trip-proof");
      check(ui.preparing() && zone.absolute_y() + zone.height() <= box.viewport_height() &&
                zone.absolute_y() >= element("trip-flights").absolute_y() + element("trip-flights").height(),
            "Short viewport keeps table and file controls separate");
      press("extras-done");
      check(!ui.preparing() && box.focused_element() == &launch, "Return to the sheet");
      press("trip-cost");
      frame(180);
      check(element("trip-breakdown").widget_as<TooltipWidget>()->is_visible() &&
                sheet.widget_as<BottomSheetWidget>()->index() == 1,
            "The short-screen breakdown must not drag the sheet");
      press("trip-cost");
      frame(140);
      box.set_viewport(width, height);
      frame();
      frame();
    }
    press("trip-extras");
    auto &flight_grid = element("trip-flights");
    auto *table = flight_grid.widget_as<DataTableWidget>();
    auto &proof = element("trip-proof");
    auto *drop = proof.widget_as<DropzoneWidget>();
    check(ui.preparing() && table && drop && box.focused_element() == &flight_grid &&
              element("trip-phone").has_attribute("inert"), "Open flight comparison");
    auto point = [&](Element &control, float fx, float fy) {
      float x = control.absolute_x() + control.width() * fx;
      float y = control.absolute_y() + control.height() * fy;
      send(Event::mouse_down(x, y));
      send(Event::mouse_up(x, y));
    };
    point(flight_grid, .86f, .08f);
    check(table->sort_column() == 2 && !table->descending() && table->row_at(0).value == "NV 318",
          "Sort by fare");
    point(flight_grid, .5f, .28f);
    check(total.text() == "10400" && box.bindings().inputs().string("flight") == "NV 318" &&
              element("flight-summary").text().find("2480") != std::string::npos,
          "Charge per-person fare using the selected row");
    point(flight_grid, .86f, .08f);
    check(table->descending() && table->selected_row() == 3 && table->text_value() == "NV 318" &&
              total.text() == "10400", "Reverse sort preserves the selected flight");
    ui.choose_file = [&] { ui.file("出行凭证.jpg", 357824); };
    press("trip-proof");
    ui.choose_file = {};
    check(drop->filename() == "出行凭证.jpg" && element("trip-extras").text().find("已添加凭证") != std::string::npos,
          "Synchronous file picker through the host");
    send(Event::file_drop(proof, "ticket.pdf", 200));
    check(drop->error() == DropzoneWidget::Error::Type && drop->filename() == "出行凭证.jpg",
          "Invalid extension keeps the accepted file");
    send(Event::file_drop(proof, "ticket.jpeg", 10000001));
    check(drop->error() == DropzoneWidget::Error::Size, "Reject an oversized file");
    send(Event::file_drop(proof, "旅程.PNG", 10000000));
    check(drop->filename() == "旅程.PNG" && drop->bytes() == 10000000 &&
              drop->error() == DropzoneWidget::Error::None, "Asynchronous replacement at the exact limit");
    set_system_dark(true);
    frame();
    check(ui.dark_surface() && drop->filename() == "旅程.PNG" && total.text() == "10400" &&
              table->selected_row() == 3 && proof.computed_style().text_color.r > .8f &&
              element("extras-card").computed_style().background_color.r < .3f,
          "Theme changes keep flight order, attachment and quote inside a dialog");
    set_system_dark(false);
    frame();
    check(ui.back(), "Close extras with Back");
    frame();
    check(box.focused_element() == &element("trip-extras") && !ui.preparing(), "Back restores focus");
    press("trip-plus");
    check(total.text() == "15600", "New guest includes the selected flight");
    press("trip-minus");
    press("trip-cost");
    frame(190);
    check(element("trip-breakdown").text().find("含机票 ¥1240 / 人") != std::string::npos,
          "Show the selected airfare in the price breakdown");
    press("trip-cost");
    press("trip-extras");
    point(proof, .95f, .5f);
    check(drop->filename().empty() && element("trip-extras").text().find("已添加") == std::string::npos,
          "Remove file without changing the flight");
    point(flight_grid, .5f, .91f);
    check(table->text_value().empty() && total.text() == "7920", "Tap again to remove the fare");
    press("extras-done");
    if (width == 390) {
      press("trip-extras");
      point(flight_grid, .5f, .28f);
      send(Event::file_drop(proof, "凭证.png", 42));
      press("extras-done");
      box.set_focus(&photos);
      send(Event::key_down(KeyCode::Right));
      check(table->text_value().empty() && total.text() == "6920" && drop->filename() == "凭证.png",
            "Switching destination clears the fare and retains the local attachment");
      send(Event::key_down(KeyCode::Left));
      press("trip-extras");
      point(proof, .95f, .5f);
      press("extras-done");
    }
    auto &bubble = element("trip-breakdown");
    auto *tip = bubble.widget_as<TooltipWidget>();
    press("trip-cost");
    frame(180);
    check(tip && tip->is_visible() && tip->text().find("2 人 × ¥3960 = ¥7920") == 0 &&
              tip->resolved_side() == TooltipWidget::Position::Top,
          "Open the current price breakdown");
    press("trip-cost");
    frame(140);
    check(!tip->is_visible(), "A second tap closes the price breakdown");
    press("trip-cost");
    frame(180);
    check(tip->is_visible() && ui.back(), "Back closes the price breakdown");
    frame();
    frame(130);
    check(!tip->is_visible() && ui.trip_open(), "Keep the quote open");
    press("trip-plus");
    check(total.text() == "11880" && element("trip-count").text() == "3", "Three guests");
    frame();
    check(box.needs_animation_frame(), "Number motion wakes the host");
    frame(320);
    check(!total.widget->needs_frame_update(total), "Number motion settles");
    press("trip-reserve");
    auto &code = element("verify-code");
    auto &veil = element("trip-veil");
    check(veil.is_effectively_visible() && box.focused_element() == &code && ui.editor() == 2,
          "Booking requests a demo code");
    check(code.width() >= 270 && code.absolute_y() > 0 &&
              code.absolute_y() + code.height() < element("verify-submit").absolute_y(),
          "OTP slots are visible above confirmation");
    if (width == 760) {
      // Simulate the space remaining above a landscape keyboard.
      box.set_viewport(width, 205);
      frame();
      auto &confirm = element("verify-submit");
      check(element("verify-info").absolute_y() >= 0 &&
                code.absolute_y() > element("verify-info").absolute_y() &&
                code.absolute_y() + code.height() < confirm.absolute_y() &&
                confirm.absolute_y() + confirm.height() <= 205 && box.focused_element() == &code,
            "Keyboard resize keeps the code, hint and submit button visible");
      box.set_viewport(width, height);
      frame();
    }
    send(Event::text_input("12 3-x45 6789"));
    check(ui.value() == "123456" && box.bindings().inputs().string("code") == "123456",
          "Digits only and bind:value");
    press("verify-submit");
    check(box.bindings().inputs().boolean("invalid_code") && veil.is_effectively_visible() &&
              !box.bindings().inputs().boolean("reserved"),
          "Incorrect OTP keeps the quote open");
    press("verify-code");
    send(Event::text_input("728 416"));
    check(!box.bindings().inputs().boolean("invalid_code") && ui.value() == "728416",
          "Corrected OTP replaces previous digits");
    if (width == 390)
      send(Event::key_down(KeyCode::Enter));
    else
      press("verify-submit");
    check(element("trip-status").text() == "已模拟预订" && !veil.is_effectively_visible() &&
              box.focused_element() == &element("trip-reserve") &&
              code.widget_as<InputOtpWidget>()->text_value().empty(),
          "Confirm quote");
    auto &result = element("trip-result");
    auto *toast = result.widget_as<ToastWidget>();
    frame(190);
    check(toast && toast->is_visible() && result.is_effectively_visible() &&
              toast->message() == "模拟预订成功，未扣款", "Show confirmation toast");
    for (int i = 0; i < 200; ++i)
      frame(16);
    check(!toast->is_visible() && !result.is_effectively_visible() &&
              box.bindings().inputs().string("feedback").empty(), "Expire and clear feedback");
    if (width == 390) {
      press("trip-reserve");
      check(!box.bindings().inputs().boolean("reserved"), "Cancel local booking");
      press("trip-reserve");
      send(Event::text_input("728"));
      check(ui.back(), "Android Back cancels verification");
      frame();
      check(!veil.is_effectively_visible() && ui.trip_open() && ui.editor() == 0, "Back to quote");
      press("trip-reserve");
      check(ui.value().empty(), "New booking clears previous digits");
      press("verify-cancel");
      check(!veil.is_effectively_visible() && !box.bindings().inputs().boolean("reserved"),
            "Cancel challenge");
    }
    auto swipe = [&](Element &host, float dx, float dy) {
      float x = host.absolute_x() + host.width() / 2, y = host.absolute_y() + (&host == &photos ? 100.f : 15.f);
      send(Event::mouse_down(x, y));
      send(Event::mouse_move(x + dx, y + dy));
      send(Event::mouse_up(x + dx, y + dy));
      for (int i = 0; i < 24; i++)
        frame(32);
    };
    swipe(photos, -photos.width() * .4f, 0);
    check(photos.widget_as<CarouselWidget>()->index() == 1 && total.text() == "10380" &&
              element("trip-status").text() == "行程总价",
          "Carousel change resets quote " + total.text());
    check(!toast->is_visible(), "A later quote must not repeat a stale confirmation");
    auto *panel = sheet.widget_as<BottomSheetWidget>();
    auto sample = [&](Element &node, detail::StylePropertyId key) {
      return gUIkits::detail::MotionAccess::animations(box).get_float(reinterpret_cast<std::uintptr_t>(&node),
          *detail::style_property_descriptor(key), 0, box.time());
    };
    auto shade = [&] { return sample(element("trip-shade"), detail::StylePropertyId::Opacity); };
    auto photo_y = [&] { return sample(photos, detail::StylePropertyId::TransformY); };
    auto start_shade = shade();
    check(start_shade > .03f && start_shade < .05f && photo_y() < -10 &&
              !gUIkits::detail::MotionAccess::animations(box).needs_frame(box.time()), "Scene rests at the middle stop");
    const float grab_x = sheet.absolute_x() + sheet.width() * .5f;
    float grab_y = sheet.absolute_y() + 15;
    send(Event::mouse_down(grab_x, grab_y));
    send(Event::mouse_move(grab_x, grab_y - height * .19f));
    auto high_shade = shade();
    auto high_y = photo_y();
    check(high_shade > .2f && high_y < -40 && panel->index() == 1 &&
              !box.bindings().inputs().boolean("expanded"), "Drag drives pixels without committing a stop");
    check(element("trip-plan").is_effectively_visible() && !element("extras-wrap").is_effectively_visible(),
          "Preview the plan before the new stop commits");
    send(Event::mouse_move(grab_x, grab_y - height * .11f));
    check(!element("trip-plan").is_effectively_visible() && element("extras-wrap").is_effectively_visible(),
          "Reverse the preview without changing the selected stop");
    check(shade() < high_shade && shade() > start_shade && photo_y() > high_y,
          "Both scene tracks follow reversal");
    frame(100);
    send(Event::mouse_up(grab_x, grab_y - height * .11f));
    frame(32);
    auto caught = sheet.height();
    auto caught_shade = shade();
    check(caught > .53f * height && caught < .63f * height, "Spring between stops");
    grab_y = sheet.absolute_y() + 15;
    send(Event::mouse_down(grab_x, grab_y));
    frame(120);
    check(std::abs(sheet.height() - caught) < .1f && shade() == caught_shade,
          "Re-grab holds the presented frame");
    send(Event::mouse_move(grab_x, grab_y + 12));
    check(std::abs(sheet.height() - caught + 12) < 1.1f && shade() < caught_shade,
          "New drag continues at the finger");
    frame(100);
    send(Event::mouse_up(grab_x, grab_y + 12));
    for (int i = 0; i < 28; ++i) frame(32);
    check(std::abs(shade() - start_shade) < .001f && !panel->needs_frame_update(sheet) &&
              !gUIkits::detail::MotionAccess::animations(box).needs_frame(box.time()), "Spring and driven scene go idle");
    motion::set_reduced_motion(box, true);
    frame(0, true);
    check(shade() == 0 && photo_y() == 0, "Reduced motion leaves the photo at its base pose");
    motion::set_reduced_motion(box, false);
    frame(0);
    check(std::abs(shade() - start_shade) < .001f, "Restoring motion reads the current stop");
    swipe(sheet, 0, -height * .27f);
    check(sheet.widget_as<BottomSheetWidget>()->index() == 2 &&
              std::abs(sheet.height() - height * .83f) < 1 &&
              box.bindings().inputs().boolean("expanded"),
          "Expand sheet");
    auto &steps = element("trip-steps");
    const std::string original = "在绿洲小镇集合\n穿越沙丘，夜宿营地\n跟着向导辨认星座";
    const std::string reordered = "穿越沙丘，夜宿营地\n跟着向导辨认星座\n在绿洲小镇集合";
    check(steps.is_effectively_visible() && steps.text() == original,
          "Default plan " + steps.text());
    swipe(steps, 0, steps.height() * .67f);
    check(steps.text() == reordered && box.bindings().inputs().string("plan") == reordered,
          "Move first activity to last");
    check(steps.is_effectively_visible() && box.bindings().inputs().boolean("expanded"),
          "Child change must not collapse the expanded panel");
    auto &undo = element("trip-undo");
    check(undo.is_effectively_visible() && undo.widget_as<ToastWidget>()->is_visible(),
          "Offer to undo the last reorder");
    if (width == 320 || width == 390) {
      const float x = undo.absolute_x() + undo.width() - 70;
      const float y = undo.absolute_y() + undo.height() / 2;
      send(Event::mouse_down(x, y));
      send(Event::mouse_up(x, y));
    } else {
      box.set_focus(&undo);
      send(Event::key_down(KeyCode::Enter));
    }
    check(steps.text() == original && !undo.is_effectively_visible() && total.text() == "10380",
          "Undo restores only the previous order");
    swipe(steps, 0, steps.height() * .67f);
    check(undo.is_effectively_visible(), "Show the same message again");
    swipe(undo, -undo.width() * .4f, 0);
    check(!undo.is_effectively_visible() && steps.text() == reordered, "Swipe away without undoing");
    if (width == 390) {
      swipe(steps, 0, steps.height() * .67f);
      const auto previous_order = steps.text();
      swipe(steps, 0, steps.height() * .67f);
      box.set_focus(&undo);
      send(Event::key_down(KeyCode::Enter));
      check(steps.text() == previous_order, "Consecutive drags undo only the most recent edit");
      swipe(steps, 0, steps.height() * .67f);
      swipe(steps, 0, steps.height() * .67f);
      check(steps.text() == reordered, "Continue editing after undo");
    }
    press("trip-plus");
    press("trip-minus");
    check(steps.text() == reordered, "Quote changes preserve the new order");
    box.set_focus(&steps);
    send(Event::key_down(KeyCode::Home, int(KeyMod::Alt)));
    check(steps.text() == original, "Keyboard reorders active item");
    if (width == 390) {
      const float x = steps.absolute_x() + 60, y = steps.absolute_y() + 16;
      send(Event::mouse_down(x, y));
      send(Event::mouse_move(x, y + 80));
      ui.cancel_drag();
      send(Event::mouse_up(-1, -1));
      check(steps.text() == original, "Interrupting a drag leaves the plan intact");
    }
    if (width == 390) {
      for (int i = 0; i < 5; ++i)
        press("trip-plus");
      check(total.text() == "20760", "Limit party to six guests");
      for (int i = 0; i < 7; ++i)
        press("trip-minus");
      check(total.text() == "3460", "Require at least one guest");
      box.set_focus(&photos);
      send(Event::key_down(KeyCode::End));
      check(total.text() == "2980" && steps.text().find("搭船") == 0,
            "Third destination by keyboard");
      send(Event::key_down(KeyCode::Left));
      press("trip-plus");
      press("trip-plus");
    }
    box.set_focus(&sheet);
    send(Event::key_down(KeyCode::Home));
    for (int i = 0; i < 24; i++)
      frame(32);
    check(std::abs(sheet.height() - height * .34f) < 1 &&
              !box.bindings().inputs().boolean("expanded"),
          "Collapse sheet");
    check(!element("trip-plus").is_effectively_visible() &&
              !element("trip-plan").is_effectively_visible(),
          "Hide partially covered controls at the compact stop");
    if (width == 390) {
      press("trip-enlarge");
      frame(400);
      check(bounds(sheet).y >= height - 1, "A compact panel also leaves the photo");
      press("trip-shrink");
      frame(400);
      check(std::abs(bounds(sheet).y - height * .66f) < 1 && panel->index() == 0,
            "The compact stop survives a round trip");
    }
    const float cx = photos.absolute_x() + photos.width() / 2;
    send(Event::mouse_down(cx, 92));
    send(Event::mouse_move(cx - 110, 92));
    ui.cancel_drag();
    send(Event::mouse_up(-1, -1));
    check(photos.widget_as<CarouselWidget>()->index() == 1, "Cancel on a second pointer");
    press("trip-back");
    check(!ui.showing_detail(), "Dismiss trip");
    press("trip-open");
    check(total.text() == "10380" && ui.back(), "Android back");
    frame();
    check(!ui.showing_detail() && !scroll.has_attribute("inert"), "Return to board");
    press("trip-open");
    press("trip-where");
    auto &commands = element("trip-commands");
    auto *palette = commands.widget_as<CommandPaletteWidget>();
    check(ui.editor() == 4 && palette && palette->match_count() == 3 &&
              element("trip-phone").has_attribute("inert"), "Focus destination search");
    if (width == 320 || width == 760) {
      const float available = width == 320 ? 340 : 218;
      box.set_viewport(width, available);
      frame();
      frame();
      check(element("places-cancel").absolute_y() >= 0 &&
                commands.absolute_y() + commands.height() <= available + 1 && ui.editor() == 4,
            "Search and cancel remain reachable above a keyboard");
      send(Event::text_input("haidao"));
      check(palette->match_count() == 1, "Pinyin alias in a short viewport");
      const float clear_x = commands.absolute_x() + commands.width() - 20;
      const float clear_y = commands.absolute_y() + 20;
      send(Event::mouse_down(clear_x, clear_y));
      send(Event::mouse_up(clear_x, clear_y));
      check(palette->match_count() == 3 && box.bindings().inputs().string("trip_query").empty(),
            "Clearing search updates the bound query");
      box.set_viewport(width, height);
      frame();
      frame();
    }
    send(Event::text_input("ISLAND"));
    check(palette->match_count() == 1 && ui.value() == "ISLAND", "Case-insensitive alias");
    send(Event::key_down(KeyCode::Enter));
    check(photos.widget_as<CarouselWidget>()->index() == 2 && total.text() == "8940" &&
              steps.text().find("搭船") == 0 && box.focused_element() == &element("trip-where"),
          "Submit updates photo, itinerary and quote together");
    press("trip-where");
    send(Event::text_input("no such trip"));
    send(Event::key_down(KeyCode::Enter));
    check(!palette->match_count() && ui.editor() == 4 && ui.back(), "Back from empty results");
    frame();
    send(Event::key_down(KeyCode::K, int(KeyMod::Control)));
    check(ui.value().empty() && ui.editor() == 4, "Shortcut opens fresh search");
    send(Event::text_input("冰川"));
    check(palette->match_count() == 1, "Search by Chinese activity");
    const float row_x = commands.absolute_x() + 50, row_y = commands.absolute_y() + 78;
    send(Event::mouse_down(row_x, row_y));
    send(Event::mouse_up(row_x, row_y));
    check(total.text() == "11880" && photos.widget_as<CarouselWidget>()->index() == 0,
          "Tap a filtered result");
    press("trip-when");
    auto &dates = element("trip-dates");
    auto *calendar = dates.widget_as<DateRangeWidget>();
    check(calendar && box.focused_element() == &dates, "Focus calendar");
    send(Event::key_down(KeyCode::End));
    send(Event::key_down(KeyCode::Enter));
    check(calendar->picking_end() && total.text() == "11880", "Wait for return date");
    for (int i = 0; i < 3; ++i)
      send(Event::key_down(KeyCode::Right));
    send(Event::key_down(KeyCode::Enter));
    check(calendar->interval() == "2027-01-31/2027-02-03" && calendar->nights() == 3 &&
              box.focused_element() == &element("trip-when"), "Commit across months");
    check(total.text() == "10200" && element("trip-status").text() == "3 晚 · 行程总价" &&
              element("trip-duration").text() == "2027-01-31   至   2027-02-03",
          "Price for three nights");
    press("trip-cost");
    frame(200);
    check(tip->is_visible() && tip->text().find("每人少住 2 晚，减去 ¥560") != std::string::npos,
          "Quote reflects the difference from the package nights");
    press("trip-when");
    send(Event::key_down(KeyCode::Left));
    send(Event::key_down(KeyCode::Enter));
    press("dates-cancel");
    check(!calendar->picking_end() && calendar->nights() == 3 && total.text() == "10200" &&
              !element("trip-phone").has_attribute("inert"), "Cancel preserves committed dates");
    press("trip-back");
    tap(Explore, 125, 20);
    check(ui.editor() == 1, "Search focus");
    send(Event::text_input("沙漠"));
    check(ui.matches_.size() == 2 && ui.searching_, "Search suggestions");
    set_system_dark(true);
    check_board(true);
    check(ui.editor() == 1 && ui.query_ == "沙漠" && ui.matches_.size() == 2 &&
              !board_mode.is_effectively_visible(), "System appearance preserves the active search");
    set_system_dark(false);
    check_board(false);
    send(Event::key_down(KeyCode::Down));
    check(ui.match_ == 1, "Arrow navigation");
    send(Event::key_down(KeyCode::Enter));
    check(ui.slide_ == 1 && !ui.searching_, "Search opens the correct destination");
    frame(16, true);
    drag(Explore, 240, 126, -120, 0);
    check(ui.slide_ == 2 && ui.offset_.position == 0, "Snap to island");
    tap(Explore, 278, 145);
    check(ui.slide_ == 0, "Wrap to mountains");
    auto &board_table = *element("flights").widget_as<DataTableWidget>();
    check(ui.flight_number() == "LK 207", "Initial boarding pass");
    RenderCommandList flights(graphics::RendererCapabilities{});
    board_table.emit_render_commands(element("flights"), flights);
    int cells = 0;
    for (const auto &command : flights.commands())
      if (std::holds_alternative<DrawTextCommand>(command))
        ++cells;
    check(cells == 20, "Header and flight values each fit on one line");
    tap(Flights, 205, 17);
    check(board_table.descending() && board_table.row_at(0).value == "QT 902" &&
              board_table.row_at(3).value == "NV 318", "Price sort");
    tap(Flights, 205, 17);
    check(!board_table.descending() && board_table.row_at(0).value == "NV 318", "Reverse sort");
    tap(Flights, 102, 48);
    check(ui.flight_number() == "NV 318", "Boarding pass follows the sorted flight");
    tap(Flights, 102, 48);
    check(ui.flight_number() == "NV 318", "A boarding pass always has a flight");
    tap(Flights, 205, 17);
    check(board_table.selected_row() == 3 && ui.flight_number() == "NV 318", "Selection survives sorting");
    auto &passport = *element("dropzone").widget_as<DropzoneWidget>();
    auto &bar = *element("upload-progress").widget_as<ProgressBarWidget>();
    tap(Upload, 100, 120);
    check(passport.filename() == "护照首页.jpg" && element("upload-sample").text() == "清除照片",
          "Try a sample photo without opening the host picker");
    frame(650);
    check(bar.value() > 0 && bar.value() < 100, "Local progress");
    frame(1000);
    check(bar.value() == 100 && element("upload-percent").text() == "100%", "Upload complete");
    tap(Upload, 100, 120);
    check(passport.filename().empty() && bar.value() == 0, "Clearing the photo resets the progress");
    ui.file("photo.jpg", 10000001);
    check(passport.error() == DropzoneWidget::Error::Size, "Reject oversized photo");
    ui.file("photo.txt", 42);
    check(passport.error() == DropzoneWidget::Error::Type, "Reject text");
    send(Event::file_drop(element("dropzone"), "passport.PNG", 48123));
    check(passport.filename() == "passport.PNG" && passport.bytes() == 48123, "Drop passport metadata");
    ui.focus_panel(Booking);
    frame(1750);
    check(bar.value() < 100, "Hidden uploads leave the progress widget untouched");
    ui.focus_panel(-1);
    frame(); // Apply the restored board layout before scrolling it.
    reveal(Upload);
    check(bar.value() == 100, "Re-enter directly at the completed upload");
    ui.file("passport.PNG", 48123);
    check(bar.value() == 0, "Replacing a file with the same name restarts the transfer");
    tap(Upload, 100, 120);
    tap(Code, 105, 18);
    check(ui.editor() == 2, "Slot focus");
    send(Event::text_input("000"));
    check(element("otp").has_class("invalid") && element("otp-status").text() == "验证码有误，请重新输入",
          "Toad rejects a complete incorrect code");
    send(Event::text_input("728416"));
    check(element("otp-status").text() == "✓ 已登录" && !element("otp").has_class("invalid"),
          "The board resets the previous validation error");
    check(ui.value() == "728416" && element("otp").has_class("success"), "OTP keyboard input");
    send(Event::text_input("728-416x9"));
    check(ui.value() == "728416" && element("otp").has_class("success"), "OTP paste");
    auto &board_dates = *element("board-dates").widget_as<DateRangeWidget>();
    auto &board_total = element("board-total");
    check(board_dates.interval() == "2026-12-19/2026-12-26" && ui.nights() == 7 &&
              board_total.text() == "4,964", "Initial quote matches the selected stay");
    tap(Booking, 196, 21);
    check(board_dates.cursor().year == 2027 && board_dates.cursor().month == 1, "Year boundary");
    tap(Booking, 164, 78);
    check(board_dates.picking_end() && ui.nights() == 7, "A partial selection keeps the committed stay");
    tap(Booking, 52, 139);
    check(board_dates.interval() == "2027-01-02/2027-01-12" && ui.nights() == 10 &&
              board_total.text() == "6,080", "Jan 2 to Jan 12");
    tap(Booking, 331, 171);
    check(board_total.text() == "9,120" && board_total.widget->needs_frame_update(board_total),
          "Number flow shows the quote for three");
    motion::set_reduced_motion(box, true);
    frame(20, true);
    check(!board_total.widget->needs_frame_update(board_total), "Reduced motion");
    motion::set_reduced_motion(box, false);
    tap(Booking, 298, 220);
    frame(850);
    check(ui.locked_ && ui.boarding_, "Lock and show boarding activity");
    tap(Seats, 124, 160);
    check(ui.seat_ == 34 && ui.hover_ == 34, "Seat 13B and tooltip");
    tap(Seats, 288, 225);
    frame(1300);
    check(ui.notices_.count() == 3 && !ui.boarding_, "Stack boarding notifications");
    tap(Phone, 77, 130);
    frame(50, true);
    check(ui.expand_.position == 1, "Expand stack");
    drag(Phone, 80, 126, 0, -43);
    check(ui.notices_.count() == 0, "Swipe away notifications");
    tap(Route, 267, 28);
    frame(16, true);
    check(ui.map_zoom_.position == 2, "Zoom into Tokyo");
    drag(Route, 150, 70, 60, 35);
    check(std::abs(ui.map_x_ - 60) < .1 && std::abs(ui.map_y_ - 35) < .1, "Pan the map");
    drag(Route, 150, 70, 90, 60);
    check(ui.map_x_ == 138 && ui.map_y_ == 71, "Stop at map edges");
    tap(Route, 267, 28);
    frame(16, true);
    check(ui.map_zoom_.position == 1 && !ui.map_detail_, "Show the whole route");
    drag(Itinerary, 155, 228, 0, -165);
    check(ui.itinerary_.schedule_ == std::array<int, 4>{3, 0, 1, 2}, "Move last stop to first");
    drag(Itinerary, 200, 64, -85, 0);
    check(ui.itinerary_.reveal_.open() && !ui.itinerary_.done_[3], "Swipe reveals without committing");
    tap(Itinerary, 249, 65);
    frame(16, true);
    check(!ui.itinerary_.reveal_.open() && ui.itinerary_.done_[3], "Commit completion on tap");
    tap(Booking, 90, 140, MouseButton::Right);
    check(ui.focus_ == Booking && ui.get(Explore).has_class("offstage"), "Focus panel");
    send(Event::key_down(KeyCode::Escape));
    check(ui.focus_ == -1, "Return to board");
    frame();
    auto &v = ui.detail_;
    check(!box.get_by_id("map-left")->is_visible(), "Board needs no map controls");
    auto material = [&](int expected) {
      graphics::RendererCapabilities caps;
      caps.path_drawing = caps.shadow = caps.blur = caps.rounded_clip = true;
      RenderCommandList out(caps);
      ui.paint_detail("detail", out);
      out.validate_snapshot();
      int blurred = 0;
      bool filtering = false;
      std::vector<bool> filters;
      for (const auto &c : out.commands()) {
        if (std::holds_alternative<SaveCommand>(c))
          filters.push_back(filtering);
        else if (std::holds_alternative<SetBlurCommand>(c)) {
          ++blurred;
          filtering = true;
        } else if (std::holds_alternative<RestoreCommand>(c)) {
          filtering = filters.back();
          filters.pop_back();
        } else if (std::holds_alternative<DrawTextCommand>(c))
          check(!filtering, "No text in material source");
      }
      check(blurred == expected, "Sample declared material sources");
      ui.use_styled_backdrops(true);
      frame(16, true);
      BackdropPlan plan{width, height};
      for (auto id : {"map-left", "map-right", "wallet-glass"}) {
        const auto &el = *box.get_by_id(id);
        if (!el.is_visible())
          continue;
        check(el.height() == (v.map() ? 44.f : 100.f), "Mask border stays inside its control");
        const auto &style = el.computed_style();
        const auto &length = style.backdrop_blur;
        check(length == (v.map() ? "11px" : "16px"), "Resolve backdrop utility from the style");
        check(plan.count < plan.capacity, "Limit the active glass controls");
        plan.regions[plan.count++] = {
            el.absolute_x(),        el.absolute_y(),   el.width(), el.height(),
            style.border_radius[0], std::stof(length), 0};
      }
      check(plan.valid() && plan.count == std::size_t(expected), "Match scene masks to controls");
      auto invalid = plan;
      invalid.regions[0].radius = invalid.regions[0].height;
      check(!invalid.valid(), "Reject oversized radius");
      invalid = plan;
      invalid.regions[0].blur = std::numeric_limits<float>::quiet_NaN();
      check(!invalid.valid(), "Reject nonfinite blur");
      invalid = plan;
      invalid.width = 1;
      check(!invalid.valid(), "Reject offscreen masks");
      invalid = plan;
      invalid.regions[1] = invalid.regions[0];
      invalid.count = 2;
      check(!invalid.valid(), "Reject overlapping masks");
      invalid.count = 3;
      check(!invalid.valid(), "Reject excess masks");
      RenderCommandList scene(caps), foreground(caps);
      ui.paint_detail("detail", scene);
      auto &action = element(v.map() ? "larger" : "wallet-all");
      auto *button = action.widget_as<ButtonWidget>();
      check(button && action.is_effectively_visible() && !button->icon_path().empty(),
            "Foreground actions are native icon buttons");
      button->emit_render_commands(action, foreground);
      scene.validate_snapshot();
      foreground.validate_snapshot();
      check(!foreground.commands().empty(), "Paint sharp overlay controls");
      for (auto *layer : {&scene, &foreground})
        for (const auto &cmd : layer->commands())
          check(!std::holds_alternative<SetBlurCommand>(cmd), "Only composite blur once");
      ui.use_styled_backdrops(false);
      frame(16, true);
      caps.blur = false;
      RenderCommandList opaque(caps);
      ui.paint_detail("detail", opaque);
      opaque.validate_snapshot();
      opaque.validate_shadow_and_blur(caps);
      check(opaque.signature() != out.signature(), "Use opaque controls without blur support");
    };
    auto touch = [&](float x, float y, float dx = 0, float dy = 0) {
      send(Event::mouse_move(x, y));
      send(Event::mouse_down(x, y));
      if (dx || dy)
        send(Event::mouse_move(x + dx, y + dy));
      send(Event::mouse_up(x + dx, y + dy));
      frame(16, true);
    };
    tap(Route, 110, 165);
    frame(16, true);
    check(v.origin == Route && v.transition.position == 1, "Open route details");
    check(v.routeProgress == 1, "Reduced motion skips route preview");
    check(ui.board_covered_ && scroll.has_attribute("inert"),
          "Cull the covered board and block its nested controls");
    material(2);
    auto initial = v.sheet.height();
    send(Event::mouse_down(width / 2, height - initial + 12));
    send(Event::mouse_move(width / 2, height - initial - 70));
    ui.cancel_drag();
    send(Event::mouse_up(-1, -1));
    frame(16, true);
    check(v.sheet.height() == initial, "Cancelling restores the sheet");
    const float before = scroll.scroll_y();
    touch(width / 2, height - v.sheet.height() + 18, 0, -260);
    check(v.sheet.target() == 2, "Expand sheet");
    touch(width / 2, height - v.sheet.height() + 170, 0, -80);
    check(v.sheet.scroll() > 0, "List takes excess sheet travel");
    touch(width / 2, height - v.sheet.height() + 100, 0, 360);
    check(v.sheet.target() < 2 && v.sheet.scroll() == 0, "Hand list back to sheet");
    touch(width - 34, 34);
    check(v.camera.zoom > 1, "Zoom control");
    touch(34, 34);
    check(!ui.board_covered_, "Restore board paint on return");
    check(!v.active() && !scroll.has_attribute("inert") && scroll.scroll_y() == before &&
              box.focused_element() == &ui.get(Route),
          "Return to route");
    tap(Pass, 101, 81);
    frame(16, true);
    check(v.origin == Pass && bounds(scroll).width == 0 && bounds(element("board-dates")).width == 0,
          "Cull the XML board behind the wallet");
    const auto visual = gUIkits::layout::DirtyFlags::Visual;
    auto &detail = element("detail");
    const float stack_y = v.stackY(height) + 10;
    ui.detail_input(Event::mouse_down(width / 2, stack_y));
    detail.clear_dirty(visual);
    check(ui.advance_detail(100, false) && !detail.is_dirty(visual),
          "Track a long press without redrawing the stack");
    ui.detail_input(Event::mouse_move(width / 2 + 20, stack_y));
    ui.detail_input(Event::mouse_up(width / 2 + 20, stack_y));
    check(!detail.is_dirty(visual) && v.pass == -1, "A stationary stack ignores a horizontal drag");
    touch(width / 2, v.stackY(height) + v.spacing(height) + 25);
    check(v.pass == 1 && v.selected.position == 1, "Expand second ticket");
    RenderCommandList wallet(graphics::RendererCapabilities{});
    ui.paint_detail("detail", wallet);
    int passes = 0;
    for (const auto &command : wallet.commands())
      if (const auto *label = std::get_if<DrawTextCommand>(&command); label && label->text == "PVG")
        ++passes;
    check(passes == 1, "The expanded ticket occludes both other tickets");
    touch(width / 2, height / 2, 0, 112);
    check(v.pass == -1, "Pull down ticket");
    send(Event::mouse_down(width / 2, v.stackY(height) + 40));
    frame(510);
    send(Event::mouse_up(width / 2, v.stackY(height) + 40));
    check(v.menu && v.pass == 0, "Long press preview");
    set_system_dark(true);
    frame();
    check(ui.dark_surface() && v.menu && v.pass == 0 &&
              element("wallet-all").computed_style().text_color.r > .8f,
          "Wallet tint and foreground change without interrupting the menu");
    set_system_dark(false);
    frame();
    auto attr = [&](const char *id, const char *name) {
      auto *value = element(id).attribute(name);
      return value ? *value : std::string{};
    };
    check(attr("actions-menu", "aria-expanded") == "true" &&
              box.focused_element() == &element("wallet-all"), "Focus the opened wallet menu");
    material(1);
    const auto menu = v.menuFrame(width, height);
    touch(menu.x + 90, menu.y + 75);
    check(!v.menu && v.pass == 1, "Switch traveler");
    check(!element("wallet-glass").is_visible() && !element("wallet-next").is_visible() &&
              box.focused_element() == &element("actions-menu"), "Restore the menu trigger");
    send(Event::key_down(KeyCode::Enter));
    send(Event::key_down(KeyCode::Down));
    check(box.focused_element() == &element("wallet-next") && v.pass == 1,
          "Navigate actions without switching traveler");
    send(Event::key_down(KeyCode::Space));
    check(v.menu && v.pass == 1, "Wait for Space release");
    send(Event::key_up(KeyCode::Space));
    check(!v.menu && v.pass == 2, "One keyboard click advances exactly once");
    send(Event::key_down(KeyCode::Enter));
    send(Event::key_down(KeyCode::Escape));
    check(!v.menu && v.pass == 2 && attr("actions-menu", "aria-expanded") == "false",
          "Back dismisses only the wallet menu");
    press("actions-menu");
    press("wallet-all");
    check(!v.menu && v.pass == -1, "Return to all tickets");
    touch(34, 34);
    check(!v.active(), "Close wallet");
    auto photo_count = [&](Tile tile, const std::string &file) {
      graphics::RendererCapabilities caps;
      caps.rounded_clip = caps.shadow = caps.path_drawing = true;
      RenderCommandList frame_commands(caps);
      if (tile != Count)
        ui.paint(tile, frame_commands);
      if (v.active())
        ui.paint_detail("detail", frame_commands);
      int hits = 0;
      for (const auto &cmd : frame_commands.commands())
        if (const auto *image = std::get_if<DrawImageCommand>(&cmd); image && image->src == file)
          ++hits;
      return hits;
    };
    tap(Hotel, 89, 73);
    check(photo_count(Hotel, "stay0.jpg") == 1, "One copy of the moving room photo");
    frame(16, true);
    check(v.origin == Hotel && v.image == 2, "Open large hotel thumbnail");
    detail.clear_dirty(visual);
    check(ui.pinch(width / 2, height / 2, .8f, 0, 0) && !detail.is_dirty(visual),
          "No new paint when zoom is already at its lower limit");
    ui.use_styled_backdrops(true);
    frame(16, true);
    for (auto id : {"photo-header", "photo-strip"}) {
      auto &bar = *box.get_by_id(id);
      check(bar.is_visible() &&
                bar.computed_style().backdrop_blur == "12px",
            "Photo viewer has two dark frosted surfaces");
    }
    for (auto id : {"dismiss", "larger", "smaller", "previous", "next", "photo-0", "photo-1", "photo-2"}) {
      auto &control = element(id);
      check(control.widget_as<ButtonWidget>() && control.width() >= 44 && control.height() >= 44 &&
                !attr(id, "aria-label").empty(), "Named photo button with a touch target");
    }
    box.set_focus(&element("next"));
    send(Event::key_down(KeyCode::Enter));
    check(v.image == 0, "Activate next once");
    send(Event::key_down(KeyCode::Left));
    check(v.image == 2, "Arrow shortcuts also work from a toolbar button");
    send(Event::key_down(KeyCode::Equal));
    check(v.camera.zoom > 1, "Zoom shortcut from toolbar");
    touch(width / 2, height - 46);
    check(v.image == 1 && v.camera.zoom == 1 && attr("photo-1", "aria-pressed") == "true" &&
              attr("photo-2", "aria-pressed") == "false", "Filmstrip selection resets zoom");
    touch(width / 2 + 56, height - 46);
    check(v.image == 2, "Select third thumbnail");
    ui.use_styled_backdrops(false);
    frame(16, true);
    touch(width / 2, height / 2, -width * .3f);
    check(v.image == 0 && attr("photo-0", "aria-pressed") == "true", "Wrap to first photo");
    const auto source = ui.source_frame();
    check(std::abs(source.w - ui.scale_[Hotel] * 97) < .01f, "Return to the newly selected thumbnail");
    for (float p : {0.f, .25f, .5f, .75f, 1.f}) {
      const auto area = source.interpolate(v.viewport(width, height), p);
      const auto photo = area.photo_crop();
      check(photo.w >= area.w - .01f && photo.h >= area.h - .01f &&
                std::abs(photo.w / photo.h - 1080.f / 660) < .001f &&
                std::abs(photo.x + photo.w / 2 - area.x - area.w / 2) < .01f &&
                std::abs(photo.y + photo.h / 2 - area.y - area.h / 2) < .01f,
            "Centered crop covers the animated frame without stretching");
    }
    touch(width / 2, height / 2);
    touch(width / 2, height / 2);
    check(v.camera.zoom > 2, "Double tap zoom");
    check(ui.pinch(width / 2, height / 2, 1.5f, 8, 12) && v.camera.zoom > 3,
          "Pinch around centroid");
    element("photo-header").clear_dirty(visual);
    element("photo-strip").clear_dirty(visual);
    ui.pinch(width / 2, height / 2, 1, -8, 0);
    check(!element("photo-header").is_dirty(visual) && !element("photo-strip").is_dirty(visual),
          "Pan leaves the photo caption and filmstrip cached");
    touch(width / 2, height / 2, -100);
    check(v.camera.panX < 0 && v.image == 0, "Pan stays on image");
    ui.pinch(width / 2, height / 2, .1f, 0, 0);
    send(Event::mouse_down(width / 2, height / 2));
    send(Event::mouse_move(width / 2, height / 2 + 140));
    check(v.drop.position > 0 && ui.board_covered_ && bounds(scroll).width == 0,
          "A live drag changes the photo and backdrop without repainting the board");
    send(Event::mouse_up(width / 2, height / 2 + 140));
    frame(16, true);
    check(!v.active() && box.focused_element() == &ui.get(Hotel) && photo_count(Hotel, "stay2.jpg") == 1,
          "Restore the room thumbnail and card focus after dismissing");
    tap(Explore, 120, 104);
    check(v.open && v.transition.position < 1 && ui.board_covered_ && bounds(scroll).width == 0,
          "Only the shared photo and stage paint during entry");
    const std::string destination[] = {"peaks.jpg", "dunes.jpg", "island.jpg"};
    check(photo_count(Explore, destination[v.image]) == 1, "The overlay owns the destination photo");
    check(ui.back(), "Interrupt transition");
    frame(1);
    check(!v.open && v.active() && ui.board_covered_, "Keep the board culled while returning");
    frame(16, true);
    check(!v.active() && photo_count(Explore, destination[ui.slide_]) == 1,
          "Interrupted transition restores the destination");
    const float unit = std::min({(width - 8) / 360, (height - 80) / 614, 1.35f});
    auto control = [&](float x, float y, float dx = 0) {
      touch(width / 2 + (x - 180) * unit, height / 2 + 27 + (y - 307) * unit, dx * unit);
    };
    tap(Actions, 155, 28);
    frame(16, true);
    check(v.origin == Alert, "Open fare history");
    control(50, 221, 210);
    int date = ui.fare_day_;
    control(290, 396);
    check(date < 29 && ui.fare_days_ == 30 && date == ui.fare_day_, "Retain fare date");
    touch(34, 34);
    check(box.focused_element() == &ui.get(Actions), "Return to fare shortcut");
    tap(Hotel, 118, 165);
    frame(320);
    check(v.loadingMs > 0 && !ui.stays_loaded_, "Show first-load placeholders");
    {
      graphics::RendererCapabilities caps;
      caps.shadow = caps.rounded_clip = true;
      RenderCommandList out(caps);
      ui.paint_detail("detail", out);
      int surfaces = 0;
      for (const auto &cmd : out.commands()) {
        if (const auto *path = std::get_if<FillPathCommand>(&cmd))
          surfaces += path->paint.type == Paint::Type::Linear;
        if (const auto *rect = std::get_if<DrawRectCommand>(&cmd))
          surfaces += rect->fill.type == Paint::Type::Linear;
      }
      check(surfaces == 1, "All skeleton shapes must share one gradient surface");
    }
    const StayLayout list(width, height);
    const float bookX = list.right - 65, bookY = list.footer + 38;
    send(Event::mouse_down(bookX, bookY));
    frame(1000);
    send(Event::mouse_up(bookX, bookY));
    check(!v.loadingMs && ui.stays_loaded_ && ui.reserved_hotel_ == -1,
          "Release after loading cannot commit a booking");
    send(Event::mouse_down(width - 34, 34));
    send(Event::mouse_up(width - 34, 34));
    check(v.loadingMs > 0, "Refresh repeats local preview");
    frame(16, true);
    check(v.loadingMs == 0, "Reduced motion resolves the preview immediately");
    auto &map_button = element("stay-map");
    check(map_button.is_effectively_visible() && element("stay-book").absolute_y() > list.footer,
          "Toolbar and booking button stay outside the list");
    const float rowX = list.left + list.imageWidth + 55, rowY = list.row(1) + 45;
    touch(rowX, rowY, -85, 8);
    check(v.swipe.open() && v.swiped == 1 && !ui.favorites_[1] && ui.hotel_ == 0,
          "Reveal requires an independent tap");
    check(ui.back() && v.open && !v.swipe.open(), "Back closes only the action");
    frame(16, true);
    send(Event::mouse_down(rowX, rowY));
    send(Event::mouse_move(rowX - 68, rowY));
    ui.cancel_drag();
    send(Event::mouse_up(-1, -1));
    frame(16, true);
    check(!v.swipe.open() && v.swipe.offset() == 0 && !ui.favorites_[1], "Cancel row reveal");
    touch(rowX, rowY, -80, 4);
    touch(list.right - 40, rowY);
    check(ui.favorites_[1] && !v.swipe.open() && ui.hotel_ == 0, "Save without selecting the room");
    touch(rowX, rowY);
    check(ui.hotel_ == 1, "Select the second room");
    touch(list.right - 24, list.row(1) + 27);
    check(!ui.favorites_[1], "Heart also removes a favorite");
    send(Event::key_down(KeyCode::F));
    check(ui.favorites_[1], "Favorite from keyboard");
    press("stay-book");
    check(ui.reserved_hotel_ == 1 && element("stay-book").text() == "取消预订", "Book from list");
    touch(rowX, rowY, 5, -110);
    const float list_offset = v.list.offset();
    set_system_dark(true);
    frame(16, true);
    check(ui.dark_surface() && ui.hotel_ == 1 && ui.reserved_hotel_ == 1 && ui.favorites_[1] &&
              v.list.offset() == list_offset, "Hotel list state survives system appearance");
    set_system_dark(false);
    frame(16, true);
    check(v.list.collapse() == 1 && !v.swipe.open() && element("stay-book").absolute_y() > list.footer,
          "Vertical scroll collapses the title without moving the footer");
    touch(rowX, rowY, 1, 195);
    check(v.list.offset() == 0 && !v.loadingMs, "Returning to the top cannot refresh");
    touch(rowX, rowY, 0, 65);
    check(!v.loadingMs && v.list.pull() == 0, "Short pull settles without loading");
    send(Event::mouse_down(rowX, rowY));
    send(Event::mouse_move(rowX, rowY + 136));
    check(v.list.armed() && !v.loadingMs, "Threshold waits for release");
    ui.cancel_drag();
    send(Event::mouse_up(-1, -1));
    check(!v.loadingMs && v.list.pull() == 0, "Cancel an armed refresh");
    send(Event::mouse_down(rowX, rowY));
    send(Event::mouse_move(rowX, rowY + 126));
    send(Event::mouse_up(rowX, rowY + 126));
    check(v.loadingMs > 0 && !map_button.is_effectively_visible(), "Reload after release");
    const auto remaining = v.loadingMs;
    check(v.list.pull() > 0 && !v.list.armed(), "Released pull settles into the loading preview");
    press("reload-stays");
    check(v.loadingMs < remaining, "A repeated request does not restart the loading sweep");
    frame(16, true);
    check(!v.loadingMs && ui.favorites_[1] &&
              ui.reserved_hotel_ == 1 && ui.hotel_ == 1, "Refresh preserves hotel choices");
    press("stay-book");
    check(ui.reserved_hotel_ == -1, "Cancel from list");
    press("stay-map");
    check(ui.hotel_ == 1 && ui.favorites_[1] && v.hotelMap, "Keep hotel selection");
    material(2);
    auto hotelPin = [&](int i) {
      auto f = v.camera.bounds(v.layout(width, height));
      return RoutePoint{f.project_x(hotel_pins[i].x / 276), f.project_y(hotel_pins[i].y / 142)};
    };
    const float middle = v.sheet.height();
    send(Event::mouse_down(width / 2, height - middle + 12));
    send(Event::mouse_move(width / 2, height - middle + 116));
    ui.cancel_drag();
    send(Event::mouse_up(-1, -1));
    frame(16, true);
    check(v.sheet.height() == middle && box.get_by_id("hotel-book")->visible(),
          "Cancelled drag restores booking control");
    auto pin = hotelPin(2);
    touch(pin.x, pin.y);
    check(ui.hotel_ == 2 && v.stop == 2, "Hit projected price on map");
    const float right = (width + std::min(width - 32, 480.f)) / 2;
    touch(right - 66, height - 42);
    check(ui.reserved_hotel_ == 2 && element("hotel-book").text() == "取消预订",
          "Map and list share the booking action");
    press("hotel-book");
    check(ui.reserved_hotel_ == -1 && element("hotel-book").text() == "模拟预订", "Cancel on map");
    press("hotel-book");
    touch(right - 24, height - v.sheet.height() + 82);
    check(ui.favorites_[2] && ui.reserved_hotel_ == 2, "Favorite preserves booking");
    check(!ui.pinch(width / 2, height - 100, 2, 0, 0), "Sheet owns touches");
    check(ui.pinch(pin.x, pin.y, 1.5f, 0, 0), "Zoom hotel map");
    auto zoomed = hotelPin(2);
    check(std::hypot(zoomed.x - pin.x, zoomed.y - pin.y) < .01f, "Zoom keeps anchor");
    touch(width / 2, 133, -68, 19);
    check(ui.hotel_ == 2 && hotelPin(2).x < zoomed.x, "Pan without selecting a price");
    touch(width / 2, height - v.sheet.height() + 15, 0, -208);
    check(v.sheet.target() == 2, "Expand hotel sheet");
    auto savedZoom = v.camera.zoom;
    const float saved_sheet = v.sheet.height();
    set_system_dark(true);
    frame(16, true);
    check(ui.dark_surface() && v.camera.zoom == savedZoom && v.sheet.height() == saved_sheet &&
              ui.reserved_hotel_ == 2, "Recolor the map in place without resizing the camera or sheet");
    set_system_dark(false);
    frame(16, true);
    touch(width - right + 43, height - v.sheet.height() + 96);
    check(v.photo() && v.image == 2 && ui.lodging_parent_.has_value(), "Preview selected room");
    ui.back();
    frame();
    check(photo_count(Count, "stay2.jpg") == 1, "One shared image above the map sheet");
    frame(16, true);
    check(v.hotelMap && v.sheet.target() == 2 && v.camera.zoom == savedZoom && ui.hotel_ == 2 &&
              !ui.lodging_parent_,
          "Return to expanded hotel map");
    touch(width / 2, height - v.sheet.height() + 210);
    check(ui.hotel_ == 0 && ui.reserved_hotel_ == 2, "Keep booking while browsing");
    send(Event::key_down(KeyCode::Left));
    check(ui.hotel_ == 2 && v.stop == 2, "Keyboard selects previous hotel");
    touch(width / 2, height - v.sheet.height() + 15, 0, 160);
    check(v.sheet.target() == 0 && !box.get_by_id("hotel-book")->visible(), "Hide compact booking");
    touch(width / 2, height - 36);
    check(v.sheet.target() == 1, "Restore hotel details");
    touch(width / 2, height - v.sheet.height() + 15, 0, -208);
    ui.back();
    frame(16, true);
    check(v.sheet.target() == 1 && v.hotelMap, "Back collapses hotel sheet");
    ui.back();
    frame(16, true);
    check(v.open && !v.hotelMap && ui.favorites_[2] && ui.hotel_ == 2, "Back restores listings");
    send(Event::key_down(KeyCode::End));
    const auto saved_offset = v.list.offset();
    const auto thumbnail = ui.room_frame(v, 0);
    touch(thumbnail.x + 31, thumbnail.y + 30);
    check(v.photo() && v.image == 0 && saved_offset > 0 &&
              std::abs(ui.source_frame().y - thumbnail.y) < .1f, "Open photo at scrolled source");
    touch(width / 2, height / 2, -width * .3f);
    press("dismiss");
    check(!v.open && photo_count(Count, "stay1.jpg") == 1, "One shared image above the list");
    frame(16, true);
    check(v.origin == Actions && ui.hotel_ == 1 && ui.reserved_hotel_ == 2,
          "Return to the viewed room and preserve booking");
    check(v.list.offset() == saved_offset, "Photo return preserves list scroll");
    box.set_viewport(820, 390);
    frame(16, true);
    send(Event::key_down(KeyCode::End));
    const auto small = ui.room_frame(v, 2);
    const auto listEnd = v.list.offset();
    press("stay-map");
    frame(16, true);
    press("hotel-list");
    frame(16, true);
    check(v.stays() && v.list.offset() == listEnd, "Unchanged map visit preserves list offset");
    check(small.y >= StayLayout::top && small.y + small.h < element("stay-book").absolute_y(),
          "Landscape scroll reveals the last room above booking");
    touch(small.x + 20, small.y + 20);
    check(v.photo() && v.image == 2, "Landscape thumbnail hit test");
    touch(410, 194, -260);
    touch(34, 34);
    const auto returned = ui.room_frame(v, 0);
    check(v.stays() && ui.hotel_ == 0 && returned.y >= StayLayout::top &&
              returned.y + returned.h < element("stay-book").absolute_y(),
          "Return to a different thumbnail even when it was offscreen");
    press("stay-map");
    frame(16, true);
    auto landscape = v.camera.bounds(v.layout(820, 390));
    auto markerY = landscape.project_y(hotel_pins[ui.hotel_].y / 142);
    check(markerY > 55 && markerY < 390 - v.sheet.height() - 40,
          "Selected hotel remains clear of toolbar and attribution after resize");
    box.set_viewport(width, height);
    frame(16, true);
    touch(105, 34);
    check(!v.hotelMap && v.open, "Explicit listing control");
    touch(34, 34);
    using Mesh = Gallery::Mesh;
    Mesh grid;
    grid.colors[0] = Color::Blue;
    grid.colors[4] = Color::Red;
    grid.center_x = .3f;
    grid.center_y = .7f;
    check(grid.sample(0, 0) == Color::Blue && grid.sample(.3f, .7f) == Color::Red,
          "Mesh preserves corner and moving center");
    int samples = 0, uploads = 0;
    ui.sample_cover = [&](const std::string &src) {
      ++samples;
      Mesh::Palette palette;
      palette.fill(src == "peaks.jpg" ? Color::Blue : Color::Red);
      return palette;
    };
    ui.upload_mesh = [&](const std::string &name, const Mesh::Pixels &pixels) {
      check(name == Gallery::mesh_source && pixels[3] == 255 && pixels.back() == 255,
            "Upload opaque mesh using one stable texture name");
      ++uploads;
    };
    tap(Bag, 125, 17);
    frame(16, true);
    frame(100);
    check(samples == 1 && uploads == 1, "No paused gradient churn");
    control(180, 493);
    frame(64);
    check(uploads > 1, "Visible playing view updates the gradient");
    frame(16, true);
    int frozen = uploads;
    frame(32, true);
    check(uploads == frozen, "Reduced motion freezes the palette");
    control(181, 417);
    check(ui.playing_ && ui.played_ > 105 && ui.played_ < 110, "Seek player");
    touch(34, 34);
    frozen = uploads;
    frame(1000);
    check(uploads == frozen, "Collapsed player stops decorative uploads");
    check(ui.played_ > 107 && !v.active(), "Keep demo progress");
    tap(Bag, 126, 17);
    frame(16, true);
    control(272, 493);
    check(ui.track_ == 1 && ui.played_ < 1 && samples == 2, "Next track samples the next cover");
    const auto warm = ui.mesh_.colors[0];
    ui.track(-1);
    frame(100);
    check(samples == 2 && ui.mesh_.colors[0].r < warm.r &&
              ui.mesh_.colors[0].r > (*ui.palettes_[0])[0].r,
          "Blend cached colors on a track change");
    frame(16, true);
    check(ui.mesh_.colors[0].b > warm.b, "Settle on the selected cover");
    touch(34, 34);
    if (width == 320) {
      frame(16, true);
      reveal(Booking);
      board_dates.set_interval("2026-01-01", "2026-01-03");
      box.set_focus(&element("board-dates"));
      send(Event::key_down(KeyCode::Enter));
      for (int month = 0; month < 24; ++month)
        send(Event::key_down(KeyCode::PageDown));
      send(Event::key_down(KeyCode::Enter));
      for (int i = 0; i < 6; ++i)
        tap(Booking, 331, 171);
      check(ui.nights() == 730 && board_total.text() == "1,232,640" && board_total.has_class("long"),
            "Group large fares and use the compact type size");
      check(*element("party-ring").attribute("data-motion-run") == "9",
            "Passenger edits replay the shared pulse from Toad");
      check(!ui.locked_ && !element("board-lock").has_class("saved"), "A changed stay releases the price");
    }
    app.request_close();
    app.shutdown();
  }
};
} // namespace patterns
int main() try {
  patterns::BoardTest::lifecycle();
  patterns::BoardTest::exercise(390, 760, true);
  for (int width : {1448, 320, 390, 430, 760, 1050, 1280})
    patterns::BoardTest::exercise(float(width), width == 1448 ? 878 : 760);
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
