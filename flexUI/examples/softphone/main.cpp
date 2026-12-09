#include "profile.h"
#include "sip_messaging.h"

#include <flexUI/gcanvas_window_host.h>
#include <flexUI/native_canvas_widget.h>
#include <flexUI/widgets/image_widget.h>
#include <flexUI/widgets/input_widget.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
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

enum class Screen { Keypad, Recents, Contacts, ContactEditor, Settings, Sip, Call, Chat, Video };
enum class CallState { Idle, Dialing, Incoming, Connected, OnHold };
enum class Registration { Idle, Registering, Registered, Unregistering };
using SurfaceInput = flexUI::NativeCanvasWidget::Callbacks::Input;

struct Recent {
  std::uint64_t id = 0;
  Person person;
  std::string detail;
  bool missed = false;
};

struct ChatMessage {
  std::uint64_t id;
  std::string peer, text, status;
  bool outgoing;
};

constexpr std::array<char, 12> dial_keys{{'1','2','3','4','5','6','7','8','9','*','0','#'}};
constexpr std::array<const char *, 2> lines{{"Personal", "Work"}};
constexpr std::size_t visible_recents = 6;
constexpr std::size_t contacts_per_page = 5;
constexpr std::size_t max_number_length = 22;

std::string key_id(char key) {
  if (key == '*') return "digit-star";
  if (key == '#') return "digit-hash";
  return std::string("digit-") + key;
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

std::string trimmed(std::string value) {
  const auto first = value.find_first_not_of(" \r\n\t");
  if (first == std::string::npos) return {};
  return value.substr(first, value.find_last_not_of(" \r\n\t") - first + 1);
}

bool user_token(std::string_view value) {
  return !value.empty() && std::none_of(value.begin(), value.end(), [](unsigned char ch) {
    return ch <= ' ' || ch == 127 || ch == '<' || ch == '>';
  });
}

bool sip_uri(std::string_view value) {
  const auto colon = value.find(':');
  if (colon == std::string_view::npos ||
      (value.substr(0, colon) != "sip" && value.substr(0, colon) != "sips")) return false;
  const auto address = value.substr(colon + 1);
  const auto at = address.find('@');
  return user_token(address) && at != std::string_view::npos && at > 0 &&
         at + 1 < address.size() && address.find('@', at + 1) == std::string_view::npos;
}

std::string initials_for(std::string_view name) {
  std::string initials;
  for (int word = 0; word < 2 && !name.empty(); ++word) {
    std::size_t length = 1;
    while (length < name.size() && (static_cast<unsigned char>(name[length]) & 0xc0) == 0x80) {
      ++length;
    }
    if (length == 1) {
      initials += static_cast<char>(std::toupper(static_cast<unsigned char>(name.front())));
    } else {
      initials += name.substr(0, length);
    }
    const auto space = name.find(' ');
    if (space == std::string_view::npos) break;
    const auto next = name.find_first_not_of(' ', space);
    if (next == std::string_view::npos) break;
    name.remove_prefix(next);
  }
  return initials;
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
  Softphone(flexUI::Box &box, std::filesystem::path file, const std::filesystem::path &assets,
            SurfaceInput &preview_input)
      : box_(box), profile_file_(std::move(file)) {
    profile_.contacts = {
        {"Riley Bennett", "4155550132", "RB"}, {"Avery Chen", "4155550178", "AC"},
        {"Jordan Ellis", "4155550106", "JE"}, {"Morgan Lee", "4155550151", "ML"},
        {"Taylor Brooks", "4155550194", "TB"}};
    history_ = {
        {next_recent_id_++, profile_.contacts[0], "Outgoing · Today, 10:42"},
        {next_recent_id_++, profile_.contacts[1], "Missed · Today, 09:16", true},
        {next_recent_id_++, profile_.contacts[2], "Incoming · Yesterday"},
        {next_recent_id_++, profile_.contacts[4], "Outgoing · Yesterday"},
    };
    readable_profile_ = load_profile(profile_file_, profile_);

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

    auto &recents_list = element("recents-list");
    focus_order_.push_back(&recents_list);
    box_.bindings().targets().set_repeat_item_click_callback(
        recents_list, [this](const std::string &key, flexUI::Element &) {
          for (const auto &entry : history_) {
            if (std::to_string(entry.id) == key) {
              dial(entry.person.number);
              return;
            }
          }
        });
    bind("contact-add", "Add contact", [this] { edit_contact(std::nullopt); });
    bind_input("search", "Search contacts").add_edit_observer(
        [this](const std::string &query) { filter_contacts(query); });
    auto &contacts_list = element("contacts-list");
    focus_order_.push_back(&contacts_list);
    box_.bindings().targets().set_repeat_item_click_callback(
        contacts_list, [this](const std::string &key, flexUI::Element &) {
          try {
            const auto idx = static_cast<std::size_t>(std::stoull(key));
            if (idx < profile_.contacts.size()) edit_contact(idx);
          } catch (...) {
          }
        });
    bind("contact-prev", "Previous page", [this] { change_contact_page(false); });
    bind("contact-next", "Next page", [this] { change_contact_page(true); });
    bind("contact-cancel", "Back to contacts", [this] { return_to_contacts(); });
    bind_input("contact-name-input", "Contact name");
    bind_input("contact-number-input", "Phone number or SIP URI");
    bind("contact-save", "Save contact", [this] { save_contact(); });
    bind("contact-call", "Call contact", [this] {
      if (edited_contact_) dial(profile_.contacts[*edited_contact_].number);
    });
    bind("contact-video", "Video call contact", [this] {
      if (edited_contact_) dial(profile_.contacts[*edited_contact_].number, true);
    });
    bind("contact-chat", "Message contact", [this] {
      if (edited_contact_) open_chat(profile_.contacts[*edited_contact_].number);
    });
    bind("contact-delete", "Confirm contact deletion", [this] {
      if (!edited_contact_) return;
      text("contact-confirm-name", "Delete " + profile_.contacts[*edited_contact_].name + "?");
      show("contact-confirm", true);
      box_.set_focus(&element("contact-keep"));
    });
    bind("contact-keep", "Keep contact", [this] {
      show("contact-confirm", false);
      box_.set_focus(&element("contact-delete"));
    });
    bind("contact-remove", "Delete contact", [this] { delete_contact(); });

    bind("personal-line", "Use Personal line", [this] { select_line(0); });
    bind("work-line", "Use Work line", [this] { select_line(1); });
    bind("open-sip", "SIP server and account", [this] { open_sip(); });
    bind("dnd", "Do not disturb", [this] {
      dnd_ = !dnd_;
      refresh();
    });
    bind("simulate", "Simulate incoming call", [this] {
      if (dnd_) {
        remember({0, demo_peer(), "Missed · Do not disturb", true});
        go(Screen::Recents, "nav-recents");
        return;
      }
      caller_ = demo_peer();
      incoming_ = true;
      state_ = CallState::Incoming;
      go(Screen::Call, "answer");
    });
    bind("preview-video", "Preview a demo video call", [this] { start_call(demo_peer(), true); });
    bind("sip-back", "Back from SIP account", [this] { close_sip(); });
    bind_input("sip-server", "Registrar server");
    bind_input("sip-port", "SIP port");
    bind_input("sip-address", "SIP account or URI");
    bind_input("sip-user", "Authentication username");
    bind_input("sip-password", "Authentication password");
    bind("sip-tls", "TLS transport", [this] { set_transport(Transport::Tls); });
    bind("sip-tcp", "TCP transport", [this] { set_transport(Transport::Tcp); });
    bind("sip-udp", "UDP transport", [this] { set_transport(Transport::Udp); });
    bind("sip-save", "Save SIP account", [this] { save_sip(false); });
    bind("sip-register", "Register SIP account", [this] { save_sip(true); });
    bind("sip-unregister", "Unregister SIP account", [this] { unregister_sip(); });

    bind("chat-back", "Back to call", [this] { go(Screen::Call, "call-chat"); });
    bind("chat-account", "SIP account for chat", [this] { open_sip(); });
    bind_input("chat-peer", "SIP recipient").set_submit_callback(
        [this](const std::string &value) { select_chat(value); });
    bind("chat-open", "Open conversation", [this] { select_chat(input("chat-peer").text()); });
    auto &peers = element("chat-peers");
    focus_order_.push_back(&peers);
    box_.bindings().targets().set_repeat_item_click_callback(
        peers, [this](const std::string &peer, flexUI::Element &) { select_chat(peer); });
    focus_order_.push_back(&element("chat-log"));
    bind_input("chat-compose", "Message text").set_submit_callback(
        [this](const std::string &) { send_chat(); });
    bind("chat-send", "Send SIP message", [this] { send_chat(); });

    bind("mute", "Mute microphone", [this] { muted_ = !muted_; refresh(); });
    bind("speaker", "Speaker", [this] { speaker_ = !speaker_; refresh(); });
    bind("hold", "Hold call", [this] {
      state_ = state_ == CallState::OnHold ? CallState::Connected : CallState::OnHold;
      refresh();
    });
    bind("call-keypad", "Open in-call keypad", [this] { go(Screen::Keypad, "start-call"); });
    bind("call-chat", "Message caller", [this] { open_chat(caller_.number); });
    bind("call-video", "Switch to video call", [this] {
      used_video_ = true;
      go(Screen::Video, "video-camera");
    });
    bind("answer", "Answer call", [this] { connect(Clock::now()); });
    bind("end-call", "End call", [this] { finish_call(); });

    bind("video-audio", "Switch to audio call", [this] { go(Screen::Call, "call-video"); });
    auto &preview = element("video-pip");
    preview.set_attribute("aria-label", "Move self-view. Use the arrow keys to choose a corner.");
    focus_order_.push_back(&preview);
    bind("video-camera", "Toggle camera preview", [this] {
      local_camera_ = !local_camera_;
      refresh_video();
    });
    bind("video-mute", "Mute microphone", [this] { muted_ = !muted_; refresh(); });
    bind("video-speaker", "Speaker", [this] { speaker_ = !speaker_; refresh(); });
    bind("video-end", "End video call", [this] { finish_call(); });
    preview_input = [this](flexUI::NativeCanvasWidget &widget, const flexUI::Event &event,
                          flexUI::Element &surface) { return handle_preview(widget, event, surface); };
    set_visual("video-remote-frame", assets / "remote-preview.jpg");
    set_visual("video-local-frame", assets / "local-preview.jpg");

    bind("nav-keypad", "Keypad", [this] { go(Screen::Keypad, "nav-keypad"); });
    bind("nav-recents", "Recents", [this] { go(Screen::Recents, "nav-recents"); });
    bind("nav-contacts", "Contacts", [this] { go(Screen::Contacts, "nav-contacts"); });
    bind("nav-chat", "Chat", [this] { open_chat(); });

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
    for (auto &event : messaging_.take_events()) apply_sip_event(std::move(event));
    if (state_ == CallState::Dialing && now - call_start_ >= 1050ms) {
      connect(now);
    } else if (state_ == CallState::Connected || state_ == CallState::OnHold) {
      update_status(now);
    }
  }

  void after_frame() {
    if (screen_ == Screen::Chat && scroll_chat_) {
      auto &log = element("chat-log");
      log.set_scroll_offset(0, log.max_scroll_y());
      scroll_chat_ = false;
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

  flexUI::InputWidget &input(std::string_view id) {
    auto *widget = element(id).widget_as<flexUI::InputWidget>();
    if (!widget) throw std::runtime_error("Missing input widget " + std::string(id));
    return *widget;
  }

  flexUI::InputWidget &bind_input(std::string_view id, const char *label) {
    auto &field = element(id);
    field.set_attribute("aria-label", label);
    focus_order_.push_back(&field);
    return input(id);
  }

  void set_visual(const char *id, const std::filesystem::path &path) {
    auto *visual = element(id).widget_as<flexUI::ImageWidget>();
    if (!visual || !std::filesystem::is_regular_file(path)) {
      throw std::runtime_error("Missing video preview asset " + path.filename().string());
    }
    visual->set_src(path.string());
    // Both bundled preview frames share these source dimensions. Supplying
    // them lets the native image widget crop to cover without stretching.
    visual->set_natural_size(1122, 1402);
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
    if (screen_ == Screen::Chat && next != Screen::Chat) save_chat_draft();
    if (screen_ == Screen::Sip && next != Screen::Sip) input("sip-password").set_text("");
    screen_ = next;
    if (state_ == CallState::Idle &&
        (next == Screen::Keypad || next == Screen::Recents || next == Screen::Contacts)) {
      home_ = next;
    }
    refresh();
    box_.set_focus(&element(focus));
  }

  bool showing_tones() const { return state_ != CallState::Idle && screen_ == Screen::Keypad; }

  bool commit_profile(Profile staged) {
    if (!readable_profile_ || !store_profile(profile_file_, staged)) return false;
    profile_ = std::move(staged);
    return true;
  }

  void edit_contact(std::optional<std::size_t> index) {
    edited_contact_ = index;
    const auto *person = index ? &profile_.contacts[*index] : nullptr;
    text("contact-editor-title", person ? "Edit contact" : "New contact");
    input("contact-name-input").set_text(person ? person->name : "");
    input("contact-number-input").set_text(person ? formatted_number(person->number) : "");
    show("contact-call-actions", person != nullptr);
    show("contact-delete", person != nullptr);
    show("contact-confirm", false);
    text("contact-error", "");
    element("contact-error").remove_class("error");
    go(Screen::ContactEditor, "contact-name-input");
  }

  void contact_error(const char *message, const char *field = nullptr) {
    text("contact-error", message);
    element("contact-error").add_class("error");
    if (field) box_.set_focus(&element(field));
  }

  void return_to_contacts() {
    edited_contact_.reset();
    filter_contacts(box_.bindings().inputs().string("search_query"));
    go(Screen::Contacts, "contact-add");
  }

  void save_contact() {
    auto name = trimmed(input("contact-name-input").text());
    auto target = trimmed(input("contact-number-input").text());
    if (name.empty() || name.size() > 96) {
      return contact_error("Enter a name of up to 96 bytes.", "contact-name-input");
    }
    if (!sip_uri(target)) {
      if (target.find_first_not_of("0123456789+*#()- .") != std::string::npos) {
        return contact_error("Enter a phone number or a valid SIP URI.", "contact-number-input");
      }
      auto number = digits_only(target);
      const auto digits = std::count_if(target.begin(), target.end(),
                                       [](char ch) { return ch >= '0' && ch <= '9'; });
      if (digits == 0 || digits > static_cast<int>(max_number_length) ||
          number.size() < static_cast<std::size_t>(digits) ||
          (target.find('+') != std::string::npos &&
           (target.front() != '+' || target.find('+', 1) != std::string::npos))) {
        return contact_error("Enter a phone number or a valid SIP URI.", "contact-number-input");
      }
      target = std::move(number);
    }
    if (target.size() > 160) return contact_error("The address is too long.", "contact-number-input");
    auto staged = profile_;
    auto person = Person{name, target, initials_for(name)};
    if (edited_contact_) staged.contacts[*edited_contact_] = std::move(person);
    else staged.contacts.push_back(std::move(person));
    if (!commit_profile(std::move(staged))) return contact_error("Could not save the contacts file.");
    return_to_contacts();
  }

  void delete_contact() {
    if (!edited_contact_) return;
    auto staged = profile_;
    staged.contacts.erase(staged.contacts.begin() + *edited_contact_);
    if (!commit_profile(std::move(staged))) return contact_error("Could not save the contacts file.");
    return_to_contacts();
  }

  void open_sip() {
    sip_return_ = screen_ == Screen::Chat ? Screen::Chat : Screen::Settings;
    const auto &account = profile_.accounts[line_];
    input("sip-server").set_text(account.server);
    input("sip-port").set_text(account.port);
    input("sip-address").set_text(account.address);
    input("sip-user").set_text(account.auth_user);
    input("sip-password").set_text(passwords_[line_]);
    text("sip-line", std::string(lines[line_]) + " · Line " + std::to_string(line_ + 1));
    set_transport(account.transport);
    update_registration();
    go(Screen::Sip, "sip-server");
  }

  void close_sip() {
    go(sip_return_, sip_return_ == Screen::Chat ? "chat-account" : "open-sip");
  }

  void set_transport(Transport value) {
    edited_transport_ = value;
    input("sip-port").set_placeholder(value == Transport::Tls ? "5061" : "5060");
    selected("sip-tls", value == Transport::Tls);
    selected("sip-tcp", value == Transport::Tcp);
    selected("sip-udp", value == Transport::Udp);
  }

  void sip_error(const char *message, const char *field = nullptr) {
    text("sip-registration", message);
    element("sip-registration").add_class("error");
    element("sip-registration").remove_class("ready");
    if (field) box_.set_focus(&element(field));
  }

  void save_sip(bool register_account) {
    SipAccount account{trimmed(input("sip-server").text()), trimmed(input("sip-port").text()),
                       trimmed(input("sip-address").text()), trimmed(input("sip-user").text()),
                       edited_transport_};
    if (!user_token(account.server) || account.server.size() > 253 ||
        account.server.find_first_of("/@?#") != std::string::npos) {
      return sip_error("Enter a registrar hostname or IP address.", "sip-server");
    }
    if (!account.port.empty()) {
      constexpr auto port_error = "Port must be between 1 and 65535.";
      if (account.port.size() > 5 || account.port.find_first_not_of("0123456789") != std::string::npos) {
        return sip_error(port_error, "sip-port");
      }
      const auto port = std::stoi(account.port);
      if (port < 1 || port > 65535) {
        return sip_error(port_error, "sip-port");
      }
    }
    if (!user_token(account.address) || account.address.size() > 160 ||
        (!sip_uri(account.address) && account.address.find_first_of(":@/") != std::string::npos)) {
      return sip_error("Enter an account name or a valid SIP URI.", "sip-address");
    }
    if ((!account.auth_user.empty() && !user_token(account.auth_user)) || account.auth_user.size() > 96) {
      return sip_error("Enter an authentication username without spaces.", "sip-user");
    }
    auto password = input("sip-password").text();
    auto staged = profile_;
    staged.accounts[line_] = std::move(account);
    if (!commit_profile(std::move(staged))) return sip_error("Could not save the SIP account file.");
    passwords_[line_] = std::move(password);
    const auto generation = registration_generation_[line_] + 1;
    const bool queued = register_account
        ? messaging_.connect(line_, generation, profile_.accounts[line_], passwords_[line_])
        : messaging_.disconnect(line_, generation);
    if (!queued) return sip_error("SIP service unavailable");
    registration_generation_[line_] = generation;
    registration_[line_] = register_account ? Registration::Registering : Registration::Unregistering;
    registration_failed_[line_] = false;
    registration_detail_[line_] = register_account ? "Registering…" : "Account saved";
    cancel_pending_message();
    update_registration();
    update_line_status();
  }

  void unregister_sip() {
    const auto generation = registration_generation_[line_] + 1;
    if (!messaging_.disconnect(line_, generation)) return sip_error("SIP service unavailable");
    registration_generation_[line_] = generation;
    registration_[line_] = Registration::Unregistering;
    registration_failed_[line_] = false;
    registration_detail_[line_] = "Unregistering…";
    cancel_pending_message();
    update_registration();
    update_line_status();
    box_.set_focus(&element("sip-register"));
  }

  void update_registration() {
    auto &status = element("sip-registration");
    const auto state = registration_[line_];
    status.toggle_class("error", registration_failed_[line_]);
    status.toggle_class("ready", state == Registration::Registered);
    text("sip-registration", registration_detail_[line_]);
    show("sip-unregister", state == Registration::Registered || state == Registration::Registering);
  }

  std::string chat_target(std::string value) const {
    value = trimmed(std::move(value));
    const auto &account = profile_.accounts[line_];
    if (!value.empty() && value.find_first_not_of("+0123456789") == std::string::npos) {
      const auto domain = account.address.find('@');
      const auto host = domain == std::string::npos ? account.server : account.address.substr(domain + 1);
      if (!host.empty()) value = "sip:" + value + "@" + host;
    }
    return message_uri(value);
  }

  void save_chat_draft() {
    if (!chat_peer_[line_].empty())
      chat_drafts_[line_][chat_peer_[line_]] = input("chat-compose").text();
  }

  void open_chat(std::string recipient = {}) {
    input("chat-peer").set_text(chat_peer_[line_]);
    const auto draft = chat_drafts_[line_].find(chat_peer_[line_]);
    input("chat-compose").set_text(draft == chat_drafts_[line_].end() ? "" : draft->second);
    text("chat-status", "");
    go(Screen::Chat, chat_peer_[line_].empty() ? "chat-peer" : "chat-compose");
    if (!recipient.empty()) {
      input("chat-peer").set_text(recipient);
      select_chat(recipient);
    }
  }

  void select_chat(const std::string &recipient) {
    auto peer = chat_target(recipient);
    if (peer.empty()) {
      text("chat-status", "Enter a SIP URI such as sip:user@example.com.");
      box_.set_focus(&element("chat-peer"));
      return;
    }
    save_chat_draft();
    chat_peer_[line_] = std::move(peer);
    input("chat-peer").set_text(chat_peer_[line_]);
    input("chat-compose").set_text(chat_drafts_[line_][chat_peer_[line_]]);
    text("chat-status", "");
    render_chat(true);
    box_.set_focus(&element("chat-compose"));
  }

  void append_chat(std::size_t line, ChatMessage message) {
    auto &history = chat_history_[line];
    if (history.size() >= 128) {
      const auto oldest = std::find_if(history.begin(), history.end(), [&](const auto &entry) {
        return entry.id != pending_message_[line];
      });
      history.erase(oldest);
    }
    history.push_back(std::move(message));
  }

  void send_chat() {
    const auto &peer = chat_peer_[line_];
    if (peer.empty() || chat_target(input("chat-peer").text()) != peer) {
      text("chat-status", "Open the recipient before sending.");
      return;
    }
    if (registration_[line_] != Registration::Registered) {
      text("chat-status", "Register this line in SIP account first.");
      return;
    }
    if (pending_message_[line_]) {
      text("chat-status", "Wait for the pending message to finish.");
      return;
    }
    auto body = trimmed(input("chat-compose").text());
    if (body.empty()) return;
    if (body.size() > max_message_bytes) {
      text("chat-status", "Use at most 1,024 UTF-8 bytes per message.");
      return;
    }
    const auto id = next_message_id_++;
    if (!messaging_.send(line_, registration_generation_[line_], id, peer, body)) {
      text("chat-status", "SIP service unavailable. Your draft was kept.");
      return;
    }
    pending_message_[line_] = id;
    append_chat(line_, {id, peer, std::move(body), "Sending…", true});
    input("chat-compose").set_text("");
    save_chat_draft();
    text("chat-status", "");
    render_chat(true);
    box_.set_focus(&element("chat-compose"));
  }

  void cancel_pending_message() {
    const auto id = std::exchange(pending_message_[line_], 0);
    for (auto &entry : chat_history_[line_])
      if (entry.id == id) entry.status = "Delivery unknown · account changed";
  }

  void apply_sip_event(SipEvent event) {
    const auto line = event.line;
    if (event.generation != registration_generation_[line]) return;
    if (event.kind == SipEvent::Kind::Registration) {
      registration_[line] = event.status == 200 ? Registration::Registered : Registration::Idle;
      registration_failed_[line] = event.status != 200 && event.text != "Not registered";
      registration_detail_[line] = std::move(event.text);
      if (line == line_) {
        update_line_status();
        if (screen_ == Screen::Sip) update_registration();
        if (screen_ == Screen::Chat) render_chat();
      }
      return;
    }
    bool scroll = false;
    if (event.kind == SipEvent::Kind::Received) {
      scroll = event.peer == chat_peer_[line];
      append_chat(line, {next_message_id_++, std::move(event.peer), std::move(event.text), "Received", false});
    } else {
      if (pending_message_[line] == event.message) pending_message_[line] = 0;
      for (auto &entry : chat_history_[line]) {
        if (entry.id != event.message) continue;
        entry.status = event.text.empty()
            ? (event.status == 202 ? "Accepted by server" : "Sent · SIP " + std::to_string(event.status))
            : "Send failed · " + event.text;
        break;
      }
    }
    if (line == line_ && screen_ == Screen::Chat) render_chat(scroll);
  }

  void render_chat(bool scroll = false) {
    const auto &peer = chat_peer_[line_];
    flexUI::UiListModel peers, messages;
    const auto &history = chat_history_[line_];
    for (auto it = history.rbegin(); it != history.rend() && peers.size() < 12; ++it) {
      if (std::any_of(peers.begin(), peers.end(), [&](const auto &item) { return item.key == it->peer; })) continue;
      flexUI::UiListItem item;
      item.key = it->peer;
      item.fields["id"] = it->peer;
      item.fields["name"] = it->peer;
      item.fields["selected"] = it->peer == peer;
      peers.push_back(std::move(item));
    }
    for (const auto &entry : history) {
      if (entry.peer != peer) continue;
      flexUI::UiListItem item;
      item.key = std::to_string(entry.id);
      item.fields["id"] = item.key;
      item.fields["text"] = entry.text;
      item.fields["status"] = entry.status;
      item.fields["outgoing"] = entry.outgoing;
      messages.push_back(std::move(item));
    }
    show("chat-peers", !peers.empty());
    show("chat-empty", messages.empty());
    text("chat-empty", peer.empty() ? "Open a SIP address to start a conversation." : "No messages yet");
    const auto registered = registration_[line_] == Registration::Registered;
    text("chat-line", std::string(lines[line_]) + (registered ? " · Registered" : " · Offline"));
    auto &inputs = box_.bindings().inputs();
    inputs.set_list("chat_peers", std::move(peers));
    inputs.set_list("chat_messages", std::move(messages));
    box_.bindings().update();
    scroll_chat_ = scroll_chat_ || scroll;
  }

  static Person demo_peer() { return {"Riley Bennett", "4155550132", "RB"}; }

  void update_line_status() {
    const auto *status = dnd_ ? "Do not disturb" :
        registration_[line_] == Registration::Registered ? "Chat registered" : "Calls in demo mode";
    box_.bindings().inputs().set_string(
        "line_status", "Line " + std::to_string(line_ + 1) + " · " + status);
    box_.bindings().update();
  }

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

  void dial(const std::string &number, bool video = false) {
    if (number.empty() || state_ != CallState::Idle) return;
    const auto contact = std::find_if(profile_.contacts.begin(), profile_.contacts.end(),
                                     [&](const Person &person) { return person.number == number; });
    start_call(contact != profile_.contacts.end() ? *contact : Person{"Unknown number", number, "?"},
               video);
  }

  void start_call(Person person, bool video) {
    if (state_ != CallState::Idle) return;
    caller_ = std::move(person);
    incoming_ = false;
    call_start_ = Clock::now();
    state_ = CallState::Dialing;
    used_video_ = video;
    local_camera_ = true;
    pip_left_ = false;
    pip_bottom_ = false;
    go(video ? Screen::Video : Screen::Call, video ? "video-camera" : "end-call");
  }

  void connect(Clock::time_point now) {
    call_start_ = now;
    state_ = CallState::Connected;
    if (screen_ == Screen::Video) refresh();
    else go(Screen::Call, "mute");
  }

  void remember(Recent recent) {
    if (recent.id == 0) recent.id = next_recent_id_++;
    history_.insert(history_.begin(), std::move(recent));
    if (history_.size() > visible_recents) history_.pop_back();
  }

  void finish_call() {
    if (state_ == CallState::Idle) return;
    const bool missed = state_ == CallState::Incoming;
    const std::string direction = missed ? "Missed" : incoming_ ? "Incoming" : "Outgoing";
    remember({0, caller_, direction + (used_video_ ? " video · Just now" : " · Just now"), missed});
    state_ = CallState::Idle;
    muted_ = speaker_ = false;
    used_video_ = false;
    tones_.clear();
    go(Screen::Recents, "nav-recents");
  }

  void refresh_video() {
    const bool ready = state_ == CallState::Connected || state_ == CallState::OnHold;
    show("video-remote-frame", ready);
    show("video-wait", !ready);
    show("video-local-frame", local_camera_);
    show("video-pip-off", !local_camera_);
    text("video-name", caller_.name);
    text("video-pip-label", local_camera_ ? "You" : "Camera off");
    text("video-camera-icon", local_camera_ ? "video" : "video-off");
    text("video-camera-text", local_camera_ ? "Camera on" : "Camera off");
    text("video-mute-text", muted_ ? "Unmute" : "Mute");
    text("video-speaker-text", speaker_ ? "Speaker on" : "Speaker");
    selected("video-camera", local_camera_);
    selected("video-mute", muted_);
    selected("video-speaker", speaker_);
    update_preview_corner();
  }

  void update_preview_corner() {
    auto &preview = element("video-pip");
    preview.toggle_class("pip-left", pip_left_);
    preview.toggle_class("pip-bottom", pip_bottom_);
  }

  bool handle_preview(flexUI::NativeCanvasWidget &widget, const flexUI::Event &event,
                      flexUI::Element &surface) {
    using flexUI::EventType;
    using flexUI::KeyCode;
    if (event.type == EventType::FocusOut) {
      pip_dragging_ = false;
      surface.remove_class("dragging");
      widget.release_pointer_capture();
      return false;
    }
    if (screen_ != Screen::Video) return false;
    const auto &area = element("video-preview-area");
    const float max_x = std::max(0.0F, area.width() - surface.width());
    const float max_y = std::max(0.0F, area.height() - surface.height());
    if (event.type == EventType::MouseDown && event.button == flexUI::MouseButton::Left) {
      pip_dragging_ = true;
      pip_grab_x_ = event.x - surface.absolute_x();
      pip_grab_y_ = event.y - surface.absolute_y();
      widget.request_pointer_capture();
      return true;
    }
    if (pip_dragging_ && event.type == EventType::MouseMove) {
      const auto x = std::clamp(event.x - area.absolute_x() - pip_grab_x_, 0.0F, max_x);
      const auto y = std::clamp(event.y - area.absolute_y() - pip_grab_y_, 0.0F, max_y);
      surface.set_custom_property("--pip-x", std::to_string(x) + "px");
      surface.set_custom_property("--pip-y", std::to_string(y) + "px");
      surface.add_class("dragging");
      return true;
    }
    if (pip_dragging_ && event.type == EventType::MouseUp && event.button == flexUI::MouseButton::Left) {
      if (surface.has_class("dragging")) {
        pip_left_ = event.x - area.absolute_x() - pip_grab_x_ < max_x / 2;
        pip_bottom_ = event.y - area.absolute_y() - pip_grab_y_ > max_y / 2;
        update_preview_corner();
      }
      pip_dragging_ = false;
      surface.remove_class("dragging");
      widget.release_pointer_capture();
      return true;
    }
    if (event.type != EventType::KeyDown || pip_dragging_) return false;
    switch (event.key) {
    case KeyCode::Left: pip_left_ = true; break;
    case KeyCode::Right: pip_left_ = false; break;
    case KeyCode::Up: pip_bottom_ = false; break;
    case KeyCode::Down: pip_bottom_ = true; break;
    case KeyCode::Enter: if (!event.repeat) pip_left_ = !pip_left_; break;
    default: return false;
    }
    update_preview_corner();
    return true;
  }

  void update_status(Clock::time_point now) {
    if (state_ == CallState::Dialing || state_ == CallState::Incoming) {
      const auto *status = state_ == CallState::Dialing ? "Calling…" : "Incoming call";
      text("video-status", std::string("Demo video · ") + status);
      return text("call-status-text", status);
    }
    const auto seconds = std::max(0LL,
        static_cast<long long>(std::chrono::duration_cast<std::chrono::seconds>(now - call_start_).count()));
    char duration[32];
    std::snprintf(duration, sizeof(duration), "%02lld:%02lld", seconds / 60, seconds % 60);
    const auto status = state_ == CallState::OnHold ? std::string("On hold · ") + duration
                                                     : std::string(duration);
    text("call-status-text", status);
    text("video-status", "Demo video · " + status);
  }

  void filter_contacts(std::string_view query) {
    const auto pattern = lowercase(std::string(query));
    contact_matches_.clear();
    for (std::size_t i = 0; i < profile_.contacts.size(); ++i) {
      const auto &contact = profile_.contacts[i];
      const auto number = formatted_number(contact.number);
      const bool matches = lowercase(contact.name).find(pattern) != std::string::npos ||
          contact.number.find(pattern) != std::string::npos || number.find(pattern) != std::string::npos;
      if (matches) contact_matches_.push_back(i);
    }
    contact_page_ = 0;
    render_contacts();
  }

  void change_contact_page(bool next) {
    if (next && (contact_page_ + 1) * contacts_per_page < contact_matches_.size()) {
      ++contact_page_;
    } else if (!next && contact_page_ > 0) {
      --contact_page_;
    }
    render_contacts();
    auto &list = element("contacts-list");
    for (auto *child : list.children()) {
      auto *elem = static_cast<flexUI::Element *>(child);
      if (elem && !elem->is_widget_owned() && elem->is_visible()) {
        box_.set_focus(elem);
        break;
      }
    }
  }

  void render_contacts() {
    const auto page_start = contact_page_ * contacts_per_page;
    flexUI::UiListModel model;
    for (std::size_t i = 0; i < contacts_per_page && page_start + i < contact_matches_.size(); ++i) {
      const auto contact_index = contact_matches_[page_start + i];
      const auto &contact = profile_.contacts[contact_index];
      const std::string number = formatted_number(contact.number);
      flexUI::UiListItem item;
      item.key = std::to_string(contact_index);
      item.fields["id"] = item.key;
      item.fields["initials"] = contact.initials;
      item.fields["name"] = contact.name;
      item.fields["detail"] = number;
      item.fields["aria_label"] = "View " + contact.name + ", " + number;
      model.push_back(std::move(item));
    }
    auto &inputs = box_.bindings().inputs();
    inputs.set_list("contacts", std::move(model));
    inputs.set_bool("no_contacts", contact_matches_.empty());
    inputs.set_string("no_contacts_text",
                      profile_.contacts.empty() ? "No contacts yet" : "No matching contacts");
    const auto pages = (contact_matches_.size() + contacts_per_page - 1) / contacts_per_page;
    inputs.set_bool("show_contact_pages", pages > 1);
    inputs.set_bool("has_prev_contact_page", contact_page_ != 0);
    inputs.set_bool("has_next_contact_page", contact_page_ + 1 < pages);
    inputs.set_string("contact_page_label",
                      std::to_string(contact_page_ + 1) + " / " + std::to_string(std::max<std::size_t>(1, pages)));
    box_.bindings().update();
  }

  void render_recents() {
    flexUI::UiListModel model;
    for (std::size_t i = 0; i < history_.size() && i < visible_recents; ++i) {
      const auto &recent = history_[i];
      flexUI::UiListItem item;
      item.key = std::to_string(recent.id);
      item.fields["id"] = item.key;
      item.fields["initials"] = recent.person.initials;
      item.fields["name"] = recent.person.name;
      item.fields["detail"] = recent.detail;
      item.fields["missed"] = recent.missed;
      item.fields["aria_label"] =
          "Call " + recent.person.name + ", " + formatted_number(recent.person.number);
      model.push_back(std::move(item));
    }
    box_.bindings().inputs().set_list("recents", std::move(model));
    box_.bindings().update();
  }

  void refresh() {
    const bool idle = state_ == CallState::Idle;
    const bool editor = screen_ == Screen::ContactEditor || screen_ == Screen::Sip;
    show("phone", screen_ != Screen::Video);
    show("open-settings", idle && !editor);
    show("line-card", idle && !editor && screen_ != Screen::Chat);
    show("bottom-nav", idle && !editor);
    show("keypad", screen_ == Screen::Keypad);
    show("recents", screen_ == Screen::Recents);
    show("contacts", screen_ == Screen::Contacts);
    show("contact-editor", screen_ == Screen::ContactEditor);
    show("settings", screen_ == Screen::Settings);
    show("sip-settings", screen_ == Screen::Sip);
    show("chat-screen", screen_ == Screen::Chat);
    show("chat-back", !idle);
    show("call-screen", screen_ == Screen::Call);
    show("video-screen", screen_ == Screen::Video);
    selected("nav-keypad", screen_ == Screen::Keypad, "aria-current");
    selected("nav-recents", screen_ == Screen::Recents, "aria-current");
    selected("nav-contacts", screen_ == Screen::Contacts, "aria-current");
    selected("nav-chat", screen_ == Screen::Chat, "aria-current");
    auto &inputs = box_.bindings().inputs();
    inputs.set_string("line_name", lines[line_]);
    inputs.set_bool("dnd", dnd_);
    inputs.set_string("dnd_state", dnd_ ? "On" : "Off");
    update_line_status();
    selected("personal-line", line_ == 0);
    selected("work-line", line_ == 1);
    element("dnd").set_attribute("aria-pressed", dnd_ ? "true" : "false");
    text("personal-line-state", line_ == 0 ? "Active" : "");
    text("work-line-state", line_ == 1 ? "Active" : "");
    update_digits();
    if (screen_ == Screen::Chat) render_chat(true);

    if (screen_ == Screen::Recents) {
      render_recents();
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
      if (screen_ == Screen::Video) refresh_video();
      update_status(Clock::now());
    }
  }

  void focus_next(bool backwards) {
    const auto is_effectively_visible = [](const flexUI::Element *node) {
      while (node && node->is_visible()) node = node->parent_elem();
      return node == nullptr;
    };
    auto *recents_list = &element("recents-list");
    auto *contacts_list = &element("contacts-list");
    auto *chat_peers = &element("chat-peers");
    std::vector<flexUI::Element *> visible;
    for (auto *control : focus_order_) {
      if (control == recents_list || control == contacts_list || control == chat_peers) {
        if (!is_effectively_visible(control)) continue;
        for (auto *child : control->children()) {
          auto *elem = static_cast<flexUI::Element *>(child);
          if (elem && !elem->is_widget_owned() && elem->is_visible()) {
            visible.push_back(elem);
          }
        }
        continue;
      }
      if (is_effectively_visible(control)) visible.push_back(control);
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
      else if (screen_ == Screen::Video) go(Screen::Call, "call-video");
      else if (screen_ == Screen::ContactEditor) return_to_contacts();
      else if (screen_ == Screen::Sip) close_sip();
      else if (screen_ == Screen::Chat && state_ != CallState::Idle) go(Screen::Call, "call-chat");
      else if (screen_ == Screen::Chat || screen_ == Screen::Settings) go(home_, "nav-keypad");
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
  std::filesystem::path profile_file_;
  Profile profile_;
  bool readable_profile_ = true;
  std::optional<std::size_t> edited_contact_;
  std::vector<std::size_t> contact_matches_;
  std::size_t contact_page_ = 0;
  std::vector<Recent> history_;
  std::uint64_t next_recent_id_ = 1;
  std::vector<flexUI::Element *> focus_order_;
  Screen screen_ = Screen::Keypad;
  Screen home_ = Screen::Keypad;
  Screen sip_return_ = Screen::Settings;
  CallState state_ = CallState::Idle;
  std::size_t line_ = 0;
  Transport edited_transport_ = Transport::Tls;
  std::array<std::string, 2> passwords_;
  std::array<Registration, 2> registration_{};
  std::array<std::uint64_t, 2> registration_generation_{}, pending_message_{};
  std::array<bool, 2> registration_failed_{};
  std::array<std::string, 2> registration_detail_{{"Not registered", "Not registered"}};
  std::array<std::string, 2> chat_peer_;
  std::array<std::map<std::string, std::string>, 2> chat_drafts_;
  std::array<std::vector<ChatMessage>, 2> chat_history_;
  std::uint64_t next_message_id_ = 1;
  bool scroll_chat_ = false;
  SipMessaging messaging_;
  bool dnd_ = false;
  bool muted_ = false;
  bool speaker_ = false;
  bool incoming_ = false;
  bool local_camera_ = true;
  bool used_video_ = false;
  bool pip_dragging_ = false;
  bool pip_left_ = false;
  bool pip_bottom_ = false;
  float pip_grab_x_ = 0;
  float pip_grab_y_ = 0;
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
  const auto tap_element = [&](const flexUI::Element &button) {
    const float x = button.absolute_x() + button.width() / 2;
    const float y = button.absolute_y() + button.height() / 2;
    send(Event::mouse_down(x, y));
    send(Event::mouse_up(x, y));
  };
  const auto tap = [&](const char *id) {
    require(static_cast<bool>(host.pump_once(0)), "FlexUI frame failed");
    tap_element(phone.element(id));
  };
  const auto repeat_rows = [&](const char *list_id) {
    std::vector<const flexUI::Element *> rows;
    for (const auto *child : phone.element(list_id).children()) {
      const auto *elem = static_cast<const flexUI::Element *>(child);
      if (elem && !elem->is_widget_owned()) rows.push_back(elem);
    }
    return rows;
  };
  const auto row_text = [&](const flexUI::Element &row, const char *cls) -> std::string {
    std::vector<const flexUI::Element *> stack{&row};
    while (!stack.empty()) {
      const auto *cur = stack.back();
      stack.pop_back();
      if (cur->has_class(cls)) return cur->text();
      for (const auto *child : cur->children()) {
        if (const auto *elem = static_cast<const flexUI::Element *>(child)) {
          stack.push_back(elem);
        }
      }
    }
    return {};
  };
  const auto tap_row = [&](const char *list_id, std::size_t index) {
    require(static_cast<bool>(host.pump_once(0)), "FlexUI frame failed");
    const auto rows = repeat_rows(list_id);
    require(index < rows.size(), "Expected repeated row does not exist");
    tap_element(*rows[index]);
  };
  const auto field = [&](const char *id) -> flexUI::InputWidget & {
    auto *widget = phone.element(id).widget_as<flexUI::InputWidget>();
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

struct SmokeProfile {
  explicit SmokeProfile(bool enabled) {
    if (!enabled) return;
    directory = std::filesystem::temp_directory_path() /
        ("relay-smoke-" + std::to_string(Clock::now().time_since_epoch().count()));
    if (!std::filesystem::create_directory(directory)) throw std::runtime_error("Smoke fixture exists");
    file = directory / "softphone.json";
  }
  ~SmokeProfile() {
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

flexUI::WidgetRegistryError register_surface(
    flexUI::WidgetRegistry &registry, const char *tag, std::shared_ptr<SurfaceInput> input) {
  return registry.register_widget(tag, [input = std::move(input)](const flexUI::UiNodeDefinition &) {
    flexUI::NativeCanvasWidget::Callbacks callbacks;
    callbacks.paint = [](const flexUI::Element &, flexUI::RenderCommandList &) {};
    callbacks.input = [input](flexUI::NativeCanvasWidget &widget,
                              const flexUI::Event &event, flexUI::Element &element) {
      return *input && (*input)(widget, event, element);
    };
    return std::make_unique<flexUI::NativeCanvasWidget>(std::move(callbacks));
  });
}

} // namespace
} // namespace relay

int main(int argc, char **argv) {
  try {
    using namespace relay;
    const std::string_view mode = argc > 1 ? argv[1] : "";
    const bool smoke_test = mode == "--smoke" || mode == "--compact-smoke" || mode == "--wide-smoke";
    const bool compact = mode == "--compact" || mode == "--compact-smoke";
    const auto assets = std::filesystem::absolute(argv[0]).parent_path() / "relay_assets";
    auto registry = flexUI::WidgetRegistry::builtins();
    if (const auto error = register_icons(registry)) throw std::runtime_error(error.message);
    const auto preview_input = std::make_shared<SurfaceInput>();
    if (const auto error = register_surface(registry, "video-preview", preview_input)) {
      throw std::runtime_error(error.message);
    }
    flexUI::DesktopApplicationBuilder builder;
    builder.widget_registry(std::move(registry))
        .xml_entry(read_asset(assets / "softphone.xml"))
        .stylesheet(read_asset(assets / "softphone.css"))
        .binding_input_list("recents", {})
        .binding_input_list("contacts", {})
        .binding_input_list("chat_peers", {})
        .binding_input_list("chat_messages", {})
        .binding_input_string("search_query", "")
        .binding_input_bool("no_contacts", false)
        .binding_input_string("no_contacts_text", "No matching contacts")
        .binding_input_bool("show_contact_pages", false)
        .binding_input_bool("has_prev_contact_page", false)
        .binding_input_bool("has_next_contact_page", false)
        .binding_input_string("contact_page_label", "1 / 1")
        .binding_input_string("line_name", "Personal")
        .binding_input_string("line_status", "Line 1 · Demo mode")
        .binding_input_bool("dnd", false)
        .binding_input_string("dnd_state", "Off");

    flexUI::GCanvasWindowHostConfig config;
    config.window.title = "Relay Softphone";
    config.window.width = compact ? 340 : mode == "--wide-smoke" ? 640 : 414;
    config.window.height = compact ? 720 : 824;
    config.window.visible = !smoke_test;
    config.window.backend = gcanvas::Backend::OpenGL;
    config.frame_mode = flexUI::GCanvasWindowHostFrameMode::Continuous;
    std::unique_ptr<Softphone> phone;
    auto built = flexUI::GCanvasWindowHost::create(config, std::move(builder));
    if (!built) {
      throw std::runtime_error(built.error.message + " " + built.error.application_error.message +
                               " " + built.error.application_error.ui_error.message);
    }
    auto &box = built.host->application().box();
    register_typefaces(box);
    const SmokeProfile smoke_profile(smoke_test);
    phone = std::make_unique<Softphone>(box, smoke_test ? smoke_profile.file : profile_file(),
                                        assets, *preview_input);
    if (smoke_test) {
      smoke(*built.host, *phone);
      verify_saved_profile(smoke_profile.file);
      const auto closed = built.host->request_close();
      const auto pumped = built.host->pump_once(0);
      if (!closed || !pumped) throw std::runtime_error("FlexUI shutdown failed");
      std::cout << "Relay call demos, contacts, SIP profiles, and chat passed\n";
      return 0;
    }

    const auto ran = built.host->run({
        [&](Clock::time_point now, double) { phone->advance(now); },
        [&] { phone->after_frame(); },
    });
    if (!ran) throw std::runtime_error(ran.error.message);
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "Relay: " << error.what() << '\n';
    return 1;
  }
}
