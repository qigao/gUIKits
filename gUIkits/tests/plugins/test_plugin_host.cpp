#include <gUIkits/components/registry.h>
#include <tinytest.hpp>

#include <gUIkits/plugin_host.h>
#include <gUIkits/application_service_dispatcher.h>
#include <gUIkits/controller.h>
#include <gUIkits/ui_xml.h>
#include "../../modules/controller/application_service_requests.hpp"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <memory>
#include <stdexcept>
#include <thread>
#include <string>
#include <vector>

#ifndef GUIKITS_TEST_ECHO_PLUGIN
#error GUIKITS_TEST_ECHO_PLUGIN must name the test plugin library
#endif
#ifndef GUIKITS_TEST_BAD_ABI_PLUGIN
#error GUIKITS_TEST_BAD_ABI_PLUGIN must name the bad ABI test library
#endif
#ifndef GUIKITS_TEST_MISSING_ENTRY_PLUGIN
#error GUIKITS_TEST_MISSING_ENTRY_PLUGIN must name the missing-entry test library
#endif
#ifndef GUIKITS_TEST_FAIL_START_PLUGIN
#error GUIKITS_TEST_FAIL_START_PLUGIN must name the start-failure test library
#endif
#ifndef GUIKITS_TEST_FAIL_CREATE_PLUGIN
#error GUIKITS_TEST_FAIL_CREATE_PLUGIN must name the create-failure test library
#endif
#ifndef GUIKITS_TEST_FAIL_STOP_PLUGIN
#error GUIKITS_TEST_FAIL_STOP_PLUGIN must name the stop-failure test library
#endif
#ifndef GUIKITS_TEST_STATIC_CRT_PLUGIN
#error GUIKITS_TEST_STATIC_CRT_PLUGIN must name the static-CRT test library
#endif

namespace {

class RecordingSink final : public gUIkits::IApplicationServiceCompletionSink {
public:
  explicit RecordingSink(bool reject_first = false)
      : reject_first_(reject_first) {}

  gUIkits::ApplicationCompletionPostResult
  try_post(const gUIkits::ApplicationCompletion &completion) override {
    std::lock_guard<std::mutex> lock(mutex_);
    ++attempts_;
    if (reject_first_) {
      reject_first_ = false;
      return {{gUIkits::ApplicationCompletionErrorCode::QueueFull,
               "test sink is full"}};
    }
    completions_.push_back(completion);
    ready_.notify_all();
    return {};
  }

  bool wait_for_count(std::size_t count, std::chrono::milliseconds timeout) {
    std::unique_lock<std::mutex> lock(mutex_);
    return ready_.wait_for(lock, timeout,
                           [this, count] { return completions_.size() >= count; });
  }

  std::size_t attempts() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return attempts_;
  }

  gUIkits::ApplicationCompletion first() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return completions_.front();
  }

private:
  mutable std::mutex mutex_;
  std::condition_variable ready_;
  bool reject_first_ = false;
  std::size_t attempts_ = 0;
  std::vector<gUIkits::ApplicationCompletion> completions_;
};

class ScopedPluginScript final : public gUIkits::IScriptModule {
public:
  explicit ScopedPluginScript(
      std::shared_ptr<std::vector<gUIkits::ApplicationServiceCompletion>> completions)
      : completions_(std::move(completions)) {}

  gUIkits::ScriptResolveResult resolve_export(
      std::string_view name, gUIkits::ScriptCallbackKind kind) override {
    if (name == "start_plugin_request" && kind == gUIkits::ScriptCallbackKind::Event)
      return {gUIkits::ScriptExportHandle{1}, {}};
    if (name == "on_service_completion" &&
        kind == gUIkits::ScriptCallbackKind::ServiceCompletion)
      return {gUIkits::ScriptExportHandle{2}, {}};
    return {};
  }

  gUIkits::ScriptCallResult call(gUIkits::ScriptExportHandle handle,
                                const gUIkits::ScriptCallContext &context) override {
    gUIkits::ScriptCallResult output;
    if (handle.value == 1 && context.callback == gUIkits::ScriptCallbackKind::Event &&
        context.event != nullptr) {
      const auto &id = context.event->current_target.id;
      const bool retiring = id == "sale::action";
      if (!retiring && id != "sales::action")
        return {{gUIkits::ScriptModuleErrorCode::RuntimeFailure,
                 "unexpected scoped plugin event target"}};
      // Both scopes publish their own terminal records concurrently. Use the
      // existing asynchronous operation for the sibling: a nonblocking
      // mailbox claim can reject on producer contention even with free slots.
      // A synchronous echo is allowed to reject that submit instead of
      // guaranteeing completion; its single-publisher path is tested above.
      auto appended = output.commands.append(
          {retiring ? 501u : 502u, "test.echo/1",
           retiring ? "cancel-watch" : "retry", "native-payload"});
      if (!appended)
        return {{gUIkits::ScriptModuleErrorCode::ResourceLimitExceeded,
                 appended.error.message}};
      return output;
    }
    if (handle.value == 2 &&
        context.callback == gUIkits::ScriptCallbackKind::ServiceCompletion &&
        context.service_completion != nullptr) {
      completions_->push_back(*context.service_completion);
      return output;
    }
    return {{gUIkits::ScriptModuleErrorCode::RuntimeFailure,
             "unexpected scoped plugin callback"}};
  }

private:
  std::shared_ptr<std::vector<gUIkits::ApplicationServiceCompletion>> completions_;
};

class BuiltinEndpoint final : public gUIkits::IApplicationServiceEndpoint {
public:
  gUIkits::ApplicationServiceSubmitResult try_submit(
      const gUIkits::ApplicationServiceRequest &,
      gUIkits::IApplicationServiceCompletionSink &) override {
    return {{gUIkits::ApplicationServiceSubmitErrorCode::Rejected,
             "test endpoint does not execute requests"}};
  }
};

class ThrowingSink final : public gUIkits::IApplicationServiceCompletionSink {
public:
  gUIkits::ApplicationCompletionPostResult
  try_post(const gUIkits::ApplicationCompletion &) override {
    throw std::runtime_error("test sink exception");
  }
};

gUIkits::ApplicationServiceRequest request(std::uint64_t id,
                                          std::string operation,
                                          std::string payload = "payload") {
  return {{id, 1}, id, "test.echo/1", std::move(operation),
          std::move(payload)};
}

gUIkits::ApplicationServiceRequest request_for(std::uint64_t id,
                                              std::string capability,
                                              std::string operation,
                                              std::string payload) {
  return {{id, 1}, id, std::move(capability), std::move(operation),
          std::move(payload)};
}

gUIkits::ApplicationServiceResolveResult
resolve(const gUIkits::PluginHostBuildResult &built,
        const gUIkits::ApplicationServiceRequest &value) {
  gUIkits::ApplicationCapabilityManifest manifest;
  manifest.allowed = {value.capability};
  manifest.required = {value.capability};
  return built.registry->resolve(value, manifest);
}

gUIkits::PluginHostBuildResult build_echo_host(
    gUIkits::PluginHostLimits limits = {}) {
  gUIkits::PluginHostBuilder builder(limits);
  auto loaded = builder.load_plugin(std::filesystem::path(GUIKITS_TEST_ECHO_PLUGIN));
  if (!loaded) {
    gUIkits::PluginHostBuildResult failed;
    failed.error = std::move(loaded.error);
    return failed;
  }
  return builder.build();
}

gUIkits::PluginHostBuildResult
build_host(const std::filesystem::path &plugin_path) {
  gUIkits::PluginHostBuilder builder;
  auto loaded = builder.load_plugin(plugin_path);
  if (!loaded) {
    gUIkits::PluginHostBuildResult failed;
    failed.error = std::move(loaded.error);
    return failed;
  }
  return builder.build();
}

} // namespace

suite("gUIkits PluginHost") {
  group("loader validation") {
    it("rejects relative paths before loading") {
      gUIkits::PluginHostBuilder builder;
      const auto result = builder.load_plugin("relative-plugin.dll");
      check_false(static_cast<bool>(result));
      check_equal(static_cast<int>(result.error.code),
                  static_cast<int>(gUIkits::PluginHostErrorCode::InvalidPath));
    }

    it("rejects a library without the fixed entry symbol") {
      gUIkits::PluginHostBuilder builder;
      const auto result = builder.load_plugin(
          std::filesystem::path(GUIKITS_TEST_MISSING_ENTRY_PLUGIN));
      check_false(static_cast<bool>(result));
      check_equal(
          static_cast<int>(result.error.code),
          static_cast<int>(gUIkits::PluginHostErrorCode::EntryPointMissing));
    }

    it("rejects an incompatible ABI major") {
      gUIkits::PluginHostBuilder builder;
      const auto result = builder.load_plugin(
          std::filesystem::path(GUIKITS_TEST_BAD_ABI_PLUGIN));
      check_false(static_cast<bool>(result));
      check_equal(static_cast<int>(result.error.code),
                  static_cast<int>(gUIkits::PluginHostErrorCode::UnsupportedAbi));
    }

    it("reports create failure without publishing a partial plugin") {
      gUIkits::PluginHostBuilder builder;
      const auto result = builder.load_plugin(
          std::filesystem::path(GUIKITS_TEST_FAIL_CREATE_PLUGIN));
      check_false(static_cast<bool>(result));
      check_equal(static_cast<int>(result.error.code),
                  static_cast<int>(gUIkits::PluginHostErrorCode::CreateFailed));
      check_equal(result.error.message,
                  std::string("create rejected by test plugin"));
    }
  }

  group("service bridge") {
    it("publishes built-in and plugin services in one immutable registry") {
      gUIkits::PluginHostBuilder builder;
      check_true(static_cast<bool>(builder.load_plugin(
          std::filesystem::path(GUIKITS_TEST_ECHO_PLUGIN))));
      gUIkits::ApplicationServiceDescriptor descriptor;
      descriptor.capability = "test.builtin/1";
      descriptor.operations.push_back({"read", 16});
      check_true(static_cast<bool>(builder.register_builtin(
          std::move(descriptor), std::make_shared<BuiltinEndpoint>())));
      auto built = builder.build();
      check_true(static_cast<bool>(built));
      check_equal(built.registry->size(), std::size_t{2});
      check_true(built.registry->contains("test.echo/1"));
      check_true(built.registry->contains("test.builtin/1"));
      check_true(static_cast<bool>(built.host->stop(std::chrono::seconds(1))));
    }

    it("routes a synchronous plugin completion through the registry") {
      auto built = build_echo_host();
      check_true(static_cast<bool>(built));
      auto value = request(1, "echo", "hello");
      auto resolved = resolve(built, value);
      check_true(static_cast<bool>(resolved));
      RecordingSink sink;
      auto submitted = resolved.endpoint->try_submit(value, sink);
      check_true(static_cast<bool>(submitted));
      check_true(sink.wait_for_count(1, std::chrono::milliseconds(50)));
      check_equal(sink.first().payload, std::string("hello"));
      check_true(static_cast<bool>(built.host->stop(std::chrono::seconds(1))));
    }

    it("keeps a completion active while the sink requests retry") {
      auto built = build_echo_host();
      check_true(static_cast<bool>(built));
      auto value = request(2, "retry", "again");
      auto resolved = resolve(built, value);
      check_true(static_cast<bool>(resolved));
      RecordingSink sink(true);
      check_true(static_cast<bool>(resolved.endpoint->try_submit(value, sink)));
      check_true(sink.wait_for_count(1, std::chrono::seconds(1)));
      check_greater(sink.attempts(), static_cast<std::size_t>(1));
      check_equal(sink.first().payload, std::string("again"));
      const auto statistics = built.host->statistics();
      check_equal(statistics.completion_retries, std::uint64_t{1});
      check_true(static_cast<bool>(built.host->stop(std::chrono::seconds(1))));
    }

    it("rejects capacity plus one without growing the slot table") {
      gUIkits::PluginHostLimits limits;
      limits.max_in_flight_per_plugin = 2;
      auto built = build_echo_host(limits);
      check_true(static_cast<bool>(built));
      RecordingSink sink;
      auto first = request(3, "hold");
      auto second = request(4, "hold");
      auto third = request(5, "hold");
      auto endpoint = resolve(built, first).endpoint;
      check_not_null(endpoint.get());
      check_true(static_cast<bool>(endpoint->try_submit(first, sink)));
      check_true(static_cast<bool>(endpoint->try_submit(second, sink)));
      const auto rejected = endpoint->try_submit(third, sink);
      check_false(static_cast<bool>(rejected));
      check_equal(static_cast<int>(rejected.error.code),
                  static_cast<int>(
                      gUIkits::ApplicationServiceSubmitErrorCode::Busy));
      check_true(static_cast<bool>(built.host->stop(std::chrono::seconds(1))));
      const auto statistics = built.host->statistics();
      check_equal(statistics.abandoned, std::uint64_t{2});
    }

    it("defensively rejects undeclared operations on a cached endpoint") {
      auto built = build_echo_host();
      check_true(static_cast<bool>(built));
      auto value = request(10, "echo");
      auto endpoint = resolve(built, value).endpoint;
      check_not_null(endpoint.get());
      value.operation = "undeclared";
      RecordingSink sink;
      const auto rejected = endpoint->try_submit(value, sink);
      check_false(static_cast<bool>(rejected));
      check_equal(static_cast<int>(rejected.error.code),
                  static_cast<int>(
                      gUIkits::ApplicationServiceSubmitErrorCode::InvalidRequest));
      value.operation = "echo";
      value.payload.assign(4097, 'x');
      const auto oversized = endpoint->try_submit(value, sink);
      check_false(static_cast<bool>(oversized));
      check_equal(static_cast<int>(oversized.error.code),
                  static_cast<int>(
                      gUIkits::ApplicationServiceSubmitErrorCode::InvalidRequest));
      check_true(static_cast<bool>(built.host->stop(std::chrono::seconds(1))));
    }

    it("restores slot invariants when a plugin throws across the C ABI") {
      auto built = build_echo_host();
      check_true(static_cast<bool>(built));
      auto value = request(8, "throw");
      auto endpoint = resolve(built, value).endpoint;
      check_not_null(endpoint.get());
      RecordingSink sink;
      const auto failed = endpoint->try_submit(value, sink);
      check_false(static_cast<bool>(failed));
      check_equal(static_cast<int>(failed.error.code),
                  static_cast<int>(
                      gUIkits::ApplicationServiceSubmitErrorCode::InternalFailure));
      value.operation = "echo";
      check_true(static_cast<bool>(endpoint->try_submit(value, sink)));
      check_true(sink.wait_for_count(1, std::chrono::milliseconds(50)));
      check_true(static_cast<bool>(built.host->stop(std::chrono::seconds(1))));
    }

    it("consumes a slot when the completion sink throws") {
      auto built = build_echo_host();
      check_true(static_cast<bool>(built));
      auto value = request(9, "echo");
      auto endpoint = resolve(built, value).endpoint;
      check_not_null(endpoint.get());
      ThrowingSink throwing_sink;
      const auto failed = endpoint->try_submit(value, throwing_sink);
      check_false(static_cast<bool>(failed));
      RecordingSink sink;
      check_true(static_cast<bool>(endpoint->try_submit(value, sink)));
      check_true(sink.wait_for_count(1, std::chrono::milliseconds(50)));
      check_true(static_cast<bool>(built.host->stop(std::chrono::seconds(1))));
    }

    it("copies request completion and error bytes across a static CRT DLL") {
      auto built = build_host(
          std::filesystem::path(GUIKITS_TEST_STATIC_CRT_PLUGIN));
      check_true(static_cast<bool>(built));

      auto value = request_for(11, "test.static-crt/1", "deferred-copy",
                               "cross-crt-payload");
      auto resolved = resolve(built, value);
      check_true(static_cast<bool>(resolved));
      RecordingSink sink;
      check_true(static_cast<bool>(resolved.endpoint->try_submit(value, sink)));
      value.payload.assign("caller-storage-was-mutated");
      check_true(sink.wait_for_count(1, std::chrono::seconds(1)));
      check_equal(sink.first().payload, std::string("cross-crt-payload"));

      auto rejected = request_for(12, "test.static-crt/1", "reject", "x");
      const auto rejection = resolved.endpoint->try_submit(rejected, sink);
      check_false(static_cast<bool>(rejection));
      check_equal(rejection.error.message,
                  std::string("request rejected by test plugin"));
      check_true(static_cast<bool>(built.host->stop(std::chrono::seconds(1))));
    }
  }

  group("ABI v2 cooperative cancellation") {
    it("rejects a retained request after the owner queue consumes its completion") {
      RecordingSink sink;
      auto built = build_echo_host();
      check_true(static_cast<bool>(built));
      auto created = gUIkits::ApplicationServiceRequestQueue::create(
          1, {}, built.registry, {{"test.echo/1"}, {"test.echo/1"}});
      check_true(static_cast<bool>(created));
      gUIkits::ApplicationCommandBatch batch;
      check_true(static_cast<bool>(batch.append(
          {700u, "test.echo/1", "echo", "retained request"})));
      gUIkits::ApplicationCommandEngine engine(*created.queue);
      auto reserved = engine.reserve(batch);
      check_true(static_cast<bool>(reserved));
      reserved.prepared->publish();
      auto received = created.queue->try_receive_request();
      check_true(static_cast<bool>(received));
      const auto& value = *received.request;
      auto resolved = resolve(built, value);
      check_true(static_cast<bool>(resolved));
      auto mismatched = value;
      ++mismatched.token.id;
      const auto denied = resolved.endpoint->try_submit(mismatched, sink);
      check(denied.error.code == gUIkits::ApplicationServiceSubmitErrorCode::InvalidRequest);

      check_true(static_cast<bool>(resolved.endpoint->try_submit(value, sink)));
      check_true(sink.wait_for_count(1, std::chrono::seconds(1)));
      auto completed = created.queue->resolve_completion(sink.first());
      check(completed.status == gUIkits::ApplicationServicePollStatus::Ready);
      check_false(value.cancellation->requested());
      check_true(value.cancellation->retired());
      const auto reused = resolved.endpoint->try_submit(value, sink);
      check(reused.error.code == gUIkits::ApplicationServiceSubmitErrorCode::InvalidRequest);
      check_equal(built.host->statistics().submitted, std::uint64_t{1});
    }
    it("keeps the cancelled terminal record when the sink is temporarily full") {
      // A real owner queue creates/signals the exact lease; the existing
      // sink rejects its first publication deterministically. No extra
      // timing assumption or synthetic cancellation record.
      RecordingSink sink(true);
      auto built = build_echo_host();
      check_true(static_cast<bool>(built));
      auto created = gUIkits::ApplicationServiceRequestQueue::create(
          1, {}, built.registry, {{"test.echo/1"}, {"test.echo/1"}});
      check_true(static_cast<bool>(created));
      gUIkits::ApplicationCommandBatch batch;
      check_true(static_cast<bool>(batch.append(
          {501u, "test.echo/1", "cancel-watch", "native-payload"})));
      gUIkits::ApplicationCommandEngine engine(*created.queue);
      auto reserved = engine.reserve(batch);
      check_true(static_cast<bool>(reserved));
      reserved.prepared->publish();
      auto received = created.queue->try_receive_request();
      check_true(static_cast<bool>(received));
      const auto &value = *received.request;
      auto endpoint = resolve(built, value);
      check_true(static_cast<bool>(endpoint));
      check_true(static_cast<bool>(endpoint.endpoint->try_submit(value, sink)));
      check_true(static_cast<bool>(created.queue->close()));
      const bool terminal = sink.wait_for_count(1, std::chrono::seconds(1));
      // Join before asserting failure so the sink outlives all DSO callbacks.
      const auto stopped = built.host->stop(std::chrono::seconds(2));
      check_true(static_cast<bool>(stopped));
      check_true(terminal);
      check_equal(sink.attempts(), std::size_t{2});
      const auto completion = sink.first();
      check_equal(completion.token.id, value.token.id);
      check_equal(completion.token.generation, value.token.generation);
      check_true(completion.status == gUIkits::ApplicationCompletionStatus::Cancelled);
      check_equal(built.host->statistics().completion_retries, std::uint64_t{1});
    }

    it("real DSO worker observes exact scoped token then publishes terminal") {
      auto host = build_echo_host();
      check_true(static_cast<bool>(host));
      if (!host) return;

      auto completions =
          std::make_shared<std::vector<gUIkits::ApplicationServiceCompletion>>();
      const std::string root =
          "<ui name=\"PluginScope\"><main id=\"root\">"
          "<section id=\"left\"/><section id=\"right\"/></main></ui>";
      const std::string panel =
          "<ui name=\"Panel\" xmlns:on=\"urn:guikits:event\">"
          "<button id=\"action\" on:key_down=\"start_plugin_request\">Run</button></ui>";
      gUIkits::DesktopApplicationBuilder builder(nullptr);
      builder.widget_registry(gUIkits::components::standard_registry());
      builder.xml_entry(root)
          .scoped_xml_component("sale", "left", panel)
          .scoped_xml_component("sales", "right", panel)
          .services(host.registry, {{"test.echo/1"}, {"test.echo/1"}})
          .script("real-plugin-v2", [completions](std::string_view,
                                                  std::string_view) {
            return gUIkits::ScriptModuleFactoryResult{
                std::make_unique<ScopedPluginScript>(completions), {}};
          });
      auto app_built = builder.build();
      check_true(static_cast<bool>(app_built));
      if (!app_built) {
        check_true(static_cast<bool>(host.host->stop(std::chrono::seconds(2))));
        return;
      }
      auto &app = *app_built.application;
      auto *sale = app.box().get_by_id("sale::action");
      auto *sales = app.box().get_by_id("sales::action");
      check_not_null(sale);
      check_not_null(sales);
      if (!sale || !sales) {
        check_true(static_cast<bool>(host.host->stop(std::chrono::seconds(2))));
        return;
      }
      app.box().set_focus(sale);
      auto event = gUIkits::Event::key_down(gUIkits::KeyCode::A);
      check_true(static_cast<bool>(app.dispatch_event(event)));
      app.box().set_focus(sales);
      event = gUIkits::Event::key_down(gUIkits::KeyCode::A);
      check_true(static_cast<bool>(app.dispatch_event(event)));
      check_equal(app.service_statistics().current_pending, std::size_t{2});

      gUIkits::ApplicationServiceDispatcherLimits limits;
      limits.max_requests_per_pump = 1;
      auto dispatcher = gUIkits::ApplicationServiceDispatcher::create(app, limits);
      check_true(static_cast<bool>(dispatcher));
      if (!dispatcher) {
        check_true(static_cast<bool>(host.host->stop(std::chrono::seconds(2))));
        return;
      }
      auto first = dispatcher.dispatcher->pump();
      check_true(static_cast<bool>(first));
      check_equal(first.submitted, std::size_t{1});
      const auto outstanding = app.inspect_scoped_service_drain("sale");
      check_true(static_cast<bool>(outstanding));
      check_true(outstanding.in_flight == std::size_t{1});
      check_false(outstanding.event_routes_retired);
      check_false(outstanding.admission_quiesced);
      check_false(outstanding.queue_drained());
      check_true(static_cast<bool>(app.retire_scoped_event_handlers("sale")));
      auto q = app.quiesce_retired_scoped_service_requests("sale");
      check_true(static_cast<bool>(q));
      check_equal(q.cancelled_queued, std::size_t{0});
      check_equal(q.newly_suppressed_in_flight, std::size_t{1});
      check_equal(app.service_statistics().current_pending, std::size_t{2});
      // The DSO may have already POSTED a true CANCELLED, but no owner has
      // claimed it yet. The queue identity remains live and must not be
      // mistaken for safe resource/DLL teardown.
      const auto before_terminal = app.inspect_scoped_service_drain("sale");
      check_true(static_cast<bool>(before_terminal));
      check_true(before_terminal.event_routes_retired);
      check_true(before_terminal.admission_quiesced);
      check_true(before_terminal.in_flight == std::size_t{1});
      check_false(before_terminal.queue_drained());
      const auto active_sibling = app.inspect_scoped_service_drain("sales");
      check_true(static_cast<bool>(active_sibling));
      check_false(active_sibling.event_routes_retired);
      check_false(active_sibling.queue_drained());

      auto second = dispatcher.dispatcher->pump();
      check_true(static_cast<bool>(second));
      check_equal(second.submitted, std::size_t{1});
      check_equal(second.failed, std::size_t{0});
      std::size_t suppressed = 0;
      std::size_t delivered = 0;
      for (int n = 0; n < 3000 && suppressed + delivered < 2; ++n) {
        auto result = app.try_dispatch_service_completion();
        check_false(static_cast<bool>(result.error));
        if (result.error) break;
        if (result.status == gUIkits::ApplicationServicePollStatus::Suppressed) {
          ++suppressed;
          // Only after consuming the DSO's actual terminal record is the
          // queue token retired. Plugin worker join is still a separate step.
          const auto after_terminal = app.inspect_scoped_service_drain("sale");
          check_true(after_terminal.queue_drained());
          check_true(after_terminal.pending() == std::size_t{0});
        } else if (result.status == gUIkits::ApplicationServicePollStatus::Ready) {
          check_true(result.dispatched);
          ++delivered;
        } else if (result.status == gUIkits::ApplicationServicePollStatus::Empty) {
          std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } else {
          check_true(false);
          break;
        }
      }
      check_equal(suppressed, std::size_t{1});
      check_equal(delivered, std::size_t{1});
      check_equal(completions->size(), std::size_t{1});
      if (!completions->empty()) {
        check_equal(completions->front().script_request_id, std::uint64_t{502});
        check_true(completions->front().status ==
                   gUIkits::ApplicationCompletionStatus::Succeeded);
        check_equal(completions->front().payload, std::string("native-payload"));
      }
      check_equal(app.service_statistics().suppressed_completions,
                  std::uint64_t{1});
      check_equal(app.service_statistics().current_pending, std::size_t{0});
      check_true(app.controller()->state() == gUIkits::ControllerState::Mounted);
      const auto final_drain = app.inspect_scoped_service_drain("sale");
      check_true(final_drain.queue_drained());
      // Do not treat that queue-only status as a worker-exit proof. The real
      // PluginHost still owns the dynamic DLL and must stop/join successfully.
      check_true(static_cast<bool>(host.host->stop(std::chrono::seconds(2))));
      check_true(static_cast<bool>(app.request_close()));
      check_true(static_cast<bool>(app.shutdown()));
    }
  }

  group("shutdown") {
    it("rolls back already-started candidates when a later start fails") {
      gUIkits::PluginHostBuilder builder;
      check_true(static_cast<bool>(builder.load_plugin(
          std::filesystem::path(GUIKITS_TEST_ECHO_PLUGIN))));
      check_true(static_cast<bool>(builder.load_plugin(
          std::filesystem::path(GUIKITS_TEST_FAIL_START_PLUGIN))));
      auto built = builder.build();
      check_false(static_cast<bool>(built));
      check_equal(static_cast<int>(built.error.code),
                  static_cast<int>(gUIkits::PluginHostErrorCode::StartFailed));
      check_null(built.host.get());
      check_null(built.registry.get());
    }

    it("keeps the DLL loaded after timeout and permits a later join") {
      auto built = build_echo_host();
      check_true(static_cast<bool>(built));
      RecordingSink sink;
      auto value = request(6, "block");
      auto endpoint = resolve(built, value).endpoint;
      check_not_null(endpoint.get());
      check_true(static_cast<bool>(endpoint->try_submit(value, sink)));
      const auto timed_out = built.host->stop(std::chrono::milliseconds(1));
      check_false(static_cast<bool>(timed_out));
      check_equal(static_cast<int>(timed_out.error.code),
                  static_cast<int>(gUIkits::PluginHostErrorCode::JoinTimedOut));
      check_equal(static_cast<int>(built.host->state()),
                  static_cast<int>(gUIkits::PluginHostState::Stopping));
      check_true(static_cast<bool>(built.host->stop(std::chrono::seconds(1))));
      check_equal(static_cast<int>(built.host->state()),
                  static_cast<int>(gUIkits::PluginHostState::Stopped));
    }

    it("rejects submissions after stop") {
      auto built = build_echo_host();
      check_true(static_cast<bool>(built));
      auto value = request(7, "echo");
      auto endpoint = resolve(built, value).endpoint;
      check_not_null(endpoint.get());
      check_true(static_cast<bool>(built.host->stop(std::chrono::seconds(1))));
      RecordingSink sink;
      const auto rejected = endpoint->try_submit(value, sink);
      check_false(static_cast<bool>(rejected));
      check_equal(static_cast<int>(rejected.error.code),
                  static_cast<int>(
                      gUIkits::ApplicationServiceSubmitErrorCode::Closed));
    }

    it("retries a failed stop and unloads only after join succeeds") {
      auto built =
          build_host(std::filesystem::path(GUIKITS_TEST_FAIL_STOP_PLUGIN));
      check_true(static_cast<bool>(built));
      const auto first = built.host->stop(std::chrono::seconds(1));
      check_false(static_cast<bool>(first));
      check_equal(static_cast<int>(first.error.code),
                  static_cast<int>(gUIkits::PluginHostErrorCode::StopFailed));
      check_equal(static_cast<int>(built.host->state()),
                  static_cast<int>(gUIkits::PluginHostState::Stopping));
      check_true(static_cast<bool>(built.host->stop(std::chrono::seconds(1))));
      check_equal(static_cast<int>(built.host->state()),
                  static_cast<int>(gUIkits::PluginHostState::Stopped));
    }

    it("makes stop idempotent and keeps cached endpoints closed after unload") {
      auto built = build_echo_host();
      check_true(static_cast<bool>(built));
      auto value = request(13, "echo", "after-stop");
      auto endpoint = resolve(built, value).endpoint;
      check_not_null(endpoint.get());
      auto registry = built.registry;

      check_true(static_cast<bool>(built.host->stop(std::chrono::seconds(1))));
      check_true(static_cast<bool>(built.host->stop(std::chrono::seconds(1))));
      built.host.reset();

      check_true(registry->contains("test.echo/1"));
      RecordingSink sink;
      const auto rejected = endpoint->try_submit(value, sink);
      check_false(static_cast<bool>(rejected));
      check_equal(static_cast<int>(rejected.error.code),
                  static_cast<int>(
                      gUIkits::ApplicationServiceSubmitErrorCode::Closed));
    }
  }
}
