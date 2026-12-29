#include <gUIkits/application/application.h>

#include "application_service_requests.hpp"
#include "gUIkits/box_mutation_host.h"
#include "gUIkits/css_stylesheet.h"
#include "gUIkits/json_value.h"
#include "gUIkits/ui_xml.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <new>
#include <optional>
#include <thread>
#include <unordered_set>
#include <utility>

namespace gUIkits {
namespace {

struct ApplicationConfig {
  gUIkits::graphics::Renderer *renderer = nullptr;
  BoxOptions box_options;
  DesktopApplicationLimits limits;
  WidgetRegistry registry;
  ScriptModuleFactory script_factory;
  ApplicationCompletionWakeup completion_wakeup;
  bool script_enabled = false;
  std::vector<DesktopScopedXmlComponent> scoped_components;
  std::vector<DesktopScopedBindingAlias> scoped_binding_aliases;
  std::vector<DesktopBindingInput> binding_inputs;
  UiXmlSha256Provider xml_sha256_provider;
};

std::optional<UiEventKind> to_ui_event_kind(EventType type) noexcept {
  switch (type) {
  case EventType::Click:
    return UiEventKind::Click;
  case EventType::MouseMove:
    return UiEventKind::MouseMove;
  case EventType::MouseDown:
    return UiEventKind::MouseDown;
  case EventType::MouseUp:
    return UiEventKind::MouseUp;
  case EventType::MouseWheel:
    return UiEventKind::MouseWheel;
  case EventType::KeyDown:
    return UiEventKind::KeyDown;
  case EventType::KeyUp:
    return UiEventKind::KeyUp;
  case EventType::TextInput:
    return UiEventKind::TextInput;
  case EventType::KeyInputComplete:
    return UiEventKind::KeyInputComplete;
  case EventType::FocusIn:
    return UiEventKind::FocusIn;
  case EventType::FocusOut:
    return UiEventKind::FocusOut;
  case EventType::CompositionStart:
    return UiEventKind::CompositionStart;
  case EventType::CompositionUpdate:
    return UiEventKind::CompositionUpdate;
  case EventType::CompositionEnd:
    return UiEventKind::CompositionEnd;
  case EventType::Change:
    return UiEventKind::Change;
  case EventType::Submit:
    return UiEventKind::Submit;
  case EventType::FileDrop: // The widget emits Change only after validating metadata.
  case EventType::MouseEnter:
  case EventType::MouseLeave:
  case EventType::TouchStart:
  case EventType::TouchMove:
  case EventType::TouchEnd:
    return std::nullopt;
  }
  return std::nullopt;
}

ControllerResult bridge_failure(ControllerErrorCode code, std::string message) {
  ControllerResult result;
  result.error.code = code;
  result.error.stage = ControllerStage::Event;
  result.error.message = std::move(message);
  return result;
}

class ControllerEventBridge final {
public:
  ControllerEventBridge(Box &box, ScriptController &controller)
      : box_(box), controller_(controller) {
    box_.set_framework_event_callback(
        [this](Element &current_target, const Event &event) { observe(current_target, event); });
  }

  ~ControllerEventBridge() { box_.set_framework_event_callback({}); }

  bool is_dispatching() const noexcept { return dispatching_; }

  ControllerEventBridge(const ControllerEventBridge &) = delete;
  ControllerEventBridge &operator=(const ControllerEventBridge &) = delete;

  ControllerResult dispatch(Event &event) {
    if (dispatching_) {
      return bridge_failure(ControllerErrorCode::InvalidState,
                            "desktop application event dispatch cannot be re-entered");
    }

    struct DispatchScope final {
      explicit DispatchScope(bool &dispatching) : dispatching_(dispatching) { dispatching_ = true; }
      ~DispatchScope() { dispatching_ = false; }
      bool &dispatching_;
    } scope(dispatching_);

    error_ = {};
    box_.dispatch_event(event);
    if (error_) {
      return {std::move(error_)};
    }
    return {};
  }

private:
  void observe(Element &current_element, const Event &event) {
    if (!dispatching_ || error_) {
      return;
    }

    const auto kind = to_ui_event_kind(event.type);
    if (!kind.has_value()) {
      return;
    }
    const UiHandle current_target = box_.handle_for(current_element);
    // Use Controller's active pre-resolved routes, not merely the immutable
    // compiler definition. No secondary event index is maintained by Box.
    if (!current_target ||
        !controller_.has_active_event_binding(current_target.id, *kind)) {
      return;
    }

    ScriptEventSnapshot snapshot;
    snapshot.event = *kind;
    snapshot.current_target = current_target;
    snapshot.target = event.target != nullptr ? box_.handle_for(*event.target) : UiHandle{};
    snapshot.x = event.x;
    snapshot.y = event.y;
    snapshot.delta_x = event.delta_x;
    snapshot.delta_y = event.delta_y;
    snapshot.button = static_cast<std::int32_t>(event.button);
    snapshot.key = static_cast<std::int32_t>(event.key);
    snapshot.native_scancode = event.native_scancode;
    snapshot.key_name = event.key_name;
    snapshot.shifted_key_name = event.shifted_key_name;
    snapshot.base_layout_key = event.base_layout_key;
    snapshot.key_input_id = event.key_input_id;
    snapshot.composition_observed = event.composition_observed;
    snapshot.repeat = event.repeat;
    snapshot.modifiers = event.mods;
    snapshot.text = event.text;
    snapshot.composition_text = event.composition_text;
    snapshot.composition_caret = event.composition_caret;
    snapshot.composition_clauses = event.composition_clauses;
    snapshot.timestamp_ms = event.timestamp_ms;
    snapshot.handled = event.handled;
    snapshot.propagate = event.propagate;
    if ((*kind == UiEventKind::Click || *kind == UiEventKind::Change) && event.target &&
        event.target->widget) {
      snapshot.item = event.target->widget->activated_item(*event.target, event);
    }
    if (*kind == UiEventKind::Click && !snapshot.item.has_value() && event.target != nullptr) {
      for (Element *cursor = event.target; cursor != nullptr; cursor = cursor->parent_elem()) {
        if (const auto *repeat_key = cursor->attribute("data-repeat-key");
            repeat_key != nullptr && !repeat_key->empty()) {
          snapshot.item = UiActivatedItem{*repeat_key, {}, 0.0};
          break;
        }
        if (cursor == &current_element) break;
      }
    }

    auto dispatched = controller_.dispatch(snapshot);
    if (!dispatched) {
      error_ = std::move(dispatched.error);
    }
  }

  Box &box_;
  ScriptController &controller_;
  ControllerError error_;
  bool dispatching_ = false;
};

struct PublishedApplicationState {
  DesktopApplicationSources sources;
  std::shared_ptr<const CompiledUiProgram> program;
  std::vector<UiScopedComponentOwnership> scoped_ownership;
  std::unique_ptr<Box> box;
  std::unique_ptr<BoxMutationHost> mutation_host;
  std::unique_ptr<UiMutationEngine> mutation_engine;
  std::unique_ptr<ScriptController> controller;
  std::unique_ptr<ControllerEventBridge> event_bridge;
};

struct CandidateResult {
  std::unique_ptr<PublishedApplicationState> state;
  DesktopApplicationError error;

  explicit operator bool() const noexcept { return state != nullptr && !static_cast<bool>(error); }
};

DesktopApplicationError fail(DesktopApplicationErrorCode code, DesktopApplicationStage stage,
                             std::string message) {
  return {code, stage, std::move(message)};
}

CandidateResult build_candidate(const ApplicationConfig &config, DesktopApplicationSources sources,
                                ApplicationCommandEngine *command_engine) {
  if (sources.ui.empty()) {
    return {{},
            fail(DesktopApplicationErrorCode::InvalidConfiguration,
                 DesktopApplicationStage::Configuration,
                 "desktop application UI source must not be empty")};
  }
  if (config.script_enabled && !config.script_factory) {
    return {{},
            fail(DesktopApplicationErrorCode::InvalidConfiguration,
                 DesktopApplicationStage::Configuration,
                 "configured desktop script requires a module factory")};
  }
  if (!config.script_enabled && !sources.script.empty()) {
    return {{},
            fail(DesktopApplicationErrorCode::InvalidConfiguration,
                 DesktopApplicationStage::Configuration,
                 "reload script source requires a configured module factory")};
  }
  if (config.script_enabled && sources.script_module_name.empty()) {
    return {{},
            fail(DesktopApplicationErrorCode::InvalidConfiguration,
                 DesktopApplicationStage::Configuration,
                 "desktop script module name must not be empty")};
  }
  try {
    // Repeating independently bounded component XML sources must not multiply
    // the application's compile-source budget by the instance count.
    // Reject before allocating parsing trees or any live Box state.
    if (!config.scoped_components.empty()) {
      std::size_t remaining = config.limits.document.max_source_bytes;
      if (sources.ui.size() > remaining) {
        auto error = fail(DesktopApplicationErrorCode::UiCompileFailed,
                          DesktopApplicationStage::UiCompile,
                          "scoped UI application exceeds the total XML source budget");
        error.ui_error = {UiDocumentErrorCode::SourceTooLarge, error.message};
        return {{}, std::move(error)};
      }
      remaining -= sources.ui.size();
      for (const auto &component : config.scoped_components) {
        if (component.source.size() > remaining) {
          auto error = fail(
              DesktopApplicationErrorCode::UiCompileFailed,
              DesktopApplicationStage::UiCompile,
              "combined scoped XML sources exceed the application source budget");
          error.ui_error = {UiDocumentErrorCode::SourceTooLarge, error.message};
          return {{}, std::move(error)};
        }
        remaining -= component.source.size();
      }
    }
    // Use the SAME canonical registry-aware XML adapter for local Component
    // definitions and host-supplied cross-file modules. The immutable source
    // catalog is part of THIS candidate, not a global source cache. A failed
    // hash/import/schema compile never reaches Box or Controller publication.
    auto compiled = sources.xml_modules.empty()
                        ? compile_ui_xml(sources.ui, config.registry,
                                         config.limits.document)
                        : compile_ui_xml(sources.ui, config.registry,
                                         sources.xml_modules,
                                         config.xml_sha256_provider,
                                         config.limits.document);
    if (!compiled) {
      auto error = fail(DesktopApplicationErrorCode::UiCompileFailed,
                        DesktopApplicationStage::UiCompile, compiled.error.message);
      error.ui_error = std::move(compiled.error);
      return {{}, std::move(error)};
    }

    // The existing explicit scoped-component builder composes a SECOND
    // candidate atop the XML-authored component program. Until a single
    // combined ownership ledger is proven, reject that combination instead
    // of dropping the XML compiler's already-qualified scope provenance.
    if (!config.scoped_components.empty() && !compiled.scoped_ownership.empty()) {
      return {{},
              fail(DesktopApplicationErrorCode::InvalidConfiguration,
                   DesktopApplicationStage::Configuration,
                   "XML-authored components cannot be combined with explicit scoped components")};
    }

    if (config.scoped_components.empty() &&
        !config.scoped_binding_aliases.empty()) {
      return {{}, fail(DesktopApplicationErrorCode::InvalidConfiguration,
                       DesktopApplicationStage::Configuration,
                       "binding aliases require a registered XML component")};
    }
    if (!config.scoped_components.empty()) {
      std::vector<UiScopedComponent> instances;
      instances.reserve(config.scoped_components.size());
      for (const auto &component : config.scoped_components) {
        auto nested = compile_ui_xml(component.source, config.limits.document);
        if (!nested) {
          auto error = fail(
              DesktopApplicationErrorCode::UiCompileFailed,
              DesktopApplicationStage::UiCompile,
              "component '" + component.scope + "' XML rejected: " +
                  nested.error.message);
          error.ui_error = std::move(nested.error);
          return {{}, std::move(error)};
        }
        instances.push_back({component.scope, component.host_id,
                             std::move(nested.program)});
      }
      if (config.scoped_binding_aliases.size() > config.limits.document.max_bindings) {
        return {{}, fail(DesktopApplicationErrorCode::InvalidConfiguration,
                         DesktopApplicationStage::Configuration,
                         "scoped aliases exceed configured binding budget")};
      }
      for (const auto &alias : config.scoped_binding_aliases) {
        auto scope = std::find_if(
            instances.begin(), instances.end(),
            [&](const UiScopedComponent &item) {
              return item.scope == alias.scope;
            });
        const auto source = std::find_if(
            config.binding_inputs.begin(), config.binding_inputs.end(),
            [&](const DesktopBindingInput &input) {
              return input.name == alias.application_name;
            });
        if (scope == instances.end() || source == config.binding_inputs.end()) {
          return {{}, fail(DesktopApplicationErrorCode::InvalidConfiguration,
                           DesktopApplicationStage::Configuration,
                           "scoped binding alias requires a declared scope and "
                           "explicit application-global typed input")};
        }
        scope->input_aliases.push_back(
            {alias.local_name, alias.application_name});
      }
      auto composed = compile_scoped_ui_components(
          *compiled.program, instances, config.registry, config.limits.document);
      if (!composed) {
        auto error = fail(
            DesktopApplicationErrorCode::UiCompileFailed,
            DesktopApplicationStage::UiCompile, composed.error.message);
        error.ui_error = std::move(composed.error);
        return {{}, std::move(error)};
      }
      compiled = std::move(composed);
    }
    // UiHandle id bytes are bounded by the controller contract, not merely
    // the XML parser's larger maximum string size. Fail before any Box mount
    // instead of admitting an uncallable scoped handler.
    for (const auto &binding : compiled.program->event_bindings()) {
      if (binding.element_id.size() > config.limits.controller.max_element_id_bytes) {
        auto error = fail(
            DesktopApplicationErrorCode::UiCompileFailed,
            DesktopApplicationStage::UiCompile,
            "compiled event element ID exceeds controller handle limit");
        error.ui_error = {UiDocumentErrorCode::InvalidComponentScope,
                          error.message, binding.source.line,
                          binding.source.column};
        return {{}, std::move(error)};
      }
    }

    if (auto schema_error = config.registry.validate(*compiled.program, config.limits.document)) {
      auto error = fail(DesktopApplicationErrorCode::UiCompileFailed,
                        DesktopApplicationStage::UiCompile, schema_error.message);
      error.ui_error = std::move(schema_error);
      return {{}, std::move(error)};
    }

    if (!config.script_enabled && !compiled.program->event_bindings().empty()) {
      auto error =
          fail(DesktopApplicationErrorCode::ScriptRequired, DesktopApplicationStage::ControllerLoad,
               "UI event handlers require an explicitly configured script module factory");
      const auto &binding = compiled.program->event_bindings().front();
      error.controller_error = {ControllerErrorCode::MissingHandlerExport,
                                ControllerStage::Load,
                                "no script module is configured for the compiled event handler",
                                binding.element_id,
                                binding.handler,
                                binding.event,
                                binding.source};
      return {{}, std::move(error)};
    }

    auto state = std::make_unique<PublishedApplicationState>();
    state->sources = std::move(sources);
    state->program = std::move(compiled.program);
    // The compiler's one candidate-local ownership ledger moves with its
    // published Box. No per-scope runtime worker/controller table is created.
    state->scoped_ownership = std::move(compiled.scoped_ownership);
    state->box = std::make_unique<Box>(config.renderer, config.box_options);

    // UI string/boolean/numeric bindings require declared typed inputs at
    // UiDocumentInstantiator admission. Seed them on the DETACHED candidate
    // before any Element/Widget ownership is published. Every reload starts
    // from the same explicit application-global inputs, not prior live state.
    if (config.binding_inputs.size() > config.limits.document.max_bindings) {
      return {{}, fail(DesktopApplicationErrorCode::InvalidConfiguration,
                       DesktopApplicationStage::Configuration,
                       "application binding input count exceeds binding budget")};
    }
    std::unordered_set<std::string> seen_inputs;
    seen_inputs.reserve(config.binding_inputs.size());
    auto &inputs = state->box->bindings().inputs();
    for (const auto &decl : config.binding_inputs) {
      if (decl.name.empty() ||
          decl.name.size() > config.limits.document.max_string_bytes ||
          !seen_inputs.emplace(decl.name).second) {
        return {{}, fail(DesktopApplicationErrorCode::InvalidConfiguration,
                         DesktopApplicationStage::Configuration,
                         "application binding input requires a bounded unique name")};
      }
      if (const auto *text = std::get_if<std::string>(&decl.value)) {
        if (text->size() > config.limits.document.max_string_bytes) {
          return {{}, fail(DesktopApplicationErrorCode::InvalidConfiguration,
                           DesktopApplicationStage::Configuration,
                           "application string input exceeds the string budget")};
        }
        inputs.set_string(decl.name, *text);
      } else if (const auto *boolean = std::get_if<bool>(&decl.value)) {
        inputs.set_bool(decl.name, *boolean);
      } else if (const auto *items = std::get_if<UiListModel>(&decl.value)) {
        if (items->size() > UiDataContext::kMaxListItems) {
          return {{}, fail(DesktopApplicationErrorCode::InvalidConfiguration,
                           DesktopApplicationStage::Configuration,
                           "application list input exceeds the list item budget")};
        }
        inputs.set_list(decl.name, *items);
      } else {
        const double number = std::get<double>(decl.value);
        if (!std::isfinite(number)) {
          return {{}, fail(DesktopApplicationErrorCode::InvalidConfiguration,
                           DesktopApplicationStage::Configuration,
                           "application numeric input must be finite")};
        }
        inputs.set_number(decl.name, number);
      }
    }

    for (const auto& layer : state->sources.style_layers) {
      if (layer.empty()) continue;
      try {
        state->box->load_style_layer(layer);
      } catch (const std::exception& error) {
        return {{}, fail(DesktopApplicationErrorCode::InvalidNativeStyles,
                         DesktopApplicationStage::StyleLoad, error.what())};
      }
    }

    // Framework/theme presets establish the base layer; concrete application
    // CSS is intentionally loaded afterward so normal cascade order makes it
    // the author override layer.
    for (const auto& source : state->sources.css) {
      auto compiled = compile_css_style_layer(source, config.limits.css);
      if (!compiled) {
        return {{}, fail(DesktopApplicationErrorCode::InvalidNativeStyles,
                         DesktopApplicationStage::StyleLoad,
                         "CSS byte " + std::to_string(compiled.error.offset) +
                             ": " + compiled.error.message)};
      }
      try {
        state->box->load_style_layer(compiled.layer);
      } catch (const std::exception& error) {
        return {{}, fail(DesktopApplicationErrorCode::InvalidNativeStyles,
                         DesktopApplicationStage::StyleLoad, error.what())};
      }
    }

    const auto instantiated =
        UiDocumentInstantiator::instantiate(*state->box, *state->program, config.registry);
    if (!instantiated) {
      auto error = fail(DesktopApplicationErrorCode::UiInstantiationFailed,
                        DesktopApplicationStage::UiInstantiation, instantiated.error.message);
      error.ui_error = instantiated.error;
      return {{}, std::move(error)};
    }

    if (config.script_enabled) {
      ScriptModuleFactoryResult created;
      try {
        created = config.script_factory(state->sources.script, state->sources.script_module_name);
      } catch (const std::exception &exception) {
        auto error = fail(DesktopApplicationErrorCode::ScriptModuleCreationFailed,
                          DesktopApplicationStage::ScriptModuleCreation,
                          std::string("script module factory failed: ") + exception.what());
        error.script_error = {ScriptModuleErrorCode::RuntimeFailure, error.message};
        return {{}, std::move(error)};
      } catch (...) {
        auto error = fail(DesktopApplicationErrorCode::ScriptModuleCreationFailed,
                          DesktopApplicationStage::ScriptModuleCreation,
                          "script module factory failed with an unknown exception");
        error.script_error = {ScriptModuleErrorCode::RuntimeFailure, error.message};
        return {{}, std::move(error)};
      }
      if (!created) {
        auto error =
            fail(DesktopApplicationErrorCode::ScriptModuleCreationFailed,
                 DesktopApplicationStage::ScriptModuleCreation,
                 created.error.message.empty() ? "script module factory returned no usable module"
                                               : created.error.message);
        error.script_error = std::move(created.error);
        return {{}, std::move(error)};
      }

      state->mutation_host = std::make_unique<BoxMutationHost>(*state->box);
      state->mutation_engine =
          std::make_unique<UiMutationEngine>(*state->mutation_host, config.limits.mutation);
      state->controller = std::make_unique<ScriptController>(
          ControllerEffects{state->mutation_engine.get(), command_engine},
          config.limits.controller);

      auto loaded = state->controller->load(std::move(created.module), state->program);
      if (!loaded) {
        auto error = fail(DesktopApplicationErrorCode::ControllerLoadFailed,
                          DesktopApplicationStage::ControllerLoad, loaded.error.message);
        error.controller_error = std::move(loaded.error);
        return {{}, std::move(error)};
      }

      auto mounted = state->controller->mount();
      if (!mounted) {
        auto error = fail(DesktopApplicationErrorCode::ControllerMountFailed,
                          DesktopApplicationStage::ControllerMount, mounted.error.message);
        error.controller_error = std::move(mounted.error);
        return {{}, std::move(error)};
      }
      state->event_bridge =
          std::make_unique<ControllerEventBridge>(*state->box, *state->controller);
    }

    return {std::move(state), {}};
  } catch (const std::exception &exception) {
    return {{},
            fail(DesktopApplicationErrorCode::CandidateBuildFailed,
                 DesktopApplicationStage::CandidateBuild,
                 std::string("desktop candidate build failed: ") + exception.what())};
  } catch (...) {
    return {{},
            fail(DesktopApplicationErrorCode::CandidateBuildFailed,
                 DesktopApplicationStage::CandidateBuild,
                 "desktop candidate build failed with an unknown exception")};
  }
}

} // namespace

struct DesktopApplication::Impl {
  ApplicationConfig config;
  std::unique_ptr<ApplicationCompletionMailbox> completion_mailbox;
  std::unique_ptr<ApplicationServiceRequestQueue> service_requests;
  std::unique_ptr<ApplicationCommandEngine> command_engine;
  std::unique_ptr<PublishedApplicationState> active;
  std::thread::id owner_thread;
  DesktopApplicationState state = DesktopApplicationState::Ready;
  bool joining_scoped_resources = false;

  // Both reload and full component recomposition use one atomic generation
  // publication contract. This is called only by the application UI Owner
  // after a detached candidate has fully passed compilation and mounting.
  DesktopApplicationResult publish_candidate(
      std::unique_ptr<PublishedApplicationState> candidate) {
    const auto current_generation = completion_mailbox->generation();
    if (current_generation == std::numeric_limits<std::uint64_t>::max()) {
      return {fail(DesktopApplicationErrorCode::GenerationExhausted,
                   DesktopApplicationStage::CompletionMailbox,
                   "desktop application completion generation exhausted")};
    }
    const auto next_generation = current_generation + 1;
    auto service_reset = service_requests->validate_generation_reset(next_generation);
    if (!service_reset) {
      auto error = fail(DesktopApplicationErrorCode::ServiceRequestFailed,
                        DesktopApplicationStage::ServiceRequests, service_reset.error.message);
      error.service_error = std::move(service_reset.error);
      return {std::move(error)};
    }
    auto advanced = completion_mailbox->advance_generation(next_generation);
    if (!advanced) {
      auto error = fail(DesktopApplicationErrorCode::CompletionMailboxFailed,
                        DesktopApplicationStage::CompletionMailbox, advanced.error.message);
      error.completion_error = std::move(advanced.error);
      return {std::move(error)};
    }
    service_requests->reset_generation(next_generation);
    active.swap(candidate);  // No allocation after generation publication.
    return {};
  }
};

struct DesktopApplicationBuilder::Impl {
  explicit Impl(gUIkits::graphics::Renderer *renderer) {
    config.renderer = renderer;
    config.registry = WidgetRegistry::elements();
  }

  ApplicationConfig config;
  DesktopApplicationSources sources;
  std::shared_ptr<const ApplicationServiceRegistry> service_registry;
  ApplicationCapabilityManifest capability_manifest;
};

DesktopApplication::DesktopApplication(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

DesktopApplication::~DesktopApplication() = default;

Box &DesktopApplication::box() noexcept { return *impl_->active->box; }

const Box &DesktopApplication::box() const noexcept { return *impl_->active->box; }

const CompiledUiProgram &DesktopApplication::program() const noexcept {
  return *impl_->active->program;
}

const std::vector<UiScopedComponentOwnership> &
DesktopApplication::scoped_component_ownership() const noexcept {
  return impl_->active->scoped_ownership;
}

DesktopScopedComponentTopologySnapshot
DesktopApplication::inspect_scoped_component_topology(std::string_view scope) const {
  const Element *scoped_root = nullptr;
  return inspect_scoped_component_topology(scope, scoped_root);
}

DesktopScopedComponentTopologySnapshot
DesktopApplication::inspect_scoped_component_topology(
    std::string_view scope, const Element *&scoped_root) const {
  const auto refused = [](DesktopApplicationErrorCode code,
                          std::string message) {
    DesktopScopedComponentTopologySnapshot result;
    result.error = fail(code, DesktopApplicationStage::CandidateBuild,
                        std::move(message));
    return result;
  };
  if (!is_owner_thread()) {
    return refused(DesktopApplicationErrorCode::WrongThread,
                   "scoped topology inspection requires the UI owner thread");
  }
  if (impl_->state != DesktopApplicationState::Ready ||
      !impl_->active || !impl_->active->box || !impl_->active->program) {
    return refused(DesktopApplicationErrorCode::InvalidState,
                   "scoped topology inspection requires a published ready Box");
  }
  if ((impl_->active->controller &&
       impl_->active->controller->state() != ControllerState::Mounted) ||
      (impl_->active->event_bridge &&
       impl_->active->event_bridge->is_dispatching())) {
    return refused(DesktopApplicationErrorCode::InvalidState,
                   "scoped topology inspection rejects active script/native callbacks");
  }
  const auto found = std::find_if(
      impl_->active->scoped_ownership.begin(),
      impl_->active->scoped_ownership.end(),
      [scope](const UiScopedComponentOwnership &owner) {
        return std::string_view(owner.scope) == scope;
      });
  if (found == impl_->active->scoped_ownership.end()) {
    return refused(DesktopApplicationErrorCode::InvalidConfiguration,
                   "scoped topology inspection requires a compiler-registered scope");
  }
  if (found->nodes.empty()) {
    return refused(DesktopApplicationErrorCode::InvalidState,
                   "scoped topology ledger has no compiled root node");
  }
  auto &live_box = *impl_->active->box;
  const Element *host = live_box.get_by_id(found->host_id);
  if (host == nullptr) {
    return refused(DesktopApplicationErrorCode::InvalidState,
                   "scoped topology host is absent from the live Box");
  }

  try {
    Box::OwnedNodeMap owned_nodes;
    if (!live_box.stage_owned_nodes(owned_nodes) || owned_nodes.count(host) == 0) {
      return refused(DesktopApplicationErrorCode::InvalidState,
                     "scoped topology host is not owned by the current Box");
    }
    // Ephemeral local pointers only: NO second runtime ownership registry.
    // Every ID, anonymous Widget and relative child ordinal is checked
    // against the currently mounted Box. Allocation has no live side effects.
    std::vector<const Element *> resolved;
    resolved.reserve(found->nodes.size());
    std::vector<std::size_t> expected_children(found->nodes.size(), 0);
    for (std::size_t i = 0; i < found->nodes.size(); ++i) {
      const auto &node = found->nodes[i];
      if (node.parent_index == UiScopedOwnedNode::kNoParent) {
        if (i != 0 || node.child_index != found->root_child_index) {
          return refused(DesktopApplicationErrorCode::InvalidState,
                         "scoped topology contains a foreign root position");
        }
      } else {
        if (node.parent_index >= i) {
          return refused(DesktopApplicationErrorCode::InvalidState,
                         "scoped topology parent precedes no compiled child");
        }
        ++expected_children[node.parent_index];
      }
    }

    DesktopScopedComponentTopologySnapshot snapshot;
    for (std::size_t i = 0; i < found->nodes.size(); ++i) {
      const auto &node = found->nodes[i];
      const Element *parent =
          node.parent_index == UiScopedOwnedNode::kNoParent
              ? host
              : resolved[node.parent_index];
      if (node.child_index >= parent->children().size()) {
        return refused(DesktopApplicationErrorCode::InvalidState,
                       "scoped topology compiled child ordinal is no longer live");
      }
      const auto owned_child = owned_nodes.find(parent->children()[node.child_index]);
      if (owned_child == owned_nodes.end()) {
        return refused(DesktopApplicationErrorCode::InvalidState,
                       "scoped topology child is not owned by the current Box");
      }
      const auto *element = owned_child->second;
      if (element->parent() != parent ||
          element->is_widget_owned() || element->element_id_text() != node.qualified_id ||
          element->tag_name() != Symbol(node.tag) ||
          (element->widget != nullptr) != node.widget ||
          (!node.qualified_id.empty() &&
           live_box.get_by_id(node.qualified_id) != element)) {
        return refused(DesktopApplicationErrorCode::InvalidState,
                       "scoped topology no longer matches the mounted Box owner");
      }
      // Structural Elements must contain exactly the compiler-authored
      // children. Widget-owned internal parts are deliberately NOT falsely
      // counted as scoped compiler nodes; their independent owner lifecycle
      // will require a separate teardown preflight.
      if (!node.widget &&
          element->children().size() != expected_children[i]) {
        return refused(DesktopApplicationErrorCode::InvalidState,
                       "scoped structural Element gained unowned descendants");
      }
      resolved.push_back(element);
      ++snapshot.resolved_compiled_nodes;
      if (node.widget) ++snapshot.compiled_widget_hosts;
      if (node.has_compiled_events) ++snapshot.compiled_event_nodes;
      if (node.has_compiled_bindings) ++snapshot.compiled_binding_nodes;
    }
    scoped_root = resolved.front();
    return snapshot;
  } catch (const std::exception &) {
    return refused(DesktopApplicationErrorCode::CandidateBuildFailed,
                   "scoped live topology preflight could not stage its bounded snapshot");
  } catch (...) {
    return refused(DesktopApplicationErrorCode::CandidateBuildFailed,
                   "scoped live topology preflight raised an unknown exception");
  }
}

DesktopScopedComponentBorrowSnapshot
DesktopApplication::inspect_scoped_component_borrowers(std::string_view scope) const {
  const Element *scoped_root = nullptr;
  auto topology = inspect_scoped_component_topology(scope, scoped_root);
  if (!topology) {
    return {{}, std::move(topology.error)};
  }

  DesktopScopedComponentBorrowSnapshot result;
  result.borrowers = impl_->active->box->inspect_subtree_borrowers(scoped_root);
  if (!result.borrowers) {
    result.error = fail(DesktopApplicationErrorCode::InvalidState,
                        DesktopApplicationStage::CandidateBuild,
                        "mounted Box could not inspect scoped root borrowers");
  }
  return result;
}

ScriptController *DesktopApplication::controller() noexcept {
  return impl_->active->controller.get();
}

const ScriptController *DesktopApplication::controller() const noexcept {
  return impl_->active->controller.get();
}

const DesktopApplicationSources &DesktopApplication::sources() const noexcept {
  return impl_->active->sources;
}

DesktopApplicationState DesktopApplication::state() const noexcept { return impl_->state; }

std::uint64_t DesktopApplication::generation() const noexcept {
  return impl_->completion_mailbox->generation();
}

ApplicationCompletionMailbox &DesktopApplication::completion_mailbox() noexcept {
  return *impl_->completion_mailbox;
}

const ApplicationCompletionMailbox &DesktopApplication::completion_mailbox() const noexcept {
  return *impl_->completion_mailbox;
}

ApplicationServiceRequestResult DesktopApplication::try_receive_service_request() {
  if (!is_owner_thread()) {
    return {ApplicationServicePollStatus::Empty,
            {},
            {ApplicationServiceErrorCode::WrongThread,
             "service request receive must run on the application owner thread",
             {}}};
  }
  if (impl_->state != DesktopApplicationState::Ready) {
    return {ApplicationServicePollStatus::Closed, {}, {}};
  }
  return impl_->service_requests->try_receive_request();
}

ApplicationServiceResolveResult DesktopApplication::resolve_service_request(
    const ApplicationServiceRequest &request) const {
  if (!is_owner_thread()) {
    return {{},
            {ApplicationServiceRegistryErrorCode::WrongThread,
             request.capability, request.operation,
             "service resolution must run on the application owner thread"}};
  }
  if (impl_->state != DesktopApplicationState::Ready) {
    return {{},
            {ApplicationServiceRegistryErrorCode::InvalidState,
             request.capability, request.operation,
             "service resolution requires a ready application"}};
  }
  return impl_->service_requests->resolve_service(request);
}

ApplicationServiceCompletionResult DesktopApplication::try_receive_service_completion() {
  if (!is_owner_thread()) {
    return {ApplicationServicePollStatus::Empty,
            {},
            {ApplicationServiceErrorCode::WrongThread,
             "service completion receive must run on the application owner thread",
             {}}};
  }
  if (impl_->state != DesktopApplicationState::Ready) {
    return {ApplicationServicePollStatus::Closed, {}, {}};
  }

  auto received = impl_->completion_mailbox->try_receive();
  if (received.error) {
    ApplicationServiceError error{ApplicationServiceErrorCode::CompletionMailboxFailed,
                                  received.error.message, std::move(received.error)};
    return {ApplicationServicePollStatus::Empty, {}, std::move(error)};
  }
  if (received.status == ApplicationCompletionReceiveStatus::Empty) {
    return {};
  }
  if (received.status == ApplicationCompletionReceiveStatus::Closed) {
    return {ApplicationServicePollStatus::Closed, {}, {}};
  }
  if (!received.completion.has_value()) {
    return {ApplicationServicePollStatus::Empty,
            {},
            {ApplicationServiceErrorCode::InternalInvariant,
             "completion mailbox returned Ready without a completion",
             {}}};
  }
  return impl_->service_requests->resolve_completion(std::move(*received.completion));
}

DesktopApplicationCompletionDispatchResult
DesktopApplication::try_dispatch_service_completion() {
  auto received = try_receive_service_completion();
  DesktopApplicationCompletionDispatchResult result;
  result.status = received.status;
  if (received.error) {
    result.error = fail(DesktopApplicationErrorCode::ServiceRequestFailed,
                        DesktopApplicationStage::ServiceRequests,
                        received.error.message);
    result.error.service_error = std::move(received.error);
    return result;
  }
  if (received.status != ApplicationServicePollStatus::Ready) {
    return result;
  }
  if (!received.completion.has_value()) {
    result.error = fail(DesktopApplicationErrorCode::ServiceRequestFailed,
                        DesktopApplicationStage::ServiceRequests,
                        "service completion receive returned Ready without a completion");
    result.error.service_error = {
        ApplicationServiceErrorCode::InternalInvariant,
        result.error.message,
        {}};
    return result;
  }

  result.completion = std::move(received.completion);
  ScriptController *active_controller = controller();
  if (active_controller == nullptr ||
      !active_controller->has_service_completion_handler()) {
    return result;
  }
  result.dispatched = true;
  auto dispatched =
      active_controller->dispatch_service_completion(*result.completion);
  if (!dispatched) {
    result.error = fail(
        DesktopApplicationErrorCode::ControllerServiceCompletionFailed,
        DesktopApplicationStage::ControllerServiceCompletion,
        dispatched.error.message);
    result.error.controller_error = std::move(dispatched.error);
  }
  return result;
}

ApplicationServiceStatistics DesktopApplication::service_statistics() const noexcept {
  return impl_->service_requests->statistics();
}

bool DesktopApplication::is_owner_thread() const noexcept {
  return std::this_thread::get_id() == impl_->owner_thread;
}

DesktopApplicationResult DesktopApplication::request_close() {
  if (!is_owner_thread()) {
    return {fail(DesktopApplicationErrorCode::WrongThread, DesktopApplicationStage::Lifecycle,
                 "desktop application close request must run on its owner thread")};
  }
  if (impl_->state == DesktopApplicationState::Ready) {
    auto service_closed = impl_->service_requests->close();
    if (!service_closed) {
      auto error = fail(DesktopApplicationErrorCode::ServiceRequestFailed,
                        DesktopApplicationStage::ServiceRequests, service_closed.error.message);
      error.service_error = std::move(service_closed.error);
      return {std::move(error)};
    }
    auto closed = impl_->completion_mailbox->close();
    if (!closed) {
      auto error = fail(DesktopApplicationErrorCode::CompletionMailboxFailed,
                        DesktopApplicationStage::CompletionMailbox, closed.error.message);
      error.completion_error = std::move(closed.error);
      return {std::move(error)};
    }
    impl_->state = DesktopApplicationState::CloseRequested;
  }
  return {};
}

DesktopApplicationResult DesktopApplication::shutdown() {
  if (!is_owner_thread()) {
    return {fail(DesktopApplicationErrorCode::WrongThread, DesktopApplicationStage::Lifecycle,
                 "desktop application shutdown must run on its owner thread")};
  }
  if (impl_->state == DesktopApplicationState::Shutdown) {
    return {};
  }
  if (impl_->state != DesktopApplicationState::CloseRequested) {
    return {fail(DesktopApplicationErrorCode::InvalidState, DesktopApplicationStage::Lifecycle,
                 "desktop application shutdown requires a close request")};
  }

  ScriptController *controller = impl_->active->controller.get();
  if (controller == nullptr) {
    impl_->state = DesktopApplicationState::Shutdown;
    return {};
  }

  auto unmounted = controller->unmount();
  if (unmounted) {
    impl_->state = DesktopApplicationState::Shutdown;
    return {};
  }

  const bool cleanup_completed = controller->state() == ControllerState::Empty;
  if (cleanup_completed) {
    impl_->state = DesktopApplicationState::Shutdown;
  }
  auto error = fail(cleanup_completed ? DesktopApplicationErrorCode::ControllerUnmountFailed
                                      : DesktopApplicationErrorCode::InvalidState,
                    DesktopApplicationStage::ControllerUnmount, unmounted.error.message);
  error.controller_error = std::move(unmounted.error);
  return {std::move(error)};
}

DesktopApplicationResult DesktopApplication::dispatch_event(Event &event) {
  if (!is_owner_thread()) {
    return {fail(DesktopApplicationErrorCode::WrongThread, DesktopApplicationStage::ControllerEvent,
                 "desktop application event dispatch must run on its owner thread")};
  }
  if (impl_->state != DesktopApplicationState::Ready) {
    return {fail(DesktopApplicationErrorCode::InvalidState,
                 DesktopApplicationStage::ControllerEvent,
                 "desktop application event dispatch requires the ready state")};
  }

  try {
    if (impl_->active->event_bridge == nullptr) {
      impl_->active->box->dispatch_event(event);
      return {};
    }
    auto dispatched = impl_->active->event_bridge->dispatch(event);
    if (!dispatched) {
      auto error = fail(DesktopApplicationErrorCode::ControllerDispatchFailed,
                        DesktopApplicationStage::ControllerEvent, dispatched.error.message);
      error.controller_error = std::move(dispatched.error);
      return {std::move(error)};
    }
    return {};
  } catch (const std::exception &exception) {
    return {fail(DesktopApplicationErrorCode::EventDispatchFailed,
                 DesktopApplicationStage::ControllerEvent,
                 std::string("desktop event dispatch failed: ") + exception.what())};
  } catch (...) {
    return {fail(DesktopApplicationErrorCode::EventDispatchFailed,
                 DesktopApplicationStage::ControllerEvent,
                 "desktop event dispatch failed with an unknown exception")};
  }
}

DesktopApplicationResult DesktopApplication::frame(double delta_seconds) {
  if (!is_owner_thread()) {
    return {fail(DesktopApplicationErrorCode::WrongThread, DesktopApplicationStage::ControllerFrame,
                 "desktop application frame must run on its owner thread")};
  }
  if (impl_->state != DesktopApplicationState::Ready) {
    return {fail(DesktopApplicationErrorCode::InvalidState,
                 DesktopApplicationStage::ControllerFrame,
                 "desktop application frame requires the ready state")};
  }
  if (!std::isfinite(delta_seconds) || delta_seconds < 0.0) {
    return {fail(DesktopApplicationErrorCode::InvalidArgument,
                 DesktopApplicationStage::ControllerFrame,
                 "desktop application frame delta must be finite and non-negative")};
  }
  if (impl_->active->controller == nullptr) {
    return {};
  }

  // Animation results are targeted, not bubbling pointer events. Drain a
  // snapshot so mutations from one handler cannot re-enter this frame.
  auto& box = *impl_->active->box;
  auto& controller = *impl_->active->controller;
  for (auto& result : box.take_animation_events()) {
    const auto kind = result.cancelled ? UiEventKind::AnimationCancel : UiEventKind::AnimationEnd;
    if (!box.resolve_handle(result.target) ||
        !controller.has_active_event_binding(result.target.id, kind)) continue;
    ScriptEventSnapshot event;
    event.event = kind;
    event.target = event.current_target = result.target;
    event.timestamp_ms = box.time();
    event.text = std::move(result.token);
    auto delivery = controller.dispatch(event);
    if (!delivery) {
      auto error = fail(DesktopApplicationErrorCode::ControllerDispatchFailed,
                        DesktopApplicationStage::ControllerEvent, delivery.error.message);
      error.controller_error = std::move(delivery.error);
      return {std::move(error)};
    }
  }
  auto framed = controller.frame(delta_seconds);
  if (framed) {
    return {};
  }
  auto error = fail(DesktopApplicationErrorCode::ControllerFrameFailed,
                    DesktopApplicationStage::ControllerFrame, framed.error.message);
  error.controller_error = std::move(framed.error);
  return {std::move(error)};
}

DesktopApplicationResult DesktopApplication::reload(DesktopApplicationSources sources) {
  if (!is_owner_thread()) {
    return {fail(DesktopApplicationErrorCode::WrongThread, DesktopApplicationStage::Configuration,
                 "desktop application reload must run on its owner thread")};
  }
  if (impl_->state != DesktopApplicationState::Ready) {
    return {fail(DesktopApplicationErrorCode::InvalidState, DesktopApplicationStage::Configuration,
                 "desktop application reload requires the ready state")};
  }

  const auto current_generation = generation();
  if (current_generation == std::numeric_limits<std::uint64_t>::max()) {
    return {fail(DesktopApplicationErrorCode::GenerationExhausted,
                 DesktopApplicationStage::CompletionMailbox,
                 "desktop application completion generation exhausted")};
  }

  auto candidate = build_candidate(impl_->config, std::move(sources), impl_->command_engine.get());
  if (!candidate) {
    return {std::move(candidate.error)};
  }
  return impl_->publish_candidate(std::move(candidate.state));
}

DesktopApplicationResult DesktopApplication::recompose_scoped_xml_components(
    std::vector<DesktopScopedXmlComponent> components,
    std::vector<DesktopScopedBindingAlias> input_aliases) {
  if (!is_owner_thread()) {
    return {fail(DesktopApplicationErrorCode::WrongThread,
                 DesktopApplicationStage::Configuration,
                 "scoped component recomposition requires the application owner thread")};
  }
  if (impl_->state != DesktopApplicationState::Ready) {
    return {fail(DesktopApplicationErrorCode::InvalidState,
                 DesktopApplicationStage::Configuration,
                 "scoped component recomposition requires the ready state")};
  }
  if (generation() == std::numeric_limits<std::uint64_t>::max()) {
    return {fail(DesktopApplicationErrorCode::GenerationExhausted,
                 DesktopApplicationStage::CompletionMailbox,
                 "desktop application completion generation exhausted")};
  }

  try {
    // Build the proposed complete set in a private configuration. Existing
    // sources, declared typed inputs, registry, capabilities, command engine
    // and script factory remain unchanged; no running owner is mutated yet.
    ApplicationConfig proposed = impl_->config;
    proposed.scoped_components = std::move(components);
    proposed.scoped_binding_aliases = std::move(input_aliases);
    auto candidate = build_candidate(
        proposed, impl_->active->sources, impl_->command_engine.get());
    if (!candidate) {
      return {std::move(candidate.error)};
    }
    auto published = impl_->publish_candidate(std::move(candidate.state));
    if (!published) return published;

    // std::vector::swap (default allocator) is noexcept. Publication already
    // advanced the generation, and the stored definition now matches the new
    // active program. The previous composition stays in proposed and retires.
    impl_->config.scoped_components.swap(proposed.scoped_components);
    impl_->config.scoped_binding_aliases.swap(proposed.scoped_binding_aliases);
    return {};
  } catch (const std::exception &exception) {
    return {fail(DesktopApplicationErrorCode::CandidateBuildFailed,
                 DesktopApplicationStage::CandidateBuild,
                 std::string("scoped component candidate failed: ") +
                     exception.what())};
  } catch (...) {
    return {fail(DesktopApplicationErrorCode::CandidateBuildFailed,
                 DesktopApplicationStage::CandidateBuild,
                 "scoped component candidate failed unexpectedly")};
  }
}

DesktopApplicationResult DesktopApplication::retire_scoped_event_handlers(
    std::string_view scope) {
  if (!is_owner_thread()) {
    return {fail(DesktopApplicationErrorCode::WrongThread,
                 DesktopApplicationStage::ControllerEventRetirement,
                 "scoped event retirement requires the application owner thread")};
  }
  if (impl_->state != DesktopApplicationState::Ready) {
    return {fail(DesktopApplicationErrorCode::InvalidState,
                 DesktopApplicationStage::ControllerEventRetirement,
                 "scoped event retirement requires the ready state")};
  }
  if (impl_->active->controller && !impl_->active->event_bridge) {
    return {fail(DesktopApplicationErrorCode::InvalidState,
                 DesktopApplicationStage::ControllerEventRetirement,
                 "scoped event retirement has an incomplete script bridge")};
  }
  if (impl_->active->event_bridge &&
      impl_->active->event_bridge->is_dispatching()) {
    return {fail(DesktopApplicationErrorCode::InvalidState,
                 DesktopApplicationStage::ControllerEventRetirement,
                 "cannot retire scoped events during native event bubbling")};
  }
  const auto defined = std::find_if(
      impl_->config.scoped_components.begin(),
      impl_->config.scoped_components.end(),
      [scope](const DesktopScopedXmlComponent &component) {
        return std::string_view(component.scope) == scope;
      });
  if (defined == impl_->config.scoped_components.end()) {
    return {fail(DesktopApplicationErrorCode::InvalidConfiguration,
                 DesktopApplicationStage::ControllerEventRetirement,
                 "scoped event retirement requires a declared XML component scope")};
  }
  // A faulted/unmounted Controller must continue to report its OWN typed
  // lifecycle error. The later topology preflight rejects the same state,
  // but cannot replace ControllerErrorCode::InvalidState with a generic
  // application error: real callers rely on the nested fault contract.
  // The Controller public API refuses before touching its route table.
  if (impl_->active->controller &&
      impl_->active->controller->state() != ControllerState::Mounted) {
    auto refused = impl_->active->controller->retire_scoped_event_handlers(scope);
    if (refused) {
      return {fail(DesktopApplicationErrorCode::InvalidState,
                   DesktopApplicationStage::ControllerEventRetirement,
                   "controller unexpectedly accepted route retirement outside Mounted")};
    }
    auto error = fail(DesktopApplicationErrorCode::ControllerEventRetirementFailed,
                      DesktopApplicationStage::ControllerEventRetirement,
                      refused.error.message);
    error.controller_error = std::move(refused.error);
    return {std::move(error)};
  }
  // The exact compiler ledger, including anonymous/Widget roots, must
  // still match the currently mounted Box before any route marker is staged.
  const auto topology = inspect_scoped_component_topology(scope);
  if (!topology) {
    auto error = topology.error;
    error.stage = DesktopApplicationStage::ControllerEventRetirement;
    return {std::move(error)};
  }
  if (!impl_->active->controller) {
    // With no script module there can be NO active script route or producer.
    // Retiring an eventless scope is vacuously true, without a fake callback
    // or a second application-owned retirement marker.
    if (topology.compiled_event_nodes != 0) {
      return {fail(DesktopApplicationErrorCode::InvalidState,
                   DesktopApplicationStage::ControllerEventRetirement,
                   "scriptless component unexpectedly owns event routes")};
    }
    return {};
  }
  auto retired = impl_->active->controller->retire_scoped_event_handlers_impl(
      scope, topology.compiled_event_nodes == 0);
  if (!retired) {
    auto error = fail(DesktopApplicationErrorCode::ControllerEventRetirementFailed,
                      DesktopApplicationStage::ControllerEventRetirement,
                      retired.error.message);
    error.controller_error = std::move(retired.error);
    return {std::move(error)};
  }
  return {};
}

DesktopApplicationScopedServiceQuiesceResult
DesktopApplication::quiesce_retired_scoped_service_requests(std::string_view scope) {
  const auto fail_result = [](DesktopApplicationErrorCode code,
                              std::string message) {
    return DesktopApplicationScopedServiceQuiesceResult{
        0, 0, fail(code, DesktopApplicationStage::ServiceRequests,
                   std::move(message))};
  };
  if (!is_owner_thread()) {
    return fail_result(DesktopApplicationErrorCode::WrongThread,
                       "scoped service quiescence requires the application owner thread");
  }
  if (impl_->state != DesktopApplicationState::Ready) {
    return fail_result(DesktopApplicationErrorCode::InvalidState,
                       "scoped service quiescence requires a ready application");
  }
  if (impl_->active->controller && !impl_->active->event_bridge) {
    return fail_result(DesktopApplicationErrorCode::InvalidState,
                       "scoped service quiescence has an incomplete script bridge");
  }
  if ((impl_->active->event_bridge &&
       impl_->active->event_bridge->is_dispatching()) ||
      (impl_->active->controller &&
       impl_->active->controller->state() != ControllerState::Mounted)) {
    return fail_result(DesktopApplicationErrorCode::InvalidState,
                       "scoped service quiescence rejects active native/script callbacks");
  }
  const auto defined = std::find_if(
      impl_->config.scoped_components.begin(),
      impl_->config.scoped_components.end(),
      [scope](const DesktopScopedXmlComponent &component) {
        return std::string_view(component.scope) == scope;
      });
  if (defined == impl_->config.scoped_components.end()) {
    return fail_result(DesktopApplicationErrorCode::InvalidConfiguration,
                       "scoped service quiescence requires a declared XML component scope");
  }
  // A still-routable script event could emit a rejected command after the
  // queue gate closes and fault the WHOLE shared ScriptController. Refuse to
  // quiesce until the sole active controller records full route retirement.
  if (impl_->active->controller) {
    if (!impl_->active->controller->is_scoped_event_route_retired(scope)) {
      return fail_result(DesktopApplicationErrorCode::InvalidState,
                         "retire scoped script event routes before service quiescence");
    }
  } else {
    // No ScriptController means no routes to retire, but still require
    // compiler/Box proof for the exact eventless scope.
    const auto topology = inspect_scoped_component_topology(scope);
    if (!topology || topology.compiled_event_nodes != 0) {
      return fail_result(DesktopApplicationErrorCode::InvalidState,
                         "scriptless scoped service quiescence requires a live eventless owner");
    }
  }
  auto quiesced = impl_->service_requests->quiesce_scope_requests(scope);
  if (!quiesced) {
    auto error = fail(DesktopApplicationErrorCode::ServiceRequestFailed,
                      DesktopApplicationStage::ServiceRequests,
                      quiesced.error.message);
    error.service_error = std::move(quiesced.error);
    return {0, 0, std::move(error)};
  }
  return {quiesced.cancelled_published, quiesced.suppressed_in_flight, {}};
}

DesktopApplicationScopedServiceDrainSnapshot
DesktopApplication::inspect_scoped_service_drain(std::string_view scope) const {
  const auto fail_result = [](DesktopApplicationErrorCode code,
                              std::string message) {
    DesktopApplicationScopedServiceDrainSnapshot result;
    result.error = fail(code, DesktopApplicationStage::ServiceRequests,
                        std::move(message));
    return result;
  };
  if (!is_owner_thread()) {
    return fail_result(DesktopApplicationErrorCode::WrongThread,
                       "scoped service drain inspection requires the owner thread");
  }
  if (impl_->state != DesktopApplicationState::Ready) {
    return fail_result(DesktopApplicationErrorCode::InvalidState,
                       "scoped service drain inspection requires a ready application");
  }
  if (impl_->active->controller && !impl_->active->event_bridge) {
    return fail_result(DesktopApplicationErrorCode::InvalidState,
                       "scoped service drain inspection has an incomplete script bridge");
  }
  if ((impl_->active->event_bridge &&
       impl_->active->event_bridge->is_dispatching()) ||
      (impl_->active->controller &&
       impl_->active->controller->state() != ControllerState::Mounted)) {
    return fail_result(DesktopApplicationErrorCode::InvalidState,
                       "scoped service drain inspection rejects active native/script callbacks");
  }
  const auto defined = std::find_if(
      impl_->config.scoped_components.begin(),
      impl_->config.scoped_components.end(),
      [scope](const DesktopScopedXmlComponent &component) {
        return std::string_view(component.scope) == scope;
      });
  if (defined == impl_->config.scoped_components.end()) {
    return fail_result(DesktopApplicationErrorCode::InvalidConfiguration,
                       "scoped service drain inspection requires a declared XML component scope");
  }
  const auto topology = inspect_scoped_component_topology(scope);
  if (!topology) {
    DesktopApplicationScopedServiceDrainSnapshot result;
    result.error = topology.error;
    result.error.stage = DesktopApplicationStage::ServiceRequests;
    return result;
  }
  if (!impl_->active->controller && topology.compiled_event_nodes != 0) {
    return fail_result(DesktopApplicationErrorCode::InvalidState,
                       "scriptless scoped service drain has unexpected event routes");
  }
  auto leases = impl_->service_requests->inspect_scope_leases(scope);
  if (!leases) {
    DesktopApplicationScopedServiceDrainSnapshot result;
    result.error = fail(DesktopApplicationErrorCode::ServiceRequestFailed,
                        DesktopApplicationStage::ServiceRequests,
                        leases.error.message);
    result.error.service_error = std::move(leases.error);
    return result;
  }
  DesktopApplicationScopedServiceDrainSnapshot result;
  result.event_routes_retired =
      !impl_->active->controller ||
      impl_->active->controller->is_scoped_event_route_retired(scope);
  result.admission_quiesced = leases.quiesced;
  result.reserved = leases.reserved;
  result.published = leases.published;
  result.in_flight = leases.in_flight;
  return result;
}

DesktopApplicationScopedResourceJoinResult DesktopApplication::join_scoped_service_resources(
    std::string_view scope, std::chrono::milliseconds timeout) {
  const auto fail_result = [](DesktopApplicationErrorCode code, std::string message) {
    return DesktopApplicationScopedResourceJoinResult{
        0, 0, fail(code, DesktopApplicationStage::ServiceRequests, std::move(message))};
  };
  if (!is_owner_thread()) {
    return fail_result(DesktopApplicationErrorCode::WrongThread,
                       "scoped resource join requires the application owner thread");
  }
  if (timeout < std::chrono::milliseconds::zero()) {
    return fail_result(DesktopApplicationErrorCode::InvalidConfiguration,
                       "scoped resource join timeout must be nonnegative");
  }
  if (impl_->joining_scoped_resources) {
    return fail_result(DesktopApplicationErrorCode::InvalidState,
                       "scoped resource join rejects reentrant calls");
  }
  auto drain = inspect_scoped_service_drain(scope);
  if (!drain) return {0, 0, std::move(drain.error)};
  if (!drain.queue_drained()) {
    return fail_result(DesktopApplicationErrorCode::InvalidState,
                       "scoped resource join requires a retired and drained service queue");
  }

  struct JoinGuard {
    bool &active;
    ~JoinGuard() { active = false; }
  };
  impl_->joining_scoped_resources = true;
  const JoinGuard guard{impl_->joining_scoped_resources};
  const auto before_generation = generation();
  try {
    // A provider may synchronously reload the application, invalidating an
    // input view into the old generation and the old admission proof.
    const std::string owned_scope(scope);
    auto joined = impl_->service_requests->join_scoped_resources(owned_scope, timeout);
    if (!joined) {
      auto error = fail(DesktopApplicationErrorCode::ServiceRegistryFailed,
                        DesktopApplicationStage::ServiceRegistry, joined.error.message);
      error.registry_error = std::move(joined.error);
      return {0, 0, std::move(error)};
    }
    if (generation() != before_generation ||
        !inspect_scoped_service_drain(owned_scope).queue_drained()) {
      return fail_result(DesktopApplicationErrorCode::InvalidState,
                         "scope changed while joining service resources");
    }
    return {before_generation, joined.joined_endpoints, {}};
  } catch (const std::bad_alloc &) {
    return fail_result(DesktopApplicationErrorCode::ServiceRequestFailed,
                       "scoped resource join allocation failed");
  }
}

DesktopApplicationBuilder::DesktopApplicationBuilder(gUIkits::graphics::Renderer *renderer)
    : impl_(std::make_unique<Impl>(renderer)) {}

DesktopApplicationBuilder::~DesktopApplicationBuilder() = default;

DesktopApplicationBuilder::DesktopApplicationBuilder(DesktopApplicationBuilder &&) noexcept =
    default;

DesktopApplicationBuilder &
DesktopApplicationBuilder::operator=(DesktopApplicationBuilder &&) noexcept = default;

DesktopApplicationBuilder &DesktopApplicationBuilder::xml_entry(std::string source) {
  impl_->sources.ui = std::move(source);
  return *this;
}

DesktopApplicationBuilder &DesktopApplicationBuilder::xml_module_source(
    std::string source_key, std::string xml) {
  impl_->sources.xml_modules.push_back({std::move(source_key), std::move(xml)});
  return *this;
}

DesktopApplicationBuilder &DesktopApplicationBuilder::xml_module_sha256_provider(
    UiXmlSha256Provider provider) {
  impl_->config.xml_sha256_provider = provider;
  return *this;
}

DesktopApplicationBuilder &
DesktopApplicationBuilder::scoped_xml_component(
    std::string scope, std::string host_id, std::string source) {
  impl_->config.scoped_components.push_back(
      {std::move(scope), std::move(host_id), std::move(source)});
  return *this;
}

DesktopApplicationBuilder &
DesktopApplicationBuilder::scoped_binding_alias(
    std::string scope, std::string local_name, std::string application_name) {
  impl_->config.scoped_binding_aliases.push_back(
      {std::move(scope), std::move(local_name), std::move(application_name)});
  return *this;
}

DesktopApplicationBuilder &
DesktopApplicationBuilder::binding_input_string(std::string name,
                                                  std::string value) {
  impl_->config.binding_inputs.push_back(
      {std::move(name), std::move(value)});
  return *this;
}

DesktopApplicationBuilder &
DesktopApplicationBuilder::binding_input_bool(std::string name, bool value) {
  impl_->config.binding_inputs.push_back({std::move(name), value});
  return *this;
}

DesktopApplicationBuilder &
DesktopApplicationBuilder::binding_input_number(std::string name, double value) {
  impl_->config.binding_inputs.push_back({std::move(name), value});
  return *this;
}

DesktopApplicationBuilder &
DesktopApplicationBuilder::binding_input_list(std::string name, UiListModel value) {
  impl_->config.binding_inputs.push_back({std::move(name), std::move(value)});
  return *this;
}

DesktopApplicationBuilder &DesktopApplicationBuilder::css_entry(std::string source) {
  if (!source.empty()) {
    impl_->sources.css.push_back(std::move(source));
  }
  return *this;
}

DesktopApplicationBuilder &DesktopApplicationBuilder::style_layer(StyleLayerSpec layer) {
  if (!layer.empty()) {
    impl_->sources.style_layers.push_back(std::move(layer));
  }
  return *this;
}

DesktopApplicationBuilder &DesktopApplicationBuilder::script(std::string source,
                                                             ScriptModuleFactory factory,
                                                             std::string module_name) {
  impl_->config.script_enabled = true;
  impl_->config.script_factory = std::move(factory);
  impl_->sources.script = std::move(source);
  impl_->sources.script_module_name = std::move(module_name);
  return *this;
}

DesktopApplicationBuilder &DesktopApplicationBuilder::renderer(gUIkits::graphics::Renderer *renderer) noexcept {
  if (impl_) {
    impl_->config.renderer = renderer;
  }
  return *this;
}

DesktopApplicationBuilder &DesktopApplicationBuilder::box_options(BoxOptions options) {
  impl_->config.box_options = std::move(options);
  return *this;
}

DesktopApplicationBuilder &DesktopApplicationBuilder::clipboard_port(clipboard::Port port) {
  impl_->config.box_options.clipboard = port;
  return *this;
}

DesktopApplicationBuilder &DesktopApplicationBuilder::limits(DesktopApplicationLimits limits) {
  impl_->config.limits = std::move(limits);
  return *this;
}

DesktopApplicationBuilder &DesktopApplicationBuilder::completion_wakeup(
    ApplicationCompletionWakeup wakeup) noexcept {
  if (impl_) {
    impl_->config.completion_wakeup = wakeup;
  }
  return *this;
}

DesktopApplicationBuilder &DesktopApplicationBuilder::widget_registry(WidgetRegistry registry) {
  impl_->config.registry = std::move(registry);
  return *this;
}

DesktopApplicationBuilder &DesktopApplicationBuilder::services(
    std::shared_ptr<const ApplicationServiceRegistry> registry,
    ApplicationCapabilityManifest manifest) {
  impl_->service_registry = std::move(registry);
  impl_->capability_manifest = std::move(manifest);
  return *this;
}

DesktopApplicationBuildResult DesktopApplicationBuilder::build() const {
  if (!impl_) {
    return {{},
            fail(DesktopApplicationErrorCode::InvalidConfiguration,
                 DesktopApplicationStage::Configuration,
                 "moved-from desktop application builder cannot build")};
  }

  std::shared_ptr<const ApplicationServiceRegistry> service_registry =
      impl_->service_registry;
  if (!service_registry) {
    try {
      ApplicationServiceRegistryBuilder registry_builder;
      auto empty_registry = registry_builder.build();
      if (!empty_registry) {
        auto error = fail(DesktopApplicationErrorCode::ServiceRegistryFailed,
                          DesktopApplicationStage::ServiceRegistry,
                          empty_registry.error.message);
        error.registry_error = std::move(empty_registry.error);
        return {{}, std::move(error)};
      }
      service_registry = std::move(empty_registry.registry);
    } catch (const std::bad_alloc &) {
      auto error = fail(DesktopApplicationErrorCode::ServiceRegistryFailed,
                        DesktopApplicationStage::ServiceRegistry,
                        "empty service registry allocation failed");
      error.registry_error = {
          ApplicationServiceRegistryErrorCode::AllocationFailed, {}, {},
          error.message};
      return {{}, std::move(error)};
    } catch (...) {
      auto error = fail(DesktopApplicationErrorCode::ServiceRegistryFailed,
                        DesktopApplicationStage::ServiceRegistry,
                        "empty service registry construction failed");
      error.registry_error = {
          ApplicationServiceRegistryErrorCode::InternalInvariant, {}, {},
          error.message};
      return {{}, std::move(error)};
    }
  }
  auto manifest_validation =
      service_registry->validate_manifest(impl_->capability_manifest);
  if (!manifest_validation) {
    auto error = fail(DesktopApplicationErrorCode::ServiceRegistryFailed,
                      DesktopApplicationStage::ServiceRegistry,
                      manifest_validation.error.message);
    error.registry_error = std::move(manifest_validation.error);
    return {{}, std::move(error)};
  }

  auto completion_mailbox =
      ApplicationCompletionMailbox::create(1, impl_->config.limits.completion,
                                           impl_->config.completion_wakeup);
  if (!completion_mailbox) {
    auto error = fail(DesktopApplicationErrorCode::CompletionMailboxFailed,
                      DesktopApplicationStage::CompletionMailbox, completion_mailbox.error.message);
    error.completion_error = std::move(completion_mailbox.error);
    return {{}, std::move(error)};
  }

  auto service_requests =
      ApplicationServiceRequestQueue::create(
          1, impl_->config.limits.service_requests, std::move(service_registry),
          impl_->capability_manifest);
  if (!service_requests) {
    auto error = fail(DesktopApplicationErrorCode::ServiceRequestFailed,
                      DesktopApplicationStage::ServiceRequests, service_requests.error.message);
    error.service_error = std::move(service_requests.error);
    return {{}, std::move(error)};
  }

  std::unique_ptr<ApplicationCommandEngine> command_engine;
  try {
    command_engine = std::make_unique<ApplicationCommandEngine>(*service_requests.queue);
  } catch (const std::bad_alloc &) {
    auto error =
        fail(DesktopApplicationErrorCode::ServiceRequestFailed,
             DesktopApplicationStage::ServiceRequests, "service command engine allocation failed");
    error.service_error = {ApplicationServiceErrorCode::AllocationFailed, error.message, {}};
    return {{}, std::move(error)};
  }

  auto candidate = build_candidate(impl_->config, impl_->sources, command_engine.get());
  if (!candidate) {
    return {{}, std::move(candidate.error)};
  }

  try {
    auto application_impl = std::make_unique<DesktopApplication::Impl>();
    application_impl->config = impl_->config;
    application_impl->completion_mailbox = std::move(completion_mailbox.mailbox);
    application_impl->service_requests = std::move(service_requests.queue);
    application_impl->command_engine = std::move(command_engine);
    application_impl->active = std::move(candidate.state);
    application_impl->owner_thread = std::this_thread::get_id();
    return {
        std::unique_ptr<DesktopApplication>(new DesktopApplication(std::move(application_impl))),
        {}};
  } catch (const std::exception &exception) {
    return {{},
            fail(DesktopApplicationErrorCode::CandidateBuildFailed,
                 DesktopApplicationStage::CandidateBuild,
                 std::string("desktop application publication failed: ") + exception.what())};
  } catch (...) {
    return {{},
            fail(DesktopApplicationErrorCode::CandidateBuildFailed,
                 DesktopApplicationStage::CandidateBuild,
                 "desktop application publication failed with an unknown exception")};
  }
}

} // namespace gUIkits
