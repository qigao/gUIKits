#pragma once

#include <gUIkits/export.h>

#include "gUIkits/application_command.h"
#include "gUIkits/application_service.h"
#include "gUIkits/event.h"
#include "gUIkits/mutation.h"
#include "gUIkits/ui_document.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gUIkits {

enum class ControllerState {
  Empty,
  Compiled,
  Mounted,
  Dispatching,
  Faulted,
  Unmounting,
};

struct ScriptExportHandle {
  std::uint64_t value = 0;

  explicit operator bool() const noexcept { return value != 0; }
};

enum class ScriptModuleErrorCode {
  None,
  InvalidExport,
  CompileFailure,
  RuntimeFailure,
  Timeout,
  Interrupted,
  ResourceLimitExceeded,
};

struct ScriptModuleError {
  ScriptModuleErrorCode code = ScriptModuleErrorCode::None;
  std::string message;

  explicit operator bool() const noexcept { return code != ScriptModuleErrorCode::None; }
};

struct ScriptResolveResult {
  std::optional<ScriptExportHandle> handle;
  ScriptModuleError error;

  explicit operator bool() const noexcept { return !static_cast<bool>(error); }
};

/// Pointer-free, value-semantic event passed across the script boundary.
struct ScriptEventSnapshot {
  UiEventKind event = UiEventKind::Click;
  /// Original routed event target.
  UiHandle target;
  /// Element whose compiled handler is being invoked. Equals target for a
  /// target handler and names each ancestor in turn during bubbling.
  UiHandle current_target;
  double x = 0.0;
  double y = 0.0;
  double delta_x = 0.0;
  double delta_y = 0.0;
  std::int32_t button = 0;
  std::int32_t key = 0;
  std::int32_t native_scancode = -1;
  std::string key_name;
  std::string shifted_key_name;
  std::uint32_t base_layout_key = 0;
  std::uint64_t key_input_id = 0;
  bool composition_observed = false;
  bool repeat = false;
  std::int32_t modifiers = 0;
  std::string text;
  std::string composition_text;
  std::optional<std::size_t> composition_caret;
  std::vector<CompositionClause> composition_clauses;
  double timestamp_ms = 0.0;
  bool handled = false;
  bool propagate = true;
  std::optional<UiActivatedItem> item;
};

enum class ScriptCallbackKind {
  Mount,
  Event,
  Frame,
  Unmount,
  ServiceCompletion,
};

struct ScriptCallContext {
  ScriptCallbackKind callback = ScriptCallbackKind::Event;
  /// Borrowed only for the duration of IScriptModule::call().
  const ScriptEventSnapshot *event = nullptr;
  double delta_seconds = 0.0;
  /// Borrowed only for a synchronous ServiceCompletion call.
  const ApplicationServiceCompletion *service_completion = nullptr;
};

struct ScriptCallResult {
  ScriptModuleError error;
  UiMutationBatch mutations{};
  ApplicationCommandBatch commands{};

  explicit operator bool() const noexcept { return !static_cast<bool>(error); }
};

/// Script runtime strategy used by ScriptController.
///
/// Implementations own their runtime/module context. Both methods are called
/// only on the controller's owner thread. A missing export is represented by a
/// successful ScriptResolveResult with an empty handle.
class IScriptModule {
public:
  virtual ~IScriptModule() = default;

  virtual ScriptResolveResult resolve_export(std::string_view name,
                                             ScriptCallbackKind callback) = 0;
  virtual ScriptCallResult call(ScriptExportHandle handle, const ScriptCallContext &context) = 0;
};

struct ControllerLimits {
  std::size_t max_element_id_bytes = 256;
  std::size_t max_event_text_bytes = 4096;
  std::size_t max_composition_text_bytes = 4096;
  std::size_t max_service_payload_bytes =
      ApplicationCompletionLimits::kDefaultMaxPayloadBytes;
  std::size_t max_service_error_code_bytes =
      ApplicationCompletionLimits::kDefaultMaxErrorCodeBytes;
  std::size_t max_service_error_message_bytes =
      ApplicationCompletionLimits::kDefaultMaxErrorMessageBytes;
  std::size_t max_service_total_string_bytes =
      ApplicationCompletionLimits::kDefaultMaxTotalStringBytes;
};

enum class ControllerErrorCode {
  None,
  InvalidState,
  InvalidArgument,
  WrongThread,
  ModuleResolutionFailed,
  MissingHandlerExport,
  ModuleCallFailed,
  ControllerFaulted,
  EventLimitExceeded,
  MutationFailed,
  CommandFailed,
  InternalInvariant,
  CompletionLimitExceeded,
  EventRetirementFailed,
};

enum class ControllerStage {
  None,
  Load,
  Mount,
  Event,
  Frame,
  Unmount,
  ServiceCompletion,
  EventRetirement,
};

struct ControllerError {
  ControllerErrorCode code = ControllerErrorCode::None;
  ControllerStage stage = ControllerStage::None;
  std::string message;
  std::string element_id;
  std::string handler;
  UiEventKind event = UiEventKind::Click;
  SourceSpan source;
  ScriptModuleError module_error;
  MutationError mutation_error;
  ApplicationCommandError command_error;

  explicit operator bool() const noexcept { return code != ControllerErrorCode::None; }
};

struct ControllerResult {
  ControllerError error;

  explicit operator bool() const noexcept { return !static_cast<bool>(error); }
};

/// Non-owning effect engines used by callback result processing.
struct ControllerEffects {
  UiMutationEngine *mutations = nullptr;
  ApplicationCommandEngine *commands = nullptr;
};

/// UI-thread-owned lifecycle coordinator for one compiled script module.
class GUIKITS_API ScriptController final {
public:
  /// Creates an empty controller owned by the calling thread.
  ///
  /// @param limits Hard byte limits checked before script dispatch.
  explicit ScriptController(ControllerLimits limits = {});
  /// Creates an empty controller using a non-owning mutation engine.
  ///
  /// @param mutation_engine Must outlive this controller and share its owner
  ///        thread. Callback batches are normalized and committed through it.
  /// @param limits Hard byte limits checked before script dispatch.
  ScriptController(UiMutationEngine &mutation_engine, ControllerLimits limits = {});
  /// Creates an empty controller with independently optional UI and
  /// application-command effect engines. Every non-null engine must outlive
  /// the controller and share its owner thread.
  ScriptController(ControllerEffects effects, ControllerLimits limits = {});
  ~ScriptController();

  ScriptController(const ScriptController &) = delete;
  ScriptController &operator=(const ScriptController &) = delete;
  ScriptController(ScriptController &&) = delete;
  ScriptController &operator=(ScriptController &&) = delete;

  /// Resolves lifecycle and compiled event exports into a detached candidate.
  ///
  /// @param module Runtime module whose ownership is transferred to this call.
  /// @param program Immutable handler table retained on success.
  /// @return Success in Compiled state, or a source-located load error while
  ///         leaving the controller Empty. A failed call destroys module.
  ControllerResult load(std::unique_ptr<IScriptModule> module,
                        std::shared_ptr<const CompiledUiProgram> program);
  /// Calls optional on_mount and transitions Compiled to Mounted.
  /// @return ModuleCallFailed and Faulted when the callback fails.
  ControllerResult mount();
  /// Dispatches one bounded snapshot to its pre-resolved event export.
  /// @return Success for an unbound event; otherwise a structured state,
  ///         limit, or module error. A module error transitions to Faulted.
  ControllerResult dispatch(const ScriptEventSnapshot &event);

  /// Atomically retire the pre-resolved event routes with compiled IDs of
  /// the exact form "scope::local_id". The immutable CompiledUiProgram,
  /// Element tree, Bindings and script module remain unchanged. Requires a
  /// mounted idle owner-thread controller and a compiler-valid ASCII scope.
  /// A repeated retirement is idempotent until the next controller lifetime.
  /// This does NOT cancel service requests or unmount script components.
  ControllerResult retire_scoped_event_handlers(std::string_view scope);

  /// Query the controller's ACTIVE event routing table, which can differ from
  /// the immutable compiler definition after a scoped event retirement.
  bool has_active_event_binding(std::string_view element_id,
                                UiEventKind event) const noexcept;

  /// Owner-thread query against the SAME active controller retirement markers.
  /// Does not re-resolve the immutable program or retain new per-scope owners.
  bool is_scoped_event_route_retired(std::string_view scope) const noexcept;

  /// Dispatches one resolved application-service completion to the optional
  /// pre-resolved `on_service_completion` export.
  /// @return Success without a module call when the export is absent.
  ControllerResult
  dispatch_service_completion(const ApplicationServiceCompletion &completion);
  /// Calls optional on_frame with a finite, non-negative delta.
  /// @return Success without a module call when on_frame is absent.
  ControllerResult frame(double delta_seconds);
  /// Stops callbacks, calls optional on_unmount, and releases owned state.
  /// @return A callback error if on_unmount fails; cleanup still completes.
  ControllerResult unmount();

  /// Returns the current lifecycle state; call only on the owner thread.
  ControllerState state() const noexcept;
  /// Retains the immutable program, or returns null while Empty.
  std::shared_ptr<const CompiledUiProgram> program() const noexcept;
  /// Reports whether `on_service_completion` was resolved during load.
  bool has_service_completion_handler() const noexcept;

private:
  friend class DesktopApplication;
  // Only DesktopApplication may attest to a zero-route scope after validating
  // the compiler-authored ownership ledger against the mounted Box. The
  // public Controller route API continues to reject unknown/empty scopes.
  ControllerResult retire_scoped_event_handlers_impl(
      std::string_view scope, bool compiler_validated_eventless);
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace gUIkits
