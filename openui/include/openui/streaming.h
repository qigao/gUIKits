#pragma once

#include <openui/agent_preview.h>

namespace openui {

// The host selects the input format once. Only the last two formats allow
// interactive OpenUI programs. Message metadata cannot change the format.
enum class StreamFormat { Markdown, OpenUI, OpenUIMessage };

// One streamed response. The default accepts Markdown, top-level OpenUI,
// gCharts and display-only guikits fences. No window or network is required.
// Use the Box overload to mount into an empty element on the UI thread.
// The Box and host must outlive this stream.
class OPENUI_API Stream final {
public:
  explicit Stream(StreamFormat format = StreamFormat::Markdown);
  Stream(gUIkits::Box& box, gUIkits::Element& host, StreamFormat format = StreamFormat::Markdown);
  ~Stream();
  Stream(const Stream&) = delete;
  Stream& operator=(const Stream&) = delete;

  // Both forms copy bytes. Use the offset overload for retries and replay.
  // Flush once per frame. Markdown publishes complete UTF-8 characters and
  // holds any partial trailing character for the next chunk. Call finish()
  // at EOF. Invalid or truncated UTF-8 leaves the last snapshot intact and
  // causes finish() to return false.
  AgentAppend append(std::string_view bytes);
  AgentAppend append(std::size_t offset, std::string_view bytes);
  bool flush();
  bool finish();
  void cancel();
  std::shared_ptr<const AgentSnapshot> snapshot() const;

  // Optional for a mounted stream. Use its host or a scrolling ancestor.
  // Pass nullptr to return control to the application. A model-only stream
  // returns false. Call after_layout() on scroll and resize frames too.
  // Use Box::update_view(false) first to restore the position before paint.
  bool set_scroll_viewport(gUIkits::Element* viewport);
  // Configures the mounted preview without binding a viewport. Returns
  // false for a model-only stream or invalid distances.
  bool set_scroll_options(ScrollOptions options);
  void after_layout();

  // Read these after any additional host registration, before streaming.
  std::string system_prompt() const;
  std::string schema() const;

  // Advanced API for registration, host-reviewed actions and transcript
  // windows. Only immutable snapshots may cross the owner thread boundary.
  AgentStreamSession& session();
  const AgentStreamSession& session() const;
  AgentPreview* preview() { return view_.get(); } // null for a model-only stream

private:
  // A mounted preview owns its own session. Exactly one of these is set.
  std::unique_ptr<AgentStreamSession> model_;
  std::unique_ptr<AgentPreview> view_;
};

} // namespace openui
