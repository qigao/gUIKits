#pragma once

#include <openui/agent_stream.h>
#include <markdown/renderer.h>
#include <gUIkits/style_program.h>
#include <optional>
#include <variant>

namespace gUIkits { class Box; class Element; }

namespace openui {

using markdown::Image;
using markdown::ImageMap;

// Optional starter styles, scoped to the preview. Load once on the Box.
OPENUI_API gUIkits::StyleLayerSpec agent_preview_styles();

// Distances are in logical pixels. The reading point is sampled and
// restored at the same distance below the top of the scrolling viewport.
struct ScrollOptions {
  float anchor_offset = 0.0f;
  float tail_threshold = 2.0f; // inclusive distance from the bottom
  bool follow_tail = true;     // false keeps the reading point even at the bottom
};

// The application chooses the event action and any V2 form fields it may
// include. OpenUI bindings update local state separately from button events.
struct AgentPermission {
  std::uint64_t generation;
  std::string control_id, action;
  std::vector<std::string> fields;
};

struct AgentEvent {
  enum class Kind { Click, Submit };
  struct Field {
    std::string id;
    std::variant<std::string, bool> value;
  };
  Kind kind;
  std::uint64_t generation, revision, sequence;
  std::string control_id, action;
  std::vector<Field> fields;
};

// One bounded desktop preview per message. Box owns all elements and must
// outlive the preview. The initially empty host is reserved for this object.
// For many messages in the same Box use AgentTranscriptWindow below.
class OPENUI_API AgentPreview {
public:
  AgentPreview(gUIkits::Box& box, gUIkits::Element& host);
  AgentPreview(gUIkits::Box& box, gUIkits::Element& host, AgentProtocol protocol);
  ~AgentPreview();
  AgentStreamSession& stream() { return stream_; }
  // Call on the UI owner between dispatch and Box::update_time/update.
  // Also publishes a batch of native edits for a finished raw OpenUI form.
  bool flush();
  // Sync native edits first so a patch based on older input cannot overwrite them.
  bool finish_openui_patch(OpenUIPatch& patch);
  // For asynchronous replies, sample pending field edits before checking the
  // ticket. A stale reply is discarded while the user's edits still publish.
  bool complete_openui_query(const OpenUIQueryCall& call, std::optional<std::string_view> result);
  // Exact source keys mapped to host-owned assets, shared by Markdown and
  // chart markers. Replace between dispatches. Pass {} to revoke all.
  bool set_images(ImageMap images);
  // Opt into reading-position preservation for the host or an ancestor.
  // The host application supplies the scrollable layout. Keep the viewport
  // alive until unbound with nullptr. An unrelated element is rejected.
  bool set_scroll_viewport(gUIkits::Element* viewport);
  // May be set before binding. Negative or non-finite distances return
  // false without changing the policy. Pass {} to restore the defaults.
  bool set_scroll_options(ScrollOptions options);
  // Call after layout, including resizes while paused or done. Use
  // Box::update_view(false) first to restore the position before painting.
  void after_layout();
  // Borrowed until the next flush. Protocol IDs never enter the Box index.
  gUIkits::Element* find(std::string_view id) const;
  // Owner only, between dispatches. Events are local requests for review.
  bool authorize(const AgentPermission& permission);
  void revoke(std::string_view control_id);
  // Borrowed until the next mutation. Copy the sequence for the trusted
  // review UI. Only the matching, still-pending event can be consumed.
  const AgentEvent* pending_event() const;
  std::optional<std::string> confirm_event(std::uint64_t sequence);
  bool reject_event(std::uint64_t sequence);
  // Alternative for hosts managing their own review and serialization.
  std::optional<AgentEvent> take_event();

private:
  friend class AgentTranscriptWindow;
  struct Impl;
  std::unique_ptr<Impl> impl_;
  AgentStreamSession stream_;
};

// Owner-thread window over host-managed history. Retains only visible
// snapshots and a bounded pool of native elements, including staging slots.
// Pass a fresh snapshot for each visible generation, in display order.
class OPENUI_API AgentTranscriptWindow {
public:
  using Snapshot = std::shared_ptr<const AgentSnapshot>;
  AgentTranscriptWindow(gUIkits::Box& box, gUIkits::Element& viewport, std::size_t capacity);
  ~AgentTranscriptWindow();
  // Rejects null, duplicate, stale (for visible messages) or over-capacity
  // input. Call outside event dispatch and layout, before the frame update.
  bool show(const std::vector<Snapshot>& messages);
  // For an owner-thread OpenUI session, sync native edits between dispatches.
  // Worker hosts can forward openui_edits with the exact mounted snapshot.
  std::vector<OpenUIField> openui_edits(const AgentSnapshot& basis) const;
  bool sync_openui_fields(AgentStreamSession& stream);
  bool complete_openui_query(AgentStreamSession& stream, const OpenUIQueryCall& call,
                             std::optional<std::string_view> result);
  // Applies to a currently mounted generation only. Eviction forgets it.
  bool set_images(std::uint64_t generation, ImageMap images);
  // Applies to the entire window, including future messages.
  bool set_scroll_options(ScrollOptions options);
  // Call after layout, even on frames without new messages. Use
  // Box::update_view(false) first to restore the position before painting.
  // A batch of show()/set_images() calls shares its initial reading position.
  // Preserve the top Markdown block or named control when possible, or
  // follow the tail if the reader was already there.
  void after_layout();
  std::size_t visible_count() const;
  // Borrowed until the next show(). A generation belongs to one stream.
  gUIkits::Element* message(std::uint64_t generation) const;
  gUIkits::Element* find(std::uint64_t generation, std::string_view id) const;
  bool authorize(const AgentPermission& permission);
  void revoke(std::uint64_t generation, std::string_view control_id);
  const AgentEvent* pending_event(std::uint64_t generation) const;
  std::optional<std::string> confirm_event(std::uint64_t generation, std::uint64_t sequence);
  bool reject_event(std::uint64_t generation, std::uint64_t sequence);
  std::optional<AgentEvent> take_event(std::uint64_t generation);

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace openui
