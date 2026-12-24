#include <gUIkits/gcanvas_window_host.h>
#include <cstdlib>

#include <tinytest.hpp>

#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <charconv>
#include <cstdio>
#include <stdexcept>
#endif

#include <atomic>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

constexpr int kTestWidth = 96;
constexpr int kTestHeight = 64;

struct RunProbe {
  gUIkits::GCanvasWindowHost *host = nullptr;
  gUIkits::GCanvasWindowHostResult close_result;
  std::size_t frame_calls = 0;
};

struct CompletionProbe {
  std::size_t command_count = 1;
  std::vector<std::uint64_t> submitted_ids;
  std::vector<std::uint64_t> completion_ids;
  bool enable_completion_handler = true;
  bool fail_completion = false;
};

class CompletionEndpoint final : public gUIkits::IApplicationServiceEndpoint {
public:
  explicit CompletionEndpoint(std::shared_ptr<CompletionProbe> probe)
      : probe_(std::move(probe)) {}

  gUIkits::ApplicationServiceSubmitResult try_submit(
      const gUIkits::ApplicationServiceRequest &request,
      gUIkits::IApplicationServiceCompletionSink &completion_sink) override {
    probe_->submitted_ids.push_back(request.script_request_id);
    gUIkits::ApplicationCompletion completion;
    completion.token = request.token;
    completion.payload =
        "automatic-" + std::to_string(request.script_request_id);
    const auto posted = completion_sink.try_post(completion);
    if (!posted) {
      return {{gUIkits::ApplicationServiceSubmitErrorCode::InternalFailure,
               posted.error.message}};
    }
    return {};
  }

private:
  std::shared_ptr<CompletionProbe> probe_;
};

class CompletionModule final : public gUIkits::IScriptModule {
public:
  explicit CompletionModule(std::shared_ptr<CompletionProbe> probe)
      : probe_(std::move(probe)) {}

  gUIkits::ScriptResolveResult resolve_export(
      std::string_view name, gUIkits::ScriptCallbackKind callback) override {
    if (name == "on_frame" && callback == gUIkits::ScriptCallbackKind::Frame) {
      return {gUIkits::ScriptExportHandle{1}, {}};
    }
    if (probe_->enable_completion_handler &&
        name == "on_service_completion" &&
        callback == gUIkits::ScriptCallbackKind::ServiceCompletion) {
      return {gUIkits::ScriptExportHandle{2}, {}};
    }
    return {};
  }

  gUIkits::ScriptCallResult call(
      gUIkits::ScriptExportHandle handle,
      const gUIkits::ScriptCallContext &context) override {
    gUIkits::ScriptCallResult result;
    if (handle.value == 1 && context.callback == gUIkits::ScriptCallbackKind::Frame) {
      if (!commands_emitted_) {
        for (std::size_t index = 0; index < probe_->command_count; ++index) {
          const auto appended = result.commands.append(
              {static_cast<std::uint64_t>(101 + index), "storage/1", "write",
               "document"});
          if (!appended) {
            return {{gUIkits::ScriptModuleErrorCode::ResourceLimitExceeded,
                     appended.error.message}};
          }
        }
        commands_emitted_ = true;
      }
      return result;
    }
    if (handle.value == 2 &&
        context.callback == gUIkits::ScriptCallbackKind::ServiceCompletion &&
        context.service_completion != nullptr) {
      if (probe_->fail_completion) {
        return {{gUIkits::ScriptModuleErrorCode::RuntimeFailure,
                 "injected host completion failure"}};
      }
      probe_->completion_ids.push_back(
          context.service_completion->script_request_id);
      const auto appended = result.mutations.append(
          gUIkits::SetTextMutation{{"surface", 1},
                                  context.service_completion->payload});
      if (!appended) {
        return {{gUIkits::ScriptModuleErrorCode::ResourceLimitExceeded,
                 appended.error.message}};
      }
      return result;
    }
    return {{gUIkits::ScriptModuleErrorCode::RuntimeFailure,
             "invalid completion host test call"}};
  }

private:
  std::shared_ptr<CompletionProbe> probe_;
  bool commands_emitted_ = false;
};

class CloseOnFrameModule final : public gUIkits::IScriptModule {
public:
  explicit CloseOnFrameModule(std::shared_ptr<RunProbe> probe)
      : probe_(std::move(probe)) {}

  gUIkits::ScriptResolveResult
  resolve_export(std::string_view name,
                 gUIkits::ScriptCallbackKind callback) override {
    if (name == "on_frame" && callback == gUIkits::ScriptCallbackKind::Frame) {
      return {gUIkits::ScriptExportHandle{1}, {}};
    }
    return {};
  }

  gUIkits::ScriptCallResult
  call(gUIkits::ScriptExportHandle handle,
       const gUIkits::ScriptCallContext &context) override {
    if (handle.value != 1 || context.callback != gUIkits::ScriptCallbackKind::Frame ||
        probe_->host == nullptr) {
      return {{gUIkits::ScriptModuleErrorCode::RuntimeFailure,
               "invalid close-on-frame test call"}};
    }
    ++probe_->frame_calls;
    probe_->close_result = probe_->host->request_close();
    return {};
  }

private:
  std::shared_ptr<RunProbe> probe_;
};

gUIkits::GCanvasWindowHostConfig host_config(gcanvas::Backend backend,
                                             bool native_pixel_size = true) {
  gUIkits::GCanvasWindowHostConfig config;
  config.window.title = "gUIkits gCanvas host test";
  config.window.width = kTestWidth;
  config.window.height = kTestHeight;
  config.window.visible = false;
  config.window.decorated = false;
  config.window.resizeable = false;
  config.window.vsync = false;
  config.window.native_pixel_size = native_pixel_size;
  config.window.backend = backend;
  return config;
}

gUIkits::DesktopApplicationBuilder application_builder() {
  gUIkits::DesktopApplicationBuilder builder;
  builder
      .xml_entry("<ui name=\"HostTest\"><div id=\"surface\"/></ui>")
      .stylesheet("#surface { width: 48px; height: 32px; background: #336699; }");
  return builder;
}

gUIkits::DesktopApplicationBuilder completion_application_builder(
    const std::shared_ptr<CompletionProbe> &probe) {
  auto builder = application_builder();
  auto endpoint = std::make_shared<CompletionEndpoint>(probe);
  gUIkits::ApplicationServiceRegistryBuilder registry_builder;
  check(registry_builder.register_service(
      {"storage/1", {{"write", 1024}}}, endpoint));
  auto registry = registry_builder.build();
  check(registry);
  builder.services(std::move(registry.registry),
                   {{"storage/1"}, {"storage/1"}})
      .script("completion-host-test",
              [probe](std::string_view, std::string_view) {
                return gUIkits::ScriptModuleFactoryResult{
                    std::make_unique<CompletionModule>(probe), {}};
              });
  return builder;
}

gUIkits::ApplicationCompletionPostResult post_completion_from_worker(
    gUIkits::DesktopApplication &application,
    const gUIkits::ApplicationServiceRequest &request, std::string payload) {
  gUIkits::ApplicationCompletion completion;
  completion.token = request.token;
  completion.payload = std::move(payload);
  gUIkits::ApplicationCompletionPostResult posted;
  std::thread worker([&] {
    posted = application.completion_mailbox().try_post(completion);
  });
  worker.join();
  return posted;
}

#ifdef _WIN32
struct ProcessUsage {
  std::int64_t private_kib;
  long handles, threads, user, gdi;
};

ProcessUsage process_usage() {
  PROCESS_MEMORY_COUNTERS_EX memory{};
  HANDLE process = GetCurrentProcess();
  DWORD handles = 0;
  if (!K32GetProcessMemoryInfo(process,
          reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&memory), sizeof(memory)) ||
      !GetProcessHandleCount(process, &handles)) {
    throw std::runtime_error("Cannot sample host memory or handles");
  }
  HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snapshot == INVALID_HANDLE_VALUE) {
    throw std::runtime_error("Cannot enumerate the process list");
  }
  PROCESSENTRY32W entry{};
  entry.dwSize = sizeof(entry);
  long threads = 0;
  for (BOOL ok = Process32FirstW(snapshot, &entry); ok;
       ok = Process32NextW(snapshot, &entry)) {
    if (entry.th32ProcessID == GetCurrentProcessId()) {
      threads = static_cast<long>(entry.cntThreads);
      break;
    }
  }
  CloseHandle(snapshot);
  if (!threads) throw std::runtime_error("Missing thread count");
  return {static_cast<std::int64_t>(memory.PrivateUsage / 1024),
          static_cast<long>(handles), threads,
          static_cast<long>(GetGuiResources(process, GR_USEROBJECTS)),
          static_cast<long>(GetGuiResources(process, GR_GDIOBJECTS))};
}

void exercise_windows_lifecycle(const char *value) {
  int cycles = 0;
  const auto end = value + std::char_traits<char>::length(value);
  const auto parsed = std::from_chars(value, end, cycles);
  if (parsed.ec != std::errc{} || parsed.ptr != end || cycles < 10 || cycles > 1000000)
    throw std::invalid_argument("GUIKITS_SOAK_CYCLES must be 10..1000000");

  // Compare like-for-like idle snapshots after destruction, including the
  // host's renderer, context, window and worker completion mailbox.
  ProcessUsage base{};
  std::shared_ptr<gcanvas::vulkan::DeviceLease> device;
  // Driver allocation pools can grow during the first few dozen swapchains.
  constexpr int warmup = 30;
  for (int cycle = -warmup + 1; cycle <= cycles; ++cycle) {
    {
      auto config = host_config(gcanvas::Backend::Vulkan, cycle % 2 == 0);
      auto built = gUIkits::GCanvasWindowHost::create(config, application_builder());
      if (!built) throw std::runtime_error(built.error.message);
      auto &host = *built.host;
      if (!device) device = host.retain_vulkan_device();
      for (int frame = 0; frame < 3; ++frame) {
        host.application().box().invalidate();
        auto result = host.pump_once(1.0 / 60);
        if (!result) throw std::runtime_error(result.error.message);
      }
      if (host.frame_stats().samples != 3 || !host.request_close() || !host.pump_once(0) ||
          host.application().state() != gUIkits::DesktopApplicationState::Shutdown) {
        throw std::runtime_error("Vulkan present or shutdown failed");
      }
    }
    if (cycle < 0 || (cycle % 10 != 0 && cycle != cycles)) continue;
    auto now = process_usage();
    if (cycle == 0) base = now;
    std::printf("Vulkan cycle=%d privateKiB=%lld handles=%ld threads=%ld user=%ld gdi=%ld\n",
                cycle, static_cast<long long>(now.private_kib), now.handles,
                now.threads, now.user, now.gdi);
    std::fflush(stdout);
    if (now.private_kib > base.private_kib + 64 * 1024 || now.handles > base.handles + 16 ||
        now.threads > base.threads + 4 || now.user > base.user + 4 || now.gdi > base.gdi + 4) {
      throw std::runtime_error("Host resource growth exceeded the lifecycle test budget");
    }
  }
}
#endif

void exercise_backend(gcanvas::Backend backend) {
  auto built = gUIkits::GCanvasWindowHost::create(
      host_config(backend), application_builder());
  check(static_cast<bool>(built));
  check_not_null(built.host.get());
  if (!built) {
    return;
  }

  check(built.host->backend() == backend);
  check_within(built.host->application().box().viewport_width(),
               static_cast<float>(kTestWidth), 0.001F);
  check_within(built.host->application().box().viewport_height(),
               static_cast<float>(kTestHeight), 0.001F);
  check(built.host->pump_once(0.0));

#ifdef _WIN32
  auto *surface = built.host->application().box().get_by_id("surface");
  check_not_null(surface);
  built.host->application().box().set_mouse_capture(surface);
  check(built.host->pump_once(0.0));
  check_true(built.host->has_native_pointer_capture());
  built.host->application().box().release_mouse_capture(surface);
  check(built.host->pump_once(0.0));
  check_false(built.host->has_native_pointer_capture());
#endif

  check(built.host->request_close());
  check(built.host->application().state() ==
        gUIkits::DesktopApplicationState::CloseRequested);
  check(built.host->pump_once(0.0));
  check(built.host->application().state() ==
        gUIkits::DesktopApplicationState::Shutdown);
}

} // namespace

spec("Frame timing") {
  it("waits only the unused budget and respects explicit intervals") {
    using T = gUIkits::FrameTiming;
    for (double hz : {60., 90., 120., 144.}) {
      check(T::interval(hz) == 1. / hz);
      check(T::remaining(T::interval(hz), 0.02) == 0);
    }
    check(T::interval(0) == 1. / 60.);
    check(T::interval(120., .005) == .005);
    check(T::remaining(.016, .008) == .008);
  }
  it("estimates missed callbacks only during continuous work") {
    gUIkits::FrameTiming timing;
    const double period = timing.interval(120);
    timing.record_cadence(0, period);
    timing.record_cadence(1, 0);
    timing.record_cadence(period * 1.05, period);
    timing.record_cadence(period * 3.02, period);
    auto stats = timing.stats();
    check(stats.intervals == 2 && stats.missed_intervals == 2);
    check(stats.over_budget == 0);
    for (std::size_t i = 0; i < timing.capacity; ++i) timing.record_cadence(period, period);
    check(timing.stats().missed_intervals == 0);
  }

  it("keeps rolling percentiles and separates vsync waits from GPU samples") {
    gUIkits::FrameTiming timing;
    for (int i = 1; i <= 100; ++i) timing.record(i, 200, 95);
    timing.record(-1, 2, 8);
    timing.record(1, 1, 0);
    auto stats = timing.stats();
    check(stats.samples == 100 && stats.over_budget == 5);
    check(stats.work_p95_ms == 95 && stats.work_p99_ms == 99);
    check(stats.present_p95_ms == 200 && stats.gpu_samples == 0);
    for (int i = 0; i < 200; ++i) {
      timing.record(1, 0, 8);
      timing.record_gpu(2);
    }
    stats = timing.stats();
    check(stats.samples == timing.capacity && stats.over_budget == 0);
    check(stats.work_p99_ms == 1 && stats.gpu_p95_ms == 2);
    check(stats.gpu_samples == timing.capacity);
  }
}

spec("gUIkits gCanvas window host owns the GPU desktop lifecycle") {
  it("rejects OpenGL before creating a desktop window") {
    auto built = gUIkits::GCanvasWindowHost::create(
        host_config(gcanvas::Backend::OpenGL), application_builder());
    check_false(static_cast<bool>(built));
    check(built.error.code == gUIkits::GCanvasWindowHostErrorCode::InvalidConfiguration);
  }

  it("drives a hidden Vulkan application") {
    exercise_backend(gcanvas::Backend::Vulkan);
#ifdef _WIN32
    if (const char *cycles = std::getenv("GUIKITS_SOAK_CYCLES")) {
      exercise_windows_lifecycle(cycles);
    }
#endif
  }

  it("keeps a DPI-scaled Vulkan viewport in logical coordinates") {
    auto built = gUIkits::GCanvasWindowHost::create(
        host_config(gcanvas::Backend::Vulkan, false), application_builder());
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }

    check_within(built.host->application().box().viewport_width(),
                 static_cast<float>(kTestWidth), 0.001F);
    check_within(built.host->application().box().viewport_height(),
                 static_cast<float>(kTestHeight), 0.001F);
    check(built.host->pump_once(0.0));
    check(built.host->request_close());
    check(built.host->pump_once(0.0));
  }

  it("dispatches a worker completion before the next frame") {
    auto probe = std::make_shared<CompletionProbe>();
    auto built = gUIkits::GCanvasWindowHost::create(
        host_config(gcanvas::Backend::Vulkan),
        completion_application_builder(probe));
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }

    check(built.host->pump_once(0.0));
    auto request = built.host->application().try_receive_service_request();
    check(request);
    check(post_completion_from_worker(
        built.host->application(), *request.request, "completion-one"));
    check(built.host->pump_once(0.0));

    check_equal(probe->completion_ids.size(), std::size_t{1});
    check_equal(probe->completion_ids.front(), std::uint64_t{101});
    check_equal(built.host->application().box().get_by_id("surface")->text(),
                std::string("completion-one"));
    check_equal(
        built.host->application().completion_mailbox().statistics().consumed,
        std::uint64_t{1});
    check(built.host->request_close());
    check(built.host->pump_once(0.0));
  }

  it("automatically routes script service requests through the registry") {
    auto probe = std::make_shared<CompletionProbe>();
    auto built = gUIkits::GCanvasWindowHost::create(
        host_config(gcanvas::Backend::Vulkan),
        completion_application_builder(probe));
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }

    check(built.host->pump_once(0.0));
    check_equal(probe->submitted_ids.size(), std::size_t{0});
    check(built.host->pump_once(0.0));
    check_equal(probe->submitted_ids.size(), std::size_t{1});
    check_equal(probe->completion_ids.size(), std::size_t{0});
    check(built.host->pump_once(0.0));
    check_equal(probe->completion_ids.size(), std::size_t{1});
    check_equal(probe->completion_ids.front(), std::uint64_t{101});
    check_equal(built.host->application().box().get_by_id("surface")->text(),
                std::string("automatic-101"));
    check(built.host->request_close());
    check(built.host->pump_once(0.0));
  }

  it("bounds automatic request dispatch per pump") {
    auto probe = std::make_shared<CompletionProbe>();
    probe->command_count = 2;
    auto config = host_config(gcanvas::Backend::Vulkan);
    config.max_service_requests_per_pump = 1;
    auto built = gUIkits::GCanvasWindowHost::create(
        config, completion_application_builder(probe));
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }

    check(built.host->pump_once(0.0));
    check(built.host->pump_once(0.0));
    check_equal(probe->submitted_ids.size(), std::size_t{1});
    check(built.host->pump_once(0.0));
    check_equal(probe->submitted_ids.size(), std::size_t{2});
    check_equal(probe->completion_ids.size(), std::size_t{1});
    check(built.host->pump_once(0.0));
    check_equal(probe->completion_ids.size(), std::size_t{2});
    check(built.host->request_close());
    check(built.host->pump_once(0.0));
  }

  it("bounds scripted completion dispatch per pump") {
    auto probe = std::make_shared<CompletionProbe>();
    probe->command_count = 2;
    auto config = host_config(gcanvas::Backend::Vulkan);
    config.max_service_completions_per_pump = 1;
    auto built = gUIkits::GCanvasWindowHost::create(
        config, completion_application_builder(probe));
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }

    check(built.host->pump_once(0.0));
    auto first = built.host->application().try_receive_service_request();
    auto second = built.host->application().try_receive_service_request();
    check(first);
    check(second);
    check(post_completion_from_worker(
        built.host->application(), *first.request, "completion-one"));
    check(post_completion_from_worker(
        built.host->application(), *second.request, "completion-two"));

    check(built.host->pump_once(0.0));
    check_equal(probe->completion_ids.size(), std::size_t{1});
    check_equal(
        built.host->application().completion_mailbox().statistics().consumed,
        std::uint64_t{1});
    check(built.host->pump_once(0.0));
    check_equal(probe->completion_ids.size(), std::size_t{2});
    check_equal(built.host->application().box().get_by_id("surface")->text(),
                std::string("completion-two"));
    check_equal(
        built.host->application().completion_mailbox().statistics().consumed,
        std::uint64_t{2});
    check(built.host->request_close());
    check(built.host->pump_once(0.0));
  }

  it("leaves completions for raw polling when no script handler exists") {
    auto probe = std::make_shared<CompletionProbe>();
    probe->enable_completion_handler = false;
    auto built = gUIkits::GCanvasWindowHost::create(
        host_config(gcanvas::Backend::Vulkan),
        completion_application_builder(probe));
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }

    check(built.host->pump_once(0.0));
    auto request = built.host->application().try_receive_service_request();
    check(request);
    check(post_completion_from_worker(
        built.host->application(), *request.request, "raw-completion"));
    check(built.host->pump_once(0.0));
    check_equal(
        built.host->application().completion_mailbox().statistics().consumed,
        std::uint64_t{0});

    auto completion =
        built.host->application().try_receive_service_completion();
    check(completion);
    check_equal(completion.completion->payload, std::string("raw-completion"));
    check(built.host->request_close());
    check(built.host->pump_once(0.0));
  }

  it("maps script completion failure and shuts down") {
    auto probe = std::make_shared<CompletionProbe>();
    probe->fail_completion = true;
    auto built = gUIkits::GCanvasWindowHost::create(
        host_config(gcanvas::Backend::Vulkan),
        completion_application_builder(probe));
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }

    check(built.host->pump_once(0.0));
    auto request = built.host->application().try_receive_service_request();
    check(request);
    check(post_completion_from_worker(
        built.host->application(), *request.request, "completion-failure"));
    const auto pumped = built.host->pump_once(0.0);

    check_false(static_cast<bool>(pumped));
    check(pumped.error.code ==
          gUIkits::GCanvasWindowHostErrorCode::ServiceCompletionFailed);
    check(pumped.error.stage ==
          gUIkits::GCanvasWindowHostStage::ServiceCompletion);
    check(pumped.error.application_error.code ==
          gUIkits::DesktopApplicationErrorCode::ControllerServiceCompletionFailed);
    check(built.host->application().state() ==
          gUIkits::DesktopApplicationState::Shutdown);
  }

  it("rejects invalid configuration before native window creation") {
    auto config = host_config(gcanvas::Backend::Vulkan);
    config.window.width = 0;
    auto built = gUIkits::GCanvasWindowHost::create(
        config, application_builder());

    check_false(static_cast<bool>(built));
    check_null(built.host.get());
    check(built.error.code ==
          gUIkits::GCanvasWindowHostErrorCode::InvalidConfiguration);
    check(built.error.stage ==
          gUIkits::GCanvasWindowHostStage::Configuration);

    config = host_config(gcanvas::Backend::Vulkan);
    config.max_service_completions_per_pump = 0;
    built = gUIkits::GCanvasWindowHost::create(config, application_builder());
    check_false(static_cast<bool>(built));
    check(built.error.code ==
          gUIkits::GCanvasWindowHostErrorCode::InvalidConfiguration);

    config.max_service_completions_per_pump =
        gUIkits::GCanvasWindowHostConfig::kMaximumServiceCompletionsPerPump + 1;
    built = gUIkits::GCanvasWindowHost::create(config, application_builder());
    check_false(static_cast<bool>(built));
    check(built.error.code ==
          gUIkits::GCanvasWindowHostErrorCode::InvalidConfiguration);

    config = host_config(gcanvas::Backend::Vulkan);
    config.max_service_requests_per_pump = 0;
    built = gUIkits::GCanvasWindowHost::create(config, application_builder());
    check_false(static_cast<bool>(built));
    check(built.error.code ==
          gUIkits::GCanvasWindowHostErrorCode::InvalidConfiguration);

    config.max_service_requests_per_pump =
        gUIkits::GCanvasWindowHostConfig::kMaximumServiceRequestsPerPump + 1;
    built = gUIkits::GCanvasWindowHost::create(config, application_builder());
    check_false(static_cast<bool>(built));
    check(built.error.code ==
          gUIkits::GCanvasWindowHostErrorCode::InvalidConfiguration);
  }

  it("finalizes a close requested from on_frame before run returns") {
    auto probe = std::make_shared<RunProbe>();
    auto builder = application_builder();
    builder.script(
        "close-on-frame",
        [probe](std::string_view, std::string_view) {
          return gUIkits::ScriptModuleFactoryResult{
              std::make_unique<CloseOnFrameModule>(probe), {}};
        });
    auto built = gUIkits::GCanvasWindowHost::create(
        host_config(gcanvas::Backend::Vulkan), std::move(builder));
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }
    probe->host = built.host.get();

    const auto run = built.host->run();
    check(static_cast<bool>(run));
    check(static_cast<bool>(probe->close_result));
    check_equal(probe->frame_calls, std::size_t{1});
    check(built.host->application().state() ==
          gUIkits::DesktopApplicationState::Shutdown);
  }

  it("rejects pump and close calls from a non-owner thread") {
    auto built = gUIkits::GCanvasWindowHost::create(
        host_config(gcanvas::Backend::Vulkan), application_builder());
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }

    gUIkits::GCanvasWindowHostResult pump_result;
    gUIkits::GCanvasWindowHostResult close_result;
    std::thread worker([&] {
      pump_result = built.host->pump_once(0.0);
      close_result = built.host->request_close();
    });
    worker.join();

    check_false(static_cast<bool>(pump_result));
    check(pump_result.error.code ==
          gUIkits::GCanvasWindowHostErrorCode::WrongThread);
    check_false(static_cast<bool>(close_result));
    check(close_result.error.code ==
          gUIkits::GCanvasWindowHostErrorCode::WrongThread);
    check(built.host->application().state() ==
          gUIkits::DesktopApplicationState::Ready);

    check(built.host->request_close());
    check(built.host->pump_once(0.0));
  }

  it("rejects non-finite and oversized explicit frame deltas") {
    auto built = gUIkits::GCanvasWindowHost::create(
        host_config(gcanvas::Backend::Vulkan), application_builder());
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }

    auto invalid = built.host->pump_once(
        std::numeric_limits<double>::infinity());
    auto oversized = built.host->pump_once(1.0);
    check_false(static_cast<bool>(invalid));
    check(invalid.error.code ==
          gUIkits::GCanvasWindowHostErrorCode::InvalidConfiguration);
    check_false(static_cast<bool>(oversized));
    check(oversized.error.code ==
          gUIkits::GCanvasWindowHostErrorCode::InvalidConfiguration);
    check(built.host->application().state() ==
          gUIkits::DesktopApplicationState::Ready);

    check(built.host->request_close());
    check(built.host->pump_once(0.0));
  }

  it("executes run frame hooks with bounded deltas and shuts down cleanly") {
    auto config = host_config(gcanvas::Backend::Vulkan);
    config.frame_mode = gUIkits::GCanvasWindowHostFrameMode::Continuous;
    config.continuous_interval_seconds = 0.005;
    auto built = gUIkits::GCanvasWindowHost::create(config, application_builder());
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }

    int before_calls = 0;
    int after_calls = 0;
    bool all_deltas_valid = true;
    gUIkits::GCanvasWindowHostFrameHooks hooks;
    hooks.before_frame = [&](std::chrono::steady_clock::time_point, double dt) {
      ++before_calls;
      if (!std::isfinite(dt) || dt < 0.0 || dt > config.max_frame_delta_seconds) {
        all_deltas_valid = false;
      }
    };
    hooks.after_frame = [&] {
      ++after_calls;
      if (after_calls >= 2) {
        check(built.host->request_close());
      }
    };

    const auto ran = built.host->run(std::move(hooks));
    check(static_cast<bool>(ran));
    const auto frames = built.host->frame_stats();
    check(frames.samples >= 2);
    check(frames.intervals >= 1);
    check(frames.work_p95_ms <= frames.work_p99_ms);
    check(all_deltas_valid);
    check(before_calls >= 2);
    check(after_calls == 2);
    check(built.host->application().state() ==
          gUIkits::DesktopApplicationState::Shutdown);
  }

  it("reports exceptions thrown from run frame hooks as FrameFailed") {
    auto config = host_config(gcanvas::Backend::Vulkan);
    config.frame_mode = gUIkits::GCanvasWindowHostFrameMode::Continuous;
    auto built = gUIkits::GCanvasWindowHost::create(config, application_builder());
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }

    gUIkits::GCanvasWindowHostFrameHooks hooks;
    hooks.before_frame = [](std::chrono::steady_clock::time_point, double) {
      throw std::runtime_error("simulated frame hook failure");
    };
    const auto ran = built.host->run(std::move(hooks));
    check_false(static_cast<bool>(ran));
    check(ran.error.code == gUIkits::GCanvasWindowHostErrorCode::FrameFailed);
    check(ran.error.message.find("simulated frame hook failure") !=
          std::string::npos);

    check(built.host->request_close());
    check(built.host->pump_once(0.0));
  }

  it("forwards window lifecycle and geometry controls and enforces owner-thread checks") {
    auto config = host_config(gcanvas::Backend::Vulkan);
    auto built = gUIkits::GCanvasWindowHost::create(config, application_builder());
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }

    check(static_cast<bool>(built.host->set_title("Updated Host Title")));
    check(static_cast<bool>(built.host->set_position(40, 40)));
    check(static_cast<bool>(built.host->set_size(128, 96)));
    const auto bad_size = built.host->set_size(0, 64);
    check_false(static_cast<bool>(bad_size));
    check(bad_size.error.code ==
          gUIkits::GCanvasWindowHostErrorCode::InvalidConfiguration);

    check(static_cast<bool>(built.host->minimize()));
    check(static_cast<bool>(built.host->restore()));
    check(static_cast<bool>(built.host->maximize()));
    check(static_cast<bool>(built.host->restore()));
    // Safe no-crash query on owner thread.
    static_cast<void>(built.host->is_minimized());

    gUIkits::GCanvasWindowHostResult wrong_thread_result;
    std::thread([&] {
      wrong_thread_result = built.host->set_title("Wrong Thread");
    }).join();
    check_false(static_cast<bool>(wrong_thread_result));
    check(wrong_thread_result.error.code ==
          gUIkits::GCanvasWindowHostErrorCode::WrongThread);

    // EventDriven run() can be woken from a background thread via static wake().
    std::atomic<bool> wake_requested{false};
    gUIkits::GCanvasWindowHostFrameHooks hooks;
    hooks.before_frame = [&](std::chrono::steady_clock::time_point, double) {
      if (wake_requested.load()) {
        check(built.host->request_close());
      }
    };
    std::thread waker([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(30));
      wake_requested.store(true);
      gUIkits::GCanvasWindowHost::wake();
    });
    const auto ran = built.host->run(std::move(hooks));
    waker.join();
    check(static_cast<bool>(ran));
    check(built.host->application().state() ==
          gUIkits::DesktopApplicationState::Shutdown);

    // Lifecycle calls after shutdown are cleanly rejected as InvalidState.
    const auto after_close = built.host->minimize();
    check_false(static_cast<bool>(after_close));
    check(after_close.error.code ==
          gUIkits::GCanvasWindowHostErrorCode::InvalidState);
  }
}
