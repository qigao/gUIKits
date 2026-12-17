#include "profile.h"

#include <gUIkits/json_value.h>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <stdexcept>
#include <system_error>

namespace relay {
namespace {

using Json = gUIkits::JsonValue;
constexpr std::uintmax_t max_profile_size = 1024 * 1024;

std::string field(const Json &entry, const char *name, std::size_t limit) {
  auto value = entry.at(name).get<std::string>();
  if (value.size() > limit) throw std::invalid_argument("Profile field exceeds its limit");
  return value;
}

Transport read_transport(const std::string &value) {
  if (value == "TLS") return Transport::Tls;
  if (value == "TCP") return Transport::Tcp;
  if (value == "UDP") return Transport::Udp;
  throw std::invalid_argument("Invalid SIP transport");
}

} // namespace

const char *transport_name(Transport transport) {
  switch (transport) {
  case Transport::Tls: return "TLS";
  case Transport::Tcp: return "TCP";
  case Transport::Udp: return "UDP";
  }
  return "TLS";
}

std::filesystem::path profile_file() {
#ifdef _WIN32
  if (const auto *base = std::getenv("LOCALAPPDATA")) {
    return std::filesystem::path(base) / "Relay" / "softphone.json";
  }
#else
  if (const auto *base = std::getenv("XDG_CONFIG_HOME")) {
    return std::filesystem::path(base) / "relay" / "softphone.json";
  }
  if (const auto *base = std::getenv("HOME")) {
    return std::filesystem::path(base) / ".config" / "relay" / "softphone.json";
  }
#endif
  return {};
}

bool load_profile(const std::filesystem::path &file, Profile &profile) {
  try {
    if (file.empty() || !std::filesystem::exists(file)) return true;
    if (std::filesystem::file_size(file) > max_profile_size) return false;
    std::ifstream input(file, std::ios::binary);
    const auto document = Json::parse(input);
    if (document.at("version") != 1 || !document.at("contacts").is_array() ||
        !document.at("accounts").is_array() || document.at("accounts").size() != 2) return false;
    Profile staged;
    for (const auto &entry : document.at("contacts")) {
      auto person = Person{field(entry, "name", 96), field(entry, "number", 160),
                           field(entry, "initials", 12)};
      if (person.name.empty() || person.number.empty()) return false;
      staged.contacts.push_back(std::move(person));
    }
    for (std::size_t index = 0; index < staged.accounts.size(); ++index) {
      const auto &entry = document.at("accounts")[index];
      staged.accounts[index] = {
          field(entry, "server", 253), field(entry, "port", 5), field(entry, "address", 160),
          field(entry, "auth_user", 96), read_transport(field(entry, "transport", 3))};
    }
    profile = std::move(staged);
    return true;
  } catch (const std::exception &) {
    return false;
  }
}

bool store_profile(const std::filesystem::path &file, const Profile &profile) {
  if (file.empty()) return false;
  std::filesystem::path stage_directory;
  const auto cleanup = [&] {
    if (stage_directory.empty()) return;
    std::error_code error;
    std::filesystem::remove(stage_directory / "softphone.json", error);
    std::filesystem::remove(stage_directory, error);
  };
  try {
    auto contacts = Json::array();
    for (const auto &person : profile.contacts) {
      contacts.push_back({{"name", person.name}, {"number", person.number}, {"initials", person.initials}});
    }
    auto accounts = Json::array();
    for (const auto &account : profile.accounts) {
      accounts.push_back({{"server", account.server}, {"port", account.port},
                          {"address", account.address}, {"auth_user", account.auth_user},
                          {"transport", transport_name(account.transport)}});
    }
    const auto data = Json{{"version", 1}, {"contacts", std::move(contacts)},
                           {"accounts", std::move(accounts)}}.dump(2);
    if (data.size() > max_profile_size) return false;
    std::filesystem::create_directories(file.parent_path());
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto directory = file.parent_path() / (".relay-save-" + std::to_string(suffix));
    if (!std::filesystem::create_directory(directory)) return false;
    stage_directory = directory;
    const auto staged = stage_directory / "softphone.json";
    std::ofstream output(staged, std::ios::binary | std::ios::trunc);
    output << data << '\n';
    output.close();
    if (!output) throw std::runtime_error("Cannot write Relay profile");
    std::filesystem::rename(staged, file);
    cleanup();
    return true;
  } catch (const std::exception &) {
    cleanup();
    return false;
  }
}

} // namespace relay
