#pragma once

#include <markdown/renderer.h>
#include <gUIkits/components/markdown_widget.h>

namespace markdown {

// Desktop Markdown preview. Append copied UTF-8 chunks on the owner thread.
// The normal Box frame loop publishes the document and advances animations.
class GUIKITS_MARKDOWN_API StreamingWidget final : public gUIkits::MarkdownWidget {
public:
  using MarkdownWidget::MarkdownWidget;
  void begin_stream();
  void finish_stream();
  bool needs_frame_update(const gUIkits::Element&) const override;
  void update(float delta_ms, gUIkits::Element& host) override;
  void emit_render_commands(const gUIkits::Element& host,
                            gUIkits::RenderCommandList& commands) override;

private:
  Renderer renderer_;
  std::uint64_t rendered_ = 0;
  bool finished_ = false;
  bool refresh_ = true;
};

} // namespace markdown
