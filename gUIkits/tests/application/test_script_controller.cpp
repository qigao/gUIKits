#include <gUIkits/components/registry.h>
#include <gUIkits/core/box.h>
#include <gUIkits/box_mutation_host.h>
#include <gUIkits/controller.h>
#include <gUIkits/ui_xml.h>
#include <gUIkits/core/widget_registry.h>

#include <tinytest.hpp>

#include <cstddef>
#include <functional>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

class FakeScriptModule final : public gUIkits::IScriptModule {
public:
  explicit FakeScriptModule(std::vector<std::string> exports,
                            std::vector<std::string> *lifecycle = nullptr)
      : lifecycle_(lifecycle) {
    std::uint64_t next_handle = 1;
    for (auto &name : exports) {
      const gUIkits::ScriptExportHandle handle{next_handle++};
      handles_.emplace(name, handle);
      names_.emplace(handle.value, std::move(name));
    }
  }

  ~FakeScriptModule() override {
    if (lifecycle_ != nullptr) {
      lifecycle_->push_back("destroy");
    }
  }

  gUIkits::ScriptResolveResult
  resolve_export(std::string_view name,
                 gUIkits::ScriptCallbackKind callback) override {
    resolved.emplace_back(name, callback);
    if (name == zero_handle_export) {
      return {gUIkits::ScriptExportHandle{}, {}};
    }
    const auto found = handles_.find(std::string(name));
    if (found == handles_.end()) {
      return {};
    }
    return {found->second, {}};
  }

  gUIkits::ScriptCallResult
  call(gUIkits::ScriptExportHandle handle,
       const gUIkits::ScriptCallContext &context) override {
    const auto found = names_.find(handle.value);
    if (found == names_.end()) {
      return {{gUIkits::ScriptModuleErrorCode::InvalidExport,
               "unknown fake export"}};
    }
    calls.push_back(found->second);
    if (on_event_call && context.callback == gUIkits::ScriptCallbackKind::Event)
      on_event_call();
    if (lifecycle_ != nullptr) {
      lifecycle_->push_back(found->second);
    }
    if (context.service_completion != nullptr) {
      service_completions.push_back(*context.service_completion);
    }
    if (found->second == failing_export) {
      return {{gUIkits::ScriptModuleErrorCode::RuntimeFailure,
               "injected callback failure"}};
    }
    if (found->second == timeout_export) {
      return {{gUIkits::ScriptModuleErrorCode::Timeout,
               "injected callback timeout"}};
    }
    if (found->second == throwing_export) {
      throw std::runtime_error("injected script exception");
    }
    gUIkits::ScriptCallResult result;
    if (found->second == mutation_export) {
      const gUIkits::UiHandle target =
          context.event != nullptr ? context.event->target
                                   : gUIkits::UiHandle{"save", 1};
      const auto appended = result.mutations.append(
          gUIkits::SetTextMutation{target, mutation_text});
      if (!appended) {
        return {{gUIkits::ScriptModuleErrorCode::ResourceLimitExceeded,
                 appended.error.message}};
      }
    }
    if (found->second == command_export) {
      const auto appended = result.commands.append(
          {41, "storage", "write", command_payload});
      if (!appended) {
        return {{gUIkits::ScriptModuleErrorCode::ResourceLimitExceeded,
                 appended.error.message}};
      }
    }
    return result;
  }

  std::vector<std::string> calls;
  std::vector<std::pair<std::string, gUIkits::ScriptCallbackKind>> resolved;
  std::vector<gUIkits::ApplicationServiceCompletion> service_completions;
  std::string failing_export;
  std::string timeout_export;
  std::string throwing_export;
  std::string zero_handle_export;
  std::string mutation_export;
  std::string mutation_text;
  std::string command_export;
  std::string command_payload;
  std::function<void()> on_event_call;

private:
  std::unordered_map<std::string, gUIkits::ScriptExportHandle> handles_;
  std::unordered_map<std::uint64_t, std::string> names_;
  std::vector<std::string> *lifecycle_ = nullptr;
};

std::shared_ptr<const gUIkits::CompiledUiProgram> controller_program() {
  const auto compiled = gUIkits::compile_ui_xml(
      R"(<ui name="Main" xmlns:on="urn:guikits:event">
  <button id="save" on:click="save_document"/>
</ui>)");
  check(static_cast<bool>(compiled));
  return compiled.program;
}

gUIkits::ScriptEventSnapshot click_event() {
  gUIkits::ScriptEventSnapshot event;
  event.event = gUIkits::UiEventKind::Click;
  event.target = {"save", 1};
  event.timestamp_ms = 42.0;
  return event;
}

std::shared_ptr<const gUIkits::CompiledUiProgram> scoped_controller_program() {
  const auto base = gUIkits::compile_ui_xml(
      "<ui name=\"App\"><main id=\"root\">"
      "<section id=\"sale_host\"/><section id=\"sales_host\"/></main></ui>");
  const auto panel = gUIkits::compile_ui_xml(
      "<ui name=\"Panel\" xmlns:on=\"urn:guikits:event\">"
      "<div id=\"panel\">"
      "<div id=\"action\" on:click=\"save_document\">Action</div>"
      "<div id=\"nested\" on:key_down=\"parent_handler\">Nested</div>"
      "</div></ui>");
  check(static_cast<bool>(base));
  check(static_cast<bool>(panel));
  if (!base || !panel) return {};
  const auto combined = gUIkits::compile_scoped_ui_components(
      *base.program,
      {{"sale", "sale_host", panel.program},
       {"sales", "sales_host", panel.program}},
      gUIkits::components::standard_registry());
  check(static_cast<bool>(combined));
  return combined.program;
}

gUIkits::ScriptEventSnapshot scoped_event(
    std::string id, gUIkits::UiEventKind event = gUIkits::UiEventKind::Click) {
  gUIkits::ScriptEventSnapshot snapshot;
  snapshot.event = event;
  snapshot.target = {std::move(id), 1};
  snapshot.current_target = snapshot.target;
  return snapshot;
}

void check_calls(const std::vector<std::string> &actual,
                 std::initializer_list<std::string_view> expected) {
  check_equal(actual.size(), expected.size());
  if (actual.size() != expected.size()) {
    return;
  }
  std::size_t index = 0;
  for (const auto item : expected) {
    check_equal(actual[index], std::string(item));
    ++index;
  }
}

} // namespace

namespace {

class ControllerPreparedMutation final : public gUIkits::IPreparedUiMutation {
public:
  ControllerPreparedMutation(int &commits, std::string &text,
                             std::string next_text,
                             std::vector<std::string> *lifecycle)
      : commits_(commits), text_(text), next_text_(std::move(next_text)),
        lifecycle_(lifecycle) {}

  void commit() noexcept override {
    text_.swap(next_text_);
    ++commits_;
    if (lifecycle_ != nullptr) {
      lifecycle_->push_back("ui_commit");
    }
  }

private:
  int &commits_;
  std::string &text_;
  std::string next_text_;
  std::vector<std::string> *lifecycle_ = nullptr;
};

class ControllerMutationHost final : public gUIkits::IUiMutationHost {
public:
  explicit ControllerMutationHost(
      std::vector<std::string> *lifecycle = nullptr)
      : lifecycle(lifecycle) {}

  gUIkits::MutationPrepareResult
  prepare(const gUIkits::UiMutationBatch &batch) override {
    ++prepare_calls;
    if (lifecycle != nullptr) {
      lifecycle->push_back("ui_prepare");
    }
    if (fail_prepare) {
      return {{}, {gUIkits::MutationErrorCode::HostPrepareFailed, 0,
                   "injected controller prepare failure"}};
    }
    const auto &mutation =
        std::get<gUIkits::SetTextMutation>(batch.mutations().front());
    return {std::make_unique<ControllerPreparedMutation>(
                commits, text, mutation.text, lifecycle),
            {}};
  }

  int prepare_calls = 0;
  int commits = 0;
  std::string text = "unchanged";
  bool fail_prepare = false;
  std::vector<std::string> *lifecycle = nullptr;
};

class ControllerPreparedCommands final
    : public gUIkits::IPreparedApplicationCommands {
public:
  ControllerPreparedCommands(int &reserved, int &published,
                             std::vector<std::string> *lifecycle)
      : reserved_(reserved), published_(published), lifecycle_(lifecycle) {}

  ~ControllerPreparedCommands() override {
    if (!published_once_) {
      --reserved_;
    }
  }

  void publish() noexcept override {
    if (published_once_) {
      return;
    }
    published_once_ = true;
    --reserved_;
    ++published_;
    if (lifecycle_ != nullptr) {
      lifecycle_->push_back("publish");
    }
  }

private:
  int &reserved_;
  int &published_;
  std::vector<std::string> *lifecycle_ = nullptr;
  bool published_once_ = false;
};

class ControllerCommandQueue final : public gUIkits::IApplicationCommandQueue {
public:
  explicit ControllerCommandQueue(
      std::vector<std::string> *lifecycle = nullptr)
      : lifecycle(lifecycle) {}

  gUIkits::ApplicationCommandReserveResult
  reserve(const gUIkits::ApplicationCommandBatch &batch) override {
    observed_scopes.emplace_back(batch.origin_scope());
    ++reserve_calls;
    if (lifecycle != nullptr) {
      lifecycle->push_back("reserve");
    }
    if (fail_reserve) {
      return {{}, {gUIkits::ApplicationCommandErrorCode::QueueFull, 0,
                   "injected full command queue"}};
    }
    auto prepared = std::make_unique<ControllerPreparedCommands>(
        reserved, published, lifecycle);
    ++reserved;
    return {std::move(prepared), {}};
  }

  std::vector<std::string> observed_scopes;
  int reserve_calls = 0;
  int reserved = 0;
  int published = 0;
  bool fail_reserve = false;
  std::vector<std::string> *lifecycle = nullptr;
};

} // namespace

spec("gUIkits scoped script event retirement") {
  it("atomically drops exact scoped event routes and preserves other callbacks") {
    const auto program = scoped_controller_program();
    if (!program) return;
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document", "parent_handler", "on_frame",
                                 "on_service_completion"});
    auto *fake = module.get();
    gUIkits::ScriptController controller;
    check(controller.load(std::move(module), program));
    check(controller.mount());
    check(controller.has_active_event_binding("sale::action", gUIkits::UiEventKind::Click));
    check(controller.has_active_event_binding("sales::action", gUIkits::UiEventKind::Click));
    check(controller.has_active_event_binding("sales::nested", gUIkits::UiEventKind::KeyDown));
    check(controller.dispatch(scoped_event("sales::action")));
    check(controller.dispatch(scoped_event("sales::nested", gUIkits::UiEventKind::KeyDown)));
    check_equal(fake->calls.size(), std::size_t{2});

    const auto unknown = controller.retire_scoped_event_handlers("other");
    check_false(static_cast<bool>(unknown));
    check(unknown.error.code == gUIkits::ControllerErrorCode::InvalidArgument);
    check(unknown.error.stage == gUIkits::ControllerStage::EventRetirement);
    for (const char *invalid : {"", "sales::action", "sales.", "2sales"}) {
      const auto rejected = controller.retire_scoped_event_handlers(invalid);
      check_false(static_cast<bool>(rejected));
      check(rejected.error.code == gUIkits::ControllerErrorCode::InvalidArgument);
    }
    check(controller.has_active_event_binding("sales::action", gUIkits::UiEventKind::Click));

    const auto retired = controller.retire_scoped_event_handlers("sales");
    check(static_cast<bool>(retired));
    check_equal(controller.program().get(), program.get());
    check_not_null(program->find_event_binding("sales::action", gUIkits::UiEventKind::Click));
    check_false(controller.has_active_event_binding("sales::action", gUIkits::UiEventKind::Click));
    check_false(controller.has_active_event_binding("sales::nested", gUIkits::UiEventKind::KeyDown));
    check(controller.has_active_event_binding("sale::action", gUIkits::UiEventKind::Click));
    check(controller.retire_scoped_event_handlers("sales"));
    check(controller.dispatch(scoped_event("sales::action")));
    check(controller.dispatch(scoped_event("sales::nested", gUIkits::UiEventKind::KeyDown)));
    check_equal(fake->calls.size(), std::size_t{2});
    check(controller.dispatch(scoped_event("sale::action")));
    check_equal(fake->calls.size(), std::size_t{3});
    check_equal(fake->calls.back(), "save_document");
    check(controller.frame(0.016));
    check_equal(fake->calls.back(), "on_frame");
    check(controller.dispatch_service_completion(
        {11, gUIkits::ApplicationCompletionStatus::Succeeded, "ok", {}, {}}));
    check_equal(fake->calls.back(), "on_service_completion");
    check(controller.state() == gUIkits::ControllerState::Mounted);

    check(controller.unmount());
    auto replacement = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document", "parent_handler"});
    auto *fresh = replacement.get();
    check(controller.load(std::move(replacement), program));
    check(controller.mount());
    check(controller.has_active_event_binding("sales::action", gUIkits::UiEventKind::Click));
    check(controller.dispatch(scoped_event("sales::action")));
    check_equal(fresh->calls.size(), std::size_t{1});
  }

  it("rejects wrong-thread and in-flight module event retirement without partial changes") {
    auto program = scoped_controller_program();
    if (!program) return;
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document", "parent_handler"});
    auto *fake = module.get();
    gUIkits::ScriptController controller;
    check(controller.load(std::move(module), program));
    const auto compiled = controller.retire_scoped_event_handlers("sales");
    check_false(static_cast<bool>(compiled));
    check(compiled.error.code == gUIkits::ControllerErrorCode::InvalidState);
    check(controller.mount());

    gUIkits::ControllerErrorCode other_thread = gUIkits::ControllerErrorCode::None;
    std::thread worker([&] {
      other_thread = controller.retire_scoped_event_handlers("sales").error.code;
    });
    worker.join();
    check(other_thread == gUIkits::ControllerErrorCode::WrongThread);
    check(controller.has_active_event_binding("sales::action", gUIkits::UiEventKind::Click));

    bool called = false;
    gUIkits::ControllerResult refused;
    fake->on_event_call = [&] {
      called = true;
      refused = controller.retire_scoped_event_handlers("sales");
    };
    check(controller.dispatch(scoped_event("sales::action")));
    check(called);
    check_false(static_cast<bool>(refused));
    check(refused.error.code == gUIkits::ControllerErrorCode::InvalidState);
    check(controller.has_active_event_binding("sales::nested", gUIkits::UiEventKind::KeyDown));
    check(controller.state() == gUIkits::ControllerState::Mounted);
    fake->on_event_call = {};
    check(controller.retire_scoped_event_handlers("sales"));
    check(controller.unmount());
    const auto after_unmount = controller.retire_scoped_event_handlers("sale");
    check_false(static_cast<bool>(after_unmount));
    check(after_unmount.error.code == gUIkits::ControllerErrorCode::InvalidState);
  }
}

spec("gUIkits trusted scoped command origin") {
  it("attributes commands to the compiled handler scope, never the event target") {
    const auto program = scoped_controller_program();
    if (!program) return;
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document", "parent_handler"});
    module->command_export = "save_document";
    module->command_payload = "data";
    ControllerCommandQueue queue;
    gUIkits::ApplicationCommandEngine engine(queue);
    gUIkits::ScriptController controller(gUIkits::ControllerEffects{nullptr, &engine});
    check(controller.load(std::move(module), program));
    check(controller.mount());
    check(controller.dispatch(scoped_event("sales::action")));
    check(controller.dispatch(scoped_event("sale::action")));
    // A bubbled event's compiled current_target, not the original target,
    // determines ownership of the emitted service request.
    auto bubble = scoped_event("sale::action");
    bubble.current_target = {"sales::action", 1};
    check(controller.dispatch(bubble));
    check_equal(queue.published, 3);
    check_equal(queue.observed_scopes.size(), std::size_t{3});
    check_equal(queue.observed_scopes[0], std::string("sales"));
    check_equal(queue.observed_scopes[1], std::string("sale"));
    check_equal(queue.observed_scopes[2], std::string("sales"));
  }

  it("does not attribute a global service completion callback to a scope") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document", "on_service_completion"});
    module->command_export = "on_service_completion";
    ControllerCommandQueue queue;
    gUIkits::ApplicationCommandEngine engine(queue);
    gUIkits::ScriptController controller(gUIkits::ControllerEffects{nullptr, &engine});
    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    check(controller.dispatch_service_completion(
        {77, gUIkits::ApplicationCompletionStatus::Succeeded, "ok", {}, {}}));
    check_equal(queue.observed_scopes.size(), std::size_t{1});
    check(queue.observed_scopes.front().empty());
  }
}

spec("gUIkits script controller lifecycle") {
  it("resolves exports before dispatch and preserves lifecycle order") {
    std::vector<std::string> calls;
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"on_mount", "save_document", "on_frame",
                                 "on_unmount"},
        &calls);
    gUIkits::ScriptController controller;

    check(controller.load(std::move(module), controller_program()));
    check(controller.state() == gUIkits::ControllerState::Compiled);
    check(controller.mount());
    check(controller.state() == gUIkits::ControllerState::Mounted);
    check(controller.dispatch(click_event()));
    check(controller.frame(1.0 / 60.0));
    check(controller.unmount());
    check(controller.state() == gUIkits::ControllerState::Empty);

    check_calls(calls, {"on_mount", "save_document", "on_frame",
                        "on_unmount", "destroy"});
  }

  it("does not call the module from a frame without an on_frame export") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document"});
    auto *fake = module.get();
    gUIkits::ScriptController controller;

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    check(controller.frame(1.0 / 60.0));
    check_empty(fake->calls);
  }

  it("resolves the optional service completion export once and no-ops when absent") {
    auto module =
        std::make_unique<FakeScriptModule>(std::vector<std::string>{"save_document"});
    auto *fake = module.get();
    gUIkits::ScriptController controller;

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    check_false(controller.has_service_completion_handler());
    check(controller.dispatch_service_completion(
        {11, gUIkits::ApplicationCompletionStatus::Succeeded, "stored", {}, {}}));
    check(fake->calls.empty());

    std::size_t resolutions = 0;
    for (const auto &[name, callback] : fake->resolved) {
      if (name == "on_service_completion" &&
          callback == gUIkits::ScriptCallbackKind::ServiceCompletion) {
        ++resolutions;
      }
    }
    check_equal(resolutions, std::size_t{1});
  }

  it("dispatches an immutable service completion to the pre-resolved export") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document", "on_service_completion"});
    auto *fake = module.get();
    gUIkits::ScriptController controller;
    const gUIkits::ApplicationServiceCompletion completion{
        41, gUIkits::ApplicationCompletionStatus::Failed, {}, "write-failed", "disk full"};

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    check_true(controller.has_service_completion_handler());
    check(controller.dispatch_service_completion(completion));
    check_equal(fake->calls.size(), std::size_t{1});
    check_equal(fake->calls.front(), std::string("on_service_completion"));
    check_equal(fake->service_completions.size(), std::size_t{1});
    if (!fake->service_completions.empty()) {
      const auto &received = fake->service_completions.front();
      check_equal(received.script_request_id, std::uint64_t{41});
      check(received.status == gUIkits::ApplicationCompletionStatus::Failed);
      check_equal(received.error_code, std::string("write-failed"));
      check_equal(received.error_message, std::string("disk full"));
    }
    check_equal(completion.error_message, std::string("disk full"));
    check(controller.state() == gUIkits::ControllerState::Mounted);
  }

  it("rejects invalid or oversized service completions before invoking script") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document", "on_service_completion"});
    auto *fake = module.get();
    gUIkits::ControllerLimits limits;
    limits.max_service_payload_bytes = 3;
    gUIkits::ScriptController controller(limits);

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    const auto invalid = controller.dispatch_service_completion(
        {0, gUIkits::ApplicationCompletionStatus::Succeeded, {}, {}, {}});
    check_false(static_cast<bool>(invalid));
    check(invalid.error.code == gUIkits::ControllerErrorCode::InvalidArgument);
    check(invalid.error.stage == gUIkits::ControllerStage::ServiceCompletion);

    const auto oversized = controller.dispatch_service_completion(
        {12, gUIkits::ApplicationCompletionStatus::Succeeded, "four", {}, {}});
    check_false(static_cast<bool>(oversized));
    check(oversized.error.code == gUIkits::ControllerErrorCode::CompletionLimitExceeded);
    check(oversized.error.stage == gUIkits::ControllerStage::ServiceCompletion);
    check(fake->calls.empty());
    check(controller.state() == gUIkits::ControllerState::Mounted);
  }

  it("faults after a service completion callback failure") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document", "on_service_completion"});
    module->failing_export = "on_service_completion";
    gUIkits::ScriptController controller;

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    const auto dispatched = controller.dispatch_service_completion(
        {51, gUIkits::ApplicationCompletionStatus::Cancelled, {}, {}, "window closed"});
    check_false(static_cast<bool>(dispatched));
    check(dispatched.error.code == gUIkits::ControllerErrorCode::ModuleCallFailed);
    check(dispatched.error.stage == gUIkits::ControllerStage::ServiceCompletion);
    check_equal(dispatched.error.handler, std::string("on_service_completion"));
    check(controller.state() == gUIkits::ControllerState::Faulted);
  }

  it("applies service completion effects through the existing transaction") {
    std::vector<std::string> lifecycle;
    lifecycle.reserve(8);
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document", "on_service_completion"}, &lifecycle);
    module->mutation_export = "on_service_completion";
    module->mutation_text = "completion committed";
    module->command_export = "on_service_completion";
    module->command_payload = "follow-up";
    ControllerMutationHost host(&lifecycle);
    gUIkits::UiMutationEngine mutations(host);
    ControllerCommandQueue queue(&lifecycle);
    gUIkits::ApplicationCommandEngine commands(queue);
    gUIkits::ScriptController controller(gUIkits::ControllerEffects{&mutations, &commands});

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    check(controller.dispatch_service_completion(
        {61, gUIkits::ApplicationCompletionStatus::Succeeded, "done", {}, {}}));
    check_calls(lifecycle,
                {"on_service_completion", "reserve", "ui_prepare", "ui_commit", "publish"});
    check_equal(host.text, std::string("completion committed"));
    check_equal(queue.published, 1);
  }

  it("does not call the module when the compiled program has no matching binding") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document"});
    auto *fake = module.get();
    gUIkits::ScriptController controller;

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    auto event = click_event();
    event.event = gUIkits::UiEventKind::KeyDown;
    check(controller.dispatch(event));
    check_empty(fake->calls);
  }

  it("rejects oversized event snapshots before invoking script") {
    gUIkits::ControllerLimits limits;
    limits.max_event_text_bytes = 3;
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document"});
    auto *fake = module.get();
    gUIkits::ScriptController controller(limits);

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    auto event = click_event();
    event.text = "four";
    const auto dispatched = controller.dispatch(event);
    check_false(static_cast<bool>(dispatched));
    check(dispatched.error.code ==
          gUIkits::ControllerErrorCode::EventLimitExceeded);
    check(controller.state() == gUIkits::ControllerState::Mounted);
    check_empty(fake->calls);
  }

  it("rejects a missing required handler without publishing partial state") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"on_mount"});
    gUIkits::ScriptController controller;

    const auto loaded =
        controller.load(std::move(module), controller_program());
    check_false(static_cast<bool>(loaded));
    check(controller.state() == gUIkits::ControllerState::Empty);
    check(loaded.error.code ==
          gUIkits::ControllerErrorCode::MissingHandlerExport);
    check_equal(loaded.error.element_id, "save");
    check_equal(loaded.error.handler, "save_document");
    check(loaded.error.event == gUIkits::UiEventKind::Click);
    check_greater(loaded.error.source.line, std::size_t{0});
  }

  it("rejects a resolved export with an invalid opaque handle") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document"});
    module->zero_handle_export = "save_document";
    gUIkits::ScriptController controller;

    const auto loaded =
        controller.load(std::move(module), controller_program());
    check_false(static_cast<bool>(loaded));
    check(loaded.error.code ==
          gUIkits::ControllerErrorCode::ModuleResolutionFailed);
    check_equal(loaded.error.handler, "save_document");
    check(controller.state() == gUIkits::ControllerState::Empty);
  }

  it("faults after a callback failure and recovers only through reload") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document"});
    auto *fake = module.get();
    fake->failing_export = "save_document";
    gUIkits::ScriptController controller;

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    const auto failed = controller.dispatch(click_event());
    check_false(static_cast<bool>(failed));
    check(failed.error.code == gUIkits::ControllerErrorCode::ModuleCallFailed);
    check(controller.state() == gUIkits::ControllerState::Faulted);

    const auto rejected = controller.dispatch(click_event());
    check_false(static_cast<bool>(rejected));
    check(rejected.error.code ==
          gUIkits::ControllerErrorCode::ControllerFaulted);
    check_equal(fake->calls.size(), std::size_t{1});

    check(controller.unmount());
    auto replacement = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document"});
    check(controller.load(std::move(replacement), controller_program()));
    check(controller.mount());
    check(controller.dispatch(click_event()));
  }

  it("converts module exceptions and never remains dispatching") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document"});
    auto *fake = module.get();
    fake->throwing_export = "save_document";
    gUIkits::ScriptController controller;

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    const auto dispatched = controller.dispatch(click_event());
    check_false(static_cast<bool>(dispatched));
    check(dispatched.error.code ==
          gUIkits::ControllerErrorCode::ModuleCallFailed);
    check(dispatched.error.module_error.code ==
          gUIkits::ScriptModuleErrorCode::RuntimeFailure);
    check(controller.state() == gUIkits::ControllerState::Faulted);
  }

  it("preserves real Box state when a callback times out") {
    gUIkits::Box box(nullptr);
    auto *save = box.create("button", "save");
    box.set_root(save);
    save->set_text("before");
    box.bindings().inputs().set_number("count", 3.0);
    const auto handle = box.handle_for(*save);
    const auto revision = box.bindings().inputs().revision();
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document"});
    module->timeout_export = "save_document";
    gUIkits::BoxMutationHost host(box);
    gUIkits::UiMutationEngine mutations(host);
    gUIkits::ScriptController controller(mutations);
    auto event = click_event();
    event.target = handle;

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    const auto dispatched = controller.dispatch(event);
    check_false(static_cast<bool>(dispatched));
    check(dispatched.error.code ==
          gUIkits::ControllerErrorCode::ModuleCallFailed);
    check(dispatched.error.module_error.code ==
          gUIkits::ScriptModuleErrorCode::Timeout);
    check(controller.state() == gUIkits::ControllerState::Faulted);
    check(box.root() == save);
    check(box.resolve_handle(handle) == save);
    check_equal(save->text(), std::string("before"));
    check_equal(box.bindings().inputs().number("count"), 3.0);
    check_equal(box.bindings().inputs().revision(), revision);
  }

  it("preserves real Box state when handler resolution fails") {
    gUIkits::Box box(nullptr);
    auto *save = box.create("button", "save");
    box.set_root(save);
    save->set_text("before");
    const auto handle = box.handle_for(*save);
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"on_mount"});
    gUIkits::BoxMutationHost host(box);
    gUIkits::UiMutationEngine mutations(host);
    gUIkits::ScriptController controller(mutations);

    const auto loaded = controller.load(std::move(module), controller_program());
    check_false(static_cast<bool>(loaded));
    check(loaded.error.code ==
          gUIkits::ControllerErrorCode::MissingHandlerExport);
    check(controller.state() == gUIkits::ControllerState::Empty);
    check(box.root() == save);
    check(box.resolve_handle(handle) == save);
    check_equal(save->text(), std::string("before"));
  }

  it("commits a callback mutation batch after module success") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document"});
    module->mutation_export = "save_document";
    module->mutation_text = "committed";
    ControllerMutationHost host;
    gUIkits::UiMutationEngine mutations(host);
    gUIkits::ScriptController controller(mutations);

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    check(controller.dispatch(click_event()));
    check_equal(host.prepare_calls, 1);
    check_equal(host.commits, 1);
    check_equal(host.text, "committed");
    check(controller.state() == gUIkits::ControllerState::Mounted);
  }

  it("commits an event mutation through the real Box host") {
    gUIkits::Box box(nullptr);
    auto *save = box.create("button", "save");
    box.set_root(save);
    save->set_text("before");
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document"});
    module->mutation_export = "save_document";
    module->mutation_text = "committed by controller";
    gUIkits::BoxMutationHost host(box);
    gUIkits::UiMutationEngine mutations(host);
    gUIkits::ScriptController controller(mutations);
    auto event = click_event();
    event.target = box.handle_for(*save);

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    check(controller.dispatch(event));
    check_equal(save->text(), std::string("committed by controller"));
    check(controller.state() == gUIkits::ControllerState::Mounted);
  }

  it("reserves commands before UI commit and publishes them afterward") {
    std::vector<std::string> lifecycle;
    lifecycle.reserve(8);
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document"}, &lifecycle);
    module->mutation_export = "save_document";
    module->mutation_text = "committed";
    module->command_export = "save_document";
    module->command_payload = "document";
    ControllerMutationHost host(&lifecycle);
    gUIkits::UiMutationEngine mutations(host);
    ControllerCommandQueue queue(&lifecycle);
    gUIkits::ApplicationCommandEngine commands(queue);
    gUIkits::ScriptController controller(
        gUIkits::ControllerEffects{&mutations, &commands});

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    check(controller.dispatch(click_event()));
    check_calls(lifecycle, {"save_document", "reserve", "ui_prepare",
                            "ui_commit", "publish"});
    check_equal(host.text, std::string("committed"));
    check_equal(queue.reserved, 0);
    check_equal(queue.published, 1);
  }

  it("does not prepare UI state when command reservation fails") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document"});
    module->mutation_export = "save_document";
    module->mutation_text = "must not commit";
    module->command_export = "save_document";
    ControllerMutationHost host;
    gUIkits::UiMutationEngine mutations(host);
    ControllerCommandQueue queue;
    queue.fail_reserve = true;
    gUIkits::ApplicationCommandEngine commands(queue);
    gUIkits::ScriptController controller(
        gUIkits::ControllerEffects{&mutations, &commands});

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    const auto dispatched = controller.dispatch(click_event());
    check_false(static_cast<bool>(dispatched));
    check(dispatched.error.code ==
          gUIkits::ControllerErrorCode::CommandFailed);
    check(dispatched.error.command_error.code ==
          gUIkits::ApplicationCommandErrorCode::QueueFull);
    check_equal(host.prepare_calls, 0);
    check_equal(host.commits, 0);
    check_equal(host.text, std::string("unchanged"));
    check_equal(queue.published, 0);
    check(controller.state() == gUIkits::ControllerState::Faulted);
  }

  it("cancels reserved commands when UI mutation preparation fails") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document"});
    module->mutation_export = "save_document";
    module->mutation_text = "must not commit";
    module->command_export = "save_document";
    ControllerMutationHost host;
    host.fail_prepare = true;
    gUIkits::UiMutationEngine mutations(host);
    ControllerCommandQueue queue;
    gUIkits::ApplicationCommandEngine commands(queue);
    gUIkits::ScriptController controller(
        gUIkits::ControllerEffects{&mutations, &commands});

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    const auto dispatched = controller.dispatch(click_event());
    check_false(static_cast<bool>(dispatched));
    check(dispatched.error.code ==
          gUIkits::ControllerErrorCode::MutationFailed);
    check_equal(host.commits, 0);
    check_equal(host.text, std::string("unchanged"));
    check_equal(queue.reserve_calls, 1);
    check_equal(queue.reserved, 0);
    check_equal(queue.published, 0);
    check(controller.state() == gUIkits::ControllerState::Faulted);
  }

  it("faults when a callback emits commands without a command engine") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document"});
    module->command_export = "save_document";
    gUIkits::ScriptController controller;

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    const auto dispatched = controller.dispatch(click_event());
    check_false(static_cast<bool>(dispatched));
    check(dispatched.error.code ==
          gUIkits::ControllerErrorCode::CommandFailed);
    check_equal(
        dispatched.error.message,
        std::string(
            "script emitted application commands without a command engine"));
    check(controller.state() == gUIkits::ControllerState::Faulted);
  }

  it("rejects mount commands before reserving service queue slots") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"on_mount", "save_document"});
    module->command_export = "on_mount";
    ControllerCommandQueue queue;
    gUIkits::ApplicationCommandEngine commands(queue);
    gUIkits::ScriptController controller(
        gUIkits::ControllerEffects{nullptr, &commands});

    check(controller.load(std::move(module), controller_program()));
    const auto mounted = controller.mount();
    check_false(static_cast<bool>(mounted));
    check(mounted.error.code == gUIkits::ControllerErrorCode::CommandFailed);
    check_equal(queue.reserve_calls, 0);
    check_equal(queue.published, 0);
    check(controller.state() == gUIkits::ControllerState::Faulted);
  }

  it("faults without a partial commit when the event handle becomes stale") {
    gUIkits::Box box(nullptr);
    auto *save = box.create("button", "save");
    box.set_root(save);
    save->set_text("before");
    auto event = click_event();
    event.target = box.handle_for(*save);
    save->set_element_id("renamed");
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document"});
    module->mutation_export = "save_document";
    module->mutation_text = "must not commit";
    gUIkits::BoxMutationHost host(box);
    gUIkits::UiMutationEngine mutations(host);
    gUIkits::ScriptController controller(mutations);

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    const auto dispatched = controller.dispatch(event);
    check_false(static_cast<bool>(dispatched));
    check(dispatched.error.code ==
          gUIkits::ControllerErrorCode::MutationFailed);
    check(dispatched.error.mutation_error.code ==
          gUIkits::MutationErrorCode::InvalidTarget);
    check_equal(save->text(), std::string("before"));
    check(controller.state() == gUIkits::ControllerState::Faulted);
  }

  it("faults without committing when callback mutation preparation fails") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document"});
    module->mutation_export = "save_document";
    module->mutation_text = "must not commit";
    ControllerMutationHost host;
    host.fail_prepare = true;
    gUIkits::UiMutationEngine mutations(host);
    gUIkits::ScriptController controller(mutations);

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    const auto dispatched = controller.dispatch(click_event());
    check_false(static_cast<bool>(dispatched));
    check(dispatched.error.code ==
          gUIkits::ControllerErrorCode::MutationFailed);
    check(dispatched.error.mutation_error.code ==
          gUIkits::MutationErrorCode::HostPrepareFailed);
    check_equal(host.commits, 0);
    check_equal(host.text, "unchanged");
    check(controller.state() == gUIkits::ControllerState::Faulted);
  }

  it("faults when a callback emits mutations without an installed engine") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document"});
    module->mutation_export = "save_document";
    module->mutation_text = "unroutable";
    gUIkits::ScriptController controller;

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    const auto dispatched = controller.dispatch(click_event());
    check_false(static_cast<bool>(dispatched));
    check(dispatched.error.code ==
          gUIkits::ControllerErrorCode::MutationFailed);
    check_equal(dispatched.error.message,
                "script emitted UI mutations without a mutation engine");
    check(controller.state() == gUIkits::ControllerState::Faulted);
  }

  it("rejects unmount mutations while still releasing the module") {
    auto module = std::make_unique<FakeScriptModule>(
        std::vector<std::string>{"save_document", "on_unmount"});
    module->mutation_export = "on_unmount";
    module->mutation_text = "too late";
    ControllerMutationHost host;
    gUIkits::UiMutationEngine mutations(host);
    gUIkits::ScriptController controller(mutations);

    check(controller.load(std::move(module), controller_program()));
    check(controller.mount());
    const auto unmounted = controller.unmount();
    check_false(static_cast<bool>(unmounted));
    check(unmounted.error.code ==
          gUIkits::ControllerErrorCode::MutationFailed);
    check_equal(host.prepare_calls, 0);
    check_equal(host.commits, 0);
    check(controller.state() == gUIkits::ControllerState::Empty);
  }

  it("unmounts before destroying its owned module") {
    std::vector<std::string> lifecycle;
    {
      auto module = std::make_unique<FakeScriptModule>(
          std::vector<std::string>{"save_document", "on_unmount"},
          &lifecycle);
      gUIkits::ScriptController controller;
      check(controller.load(std::move(module), controller_program()));
      check(controller.mount());
    }

    check_calls(lifecycle, {"on_unmount", "destroy"});
  }
}
