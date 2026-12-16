#include "application.hpp"

namespace relay {
namespace {

void verify_interactions(gUIkits::GCanvasWindowHost &host, Softphone &phone) {
  using gUIkits::Event;
  using gUIkits::KeyCode;
  auto &app = host.application();
  const auto require = [](bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
  };
  const auto send = [&](Event event) {
    require(static_cast<bool>(app.dispatch_event(event)), "gUIkits event dispatch failed");
  };
  const auto tap_element = [&](const gUIkits::Element &button) {
    const float x = button.absolute_x() + button.width() / 2;
    const float y = button.absolute_y() + button.height() / 2;
    send(Event::mouse_down(x, y));
    send(Event::mouse_up(x, y));
  };
  const auto tap = [&](const char *id) {
    require(static_cast<bool>(host.pump_once(0)), "gUIkits frame failed");
    tap_element(phone.element(id));
  };
  const auto repeat_rows = [&](const char *list_id) {
    std::vector<const gUIkits::Element *> rows;
    for (const auto *child : phone.element(list_id).children()) {
      const auto *elem = static_cast<const gUIkits::Element *>(child);
      if (elem && !elem->is_widget_owned()) rows.push_back(elem);
    }
    return rows;
  };
  const auto row_text = [&](const gUIkits::Element &row, const char *cls) -> std::string {
    std::vector<const gUIkits::Element *> stack{&row};
    while (!stack.empty()) {
      const auto *cur = stack.back();
      stack.pop_back();
      if (cur->has_class(cls)) return cur->text();
      for (const auto *child : cur->children()) {
        if (const auto *elem = static_cast<const gUIkits::Element *>(child)) {
          stack.push_back(elem);
        }
      }
    }
    return {};
  };
  const auto tap_row = [&](const char *list_id, std::size_t index) {
    require(static_cast<bool>(host.pump_once(0)), "gUIkits frame failed");
    const auto rows = repeat_rows(list_id);
    require(index < rows.size(), "Expected repeated row does not exist");
    tap_element(*rows[index]);
  };
  const auto field = [&](const char *id) -> gUIkits::InputWidget & {
    auto *widget = phone.element(id).widget_as<gUIkits::InputWidget>();
    require(widget != nullptr, "Expected an editable field");
    return *widget;
  };
  tap("start-call");
  require(phone.element("dial-hint").text() == "Enter a phone number to call",
          "An empty number did not show validation");
  const auto &erase = phone.element("backspace");
  require(erase.absolute_x() + erase.width() < app.box().viewport_width(),
          "The dial pad extends past the window edge");
  tap("digit-4");
  send(Event::text_input("15"));
  require(phone.element("digits").text() == "415", "Dial entry did not accept pointer and keyboard input");
  send(Event::key_down(KeyCode::Backspace));
  require(phone.element("digits").text() == "41", "Keyboard backspace did not edit the number");
  send(Event::key_down(KeyCode::Tab));
  require(app.box().focused_element() == &phone.element("digit-5"), "Tab did not move to the next key");
  tap("start-call");
  require(phone.element("call-status-text").text() == "Calling…", "Outgoing call did not start");
  phone.advance(Clock::now() + 2s);
  require(phone.element("mute").attribute("aria-pressed") != nullptr, "Call controls were not enabled");
  tap("call-keypad");
  tap("digit-2");
  require(phone.element("digits").text() == "2", "The in-call keypad did not record a touch tone");
  tap("start-call");
  tap("mute");
  require(*phone.element("mute").attribute("aria-pressed") == "true", "Mute toggle did not update");
  tap("speaker");
  require(phone.element("speaker-text").text() == "Speaker on", "Speaker toggle did not update");
  tap("hold");
  require(phone.element("call-status-text").text().find("On hold") == 0, "Hold did not update the call");
  tap("end-call");
  {
    const auto recents = repeat_rows("recents-list");
    require(!recents.empty() && row_text(*recents[0], "record-name") == "Unknown number",
            "Call was not added to Recents");
  }
  tap("nav-contacts");
  tap("search");
  send(Event::text_input("Avery"));
  require(app.box().bindings().inputs().string("search_query") == "Avery",
          "Two-way search bind:value did not sync back to data context");
  {
    const auto contacts = repeat_rows("contacts-list");
    require(contacts.size() == 1 && row_text(*contacts[0], "record-name") == "Avery Chen",
            "Contact search results are incorrect");
  }
  tap("contact-add");
  send(Event::text_input("Avery Demo"));
  tap("contact-number-input");
  send(Event::text_input("4155550101"));
  tap("contact-save");
  {
    const auto contacts = repeat_rows("contacts-list");
    require(contacts.size() == 2 && row_text(*contacts[1], "record-name") == "Avery Demo",
            "New contact is missing");
  }
  tap_row("contacts-list", 1);
  require(field("contact-name-input").text() == "Avery Demo", "Contact values did not load");
  field("contact-name-input").set_text("Avery Example");
  tap("contact-save");
  {
    const auto contacts = repeat_rows("contacts-list");
    require(contacts.size() == 2 && row_text(*contacts[1], "record-name") == "Avery Example",
            "Contact edit did not save");
  }
  tap_row("contacts-list", 1);
  tap("contact-delete");
  tap("contact-keep");
  require(field("contact-name-input").text() == "Avery Example", "Cancel deletion lost the contact");
  tap("contact-delete");
  tap("contact-remove");
  require(repeat_rows("contacts-list").size() == 1, "Deleted contact remained in results");
  tap_row("contacts-list", 0);
  tap("contact-video");
  require(!phone.element("video-screen").has_class("hidden") &&
              phone.element("video-name").text() == "Avery Chen",
          "The contact did not open a video call");
  require(phone.element("video-remote-frame").has_class("hidden"), "Remote frame appeared before connect");
  phone.advance(Clock::now() + 2s);
  require(!phone.element("video-remote-frame").has_class("hidden") &&
              phone.element("video-wait").has_class("hidden"), "Remote frame did not appear after connect");
  tap("video-camera");
  require(phone.element("video-local-frame").has_class("hidden") &&
              !phone.element("video-remote-frame").has_class("hidden"),
          "Pausing the local camera removed the wrong frame");
  tap("video-camera");
  require(!phone.element("video-local-frame").has_class("hidden"), "Local camera preview did not return");
  require(static_cast<bool>(host.pump_once(0)), "Video layout frame failed");
  auto &pip = phone.element("video-pip");
  const auto &stage = phone.element("video-stage");
  const auto &area = phone.element("video-preview-area");
  const auto &dock = phone.element("video-dock");
  require(std::abs(stage.absolute_x()) < 1 && std::abs(stage.absolute_y()) < 1 &&
              std::abs(stage.width() - app.box().viewport_width()) < 1 &&
              std::abs(stage.height() - app.box().viewport_height()) < 1 &&
              phone.element("phone").has_class("hidden"),
          "Video did not fill the app viewport");
  require(dock.parent_elem() == &stage && dock.absolute_y() >= area.absolute_y() + area.height() &&
              dock.absolute_y() + dock.height() <= stage.height() + 1,
          "Video controls did not float over the lower edge");
  send(Event::mouse_down(pip.absolute_x() + pip.width() / 2, pip.absolute_y() + pip.height() / 2));
  send(Event::mouse_move(stage.absolute_x() + 16, stage.absolute_y() + stage.height() - 28));
  require(pip.has_class("dragging"), "Self-view did not capture the drag");
  send(Event::mouse_up(stage.absolute_x() + 16, stage.absolute_y() + stage.height() - 28));
  require(pip.has_class("pip-left") && pip.has_class("pip-bottom") && !pip.has_class("dragging"),
          "Self-view did not snap after release");
  require(static_cast<bool>(host.pump_once(0)), "Self-view did not repaint after drag");
  require(pip.absolute_x() < area.absolute_x() + 2 &&
              pip.absolute_y() + pip.height() > area.absolute_y() + area.height() - 2,
          "Self-view did not move to the lower left");
  send(Event::key_down(KeyCode::Right));
  send(Event::key_down(KeyCode::Up));
  require(!pip.has_class("pip-left") && !pip.has_class("pip-bottom"),
          "The keyboard could not move the self-view");
  require(static_cast<bool>(host.pump_once(0)), "Self-view did not repaint after a keyboard move");
  require(pip.absolute_x() + pip.width() > area.absolute_x() + area.width() - 2 &&
              pip.absolute_y() < area.absolute_y() + 2, "Self-view did not move to the upper right");
  tap("video-audio");
  require(!phone.element("call-screen").has_class("hidden") &&
              !phone.element("phone").has_class("hidden"), "Video could not restore the audio layout");
  tap("call-video");
  require(!phone.element("video-remote-frame").has_class("hidden"), "Call lost its connection on video switch");
  tap("video-end");
  {
    const auto recents = repeat_rows("recents-list");
    require(!recents.empty() && row_text(*recents[0], "record-detail") == "Outgoing video · Just now",
            "Video call was not recorded in Recents");
  }
  tap("open-settings");
  tap("work-line");
  require(phone.element("line-name").text() == "Work", "Line selection did not update");
  tap("open-sip");
  tap("sip-register");
  require(phone.element("sip-registration").text().find("Enter a registrar") == 0,
          "SIP form accepted a missing server");
  const char *test_port = std::getenv("RELAY_TEST_SIP_PORT");
  const auto *test_server = test_port ? "127.0.0.1" : "pbx.example.invalid";
  field("sip-server").set_text(test_server);
  field("sip-port").set_text("70000");
  field("sip-address").set_text("sip:1001@example.invalid");
  field("sip-user").set_text("relay-test");
  field("sip-password").set_text("relay-demo-test-secret");
  tap("sip-register");
  require(phone.element("sip-registration").text().find("Port must be") == 0,
          "SIP form accepted an invalid port");
  field("sip-port").set_text(test_port ? test_port : "5060");
  tap("sip-udp");
  const auto wait_for_sip = [&](auto ready, const char *message) {
    const auto deadline = Clock::now() + 3s;
    do {
      phone.advance(Clock::now());
      require(static_cast<bool>(host.pump_once(0)), "SIP chat layout frame failed");
      if (ready()) return;
      std::this_thread::sleep_for(10ms);
    } while (Clock::now() < deadline);
    throw std::runtime_error(std::string(message) + " · " + phone.element("sip-registration").text());
  };
  if (test_port) {
    tap("sip-register");
    wait_for_sip([&] { return phone.element("sip-registration").text() == "Registered for chat"; },
                 "SIP registration did not complete");
    tap("sip-back");
    tap("nav-chat");
    field("chat-peer").set_text("sip:1002@example.invalid");
    tap("chat-open");
    field("chat-compose").set_text("SIP hello café");
    tap("chat-send");
    wait_for_sip([&] {
      const auto rows = repeat_rows("chat-messages");
      return rows.size() == 2 && row_text(*rows[0], "chat-meta") == "Sent · SIP 200" &&
             row_text(*rows[1], "chat-body") == "SIP reply café";
    }, "SIP message round trip did not render");
    tap("chat-account");
    tap("sip-unregister");
    wait_for_sip([&] { return phone.element("sip-registration").text() == "Not registered"; },
                 "SIP unregistration did not complete");
    tap("sip-back");
    tap("open-settings");
  } else {
    tap("sip-save");
    wait_for_sip([&] { return phone.element("sip-registration").text() == "Not registered"; },
                 "SIP account save did not complete");
    tap("sip-back");
  }
  tap("personal-line");
  tap("open-sip");
  require(field("sip-server").text().empty(), "SIP accounts leaked across lines");
  tap("sip-back");
  tap("work-line");
  tap("open-sip");
  require(field("sip-server").text() == test_server &&
              field("sip-user").text() == "relay-test", "Saved SIP account did not load");
  tap("sip-back");
  tap("simulate");
  require(phone.element("call-status-text").text() == "Incoming call", "Incoming simulation failed");
  tap("answer");
  tap("end-call");
  {
    const auto recents = repeat_rows("recents-list");
    require(!recents.empty() && row_text(*recents[0], "record-name") == "Riley Bennett",
            "Incoming call was not recorded");
  }
  tap("open-settings");
  tap("dnd");
  tap("simulate");
  {
    const auto recents = repeat_rows("recents-list");
    require(!recents.empty() && row_text(*recents[0], "record-detail") == "Missed · Do not disturb",
            "Do not disturb did not silence the incoming demo call");
  }
  tap("nav-chat");
  field("chat-peer").set_text("sip:1002@example.invalid");
  tap("chat-open");
  field("chat-compose").set_text("Keep my offline draft");
  tap("chat-send");
  require(phone.element("chat-status").text() == "Register this line in SIP account first." &&
              field("chat-compose").text() == "Keep my offline draft", "Offline send lost the draft");
  field("chat-peer").set_text("sip:1003@example.invalid");
  tap("chat-open");
  require(field("chat-compose").text().empty(), "A draft leaked to another recipient");
  field("chat-peer").set_text("sip:1002@example.invalid");
  tap("chat-open");
  require(field("chat-compose").text() == "Keep my offline draft", "The conversation draft was lost");
}

struct TemporaryProfile {
  TemporaryProfile() {
    directory = std::filesystem::temp_directory_path() /
        ("relay-test-" + std::to_string(Clock::now().time_since_epoch().count()));
    if (!std::filesystem::create_directory(directory)) throw std::runtime_error("Smoke fixture exists");
    file = directory / "softphone.json";
  }
  ~TemporaryProfile() {
    if (directory.empty()) return;
    std::error_code error;
    std::filesystem::remove(file, error);
    std::filesystem::remove(directory, error);
  }
  std::filesystem::path directory;
  std::filesystem::path file;
};

void verify_saved_profile(const std::filesystem::path &file) {
  Profile restored;
  const auto *server = std::getenv("RELAY_TEST_SIP_PORT") ? "127.0.0.1" : "pbx.example.invalid";
  if (!load_profile(file, restored) || restored.contacts.size() != 5 ||
      !restored.accounts[0].server.empty() || restored.accounts[1].server != server ||
      restored.accounts[1].transport != Transport::Udp ||
      read_asset(file).find("relay-demo-test-secret") != std::string::npos) {
    throw std::runtime_error("Profile round trip lost contact or per-line SIP data, or wrote a password");
  }
}

} // namespace
} // namespace relay

int main(int argc, char **argv) {
  using namespace relay;
  try {
    const std::string_view layout = argc > 1 ? argv[1] : "";
    const int width = layout == "compact" ? 340 : layout == "wide" ? 640 : 414;
    const TemporaryProfile profile;
    with_application(argv[0], profile.file, width, layout == "compact" ? 720 : 824, false,
                     [&](auto &host, auto &phone) {
      verify_interactions(host, phone);
      verify_saved_profile(profile.file);
      const auto closed = host.request_close();
      const auto pumped = host.pump_once(0);
      if (!closed || !pumped) throw std::runtime_error("gUIkits shutdown failed");
    });
    std::cout << "Relay call demos, contacts, SIP profiles, and chat passed\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "Relay tests: " << error.what() << '\n';
    return 1;
  }
}
