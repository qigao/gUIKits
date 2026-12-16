#pragma once

#include <array>
#include <filesystem>
#include <string>
#include <vector>

namespace relay {

struct Person {
  std::string name;
  std::string number;
  std::string initials;
};

enum class Transport { Tls, Tcp, Udp };

struct SipAccount {
  std::string server;
  std::string port;
  std::string address;
  std::string auth_user;
  Transport transport = Transport::Tls;
};

struct Profile {
  std::vector<Person> contacts;
  std::array<SipAccount, 2> accounts;
};

const char *transport_name(Transport transport);
std::filesystem::path profile_file();

// A missing profile is a normal first launch. An invalid file leaves the
// caller's existing profile intact. Account passwords are session-only.
bool load_profile(const std::filesystem::path &file, Profile &profile);
bool store_profile(const std::filesystem::path &file, const Profile &profile);

} // namespace relay
