#include <gUIkits/motion/drag_velocity.h>
#include <gUIkits/motion/fling.h>
#include <gUIkits/motion/layout.h>
#include "application.hpp"

namespace telemoji {
namespace {

void verify_demo(Chat &chat, HostView &ui, GCanvasWindowHost &host) {
  const auto check = [](bool pass, const char *context) {
    if (!pass)
      throw std::runtime_error(context);
  };
  const auto pump = [&] {
    if (const auto frame = host.pump_once(0); !frame)
      throw std::runtime_error(frame.error.message);
    ui.sync_fields();
    if (const auto frame = host.pump_once(0); !frame)
      throw std::runtime_error(frame.error.message);
  };
  const gUIkits::motion::SharedElement<Rect> photo{{48, 12, 40, 40}, {18, 180, 48, 48}};
  const auto middle = photo.sample(.5f);
  check(middle.x == 33 && middle.y == 96 && middle.w == 44 && middle.h == 44 &&
            photo.sample(-1).x == 48 && photo.sample(2).x == 18,
        "Shared avatar geometry did not follow the two measured bounds");
  pump();
  check(ui.view.fields()[SearchChats].w > 0 && ui.view.fields()[Composer].w == 0,
        "The compact window did not start in the chat list");
  auto &box = host.application().box();
  for (float size : {13.49f, 13.51f, 13.49f}) {
    for (bool bold : {false, true}) {
      const std::string sample = "Monday / 星期一";
      gUIkits::graphics::TextMetrics direct{};
      float cached = 0;
      check(box.measure_text(sample, "sans-serif", size, bold, direct) &&
                box.measure_text_width(sample, "sans-serif", size, bold, cached) &&
                cached == direct.width,
            "Cached text width disagreed with the active font at a fractional size");
    }
  }
  const auto dispatch = [&](Event event) {
    check(static_cast<bool>(host.application().dispatch_event(event)), "gUIkits input failed");
  };
  const auto click = [&](float x, float y) {
    dispatch(Event::mouse_move(x, y));
    dispatch(Event::mouse_down(x, y));
    dispatch(Event::mouse_up(x, y));
    pump();
  };
  const auto check_layout = [&](float width, float height) {
    RenderCommandList commands(box.renderer_capabilities());
    ui.view.paint(width, height, commands);
    for (const auto &field : ui.view.fields()) {
      if (field.w > 0 && field.h > 0)
        check(field.x >= 0 && field.y >= 0 && field.right() <= width && field.bottom() <= height,
              "A visible field extends outside the viewport");
    }
  };
  const auto composer_text = [&] {
    return box.query_selector("#composer")->widget_as<ComposerInput>()->text();
  };
  // A short viewport gives the five demo chats room to scroll. Exercise
  // the same gesture times and cancellation mapping as the mobile hosts.
  ui.view.mobile_interactions = true;
  check_layout(320, 320);
  // The visible row can differ from the active conversation, especially
  // after pinning or filtering. Keep the original model index throughout.
  check_layout(320, 568);
  const auto swipe_row = [&](float end, int release = 2) {
    ui.view.input(pointer_event(0, 255, 200, 0));
    ui.view.input(pointer_event(1, end, 203, 20));
    check(!ui.view.long_press(), "A swipe also triggered a long press");
    ui.view.input(pointer_event(release, end, 203, 30));
  };
  const auto tap_row = [&](float x, float y) {
    ui.view.input(pointer_event(0, x, y, 0));
    ui.view.input(pointer_event(2, x, y, 40));
  };
  const auto settle = [&] {
    for (int i = 0; i < 80 && ui.view.settling_row(); ++i) ui.view.advance_row(8, false);
    check(!ui.view.settling_row(), "Row animation never idled");
    check_layout(320, 568);
  };
  ui.view.input(pointer_event(0, 150, 205, 0));
  ui.view.input(pointer_event(1, 137, 190, 16));
  ui.view.input(pointer_event(1, 45, 180, 32));
  ui.view.input(pointer_event(3, 0, 0, 0));
  check(!ui.view.can_back() && !ui.view.take_swipe_feedback() && !ui.view.scrolling(),
        "A diagonal scroll changed axis or survived cancellation");
  const auto original_chats = chat.chats;
  swipe_row(200);
  settle();
  check(!ui.view.can_back() && !chat.thread_open() && !ui.view.take_swipe_feedback(),
        "Short swipe opened an action");
  swipe_row(120, 3);
  settle();
  check(!ui.view.can_back() && !ui.view.take_swipe_feedback(), "Cancelled swipe was committed");
  swipe_row(140);
  check(ui.view.take_swipe_feedback() && !ui.view.take_swipe_feedback(),
        "Opening a row must emit exactly one selection haptic");
  check(ui.view.advance_row(0, true) && !ui.view.settling_row(), "Reduced motion retained a spring");
  check_layout(320, 568);
  tap_row(268, 200);
  check(!ui.view.can_back() && chat.chats[0].value("unread", 0) == 0 && !chat.thread_open(),
        "Read action opened the wrong chat");
  check_layout(320, 568);
  swipe_row(120);
  settle();
  ui.view.input(pointer_event(0, 100, 200, 0));
  ui.view.input(pointer_event(1, 240, 202, 30));
  ui.view.input(pointer_event(3, 0, 0, 40));
  settle();
  check(ui.view.can_back() && !ui.view.take_swipe_feedback(),
        "Cancelling a close lost the open state or repeated feedback");
  ui.view.input(pointer_event(0, 100, 200, 0));
  ui.view.input(pointer_event(1, 240, 202, 30));
  ui.view.input(pointer_event(2, 240, 202, 40));
  settle();
  check(!ui.view.can_back() && !ui.view.take_swipe_feedback(), "Right swipe did not close the row");
  ui.view.input(pointer_event(0, 120, 200, 0));
  check(ui.view.long_press() && !ui.view.long_press(), "Repeated hold reopened the menu");
  check_layout(320, 568);
  ui.view.input(pointer_event(2, 120, 320, 600));
  check(chat.chats[0].value("pinned", false) && ui.view.can_back(),
        "Long press selected a menu item on release");
  tap_row(120, 320);
  check(!chat.chats[0].value("pinned", false) && !ui.view.can_back(), "Unpin action failed");
  check_layout(320, 568);
  swipe_row(115);
  ui.view.advance_row(16, false);
  check_layout(320, 568);
  tap_row(270, 200);
  check(chat.chats[1].value("unread", 0) == 1 && chat.chats[0].value("unread", 0) == 0,
        "Reordered row changed the original conversation");
  chat.chats = original_chats;
  chat.toast.clear();
  check_layout(320, 568);
  ui.view.input(pointer_event(0, 120, 200, 0));
  check(ui.view.long_press(), "Cannot reopen the conversation actions");
  check_layout(320, 568);
  tap_row(120, 200);
  check(!ui.view.can_back() && !chat.thread_open(), "Outside tap reached a chat behind the menu");
  check_layout(320, 568);
  swipe_row(140);
  settle();
  ui.view.input(Event::key_down(KeyCode::Escape));
  check(!ui.view.can_back() && !chat.thread_open(), "Back did not dismiss the row");
  swipe_row(140);
  check_layout(320, 320);
  check(!ui.view.can_back() && !ui.view.settling_row(), "Resize retained row actions");
  const auto swipe = [&](int release, float at) {
    ui.view.input(pointer_event(0, 120, 290, 0));
    ui.view.input(pointer_event(1, 120, 270, 16));
    ui.view.input(pointer_event(1, 120, 250, 32));
    ui.view.input(pointer_event(release, 120, 250, at));
  };
  swipe(2, 40);
  check(chat.list_scroll == 40 && ui.view.scrolling(), "A quick swipe lost momentum");
  check(ui.view.advance_scroll(16, false) && chat.list_scroll > 40, "List stopped at lift");
  ui.view.input(pointer_event(0, 120, 199, 0));
  ui.view.input(pointer_event(2, 120, 199, 8));
  check(!ui.view.scrolling() && !chat.thread_open(), "Braking a fling activated a chat");
  chat.list_scroll = 0;
  swipe(3, 40);
  check(!ui.view.scrolling() && !chat.thread_open(), "Cancel started a fling or opened a chat");
  swipe(2, 200);
  check(!ui.view.scrolling(), "A stationary finger retained stale momentum");
  swipe(2, 40);
  const float held = chat.list_scroll;
  check(!ui.view.advance_scroll(16, true) && !ui.view.scrolling() && chat.list_scroll == held,
        "Reduced motion continued scrolling");
  swipe(2, 40);
  for (int i = 0; i < 90 && ui.view.scrolling(); ++i) ui.view.advance_scroll(8, false);
  check(!ui.view.scrolling() && chat.list_scroll == 204, "List did not stop at the boundary");
  chat.list_scroll = 0;
  swipe(2, 40);
  check_layout(320, 568);
  check(!ui.view.scrolling() && chat.list_scroll == 0, "Resize retained a stale fling");
  chat.popup = Popup::Settings;
  check_layout(320, 320);
  swipe(2, 40);
  check(ui.view.scrolling() && ui.view.advance_scroll(16, false) && chat.list_scroll == 0,
        "Settings fling escaped into the chat list");
  ui.view.cancel_pointer();
  chat.popup = Popup::None;
  check_layout(320, 568);
  ui.view.mobile_interactions = false;
  gUIkits::motion::DragVelocity velocity;
  velocity.reset(0, 0);
  velocity.move(-20, 20);
  velocity.move(-25, 20);
  check(velocity.release(24) == -1000, "Duplicate timestamp changed velocity");
  velocity.move(-10, 30);
  check(velocity.release(31) > 0 && velocity.release(29) == 0, "Reversal retained old velocity");
  const auto coast = [](int hz) {
    gUIkits::motion::Fling fling;
    fling.start(1500);
    float offset = 0;
    for (int i = 0; i < hz / 2; ++i)
      fling.advance(1000.0f / hz, [&](float dy) { offset += dy; return true; });
    return offset;
  };
  check(std::abs(coast(60) - coast(120)) < .01f, "Fling distance depended on the display rate");
  click(285, 32);
  check(chat.popup == Popup::Settings && ui.view.fields()[SearchChats].w == 0,
        "The settings button did not open a separate screen");
  click(230, 234);
  click(180, 346);
  click(180, 410);
  check(chat.dark && !chat.preferences.large_emoji && !chat.preferences.demo_replies,
        "Settings did not apply changes immediately");
  box.set_focus(box.query_selector("#view"));
  dispatch(Event::key_down(KeyCode::Escape));
  pump();
  check(chat.popup == Popup::None && ui.view.fields()[SearchChats].w > 0,
        "Escape did not return to the chats screen");

  dispatch(Event::key_down(KeyCode::Tab));
  dispatch(Event::key_down(KeyCode::Enter));
  pump();
  check(chat.popup == Popup::Settings, "The settings button was unreachable by keyboard");
  dispatch(Event::key_down(KeyCode::Tab));
  dispatch(Event::key_down(KeyCode::Space));
  pump();
  check(!chat.dark, "The theme control did not respond to the keyboard");
  check_layout(1040, 350);
  check(chat.popup == Popup::Settings && ui.view.fields()[SearchChats].w == 0,
        "Opening settings over the split layout exposed background fields");
  ui.invalidate();
  pump();
  dispatch(Event::key_down(KeyCode::Escape));
  pump();

  Chat silent_demo(chat.data);
  silent_demo.preferences.demo_replies = false;
  const auto message_count = silent_demo.messages().size();
  silent_demo.send("A local test message");
  check(silent_demo.next_wake_ms(Clock::now()) >= 0, "Send did not schedule a response");
  silent_demo.advance(Clock::now() + 3s);
  check(silent_demo.next_wake_ms(Clock::now() + 3s) == -1, "Idle chat scheduled a frame");
  silent_demo.notify("Notice", "");
  auto deadline = silent_demo.toast_until;
  check(silent_demo.next_wake_ms(deadline - 10ms) == 10, "Wrong toast deadline");
  silent_demo.advance(deadline);
  check(silent_demo.next_wake_ms(deadline) == -1, "Expired toast kept the clock alive");
  check(silent_demo.messages().size() == message_count + 1 && !silent_demo.typing(),
        "Turning off demo replies still produced an automatic response");

  chat.dark = false;
  chat.preferences = {};
  ui.invalidate();
  pump();
  const auto search = ui.view.fields()[SearchChats];
  click(search.x + 6, search.y + 12);
  check(box.focused_element() == box.query_selector("#chat-search"),
        "Search did not take native focus");
  dispatch(Event::text_input("Elena"));
  check(box.focused_element()->widget_as<InputWidget>()->text() == "Elena",
        "Native search input failed");
  ui.encode_field(SearchChats, "");
  pump();
  click(120, 199);
  check(chat.thread_open() && ui.view.fields()[Composer].w > 0,
        "Choosing a chat did not open its conversation");

  ui.view.mobile_interactions = true;
  check_layout(320, 280);
  bool selected_message = false;
  for (int y = 188; y >= 100 && !selected_message; y -= 12) {
    ui.view.input(pointer_event(0, 155, y, 0));
    selected_message = ui.view.long_press();
    ui.view.input(pointer_event(2, 155, y, 650));
  }
  check(selected_message && !chat.selected.empty() && !ui.view.can_preview_back(),
        "A bubble hold did not retain the message actions after lift");
  ui.view.input(Event::key_down(KeyCode::Escape));
  check(chat.selected.empty() && chat.thread_open(), "Closing message actions popped the thread");
  ui.view.input(pointer_event(0, 120, 145, 0));
  ui.view.input(pointer_event(1, 120, 170, 20));
  ui.view.input(pointer_event(2, 120, 170, 30));
  check(chat.scroll_from_bottom == 25 && ui.view.advance_scroll(16, false) &&
            chat.scroll_from_bottom > 25, "Thread fling used the wrong origin");
  const float thread_position = chat.scroll_from_bottom;
  ui.view.cancel_pointer();
  chat.popup = Popup::Emoji;
  check_layout(320, 280);
  ui.view.input(pointer_event(0, 120, 185, 0));
  ui.view.input(pointer_event(1, 120, 165, 16));
  ui.view.input(pointer_event(2, 120, 165, 20));
  check(chat.emoji_scroll == 20 && ui.view.advance_scroll(16, false) &&
            chat.emoji_scroll > 20 && chat.scroll_from_bottom == thread_position,
        "Emoji fling moved the underlying conversation");
  ui.view.input(Event::key_down(KeyCode::Escape));
  check(!ui.view.scrolling() && chat.popup == Popup::None, "Back retained popup momentum");
  chat.scroll_from_bottom = chat.emoji_scroll = 0;
  {
    gUIkits::interaction::BottomSheet sheet;
    sheet.present();
    check(sheet.advance(16, false) && sheet.progress() > 0 && sheet.progress() < 1,
          "Sheet entry skipped its intermediate frame");
    sheet.advance(0, true);
    check(!sheet.needs_frame() && !sheet.begin_drag(20, 0, 0) &&
              !sheet.begin_drag(20, -5, 0) && sheet.begin_drag(20, 240, 0),
          "Sheet accepted an invalid height or rejected a valid one");
    sheet.drag(260, 50);
    sheet.release(60, true);
    sheet.advance(0, true);
    check(sheet.visible() && sheet.progress() == 1, "Cancellation dismissed the sheet");
    sheet.begin_drag(0, 240, 0);
    sheet.drag(36, 16);
    sheet.release(30);
    check(sheet.dismissing(), "Fast short drag lost release velocity");
    sheet.advance(24, false);
    const float interrupted = sheet.progress();
    sheet.present();
    check(sheet.progress() == interrupted && !sheet.dismissing(), "Reopening jumped to an endpoint");
    sheet.advance(0, true);
    sheet.begin_drag(0, 240, 0);
    sheet.drag(36, 16);
    sheet.release(150);
    sheet.advance(0, true);
    check(sheet.progress() == 1, "A paused short drag dismissed the sheet");
  }
  const auto settle_sheet = [&] {
    for (int i = 0; i < 90 && ui.view.sheet_animating(); ++i) ui.view.advance_sheet(8, false);
    check(!ui.view.sheet_animating(), "Bottom sheet kept requesting frames");
    check_layout(320, 568);
  };
  const Chat before_sheets = chat;
  ui.encode_field(Composer, "Unsent draft");
  check_layout(320, 568);
  tap_row(230, 530);
  check(chat.popup == Popup::Attachment && ui.view.sheet_animating() && !ui.view.begin_back(),
        "Attachment sheet did not capture navigation");
  settle_sheet();
  check(ui.view.fields()[Composer].w == 0, "Composer intercepted an attachment action");
  ui.view.input(Event::key_down(KeyCode::PageUp));
  check(chat.scroll_from_bottom == 0, "Page Up scrolled the conversation behind its sheet");
  ui.view.input(pointer_event(0, 140, 310, 0));
  ui.view.input(pointer_event(1, 140, 512, 130));
  ui.view.input(pointer_event(3, 0, 0, 150));
  settle_sheet();
  check(chat.popup == Popup::Attachment, "Interrupted drag dismissed attachments");
  ui.view.input(pointer_event(0, 140, 310, 0));
  ui.view.input(pointer_event(1, 140, 512, 130));
  ui.view.input(pointer_event(2, 140, 512, 150));
  settle_sheet();
  check(chat.popup == Popup::None && chat.thread_open(), "Downward drag popped the conversation");
  tap_row(230, 530);
  settle_sheet();
  tap_row(110, 190);
  settle_sheet();
  check(chat.popup == Popup::None && chat.selected.empty(), "Backdrop tap activated a message");
  tap_row(230, 530);
  settle_sheet();
  tap_row(130, 524);
  check_layout(320, 568);
  ui.sync_fields();
  check(chat.popup == Popup::Poll && ui.focused_field() == Question && ui.poll_has_next(),
        "Poll sheet did not focus its question");
  const auto before_poll = chat.messages().size();
  ui.encode_field(Question, "Vote draft");
  check(ui.poll_return(), "Question ignored the keyboard action");
  ui.sync_fields();
  check(ui.focused_field() == Option1 && ui.poll_has_next(), "Next skipped the first option");
  ui.encode_field(Option1, "First");
  check_layout(320, 188);
  ui.sync_fields();
  check(ui.view.fields()[Option1].w > 0 && ui.view.fields()[Option2].w == 0,
        "Short viewport failed to isolate the current option");
  ui.poll_return();
  ui.sync_fields();
  check_layout(320, 188);
  ui.sync_fields();
  check(ui.focused_field() == Option2 && !ui.poll_has_next(), "Next lost the last option");
  check(ui.view.fields()[Option2].w > 0 && ui.view.fields()[Composer].w == 0,
        "Keyboard resize covered the current poll field");
  ui.encode_field(Option2, "Second");
  ui.poll_return();
  check(chat.messages().size() == before_poll && ui.focused_field() < 0, "Done sent a poll");
  ui.view.input(Event::key_down(KeyCode::Escape));
  settle_sheet();
  check(chat.thread_open() && chat.popup == Popup::None && composer_text() == "Unsent draft",
        "Cancelling the poll lost the composer draft");
  const auto switch_thread = [&](float row) {
    tap_row(24, 32);
    ui.advance_navigation(0, true);
    check_layout(320, 568);
    tap_row(120, row);
    ui.advance_navigation(0, true);
    check_layout(320, 568);
  };
  switch_thread(269);
  check(chat.active == 1 && ui.field_text(Question).empty() && ui.field_text(Option2).empty(),
        "A poll draft crossed conversations");
  switch_thread(199);
  check(chat.active == 0 && ui.field_text(Option2) == "Second" && composer_text() == "Unsent draft",
        "Returning to the conversation lost a draft");
  tap_row(230, 530);
  settle_sheet();
  tap_row(130, 524);
  check_layout(320, 568);
  check(ui.field_text(Question) == "Vote draft", "Reopening discarded the question");
  tap_row(48, 532);
  check_layout(320, 568);
  check(chat.poll_options == 3 && ui.view.fields()[Option3].h > 0, "Add option did not relayout");
  tap_row(48, 532);
  check_layout(320, 320);
  check(chat.poll_options == 4 && ui.view.fields()[Option4].h >= 24, "Fourth option clipped");
  check_layout(320, 568);
  tap_row(255, 532);
  check(chat.popup == Popup::None && chat.messages().size() == before_poll + 1 &&
            composer_text() == "Unsent draft" && ui.field_text(Question).empty(),
        "Poll submission changed the draft or failed to clear the form");
  check_layout(320, 568);
  const auto open_picker = [&](float y) {
    tap_row(230, 530);
    settle_sheet();
    tap_row(120, y);
    const auto request = ui.view.attachments.take_request();
    check(!ui.view.attachments.take_request().id, "Picker request was delivered twice");
    settle_sheet();
    return request;
  };
  const auto library = open_picker(366);
  check(library.kind == AttachmentRequest::Photo && !ui.view.attachments.finish({library.id}),
        "Cancelling a photo created an attachment");
  const auto failed = open_picker(420);
  check(!ui.view.attachments.finish({failed.id, {}, {}, "Camera unavailable"}) &&
            chat.toast == "Camera unavailable" && chat.messages().size() == before_poll + 1,
        "Failed capture added a message or hid the error");
  chat.toast.clear();
  const auto delayed = open_picker(472);
  tap_row(230, 530);
  settle_sheet();
  tap_row(130, 524);
  check_layout(320, 568);
  check(!ui.view.attachments.finish({delayed.id, "late.pdf", {}, {}, 10}) && chat.popup == Popup::Poll,
        "A late import replaced the poll");
  chat.toast.clear();
  ui.view.input(Event::key_down(KeyCode::Escape));
  settle_sheet();
  const auto camera = open_picker(420);
  check(camera.kind == AttachmentRequest::Camera, "Camera did not launch");
  switch_thread(269);
  switch_thread(199);
  const auto file = open_picker(472);
  check(file.kind == AttachmentRequest::Document &&
            !ui.view.attachments.finish({camera.id, "stale.jpg", {}, {}, 100}) &&
            ui.view.attachments.finish({file.id, "report.txt", {}, {}, 12}) &&
            !ui.view.attachments.finish({file.id, "again.txt", {}, {}, 12}),
        "Attachment request accepted a stale or duplicate result");
  check(chat.messages().size() == before_poll + 2 && composer_text() == "Unsent draft" &&
            content(chat.messages().back()) == "report.txt", "Import did not preserve the draft");
  chat = before_sheets;
  ui.encode_field(Composer, "");
  ui.view.mobile_interactions = false;
  check_layout(320, 568);
  ui.invalidate();
  pump();

  ui.encode_field(Composer, "Draft for Elena");
  box.set_focus(box.query_selector("#composer"));
  chat.selected = "message";
  check(ui.view.can_back() && !ui.view.begin_back(), "Selection did not take back priority");
  ui.view.input(Event::key_down(KeyCode::Escape));
  check(chat.selected.empty() && chat.thread_open(), "Back discarded the conversation");
  int recordings = 0;
  uint64_t original_page = 0;
  ui.view.thread_layer = [&](const auto &snapshot, float progress, bool fresh) {
    check(!snapshot.commands().empty() && progress > 0, "Invalid conversation layer");
    if (fresh) {
      ++recordings;
      const auto key = snapshot.signature();
      if (recordings == 1) original_page = key;
      else check((key != original_page) == chat.search_messages,
                 "Conversation cache key did not follow the rendered content");
    }
    return false; // Exercise direct replay when a GPU texture cannot be allocated.
  };
  check(ui.view.begin_back(), "Could not preview the chat list");
  chat.pages.update_back(.5f);
  ui.advance_navigation(0, false);
  pump();
  check(ui.view.back_offset() == 160 && box.query_selector("#composer")->presentation_x() == 160 &&
            ui.view.fields()[SearchChats].w == 0 && chat.thread_open(),
        "Preview moved the wrong controls or exposed the background search");
  chat.pages.update_back(.25f);
  ui.advance_navigation(0, false);
  pump();
  check(recordings == 1 && ui.view.fields()[Composer].w > 0 && ui.focused_field() == Composer,
        "Reversing a gesture rebuilt the snapshot or dropped its editor");
  for (bool show_search : {true, false}) {
    chat.search_messages = show_search;
    ui.invalidate();
    pump();
  }
  check(recordings == 3, "Changed page content reused stale commands");
  ui.view.thread_layer = {};
  chat.pages.release_back(false);
  for (int i = 0; i < 60 && chat.pages.needs_frame(); ++i)
    ui.advance_navigation(1.0 / 60, false);
  pump();
  check(!chat.pages.busy() && ui.view.back_offset() == 0 && chat.thread_open() &&
            composer_text() == "Draft for Elena" && ui.focused_field() == Composer,
        "Cancelling back lost the editor or draft");
  // Simulate the Android host retaining both recordings after cancellation.
  int list_records = 0, thread_records = 0;
  ui.view.backdrop_layer = [&](const auto &, float, bool fresh) {
    if (fresh) ++list_records;
    return false;
  };
  ui.view.thread_layer = [&](const auto &, float, bool fresh) {
    if (fresh) ++thread_records;
    return false;
  };
  const auto preview = [&] {
    check(ui.view.begin_back(), "Could not restart back");
    chat.pages.update_back(.3f);
    ui.advance_navigation(0, false);
    pump();
  };
  const auto cancel = [&] {
    chat.pages.release_back(false);
    for (int i = 0; i < 60 && chat.pages.needs_frame(); ++i)
      ui.advance_navigation(1.0 / 60, false);
    pump();
  };
  preview();
  cancel();
  preview();
  check(list_records == 1 && thread_records == 1 && ui.focused_field() == Composer,
        "Unchanged pages were recorded again after cancel");
  ui.encode_field(Composer, "Edited while tracking");
  pump();
  check(list_records == 1 && thread_records == 2,
        "Editing the conversation moved the background or reused the old thread");
  cancel();
  preview();
  check(list_records == 2 && thread_records == 3, "Deferred list change survived cancellation");
  cancel();
  ui.encode_field(Composer, "Draft for Elena");
  pump();
  preview();
  check(list_records == 3 && thread_records == 4, "Idle edit reused stale recordings");
  cancel();
  ui.view.discard_pages();
  preview();
  check(list_records == 4 && thread_records == 5, "Eviction kept a page recording alive");
  ui.invalidate();
  chat.pages.release_back(false);
  ui.advance_navigation(1.0 / 120, false);
  preview();
  check(list_records == 5 && thread_records == 6,
        "Interrupting a cancellation reused a stale background");
  ui.view.thread_layer = {};
  ui.view.backdrop_layer = {};
  check_layout(768, 620);
  check(!ui.view.can_back() && !chat.pages.busy() && ui.view.back_offset() == 0,
        "A split layout retained compact back handling");
  check(ui.view.fields()[SearchChats].w > 0 && ui.view.fields()[Composer].w > 0,
        "The split layout did not fit at its breakpoint");
  check_layout(767, 620);
  check(ui.view.fields()[SearchChats].w == 0 && ui.view.fields()[Composer].w > 0,
        "Narrowing the window did not preserve the open thread");
  check_layout(320, 568);
  check(chat.active == 0 && composer_text() == "Draft for Elena",
        "Resizing changed the conversation or draft");
  ui.invalidate();
  pump();
  check(ui.view.begin_back(), "Could not resume navigation after resize");
  chat.pages.update_back(.7f);
  chat.pages.release_back(true);
  for (int i = 0; i < 60 && chat.pages.needs_frame(); ++i)
    ui.advance_navigation(1.0 / 60, false);
  pump();
  check(!ui.view.can_back() && !chat.thread_open() && ui.view.fields()[SearchChats].w > 0 &&
            ui.view.fields()[Composer].w == 0,
        "Back did not open the compact chat list");
  ui.view.mobile_interactions = true;
  click(120, 269);
  check(chat.pages.needs_frame(), "Opening a compact conversation did not start a transition");
  ui.advance_navigation(.04, false);
  pump();
  check(ui.view.back_offset() > 0 && ui.view.back_offset() < 320, "Entry skipped the middle frame");
  ui.advance_navigation(0, true);
  pump();
  check(!chat.pages.busy() && ui.view.back_offset() == 0, "Reduced motion left entry active");
  check(chat.active == 1 && ui.view.fields()[Composer].w > 0 && composer_text().empty(),
        "Switching chats left the previous recipient's draft in the composer");
  click(24, 32);
  check(chat.pages.needs_frame(), "Toolbar back skipped the transition");
  ui.advance_navigation(0, true);
  pump();
  ui.view.mobile_interactions = false;
  click(120, 199);
  check(chat.active == 0 && chat.thread_open() && composer_text() == "Draft for Elena",
        "Returning to a conversation did not restore its draft");
  check_layout(1040, 700);
  check(ui.view.fields()[SearchChats].w > 0 && composer_text() == "Draft for Elena",
        "Widening the window did not restore the sidebar and keep the draft");
  ui.invalidate();
  pump();
  click(290, 32);
  click(204, 81);
  check(ui.view.fields()[SearchMessages].w > 0 &&
            box.focused_element() == box.query_selector("#message-search"),
        "Conversation search was unreachable in the narrow header");
  click(298, 82);
  check(ui.view.fields()[SearchMessages].w == 0, "Conversation search did not close");
  ui.encode_field(Composer, "");

  const auto initial = chat.messages().size();
#ifndef GUIKITS_TURBO_AUDIO
  pump();
  click(284, 529);
  check(chat.recording == Clock::time_point{} && chat.toast == "Voice input unavailable in this build",
        "A build without audio started a recording");
  click(284, 529);
  check(chat.messages().size() == initial && chat.recording == Clock::time_point{},
        "An unavailable microphone produced a voice message");
#endif
  const auto original = value(chat.messages().back(), "id");
  chat.reply = original;
  const auto composer = ui.view.fields()[Composer];
  click(composer.x + 6, composer.y + 12);
  check(box.focused_element() == box.query_selector("#composer"),
        "Composer did not take native focus");
  dispatch(Event::text_input("Hello from native gUIkits 👋"));
  dispatch(Event::key_down(KeyCode::Enter, static_cast<int>(KeyMod::Shift)));
  dispatch(Event::text_input("Second line"));
  dispatch(Event::key_down(KeyCode::Enter));
  check(chat.messages().size() == initial + 1 && chat.messages().back().contains("replyTo"),
        "Reply was not sent");
  const auto sent = value(chat.messages().back(), "id");
  check(value(chat.messages().back(), "text") == "Hello from native gUIkits 👋\nSecond line",
        "Native UTF-8 input or Shift+Enter was lost");
  chat.react(sent, "🔥");
  check(chat.messages().back().at("reactions").size() == 1, "Reaction was not recorded");
  chat.pin(sent);
  check(value(chat.current(), "pinnedMessageId") == sent, "Message was not pinned");
  chat.edit = sent;
  ui.encode_field(Composer, "Edited message");
  ui.view.send();
  check(value(chat.messages().back(), "text") == "Edited message", "Message was not edited");
  chat.advance(Clock::now() + 1s);
  check(value(chat.messages().back(), "status") == "read", "Read receipt did not advance");
  chat.advance(Clock::now() + 2s);
  check(chat.typing(), "Typing indicator did not advance");
  chat.advance(Clock::now() + 3s);
  check(chat.messages().size() == initial + 2, "Simulated reply did not arrive");
  chat.erase(sent);
  check(value(chat.current(), "pinnedMessageId").empty(), "Deleted message remained pinned");
  chat.popup = Popup::Poll;
  chat.poll_options = 4;
  check_layout(568, 320);
  check(ui.view.fields()[Question].w > 0 && ui.view.fields()[Option4].h >= 22 &&
            ui.view.fields()[Composer].w == 0,
        "The poll form did not fit inside a short viewport");
  ui.invalidate();
  pump();
  const auto fill = [&](Field field, const char *text) {
    const auto area = ui.view.fields()[field];
    click(area.x + 8, area.y + 12);
    dispatch(Event::text_input(text));
  };
  fill(Question, "Which design?");
  fill(Option1, "A");
  fill(Option2, "B");
  dispatch(Event::key_down(KeyCode::Enter));
  pump();
  check(chat.popup == Popup::None &&
            value(chat.messages().back()["attachment"], "title") == "Which design?",
        "Poll was not submitted from its native form");
  const auto poll = value(chat.messages().back(), "id");
  chat.vote(poll, 1);
  check(chat.messages().back()["attachment"]["options"][1].value("votes", 0) == 1,
        "Vote was not counted");
  pump();
  click(290, 32);
  click(204, 117);
  check(chat.popup == Popup::Call, "Voice call preview did not open");
  dispatch(Event::key_down(KeyCode::Escape));
  pump();
  check(chat.popup == Popup::None, "Voice call preview did not close");
  std::cout << "Telemoji layouts, settings, navigation, scrolling, row actions, editor and chat actions passed\n";
}

} // namespace
} // namespace telemoji

int main(int, char **argv) {
  try {
    telemoji::with_application(argv[0], {}, 320, 568, false, false, false,
                               [](auto &host, auto &chat, auto &display) {
      telemoji::verify_demo(chat, display, host);
      const auto closed = host.request_close();
      if (!closed || !host.pump_once(0))
        throw std::runtime_error("gUIkits shutdown failed");
    });
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "Telemoji tests: " << error.what() << '\n';
    return 1;
  }
}
