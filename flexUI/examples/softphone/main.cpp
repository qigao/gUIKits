#include <flexUI/gcanvas_window_host.h>
#include <flexUI/widgets/input_widget.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace relay {
flexUI::WidgetRegistryError register_icons(flexUI::WidgetRegistry &registry);

namespace {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

enum class Screen { Keypad, Recents, Contacts, Settings, Call };
enum class CallState { Idle, Dialing, Incoming, Connected, OnHold };

struct Person {
  std::string name;
  std::string number;
  std::string initials;
};

struct Recent {
  Person person;
  std::string detail;
  bool missed = false;
};

constexpr std::array<char, 12> dial_keys{{'1','2','3','4','5','6','7','8','9','*','0','#'}};
constexpr std::array<const char *, 2> lines{{"Personal", "Work"}};
constexpr std::size_t visible_recents = 6;
constexpr std::size_t max_number_length = 22;

std::string key_id(char key) {
  if (key == '*') return "digit-star";
  if (key == '#') return "digit-hash";
  return std::string("digit-") + key;
}

std::string slot(std::string_view prefix, std::size_t index) {
  return std::string(prefix) + "-" + std::to_string(index);
}

std::string digits_only(std::string_view source) {
  std::string number;
  for (char ch : source) {
    if ((ch >= '0' && ch <= '9') || ch == '*' || ch == '#' ||
        (ch == '+' && number.empty())) number.push_back(ch);
    if (number.size() == max_number_length) break;
  }
  return number;
}

std::string formatted_number(std::string_view number) {
  auto local = number;
  std::string prefix;
  if (local.size() == 12 && local.substr(0, 2) == "+1") {
    local.remove_prefix(2);
    prefix = "+1 ";
  }
  if (local.size() == 10 && local.find_first_not_of("0123456789") == std::string_view::npos) {
    return prefix + "(" + std::string(local.substr(0, 3)) + ") " +
           std::string(local.substr(3, 3)) + "-" + std::string(local.substr(6));
  }
  return std::string(number);
}

std::string lowercase(std::string value) {
  for (char &ch : value) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return value;
}

std::string read_asset(const std::filesystem::path &file) {
  std::ifstream input(file, std::ios::binary);
  if (!input) throw std::runtime_error("Cannot open " + file.string());
  return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void register_typefaces(flexUI::Box &box) {
  namespace fs = std::filesystem;
#if defined(_WIN32)
  const auto *windows = std::getenv("WINDIR");
  if (!windows) return;
  const auto directory = fs::path(windows) / "Fonts";
  const auto regular = directory / "segoeui.ttf";
  const auto bold = directory / "segoeuib.ttf";
#elif defined(__APPLE__)
  const fs::path directory = "/System/Library/Fonts/Supplemental";
  const auto regular = directory / "Arial.ttf";
  const auto bold = directory / "Arial Bold.ttf";
#else
  const fs::path directory = "/usr/share/fonts/truetype/dejavu";
  const auto regular = directory / "DejaVuSans.ttf";
  const auto bold = directory / "DejaVuSans-Bold.ttf";
#endif
  if (fs::is_regular_file(regular)) box.register_font("sans-serif", regular.string());
  if (fs::is_regular_file(bold)) box.register_font("sans-serif-bold", bold.string());
}

class Softphone {
public:
  explicit Softphone(flexUI::Box &box) : box_(box) {
    contacts_ = {{
        {"Riley Bennett", "4155550132", "RB"}, {"Avery Chen", "4155550178", "AC"},
        {"Jordan Ellis", "4155550106", "JE"}, {"Morgan Lee", "4155550151", "ML"},
        {"Taylor Brooks", "4155550194", "TB"}}};
    history_ = {
        {contacts_[0], "Outgoing · Today, 10:42"},
        {contacts_[1], "Missed · Today, 09:16", true},
        {contacts_[2], "Incoming · Yesterday"},
        {contacts_[4], "Outgoing · Yesterday"},
    };

    bind("open-settings", "Settings", [this] {
      go(screen_ == Screen::Settings ? home_ : Screen::Settings, "open-settings");
    });
    for (char key : dial_keys) {
      const std::string name = key == '*' ? "Star" : key == '#' ? "Pound" : std::string(1, key);
      bind(key_id(key), name, [this, key] { write_digits(std::string(1, key)); });
    }
    bind("start-call", "Call", [this] {
      if (showing_tones()) {
        go(Screen::Call, "call-keypad");
      } else if (!digits_.empty()) {
        dial(digits_);
      } else {
        text("dial-hint", "Enter a phone number to call");
        element("dial-hint").add_class("dial-warning");
      }
    });
    bind("backspace", "Delete last digit", [this] { erase_digit(); });

    for (std::size_t i = 0; i < visible_recents; ++i) {
      bind(slot("recent", i), "Call recent number", [this, i] {
        if (i < history_.size()) dial(history_[i].person.number);
      });
    }
    auto &search = element("search");
    search.set_attribute("aria-label", "Search contacts");
    focus_order_.push_back(&search);
    auto *input = search.widget_as<flexUI::InputWidget>();
    if (!input) throw std::runtime_error("Contact search requires an InputWidget");
    input->add_edit_observer([this](std::string_view query) { filter_contacts(query); });
    for (std::size_t i = 0; i < contacts_.size(); ++i) {
      bind(slot("contact", i), "Call contact", [this, i] {
        dial(contacts_[i].number);
      });
    }

    bind("personal-line", "Use Personal line", [this] { select_line(0); });
    bind("work-line", "Use Work line", [this] { select_line(1); });
    bind("dnd", "Do not disturb", [this] {
      dnd_ = !dnd_;
      refresh();
    });
    bind("simulate", "Simulate incoming call", [this] {
      if (dnd_) {
        remember({contacts_[0], "Missed · Do not disturb", true});
        go(Screen::Recents, "nav-recents");
        return;
      }
      caller_ = contacts_[0];
      incoming_ = true;
      state_ = CallState::Incoming;
      go(Screen::Call, "answer");
    });

    bind("mute", "Mute microphone", [this] { muted_ = !muted_; refresh(); });
    bind("speaker", "Speaker", [this] { speaker_ = !speaker_; refresh(); });
    bind("hold", "Hold call", [this] {
      state_ = state_ == CallState::OnHold ? CallState::Connected : CallState::OnHold;
      refresh();
    });
    bind("call-keypad", "Open in-call keypad", [this] { go(Screen::Keypad, "start-call"); });
    bind("answer", "Answer call", [this] { connect(Clock::now()); });
    bind("end-call", "End call", [this] { finish_call(); });

    bind("nav-keypad", "Keypad", [this] { go(Screen::Keypad, "nav-keypad"); });
    bind("nav-recents", "Recents", [this] { go(Screen::Recents, "nav-recents"); });
    bind("nav-contacts", "Contacts", [this] { go(Screen::Contacts, "nav-contacts"); });

    filter_contacts({});
    refresh();
    box_.set_focus(&element("viewport"));
    box_.set_event_callback([this](flexUI::Element &target, const flexUI::Event &event) {
      if (&target == event.target) handle_key(target, event);
    });
  }

  flexUI::Element &element(std::string_view id) {
    auto *found = box_.get_by_id(std::string(id));
    if (!found) throw std::runtime_error("Missing FlexUI element " + std::string(id));
    return *found;
  }

  void advance(Clock::time_point now) {
    if (state_ == CallState::Dialing && now - call_start_ >= 1050ms) {
      connect(now);
    } else if (state_ == CallState::Connected || state_ == CallState::OnHold) {
      update_status(now);
    }
  }

private:
  template <typename Handler>
  void bind(std::string_view id, std::string name, Handler handler) {
    auto &button = element(id);
    button.set_attribute("aria-label", name);
    button.on_click(std::move(handler));
    focus_order_.push_back(&button);
  }

  void text(std::string_view id, const std::string &value) {
    auto &node = element(id);
    if (node.text() != value) node.set_text(value);
  }

  void show(std::string_view id, bool visible) { element(id).toggle_class("hidden", !visible); }

  void selected(std::string_view id, bool enabled, const char *attribute = "aria-pressed") {
    auto &node = element(id);
    node.toggle_class("selected", enabled);
    node.set_attribute(attribute, enabled ? "true" : "false");
  }

  void go(Screen next, std::string_view focus) {
    screen_ = next;
    if (state_ == CallState::Idle &&
        (next == Screen::Keypad || next == Screen::Recents || next == Screen::Contacts)) {
      home_ = next;
    }
    refresh();
    box_.set_focus(&element(focus));
  }

  bool showing_tones() const { return state_ != CallState::Idle && screen_ == Screen::Keypad; }

  void select_line(std::size_t index) {
    line_ = index;
    refresh();
  }

  void write_digits(std::string_view input) {
    if (screen_ != Screen::Keypad) return;
    auto &value = showing_tones() ? tones_ : digits_;
    value = digits_only(value + std::string(input));
    update_digits();
  }

  void erase_digit() {
    if (screen_ != Screen::Keypad) return;
    auto &value = showing_tones() ? tones_ : digits_;
    if (value.empty()) return;
    value.pop_back();
    update_digits();
  }

  void update_digits() {
    const auto &value = showing_tones() ? tones_ : digits_;
    text("digits", value.empty() ? (showing_tones() ? "Send touch tones" : "Enter a number")
                                 : formatted_number(value));
    element("digits").toggle_class("filled", !value.empty());
    element("dial-hint").remove_class("dial-warning");
    text("dial-hint", showing_tones() ? "Demo DTMF keypad" : "Tap a key or type a number");
    text("start-call-text", showing_tones() ? "Back to call" : "Call");
    text("start-call-icon", showing_tones() ? "wave" : "call");
    element("start-call").set_attribute("aria-label", showing_tones() ? "Back to call" : "Call");
  }

  void dial(const std::string &number) {
    if (number.empty() || state_ != CallState::Idle) return;
    const auto contact = std::find_if(contacts_.begin(), contacts_.end(),
                                     [&](const Person &person) { return person.number == number; });
    caller_ = contact != contacts_.end() ? *contact : Person{"Unknown number", number, "?"};
    incoming_ = false;
    call_start_ = Clock::now();
    state_ = CallState::Dialing;
    go(Screen::Call, "end-call");
  }

  void connect(Clock::time_point now) {
    call_start_ = now;
    state_ = CallState::Connected;
    go(Screen::Call, "mute");
  }

  void remember(Recent recent) {
    history_.insert(history_.begin(), std::move(recent));
    if (history_.size() > visible_recents) history_.pop_back();
  }

  void finish_call() {
    if (state_ == CallState::Idle) return;
    const bool missed = state_ == CallState::Incoming;
    remember({caller_, missed ? "Missed · Just now"
                              : incoming_ ? "Incoming · Just now" : "Outgoing · Just now",
              missed});
    state_ = CallState::Idle;
    muted_ = speaker_ = false;
    tones_.clear();
    go(Screen::Recents, "nav-recents");
  }

  void update_status(Clock::time_point now) {
    if (state_ == CallState::Dialing) return text("call-status-text", "Calling…");
    if (state_ == CallState::Incoming) return text("call-status-text", "Incoming call");
    const auto seconds = std::max(0LL,
        static_cast<long long>(std::chrono::duration_cast<std::chrono::seconds>(now - call_start_).count()));
    char duration[32];
    std::snprintf(duration, sizeof(duration), "%02lld:%02lld", seconds / 60, seconds % 60);
    text("call-status-text", state_ == CallState::OnHold
                                ? std::string("On hold · ") + duration : duration);
  }

  void fill_record(std::string_view prefix, std::size_t i, const Person &person,
                   const std::string &detail, bool missed = false) {
    auto &row = element(slot(prefix, i));
    row.set_attribute("aria-label", "Call " + person.name + ", " + formatted_number(person.number));
    text(slot(std::string(prefix) + "-avatar", i), person.initials);
    text(slot(std::string(prefix) + "-name", i), person.name);
    const auto detail_id = slot(std::string(prefix) + "-detail", i);
    text(detail_id, detail);
    element(detail_id).toggle_class("missed", missed);
  }

  void filter_contacts(std::string_view query) {
    const auto pattern = lowercase(std::string(query));
    bool any = false;
    for (std::size_t i = 0; i < contacts_.size(); ++i) {
      const auto &contact = contacts_[i];
      const auto number = formatted_number(contact.number);
      const bool matches = lowercase(contact.name).find(pattern) != std::string::npos ||
          contact.number.find(pattern) != std::string::npos || number.find(pattern) != std::string::npos;
      show(slot("contact", i), matches);
      if (matches) fill_record("contact", i, contact, number);
      any |= matches;
    }
    show("no-contacts", !any);
  }

  void refresh() {
    const bool idle = state_ == CallState::Idle;
    show("open-settings", idle);
    show("line-card", idle);
    show("bottom-nav", idle);
    show("keypad", screen_ == Screen::Keypad);
    show("recents", screen_ == Screen::Recents);
    show("contacts", screen_ == Screen::Contacts);
    show("settings", screen_ == Screen::Settings);
    show("call-screen", screen_ == Screen::Call);
    selected("nav-keypad", screen_ == Screen::Keypad, "aria-current");
    selected("nav-recents", screen_ == Screen::Recents, "aria-current");
    selected("nav-contacts", screen_ == Screen::Contacts, "aria-current");
    text("line-name", lines[line_]);
    text("line-status", "Line " + std::to_string(line_ + 1) +
                           (dnd_ ? " · Do not disturb" : " · Demo mode"));
    element("line-card").toggle_class("quiet", dnd_);
    selected("personal-line", line_ == 0);
    selected("work-line", line_ == 1);
    selected("dnd", dnd_);
    text("personal-line-state", line_ == 0 ? "Active" : "");
    text("work-line-state", line_ == 1 ? "Active" : "");
    text("dnd-state", dnd_ ? "On" : "Off");
    update_digits();

    if (screen_ == Screen::Recents) {
      for (std::size_t i = 0; i < visible_recents; ++i) {
        show(slot("recent", i), i < history_.size());
        if (i < history_.size()) {
          const auto &recent = history_[i];
          fill_record("recent", i, recent.person, recent.detail, recent.missed);
        }
      }
    }
    if (!idle) {
      const bool incoming = state_ == CallState::Incoming;
      show("answer", incoming);
      show("in-call-controls", state_ == CallState::Connected || state_ == CallState::OnHold);
      selected("mute", muted_);
      selected("speaker", speaker_);
      selected("hold", state_ == CallState::OnHold);
      text("mute-text", muted_ ? "Unmute" : "Mute");
      text("speaker-text", speaker_ ? "Speaker on" : "Speaker");
      text("hold-text", state_ == CallState::OnHold ? "Resume" : "Hold");
      text("end-call-text", incoming ? "Decline" : "End call");
      element("end-call").set_attribute("aria-label", incoming ? "Decline call" : "End call");
      text("caller-name", caller_.name);
      text("caller-initials", caller_.initials);
      text("caller-number", formatted_number(caller_.number));
      update_status(Clock::now());
    }
  }

  void focus_next(bool backwards) {
    std::vector<flexUI::Element *> visible;
    for (auto *control : focus_order_) {
      const flexUI::Element *ancestor = control;
      while (ancestor && ancestor->is_visible()) ancestor = ancestor->parent_elem();
      if (!ancestor) visible.push_back(control);
    }
    if (visible.empty()) return;
    const auto current = std::find(visible.begin(), visible.end(), box_.focused_element());
    if (backwards) {
      box_.set_focus(current == visible.begin() || current == visible.end()
                         ? visible.back() : *std::prev(current));
    } else {
      box_.set_focus(current == visible.end() || std::next(current) == visible.end()
                         ? visible.front() : *std::next(current));
    }
  }

  void handle_key(flexUI::Element &target, const flexUI::Event &event) {
    using flexUI::EventType;
    using flexUI::KeyCode;
    if (event.type == EventType::TextInput) {
      write_digits(event.text);
      return;
    }
    if (event.type != EventType::KeyDown) return;
    if (event.key == KeyCode::Tab) {
      focus_next((event.mods & static_cast<int>(flexUI::KeyMod::Shift)) != 0);
    } else if (event.key == KeyCode::Escape && !event.repeat) {
      if (showing_tones()) go(Screen::Call, "call-keypad");
      else if (screen_ == Screen::Settings) go(home_, "open-settings");
    } else if (event.key == KeyCode::Backspace && screen_ == Screen::Keypad) {
      erase_digit();
    } else if ((event.key == KeyCode::Enter || event.key == KeyCode::KeypadEnter ||
                event.key == KeyCode::Space) && !event.repeat && target.click_callback()) {
      target.click_callback()();
    } else if (event.key == KeyCode::Enter && !event.repeat && screen_ == Screen::Keypad) {
      element("start-call").click_callback()();
    }
  }

  flexUI::Box &box_;
  std::array<Person, 5> contacts_;
  std::vector<Recent> history_;
  std::vector<flexUI::Element *> focus_order_;
  Screen screen_ = Screen::Keypad;
  Screen home_ = Screen::Keypad;
  CallState state_ = CallState::Idle;
  std::size_t line_ = 0;
  bool dnd_ = false;
  bool muted_ = false;
  bool speaker_ = false;
  bool incoming_ = false;
  std::string digits_;
  std::string tones_;
  Person caller_;
  Clock::time_point call_start_{};
};

void smoke(flexUI::GCanvasWindowHost &host, Softphone &phone) {
  using flexUI::Event;
  using flexUI::KeyCode;
  auto &app = host.application();
  const auto require = [](bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
  };
  const auto send = [&](Event event) {
    require(static_cast<bool>(app.dispatch_event(event)), "FlexUI event dispatch failed");
  };
  const auto tap = [&](const char *id) {
    require(static_cast<bool>(host.pump_once(0)), "FlexUI frame failed");
    const auto &button = phone.element(id);
    const float x = button.absolute_x() + button.width() / 2;
    const float y = button.absolute_y() + button.height() / 2;
    send(Event::mouse_down(x, y));
    send(Event::mouse_up(x, y));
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
  require(phone.element("recent-name-0").text() == "Unknown number", "Call was not added to Recents");
  tap("nav-contacts");
  tap("search");
  send(Event::text_input("Avery"));
  require(phone.element("contact-0").has_class("hidden"), "Contact search retained an unrelated row");
  require(!phone.element("contact-1").has_class("hidden"), "Contact search hid the matching row");
  tap("open-settings");
  tap("work-line");
  require(phone.element("line-name").text() == "Work", "Line selection did not update");
  tap("simulate");
  require(phone.element("call-status-text").text() == "Incoming call", "Incoming simulation failed");
  tap("answer");
  tap("end-call");
  require(phone.element("recent-name-0").text() == "Riley Bennett", "Incoming call was not recorded");
  tap("open-settings");
  tap("dnd");
  tap("simulate");
  require(phone.element("recent-detail-0").text() == "Missed · Do not disturb",
          "Do not disturb did not silence the incoming demo call");
}

} // namespace
} // namespace relay

int main(int argc, char **argv) {
  try {
    using namespace relay;
    const std::string_view mode = argc > 1 ? argv[1] : "";
    const bool smoke_test = mode == "--smoke" || mode == "--compact-smoke";
    const bool compact = mode == "--compact" || mode == "--compact-smoke";
    const auto assets = std::filesystem::absolute(argv[0]).parent_path() / "relay_assets";
    auto registry = flexUI::WidgetRegistry::builtins();
    if (const auto error = register_icons(registry)) throw std::runtime_error(error.message);
    flexUI::DesktopApplicationBuilder builder;
    builder.widget_registry(std::move(registry))
        .xml_entry(read_asset(assets / "softphone.xml"))
        .stylesheet(read_asset(assets / "softphone.css"));

    flexUI::GCanvasWindowHostConfig config;
    config.window.title = "Relay Softphone";
    config.window.width = compact ? 340 : 414;
    config.window.height = compact ? 720 : 824;
    config.window.visible = !smoke_test;
    config.window.backend = gcanvas::Backend::OpenGL;
    std::unique_ptr<Softphone> phone;
    auto built = flexUI::GCanvasWindowHost::create(config, std::move(builder));
    if (!built) {
      throw std::runtime_error(built.error.message + " " + built.error.application_error.message +
                               " " + built.error.application_error.ui_error.message);
    }
    auto &box = built.host->application().box();
    register_typefaces(box);
    phone = std::make_unique<Softphone>(box);
    if (smoke_test) {
      smoke(*built.host, *phone);
      const auto closed = built.host->request_close();
      const auto pumped = built.host->pump_once(0);
      if (!closed || !pumped) throw std::runtime_error("FlexUI shutdown failed");
      std::cout << "Relay keypad, calls, Recents, Contacts, and line settings passed\n";
      return 0;
    }

    auto previous = Clock::now();
    while (built.host->application().state() != flexUI::DesktopApplicationState::Shutdown) {
      const auto now = Clock::now();
      phone->advance(now);
      const auto frame = built.host->pump_once(std::chrono::duration<double>(now - previous).count());
      if (!frame) throw std::runtime_error(frame.error.message);
      previous = now;
      std::this_thread::sleep_for(16ms);
    }
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "Relay: " << error.what() << '\n';
    return 1;
  }
}
