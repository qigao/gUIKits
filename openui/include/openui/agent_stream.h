#pragma once

#include <gUIkits/components/markdown_widget.h>
#include <openui/protocol.h>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace openui {

namespace detail {
struct OpenUIFence;
struct NativeSignature;
// Public component name -> immutable built-in declaration.
using NativeComponents = std::map<std::string, const NativeSignature*, std::less<>>;
}

enum class AgentProtocol { DisplayV1, InteractiveV2, OpenUI, OpenUIMarkdown, OpenUIMessage };

enum class AgentKind {
  Card, Label, Badge, Progress, Table, List, Tree, Row, Column, Grid, Tabs, Accordion,
  Button, Input, Select, Checkbox, Form, Chart, TextArea, RichText, Image, Separator, FieldGroup, Diagram
};

struct AgentPanel {
  std::string key, title;
};

struct AgentItem {
  std::string key, text;
  std::vector<AgentItem> children;
  bool operator==(const AgentItem& rhs) const {
    return key == rhs.key && text == rhs.text && children == rhs.children;
  }
};

// Children are indices into the same snapshot, including anonymous controls.
// Tabs and accordions have one panel descriptor per child.
struct AgentControl {
  AgentKind kind;
  std::string id, text, color; // text also holds card title or progress label
  double value = 0;
  std::vector<std::size_t> children;
  std::vector<AgentPanel> panels;
  std::size_t grid_columns = 0;
  std::vector<std::string> columns;
  std::vector<std::vector<std::string>> rows;
  std::vector<AgentItem> items;
  // OpenUI fields mirror a $variable or a form-local value.
  std::string initial_value, placeholder, submit;
  std::string binding;
  bool checked = false;
  bool diagram_draft = false; // Only complete lines of an unfinished diagram call.
  bool unresolved_children = false; // Empty panel or panel group waiting for a definition.
  std::vector<OpenUIAction> actions;
  std::optional<OpenUIControlInfo> openui_info;
  // Nested Markdown is display-only. Images use a host-approved lookup key.
  gUIkits::MarkdownWidget::Document rich_text;
  std::string image_key;
  // Diagram source is in text. Only the registered component selects the language.
  std::string diagram_language;
  bool is_plot() const { return kind == AgentKind::Chart || kind == AgentKind::Diagram; }
};

enum class AgentBlockState { Pending, Preview, Committed, Error, Cancelled };

struct AgentBlock {
  std::size_t block; // top-level Markdown block, zero based
  AgentBlockState state = AgentBlockState::Pending;
  std::size_t target = std::string::npos;
  bool creates = false; // operations update target without adding another view
  std::string error;
};

struct AgentSnapshot {
  gUIkits::MarkdownWidget::Document document;
  std::vector<AgentBlock> blocks;
  std::vector<std::shared_ptr<const AgentControl>> controls;
  // Host-reviewed proposals only. Parsing never executes a tool.
  std::vector<OpenUIRequest> requests;
  std::optional<OpenUIEffect> pending_effect;
  std::vector<std::string> diagnostics;
  std::vector<OpenUIDiagnostic> openui_diagnostics;
  bool openui() const { return openui_; }
  OPENUI_API const AgentControl* find(std::string_view id) const;
  std::uint64_t generation() const { return generation_; }
  std::uint64_t revision() const { return revision_; }
  bool closed() const { return closed_; }
  bool cancelled() const { return cancelled_; }

private:
  friend class AgentStreamSession;
  AgentSnapshot() = default;
  AgentSnapshot(const AgentSnapshot&) = default;
  std::uint64_t generation_ = 0, revision_ = 0;
  bool closed_ = false, cancelled_ = false, openui_ = false;
};

enum class AgentAppend { Accepted, Duplicate, Gap, Conflict, CapacityExceeded, Closed };

// One instance per message generation. Serialize calls on one owner (which
// may be a worker). Only immutable snapshots cross to a different thread.
class AgentStreamSession {
public:
  OPENUI_API AgentStreamSession();
  explicit OPENUI_API AgentStreamSession(AgentProtocol protocol);
  OPENUI_API ~AgentStreamSession();
  AgentStreamSession(const AgentStreamSession&) = delete;
  AgentStreamSession& operator=(const AgentStreamSession&) = delete;
  OPENUI_API AgentAppend append(std::size_t offset, std::string_view bytes);
  // Original transport bytes and the current program for the next model turn.
  const std::string& source() const { return source_; }
  const std::string& openui_content() const {
    return protocol_ == AgentProtocol::OpenUI && message_content_.empty() ? source_ : message_content_;
  }
  std::uint64_t generation() const { return generation_; }
  bool closed() const { return closed_; }
  // Coalesce chunks before parsing. False leaves the last usable snapshot
  // in place. Invalid individual commands instead become Error blocks.
  OPENUI_API bool flush();
  OPENUI_API bool finish();
  OPENUI_API void cancel();
  // Select the component signatures before registration or the first chunk.
  OPENUI_API bool set_openui_library(OpenUILibrary library);
  // Same preset as openui::Stream. ReactUI plus Chart, Mermaid, Graphviz,
  // Infographic, Badge, Progress and, for raw programs and messages, Checkbox.
  OPENUI_API bool use_standard_openui_library();
  OpenUILibrary openui_library() const { return library_; }
  // Opt a ReactUI session into a native component before the first byte.
  // The optional alias is its name in OpenUI Lang. Existing names stay reserved.
  OPENUI_API bool register_openui_native_component(std::string_view component, std::string_view alias = {});
  // Register trusted, pure synchronous functions before receiving any raw
  // OpenUI bytes. They may run repeatedly, including during previews.
  OPENUI_API bool register_openui_function(OpenUIFunction function);
  OPENUI_API bool register_openui_action(OpenUIActionDefinition action);
  // Opt in before streaming. @OpenUrl only offers an untrusted URL to the host.
  OPENUI_API bool enable_openui_url_events(bool enable = true);
  OPENUI_API std::string openui_library_schema() const;
  OPENUI_API std::string openui_system_prompt(bool edit = false) const;
  // Save the program, explicit $state overrides and edited local fields. Restoration is
  // opt-in on a fresh raw OpenUI session. Streaming never applies context.
  OPENUI_API std::optional<std::string> save_openui_message(const AgentSnapshot& basis,
      OpenUIAttributes attributes = {}, OpenUIStateFormat format = OpenUIStateFormat::FormState) const;
  OPENUI_API bool restore_openui_message(std::string_view stored);
  OPENUI_API bool apply_openui_patch(const AgentSnapshot& basis, std::string_view patch);
  // OpenUI programs only, after finish(). A stale snapshot cannot update a newer
  // response. Values are JSON data, never parsed as OpenUI expressions.
  OPENUI_API bool set_openui_state(const AgentSnapshot& basis, std::string_view variable, std::string_view json);
  OPENUI_API bool edit_openui_fields(const AgentSnapshot& basis, const std::vector<OpenUIField>& edits);
  OPENUI_API bool resolve_openui(const AgentSnapshot& basis, std::string_view request, std::string_view json);
  // Opt-in scheduling. Polling returns proposals only, never performs I/O.
  // Host checks the tool and arguments for each read, then returns JSON or
  // nullopt for a declined/failed call. Mutation is never scheduled.
  using QueryClock = std::chrono::steady_clock;
  OPENUI_API std::vector<OpenUIQueryCall> poll_openui_queries(QueryClock::time_point now = QueryClock::now());
  // min() means immediately. No time means idle or waiting for a reply.
  OPENUI_API std::optional<QueryClock::time_point> next_openui_refresh() const;
  // Explicit retry/refresh, including a one-shot read. Coalesce requests
  // made while it is running into one follow-up read.
  OPENUI_API bool request_openui_refresh(const AgentSnapshot& basis, std::string_view name);
  OPENUI_API bool complete_openui_query(const OpenUIQueryCall& call, std::optional<std::string_view> result);
  // Retire all tickets and reset the clock. A later poll restarts reads.
  OPENUI_API void cancel_openui_queries();
  // Apply only local actions. External steps require the explicit begin /
  // resume interface. No call performs I/O.
  OPENUI_API bool apply_openui_action(const AgentSnapshot& basis, std::string_view button);
  // Optionally select up to 16 declared $variables for the events in this
  // action. Capture each value at its step, before the host reviews it.
  OPENUI_API bool begin_openui_action(const AgentSnapshot& basis, std::string_view button,
      const std::vector<std::string>& variables = {});
  // Preview a pending event for review. Only explicitly named controls and
  // variables enter formState. Review the event's parameters separately.
  OPENUI_API std::optional<std::string> openui_event_json(const AgentSnapshot& basis,
      const std::vector<std::string>& fields = {}, std::string_view form_name = {}) const;
  // Build the chat user turn for a pending @ToAssistant. The host decides
  // whether to persist or forward it. No side effects or implicit approval.
  OPENUI_API std::optional<std::string> openui_user_message(const AgentSnapshot& basis,
      const std::vector<std::string>& fields = {}, std::string_view form_name = {}) const;
  // Claim an approved event once before dispatch. Report delivery with
  // resume_openui_action on the new running snapshot, including on failure.
  OPENUI_API bool start_openui_event(const AgentSnapshot& basis);
  // After approval, claim a pending Mutation before dispatching it once.
  // Complete against the new running snapshot with JSON on success, or a
  // displayable error message on failure. The session builds status/data/error.
  OPENUI_API bool start_openui_mutation(const AgentSnapshot& basis);
  OPENUI_API bool complete_openui_mutation(const AgentSnapshot& running, bool success, std::string_view response);
  // Decline a pending step, or resume with a host-shaped raw value.
  OPENUI_API bool resume_openui_action(const AgentSnapshot& basis, bool success, std::string_view result = "null");
  std::shared_ptr<const AgentSnapshot> snapshot() const { return visible_; }

private:
  const std::uint64_t generation_;
  const AgentProtocol protocol_;
  std::string source_;
  // Validated Markdown bytes visible at the last successful publication.
  std::size_t markdown_bytes_ = 0;
  std::string message_content_;
  std::size_t message_offset_ = 0, message_end_ = 0, message_checked_ = 0;
  bool reading_content_ = true;
  bool preview_message_tail(std::string_view& tail);
  bool flush_openui_message();
  void preview_openui();
  bool closed_ = false, dirty_ = true, valid_ = false;
  std::vector<std::string> bodies_;
  std::shared_ptr<const AgentSnapshot> committed_, visible_;
  std::shared_ptr<detail::OpenUIProgram> program_;
  std::shared_ptr<detail::OpenUIFence> open_fence_;
  OpenUILibrary library_ = OpenUILibrary::Native;
  detail::NativeComponents components_;
  std::vector<OpenUIFunction> functions_;
  std::vector<OpenUIActionDefinition> actions_;
  bool url_events_ = false;
  bool can_configure_openui() const;
  bool available_openui_name(std::string_view name) const;
  bool evaluating_ = false;
  struct QuerySlot {
    std::size_t index;
    std::optional<QueryClock::time_point> last;
    std::uint64_t active = 0;
    bool requested = false;
  };
  std::vector<QuerySlot> queries_;
  std::uint64_t next_query_ = 1;
  void sync_openui_queries(const AgentSnapshot& next);
  std::optional<QueryClock::time_point> query_due(const QuerySlot& slot) const;
  bool store_openui_result(const OpenUIRequest& request, std::string_view json, bool skip_unchanged);
  bool publish_openui(std::shared_ptr<detail::OpenUIProgram> program, bool runtime, bool restoring = false);
  bool advance_openui(std::shared_ptr<detail::OpenUIProgram> program);
  bool editable_openui(const AgentSnapshot& basis) const;
};

// A separate, bounded response stream. It cannot publish a partial tree or
// mutate a newer snapshot. Discarding the object cancels an unfinished edit.
class OPENUI_API OpenUIPatch {
public:
  explicit OpenUIPatch(std::shared_ptr<const AgentSnapshot> basis) : basis_(std::move(basis)) {}
  AgentAppend append(std::size_t offset, std::string_view bytes);
  std::size_t size() const { return bytes_.size(); }
  bool finish(AgentStreamSession& session);
  void cancel() { basis_.reset(); bytes_.clear(); }

private:
  std::shared_ptr<const AgentSnapshot> basis_;
  std::string bytes_;
};

} // namespace openui
