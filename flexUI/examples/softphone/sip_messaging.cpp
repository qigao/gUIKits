#include "sip_messaging.h"

// Keep Libre's C allocator symbols within the messaging library.
#include <re.h>
#ifdef _WIN32
#include <wincrypt.h>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>

namespace relay {
namespace {

constexpr std::size_t max_commands = 16;
constexpr std::size_t max_incoming_events = 128;

std::string copy(const pl &value) {
  return pl_isset(&value) ? std::string(value.p, value.l) : std::string{};
}

std::string failure(int error, const sip_msg *response) {
  if (response) return "SIP " + std::to_string(response->scode);
  char detail[128]{};
  return str_error(error ? error : EIO, detail, sizeof(detail));
}

sip_transp protocol(Transport transport) {
  switch (transport) {
  case Transport::Tls: return SIP_TRANSP_TLS;
  case Transport::Tcp: return SIP_TRANSP_TCP;
  case Transport::Udp: return SIP_TRANSP_UDP;
  }
  return SIP_TRANSP_NONE;
}

std::string registrar_host(std::string_view server) {
  if (server.empty() || server.find_first_of("\r\n\t @;?<>/\\") != std::string_view::npos) return {};
  if (server.find(':') == std::string_view::npos) {
    if (server.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-") !=
        std::string_view::npos) return {};
    return std::string(server);
  }
  if (server.front() == '[' && server.back() == ']') server = server.substr(1, server.size() - 2);
  const std::string literal(server);
  sa address{};
  return !sa_set_str(&address, literal.c_str(), 0) && sa_af(&address) == AF_INET6
             ? "[" + literal + "]" : std::string{};
}

int load_trust(tls *context) {
  const char *file = std::getenv("SSL_CERT_FILE");
  const char *path = std::getenv("SSL_CERT_DIR");
  if (file || path) return tls_add_cafile_path(context, file, path);
#ifdef _WIN32
  auto *store = CertOpenSystemStoreW(0, L"ROOT");
  if (!store) return ENOENT;
  int result = ENOENT;
  PCCERT_CONTEXT cert = nullptr;
  while ((cert = CertEnumCertificatesInStore(store, cert))) {
    DWORD size = 0;
    if (!CryptBinaryToStringA(cert->pbCertEncoded, cert->cbCertEncoded, CRYPT_STRING_BASE64HEADER,
                              nullptr, &size)) continue;
    std::string pem(size, '\0');
    if (CryptBinaryToStringA(cert->pbCertEncoded, cert->cbCertEncoded, CRYPT_STRING_BASE64HEADER,
                            pem.data(), &size) && !tls_add_capem(context, pem.c_str())) result = 0;
  }
  CertCloseStore(store, 0);
  return result;
#else
  for (const char *bundle : {"/etc/ssl/cert.pem", "/etc/ssl/certs/ca-certificates.crt",
                             "/etc/pki/tls/certs/ca-bundle.crt"})
    if (fs_isfile(bundle)) return tls_add_ca(context, bundle);
  return ENOENT;
#endif
}

struct Command {
  enum class Kind { Connect, Disconnect, Send };
  Kind kind;
  std::size_t line;
  std::uint64_t generation;
  SipAccount account;
  std::string password;
  std::uint64_t id = 0;
  std::string peer;
  std::string text;
};

} // namespace

std::string message_uri(std::string_view address) {
  if (address.empty() || address.size() > 256 || address.find_first_of("<>?\"\\,;") != std::string_view::npos ||
      std::any_of(address.begin(), address.end(), [](unsigned char ch) { return ch <= ' ' || ch >= 127; }))
    return {};
  const pl value{address.data(), address.size()};
  uri parsed{};
  if (uri_decode(&parsed, &value) || !pl_isset(&parsed.user) || !pl_isset(&parsed.host)) return {};
  const bool secure = !pl_strcasecmp(&parsed.scheme, "sips");
  if (!secure && pl_strcasecmp(&parsed.scheme, "sip")) return {};
  auto host = registrar_host(copy(parsed.host));
  if (host.empty()) return {};
  for (char &ch : host)
    if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
  if (parsed.port && parsed.port != (secure ? SIP_PORT_TLS : SIP_PORT))
    host += ":" + std::to_string(parsed.port);
  return (secure ? "sips:" : "sip:") + copy(parsed.user) + "@" + host;
}

struct SipMessaging::Worker {
  struct Line {
    Worker &owner;
    std::size_t index;
    std::uint64_t generation = 0;
    sip *stack = nullptr;
    sip_lsnr *listener = nullptr;
    sipreg *registration = nullptr;
    struct sip_request *request = nullptr;
    sip_dialog *dialog = nullptr;
    sip_auth *auth = nullptr;
    std::string identity, user, password, auth_user, route;
    std::string body;
    std::uint64_t message = 0;
    std::uint64_t unregister_deadline = 0;
    unsigned auth_attempts = 0;
    bool registered = false;
    bool unregistering = false;
    bool closed = false;
    bool secure = false;

    void reset() {
      registered = unregistering = closed = false;
      unregister_deadline = 0;
      request = static_cast<struct sip_request *>(mem_deref(request));
      registration = static_cast<sipreg *>(mem_deref(registration));
      listener = static_cast<sip_lsnr *>(mem_deref(listener));
      if (stack) sip_close(stack, true);
      stack = static_cast<sip *>(mem_deref(stack));
      dialog = static_cast<sip_dialog *>(mem_deref(dialog));
      auth = static_cast<sip_auth *>(mem_deref(auth));
      message = 0;
      body.clear();
      password.clear();
    }

    void state(int status, std::string detail) {
      owner.publish({SipEvent::Kind::Registration, index, generation, 0, status, {}, std::move(detail)});
    }

    static int credentials(char **username, char **secret, const char *, void *context) {
      const auto &line = *static_cast<Line *>(context);
      if (line.password.empty()) return EACCES;
      int error = str_dup(username, line.auth_user.c_str());
      if (!error) error = str_dup(secret, line.password.c_str());
      return error;
    }

    static void registration_result(int error, const sip_msg *response, void *context) noexcept {
      auto &line = *static_cast<Line *>(context);
      try {
        if (response && response->scode < 200 && !error) return;
        line.registered = !error && response && response->scode < 300 && !line.unregistering;
        if (line.unregistering) {
          line.closed = true;
          line.state(0, error || !response || response->scode >= 300
                            ? "Unregister failed · " + failure(error, response) : "Not registered");
        } else {
          line.state(line.registered ? 200 : 0, line.registered ? "Registered for chat" : failure(error, response));
        }
      } catch (...) {}
    }

    static bool receive(const sip_msg *request, void *context) noexcept {
      auto &line = *static_cast<Line *>(context);
      if (pl_strcmp(&request->met, "MESSAGE")) return false;
      const auto reply = [&](int status, const char *reason) {
        sip_treply(nullptr, line.stack, request, static_cast<uint16_t>(status), reason);
        return true;
      };
      try {
        if (!line.registered || pl_strcmp(&request->uri.user, line.user.c_str()))
          return reply(404, "Not Found");
        if (!msg_ctype_cmp(&request->ctyp, "text", "plain")) return reply(415, "Unsupported Media Type");
        const auto bytes = mbuf_get_left(request->mb);
        if (!bytes || bytes > max_message_bytes) return reply(413, "Content Too Large");
        const auto &from = request->from.auri;
        auto peer = message_uri(std::string_view(from.p, from.l));
        if (peer.empty()) return reply(400, "Bad Request");
        std::string text(reinterpret_cast<const char *>(mbuf_buf(request->mb)), bytes);
        if (text.find('\0') != std::string::npos) return reply(400, "Bad Request");
        if (!line.owner.publish({SipEvent::Kind::Received, line.index, line.generation, 0, 0,
                                 std::move(peer), std::move(text)})) return reply(503, "Service Unavailable");
        return reply(200, "OK");
      } catch (...) {
        return reply(500, "Server Internal Error");
      }
    }

    void start(Command command, dnsc *dns) {
      reset();
      generation = command.generation;
      const auto &account = command.account;
      const auto host = registrar_host(account.server);
      identity = host.empty() ? std::string{} : message_uri(account.address.find('@') != std::string::npos
          ? account.address : "sip:" + account.address + "@" + host);
      secure = account.transport == Transport::Tls;
      if (identity.empty() || (!secure && identity.rfind("sips:", 0) == 0)) {
        state(0, "Check the registrar and SIP account address");
        return;
      }
      user = identity.substr(identity.find(':') + 1, identity.find('@') - identity.find(':') - 1);
      auth_user = account.auth_user.empty() ? user : account.auth_user;
      password = std::move(command.password);
      const auto tp = protocol(account.transport);
      const auto port = account.port.empty() ? std::to_string(sip_transp_port(tp, 0)) : account.port;
      const auto server = "sip:" + host + ":" + port + sip_transp_param(tp);
      route = server;
      sa local{};
      sa peer{};
      const auto network_host = host.front() == '[' ? host.substr(1, host.size() - 2) : host;
      const bool numeric = !sa_set_str(&peer, network_host.c_str(), static_cast<uint16_t>(std::stoi(port)));
      int error = numeric ? net_dst_source_addr_get(&peer, &local) : net_default_source_addr_get(AF_INET, &local);
      if (!numeric && error) error = net_default_source_addr_get(AF_INET6, &local);
      if (!error) sa_set_port(&local, 0);
      if (!error) error = sip_alloc(&stack, dns, 32, 32, 32, "Relay Softphone", nullptr, nullptr);
      if (!error && secure) {
        tls *context = nullptr;
        error = tls_alloc(&context, TLS_METHOD_TLS, nullptr, nullptr);
        if (!error) error = load_trust(context);
        if (!error) error = sip_transp_add_sock(stack, tp, false, &local, context);
        mem_deref(context);
      } else if (!error) {
        error = sip_transp_add(stack, tp, &local);
      }
      if (!error) error = sip_listen(&listener, stack, true, receive, this);
      if (!error) error = sipreg_alloc(&registration, stack, server.c_str(), identity.c_str(), nullptr,
                                       identity.c_str(), 300, user.c_str(), nullptr, 0, 0,
                                       credentials, this, false, registration_result, this, nullptr, nullptr);
      if (!error) error = sipreg_send(registration);
      if (error) {
        reset();
        state(0, "Registration failed · " + failure(error, nullptr));
      }
    }

    void stop() {
      if (!registered) {
        reset();
        state(0, "Not registered");
      } else {
        registered = false;
        unregistering = true;
        unregister_deadline = tmr_jiffies() + 32000;
        sipreg_unregister(registration);
      }
    }

    int request_message() {
      return sip_drequestf(&request, stack, true, "MESSAGE", dialog, 0, auth, nullptr, sent, this,
                           "Content-Type: text/plain; charset=UTF-8\r\nContent-Length: %zu\r\n\r\n%b",
                           body.size(), body.data(), body.size());
    }

    static void sent(int error, const sip_msg *response, void *context) noexcept {
      auto &line = *static_cast<Line *>(context);
      try {
        if (response && response->scode < 200 && !error) return;
        if (response && (response->scode == 401 || response->scode == 407) &&
            line.auth_attempts++ < 2 &&
            !sip_auth_authenticate(line.auth, response) && !line.request_message()) return;
        line.finish(error, response);
      } catch (...) {}
    }

    void finish(int error, const sip_msg *response) {
      const auto id = std::exchange(message, 0);
      dialog = static_cast<sip_dialog *>(mem_deref(dialog));
      auth = static_cast<sip_auth *>(mem_deref(auth));
      body.clear();
      const int status = response ? response->scode : 0;
      owner.publish({SipEvent::Kind::Sent, index, generation, id, status, {},
                     !error && status >= 200 && status < 300 ? std::string{} : failure(error, response)});
    }

    void transmit(Command command) {
      if (command.generation != generation || !registered || request ||
          (!secure && command.peer.rfind("sips:", 0) == 0)) {
        owner.publish({SipEvent::Kind::Sent, index, command.generation, command.id, 0, {},
                       "The selected account cannot send this message"});
        return;
      }
      message = command.id;
      body = std::move(command.text);
      auth_attempts = 0;
      const char *routes[] = {route.c_str()};
      int error = sip_dialog_alloc(&dialog, command.peer.c_str(), command.peer.c_str(), nullptr,
                                   identity.c_str(), routes, 1);
      if (!error) error = sip_auth_alloc(&auth, credentials, this, false);
      if (!error) error = request_message();
      if (error) finish(error, nullptr);
    }
  };

  std::mutex mutex;
  std::deque<Command> commands;
  std::vector<SipEvent> events;
  int startup_error = 0;
  std::atomic<bool> stopping{false};
  tmr timer{};
  dnsc *dns = nullptr;
  std::array<Line, 2> lines{{{*this, 0}, {*this, 1}}};
  std::thread thread{[this] { run(); }};

  ~Worker() {
    stopping = true;
    thread.join();
  }

  bool enqueue(Command command) {
    std::lock_guard<std::mutex> lock(mutex);
    if (startup_error || commands.size() >= max_commands || command.line >= lines.size()) return false;
    commands.push_back(std::move(command));
    return true;
  }

  bool publish(SipEvent event) {
    std::lock_guard<std::mutex> lock(mutex);
    if (event.kind == SipEvent::Kind::Received && events.size() >= max_incoming_events) return false;
    events.push_back(std::move(event));
    return true;
  }

  void run() {
    int error = libre_init();
    if (!error) {
      std::array<sa, 8> servers{};
      auto count = static_cast<uint32_t>(servers.size());
      if (dns_srv_get(nullptr, 0, servers.data(), &count)) count = 0;
      error = dnsc_alloc(&dns, nullptr, servers.data(), count);
      if (!error) {
        tmr_init(&timer);
        tmr_start(&timer, 0, tick, this);
        error = re_main(nullptr);
        tmr_cancel(&timer);
        for (auto &line : lines) line.reset();
      }
      mem_deref(dns);
      libre_close();
    }
    std::lock_guard<std::mutex> lock(mutex);
    startup_error = error ? error : EIO;
    for (const auto &command : commands) {
      events.push_back({command.id ? SipEvent::Kind::Sent : SipEvent::Kind::Registration,
                        command.line, command.generation, command.id, 0, {}, "SIP transport unavailable"});
    }
  }

  static void tick(void *context) noexcept {
    auto &worker = *static_cast<Worker *>(context);
    if (worker.stopping) {
      re_cancel();
      return;
    }
    try {
      std::deque<Command> work;
      {
        std::lock_guard<std::mutex> lock(worker.mutex);
        work.swap(worker.commands);
      }
      for (auto &line : worker.lines) {
        if (line.unregistering && !line.closed && tmr_jiffies() >= line.unregister_deadline) {
          line.state(0, "SIP unregistration timed out");
          line.closed = true;
        }
        if (line.closed) line.reset();
      }
      for (auto &command : work) {
        auto &line = worker.lines[command.line];
        switch (command.kind) {
        case Command::Kind::Connect: line.start(std::move(command), worker.dns); break;
        case Command::Kind::Disconnect:
          line.generation = command.generation;
          line.stop();
          break;
        case Command::Kind::Send: line.transmit(std::move(command)); break;
        }
      }
      tmr_start(&worker.timer, 20, tick, &worker);
    } catch (...) {
      re_cancel();
    }
  }
};

SipMessaging::SipMessaging() : worker_(std::make_unique<Worker>()) {}
SipMessaging::~SipMessaging() = default;

bool SipMessaging::connect(std::size_t line, std::uint64_t generation, SipAccount account,
                           std::string password) {
  return worker_->enqueue({Command::Kind::Connect, line, generation, std::move(account), std::move(password)});
}

bool SipMessaging::disconnect(std::size_t line, std::uint64_t generation) {
  return worker_->enqueue({Command::Kind::Disconnect, line, generation, {}, {}});
}

bool SipMessaging::send(std::size_t line, std::uint64_t generation, std::uint64_t id,
                        std::string peer, std::string text) {
  return worker_->enqueue({Command::Kind::Send, line, generation, {}, {}, id, std::move(peer), std::move(text)});
}

std::vector<SipEvent> SipMessaging::take_events() {
  std::lock_guard<std::mutex> lock(worker_->mutex);
  std::vector<SipEvent> events;
  events.swap(worker_->events);
  return events;
}

} // namespace relay
