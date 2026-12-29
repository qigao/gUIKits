/*
 * gUIkits - MarkdownWidget
 *
 * Markdown renderer using the SaltsBase C11 RichDoc parser and owned gUIkits elements.
 */

#ifndef GUIKITS_MARKDOWN_WIDGET_H
#define GUIKITS_MARKDOWN_WIDGET_H

#include <gUIkits/export.h>

#include <gUIkits/core/widget.h>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace gUIkits {
class GUIKITS_API MarkdownViewport;

enum class MarkdownAppendStatus {
    Appended,
    NoChange,
    CapacityExceeded
};

/**
 * MarkdownWidget - Markdown renderer
 * 
 * Takes a markdown string and populates the owner Element with 
 * child elements representing the markdown structure.
 */
class GUIKITS_API MarkdownWidget : public Widget {
public:
    static constexpr std::size_t kDefaultMaxRenderElements = 16384u;
    static constexpr std::size_t kMaxMarkdownBytes = 1024u * 1024u;
    explicit MarkdownWidget(
        const std::string& markdown = "",
        std::size_t max_render_elements = kDefaultMaxRenderElements);

    // Widget interface
    void emit_render_commands(const Element& elem, RenderCommandList& commands) override;
    bool handle_event(const Event& event, Element& elem) override;
    void update(float delta_ms, Element& elem) override;
    bool needs_frame_update(const Element&) const override;
    const char* type_name() const override { return "MarkdownWidget"; }

    // Parsing and validation are independent of Box and may run on a worker.
    // Only the owner may publish the immutable document into this widget.
    struct PreparedDocument;
    using Document = std::shared_ptr<const PreparedDocument>;
    static Document prepare(std::string source);
    bool apply_prepared(Element& elem, const Document& document);
    // Optional windowed projection. The caller owns scroll geometry/spacers.
    static std::size_t block_count(const Document& document);
    // Owner-independent inspection of canonical top-level fenced blocks.
    // A closing line without a line ending is tentative until EOF.
    struct Fence {
        std::size_t block;
        std::string info, body;
        bool open;
    };
    static std::vector<Fence> top_level_fences(const Document& document, bool eof);
    bool apply_prepared(Element& elem, const Document& document, const MarkdownViewport& window);

    // Capture on the owner, prepare the copied source on a worker, then
    // publish on the owner. Later edits invalidate older completions.
    struct Snapshot { std::uint64_t revision; std::string source; };
    Snapshot begin_prepare();
    bool finish_prepare(Element& elem, std::uint64_t revision, const Document& document);
    bool published() const { return published_revision_ == revision_; }
    // Borrowed until the next publication. Use the parser's fence semantics,
    // including nested blocks and fence lengths, for streaming decorations.
    const Element* open_code_fence() const;

    // Markdown access
    const std::string& markdown() const;
    void set_markdown(const std::string& markdown);

    // UI-owner-thread only. Appends copied source bytes without parsing now;
    // multiple calls coalesce into one projection at the next update(). The
    // source is bounded, and a capacity rejection leaves it unchanged.
    MarkdownAppendStatus append_markdown(std::string_view delta);

protected:
    bool projection_pending() const { return needs_rebuild_ || !pending_retirement_.empty(); }
    std::uint64_t projection_generation() const { return generation_; }

private:
    bool rebuild_elements(Element& elem, const Document& prepared = {},
                          const MarkdownViewport* window = nullptr);

    std::string markdown_;
    bool shared_window_source_ = false;
    bool needs_rebuild_ = true;
    bool rebuilding_ = false;
    const std::size_t max_render_elements_;
    std::uint64_t revision_ = 1, published_revision_ = 0, generation_ = 0;
    Document published_document_;
    std::size_t published_first_ = 0;
    // Start of each top-level block in the flattened Element list, plus end.
    std::vector<std::size_t> root_offsets_;
    // Borrowed identities only; Box remains the sole Element owner.
    std::vector<Element*> published_projection_;
    // At most one detached projection may await a callback-safe Box drain.
    // If retirement fails, further parse/publish work is blocked until it
    // succeeds; the renderer cannot accumulate unbounded orphaned Elements.
    std::vector<Element*> pending_retirement_;
};

} // namespace gUIkits

#endif // GUIKITS_MARKDOWN_WIDGET_H
