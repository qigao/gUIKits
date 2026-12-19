/*
 * gUIkits - MarkdownWidget
 *
 * Markdown renderer using the SaltsBase C11 RichDoc parser and owned gUIkits elements.
 */

#ifndef GUIKITS_MARKDOWN_WIDGET_H
#define GUIKITS_MARKDOWN_WIDGET_H

#include "../widget.h"
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace gUIkits {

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
class MarkdownWidget : public Widget {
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
    const char* type_name() const override { return "MarkdownWidget"; }

    // Parsing and validation are independent of Box and may run on a worker.
    // Only the owner may publish the immutable document into this widget.
    struct PreparedDocument;
    using Document = std::shared_ptr<const PreparedDocument>;
    static Document prepare(std::string source);
    bool apply_prepared(Element& elem, const Document& document);

    // Markdown access
    const std::string& markdown() const { return markdown_; }
    void set_markdown(const std::string& markdown);

    // UI-owner-thread only. Appends copied source bytes without parsing now;
    // multiple calls coalesce into one projection at the next update(). The
    // source is bounded, and a capacity rejection leaves it unchanged.
    MarkdownAppendStatus append_markdown(std::string_view delta);

private:
    bool rebuild_elements(Element& elem, const Document& prepared = {});

    std::string markdown_;
    bool needs_rebuild_ = true;
    bool rebuilding_ = false;
    const std::size_t max_render_elements_;
    // Borrowed identities only; Box remains the sole Element owner.
    std::vector<Element*> published_projection_;
    // At most one detached projection may await a callback-safe Box drain.
    // If retirement fails, further parse/publish work is blocked until it
    // succeeds; the renderer cannot accumulate unbounded orphaned Elements.
    std::vector<Element*> pending_retirement_;
};

} // namespace gUIkits

#endif // GUIKITS_MARKDOWN_WIDGET_H
