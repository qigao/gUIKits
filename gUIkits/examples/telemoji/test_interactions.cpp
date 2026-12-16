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
  pump();
  check(ui.view.fields()[SearchChats].w > 0 && ui.view.fields()[Composer].w == 0,
        "The compact window did not start in the chat list");
  auto &box = host.application().box();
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
  silent_demo.advance(Clock::now() + 3s);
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
  check(chat.thread_open && ui.view.fields()[Composer].w > 0,
        "Choosing a chat did not open its conversation");

  ui.encode_field(Composer, "Draft for Elena");
  check_layout(768, 620);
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
  click(24, 32);
  check(!chat.thread_open && ui.view.fields()[SearchChats].w > 0 &&
            ui.view.fields()[Composer].w == 0,
        "Back did not open the compact chat list");
  click(120, 269);
  check(chat.active == 1 && ui.view.fields()[Composer].w > 0 && composer_text().empty(),
        "Switching chats left the previous recipient's draft in the composer");
  click(24, 32);
  click(120, 199);
  check(chat.active == 0 && chat.thread_open && composer_text() == "Draft for Elena",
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
  std::cout << "Telemoji settings, responsive layouts, navigation, drafts, editor, and chat actions passed\n";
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
