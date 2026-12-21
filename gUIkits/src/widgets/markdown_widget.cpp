/*
 * gUIkits MarkdownWidget: one canonical SaltsBase Markdown parser.
 *
 * C11 RichDoc is the sole syntax/semantic authority, including Unicode 17
 * reference folding, task checkboxes and GFM table/list ownership. The
 * public view is borrowed only until projection finishes; gUIkits owns its
 * copied text/elements. No alternate grammar or fallback.
 */
#include <gUIkits/widgets/markdown_widget.h>
#include <gUIkits/widgets/markdown_viewport.h>
#include "../text_layout_internal.h"
#include <gUIkits/box.h>
#include <gUIkits/element.h>
#include <gUIkits/syntax_highlighter.h>
#include <gUIkits/markdown_c11.h>
#include <gUIkits/markdown_html.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace gUIkits {
namespace {

constexpr size_t kMaxMarkdownNodes = 16384u;
// Renderer-only providers do not receive an unbounded source or unlimited
// byte-range hints. Larger code blocks still display all C11-owned text.
constexpr size_t kMaxHighlightBytes = 64u * 1024u;
constexpr size_t kMaxHighlightTokens = 1024u;

std::string semantic(const ui_rich_document_view& view,
                     const ui_block& block) {
    const size_t n = block.byte_end - block.byte_begin;
    return n ? std::string(view.document.source + block.byte_begin, n)
             : std::string{};
}

/* Native UI and HTML share one C11 SAFE destination policy. Never turn a
 * decoded javascript:/data:/control-laden link into a UI href/src. Return
 * only owned bytes after complete validation; no parser reentry. */
std::string safe_attribute_metadata(
    const ui_rich_document_view& view, size_t id,
    bool (*admit)(const char*, size_t)) {
    const char* value = nullptr;
    size_t bytes = 0u;
    if (ui_rich_document_metadata(&view, id, &value, &bytes) != UI_OK ||
        !admit(value, bytes) || (bytes && !value))
        throw std::logic_error("unsafe C11 RichDoc URL or title metadata");
    return bytes ? std::string(value, bytes) : std::string{};
}


bool known_kind(ui_block_kind kind) {
    switch (kind) {
    case UI_BLOCK_DOCUMENT:
    case UI_BLOCK_PARAGRAPH:
    case UI_BLOCK_HEADING:
    case UI_BLOCK_TEXT:
    case UI_BLOCK_CODE_FENCE:
    case UI_BLOCK_CODE_INDENTED:
    case UI_BLOCK_CODE_SPAN:
    case UI_BLOCK_LIST:
    case UI_BLOCK_LIST_ITEM:
    case UI_BLOCK_ORDERED_LIST:
    case UI_BLOCK_TASK_ITEM:
    case UI_BLOCK_CHECKBOX:
    case UI_BLOCK_QUOTE:
    case UI_BLOCK_TABLE:
    case UI_BLOCK_TABLE_ROW:
    case UI_BLOCK_TABLE_CELL:
    case UI_BLOCK_EMPHASIS:
    case UI_BLOCK_STRONG:
    case UI_BLOCK_LINK:
    case UI_BLOCK_IMAGE:
    case UI_BLOCK_STRIKETHROUGH:
    case UI_BLOCK_UNDERLINE:
    case UI_BLOCK_RULE:
    case UI_BLOCK_ENTITY:
    case UI_BLOCK_LINE_BREAK:
    case UI_BLOCK_HARD_LINE_BREAK:
    case UI_BLOCK_MATH:
    case UI_BLOCK_MATH_BLOCK:
    case UI_BLOCK_HIGHLIGHT:
    case UI_BLOCK_SUPERSCRIPT:
    case UI_BLOCK_SUBSCRIPT:
    case UI_BLOCK_FOOTNOTE:
    case UI_BLOCK_FOOTNOTE_DEF:
    case UI_BLOCK_DEFINITION_LIST:
    case UI_BLOCK_DEFINITION_TERM:
    case UI_BLOCK_DEFINITION_DESC:
    case UI_BLOCK_DIAGRAM:
    case UI_BLOCK_LINK_TITLE:
    case UI_BLOCK_IMAGE_TITLE:
    case UI_BLOCK_RAW_HTML_INLINE:
    case UI_BLOCK_RAW_HTML_BLOCK:
    case UI_BLOCK_URI_AUTOLINK:
        return true;
    default:
        return false;
    }
}

bool preflight(const ui_rich_document_view& view) {
    if (ui_rich_document_validate(&view, kMaxMarkdownNodes) != UI_OK ||
        view.document.block_count == 0 ||
        view.document.blocks[0].kind != UI_BLOCK_DOCUMENT)
        return false;
    for (size_t i = 0; i < view.document.block_count; ++i) {
        const ui_block& node = view.document.blocks[i];
        if (!known_kind(node.kind)) return false;
        if (node.kind == UI_BLOCK_HEADING &&
            (node.heading_level < 1u || node.heading_level > 6u))
            return false;
        if (node.kind == UI_BLOCK_CHECKBOX) {
            const char* data = nullptr;
            size_t length = 0;
            if (ui_rich_document_metadata(&view, i, &data, &length) != UI_OK ||
                length != 1u || !data || (data[0] != 'x' && data[0] != ' '))
                return false;
            const uint32_t parent = node.parent_index;
            if (parent == UI_PARENT_NONE ||
                view.document.blocks[parent].kind != UI_BLOCK_TASK_ITEM)
                return false;
        }
    }
    return true;
}

bool is_metadata_leaf(ui_block_kind k) {
    return k == UI_BLOCK_LINK_TITLE || k == UI_BLOCK_IMAGE_TITLE;
}

void add_content(Element* target, const std::string& value) {
    if (!value.empty()) target->set_text(value);
}

/* The owned staged forest is detached from the visible Box tree until
 * the entire C11 projection succeeds. Failed projections destroy these
 * unique_ptrs instead of accumulating orphaned Box::create() nodes. */
struct Projection {
    std::vector<std::unique_ptr<Element>> elements;
    std::vector<Element*> roots;

    ~Projection() {
        // During rejected staging, children refer to other nodes in this
        // batch. Unlink in reverse construction order while all nodes live,
        // then let unique_ptr release the entire unpublished forest.
        for (auto it = elements.rbegin(); it != elements.rend(); ++it) {
            Element* element = it->get();
            if (element && element->parent_elem())
                element->parent_elem()->remove_child(element);
        }
    }
};

Element* staged_create(Projection& result, const std::string& tag,
                       size_t limit) {
    if (result.elements.size() >= limit)
        throw std::length_error("MarkdownWidget projection capacity exceeded");
    auto element = std::make_unique<Element>();
    element->set_tag(tag);
    Element* ptr = element.get();
    result.elements.push_back(std::move(element));
    return ptr;
}

// Syntax highlighting is presentation over already-accepted C11 code
// TEXT. Neither the highlighter nor its hint may add Markdown grammar.
std::string fence_language(const ui_rich_document_view& view, size_t id) {
    const char* value = nullptr;
    size_t length = 0u;
    if (ui_rich_document_metadata(&view, id, &value, &length) != UI_OK)
        throw std::logic_error("invalid C11 code fence metadata");
    if (!value || !length) return {};
    size_t n = 0u;
    while (n < length && value[n] != ' ' && value[n] != '\t') ++n;
    if (!n || n > 48u) return {};
    for (size_t i = 0; i < n; ++i) {
        const char c = value[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '+'))
            return {};
    }
    return std::string(value, n);
}

bool utf8_boundary(std::string_view code, size_t offset) {
    return offset == 0u || offset == code.size() ||
        (static_cast<unsigned char>(code[offset]) & 0xc0u) != 0x80u;
}

void project_code_text(Element* code_block, Projection& result, size_t limit,
                       const std::string& source, const std::string& language) {
    std::vector<HighlightToken> tokens;
    // An optional Tree-sitter highlighter may tokenize C11-owned code text,
    // but cannot become a Markdown parser. Invalid/unavailable highlights
    // retain the exact same visible code as plain presentation.
    if (!language.empty() && source.size() <= kMaxHighlightBytes) {
        try {
            if (auto highlighter = HighlighterFactory::instance().acquire(language))
                tokens = highlighter->highlight(source);
        } catch (const std::exception&) {
            tokens.clear();
        }
    }
    size_t prev = 0u;
    // Optional highlighter complexity must never consume the Widget's entire
    // bounded Element quota and reject otherwise printable C11-owned code.
    // Plain text is always the semantic fallback; not a Markdown fallback.
    const size_t remaining = limit - result.elements.size();
    if (tokens.size() > kMaxHighlightTokens ||
        tokens.size() > remaining / 3u)
        tokens.clear();
    for (const auto& token : tokens) {
        if (token.length == 0u || token.start < prev ||
            token.start > source.size() ||
            token.length > source.size() - token.start ||
            !utf8_boundary(source, token.start) ||
            !utf8_boundary(source, token.start + token.length)) {
            tokens.clear();
            break;
        }
        prev = token.start + token.length;
    }

    Element* line = nullptr;
    const auto ensure_line = [&]() -> Element* {
        if (!line) {
            line = staged_create(result, "div", limit);
            line->add_class("md-code-line");
            if (code_block->append(line) != line)
                throw std::logic_error("detached code line rejected");
        }
        return line;
    };
    const auto emit = [&](size_t from, size_t to, HighlightType type) {
        while (from < to) {
            Element* current = ensure_line();
            const size_t newline = source.find('\n', from);
            const size_t end = newline == std::string::npos
                ? to : std::min(newline, to);
            if (end > from) {
                Element* part = staged_create(result, "span", limit);
                if (type != HighlightType::Plain)
                    part->add_class(highlight_class(type));
                part->set_text(source.substr(from, end - from));
                if (current->append(part) != part)
                    throw std::logic_error("detached code span rejected");
            }
            if (end < to && source[end] == '\n') {
                line = nullptr;
                from = end + 1u;
            } else {
                from = end;
            }
        }
    };

    if (source.empty()) {
        (void)ensure_line();
        return;
    }
    size_t cursor = 0u;
    for (const auto& token : tokens) {
        if (token.start > cursor)
            emit(cursor, token.start, HighlightType::Plain);
        emit(token.start, token.start + token.length, token.type);
        cursor = token.start + token.length;
    }
    if (cursor < source.size()) emit(cursor, source.size(), HighlightType::Plain);
}

/* Rendering is an owned projection, NOT a second Markdown parser. The
 * semantic source indexes the immutable decoded C11 text arena, never the
 * raw UTF-8 Markdown. Store only copied std::strings in each Element. */
void project(const ui_rich_document_view& view,
             Projection& result, size_t limit) {
    const size_t count = view.document.block_count;
    std::vector<Element*> owners(count, nullptr);
    std::vector<size_t> child_count(count, 0u);
    // Column order is a property of each typed TABLE_ROW, not Markdown
    // punctuation. Consume the parent TABLE's immutable C11 alignment bytes.
    std::vector<size_t> row_columns(count, 0u);
    std::vector<std::string> code_languages(count);
    for (size_t i = 1; i < count; ++i) {
        const uint32_t parent = view.document.blocks[i].parent_index;
        if (!is_metadata_leaf(view.document.blocks[i].kind)) ++child_count[parent];
    }
    for (size_t i = 1; i < count; ++i) {
        const ui_block& block = view.document.blocks[i];
        Element* parent = owners[block.parent_index];
        if (block.parent_index != 0u && !parent)
            throw std::logic_error("invalid RichDoc projection ancestry");
        const ui_block_kind kind = block.kind;
        if (is_metadata_leaf(kind)) continue;
        Element* elem = nullptr;
        const bool single_text = kind == UI_BLOCK_TEXT &&
            child_count[block.parent_index] == 1u &&
            (view.document.blocks[block.parent_index].kind == UI_BLOCK_HEADING ||
             view.document.blocks[block.parent_index].kind == UI_BLOCK_PARAGRAPH ||
             view.document.blocks[block.parent_index].kind == UI_BLOCK_EMPHASIS ||
             view.document.blocks[block.parent_index].kind == UI_BLOCK_STRONG);
        if (single_text) {
            add_content(parent, semantic(view, block));
            owners[i] = parent;
            continue;
        }
        switch (kind) {
        case UI_BLOCK_HEADING: {
            char heading_tag[4] = {'h', char('0' + block.heading_level), '\0', '\0'};
            elem = staged_create(result, heading_tag, limit);
            elem->add_class("md-header");
            elem->add_class(heading_tag);
            break;
        }
        case UI_BLOCK_TEXT:
            if (view.document.blocks[block.parent_index].kind ==
                    UI_BLOCK_CODE_FENCE ||
                view.document.blocks[block.parent_index].kind ==
                    UI_BLOCK_CODE_INDENTED) {
                project_code_text(parent, result, limit, semantic(view, block),
                                  code_languages[block.parent_index]);
                owners[i] = parent;
                continue;
            }
            [[fallthrough]];
        case UI_BLOCK_ENTITY:
        case UI_BLOCK_RAW_HTML_INLINE:
        case UI_BLOCK_URI_AUTOLINK:
            elem = staged_create(result, "span", limit);
            add_content(elem, semantic(view, block));
            break;
        case UI_BLOCK_PARAGRAPH:
            elem = staged_create(result, "div", limit); elem->add_class("md-p"); break;
        case UI_BLOCK_LIST:
            elem = staged_create(result, "div", limit); elem->add_class("md-ul"); break;
        case UI_BLOCK_ORDERED_LIST:
            elem = staged_create(result, "div", limit); elem->add_class("md-ol"); break;
        case UI_BLOCK_LIST_ITEM:
        case UI_BLOCK_TASK_ITEM:
            elem = staged_create(result, "div", limit); elem->add_class("md-li");
            if (kind == UI_BLOCK_TASK_ITEM) elem->add_class("md-task-item");
            break;
        case UI_BLOCK_CHECKBOX: {
            const char* data = nullptr; size_t size = 0;
            (void)ui_rich_document_metadata(&view, i, &data, &size);
            elem = staged_create(result, "span", limit);
            elem->add_class("md-checkbox");
            elem->set_text(data[0] == 'x' ? "[x] " : "[ ] ");
            break;
        }
        case UI_BLOCK_QUOTE:
            elem = staged_create(result, "div", limit); elem->add_class("md-quote"); break;
        case UI_BLOCK_TABLE:
            elem = staged_create(result, "div", limit); elem->add_class("md-table"); break;
        case UI_BLOCK_TABLE_ROW:
            elem = staged_create(result, "div", limit); elem->add_class("md-tr"); break;
        case UI_BLOCK_TABLE_CELL: {
            const uint32_t row_id = block.parent_index;
            if (row_id >= i || view.document.blocks[row_id].kind != UI_BLOCK_TABLE_ROW)
                throw std::logic_error("table cell without typed row owner");
            const uint32_t table_id = view.document.blocks[row_id].parent_index;
            if (table_id >= row_id ||
                view.document.blocks[table_id].kind != UI_BLOCK_TABLE)
                throw std::logic_error("table row without typed table owner");
            const char* alignment = nullptr;
            size_t column_count = 0u;
            if (ui_rich_document_metadata(
                    &view, table_id, &alignment, &column_count) != UI_OK ||
                !alignment || row_columns[row_id] >= column_count)
                throw std::logic_error("invalid typed GFM table alignment");
            const unsigned char align =
                static_cast<unsigned char>(alignment[row_columns[row_id]++]);
            elem = staged_create(result, "div", limit);
            elem->add_class("md-td");
            const char* value = nullptr;
            switch (align) {
            case UI_TABLE_ALIGN_NONE: break;
            case UI_TABLE_ALIGN_LEFT: value = "left"; break;
            case UI_TABLE_ALIGN_CENTER: value = "center"; break;
            case UI_TABLE_ALIGN_RIGHT: value = "right"; break;
            default: throw std::logic_error("unknown typed GFM table alignment");
            }
            if (value) {
                elem->add_class(std::string("md-align-") + value);
                elem->set_attribute("data-gfm-align", value);
            }
            break;
        }
        case UI_BLOCK_EMPHASIS:
            elem = staged_create(result, "span", limit); elem->add_class("md-em"); break;
        case UI_BLOCK_STRONG:
            elem = staged_create(result, "span", limit); elem->add_class("md-strong"); break;
        case UI_BLOCK_STRIKETHROUGH:
            elem = staged_create(result, "span", limit); elem->add_class("md-del"); break;
        case UI_BLOCK_UNDERLINE:
            elem = staged_create(result, "span", limit); elem->add_class("md-u"); break;
        case UI_BLOCK_LINK:
        case UI_BLOCK_IMAGE: {
            const bool image = kind == UI_BLOCK_IMAGE;
            // The sole C11 parser owns decoded destination/title metadata.
            // Reuse HTML's public SAFE admission, never another URI parser.
            const auto target = safe_attribute_metadata(
                view, i, image ? &ui_markdown_html_safe_image_src
                               : &ui_markdown_html_safe_href);
            elem = staged_create(result, "span", limit);
            elem->add_class(image ? "md-img" : "md-a");
            elem->set_attribute(image ? "src" : "href", target);
            const ui_block_kind title_kind = image
                ? UI_BLOCK_IMAGE_TITLE : UI_BLOCK_LINK_TITLE;
            if (i + 1u < count &&
                view.document.blocks[i + 1u].parent_index == i &&
                view.document.blocks[i + 1u].kind == title_kind) {
                elem->set_attribute("title", safe_attribute_metadata(
                    view, i + 1u, &ui_markdown_html_safe_title));
            }
            break;
        }
        case UI_BLOCK_CODE_FENCE:
            code_languages[i] = fence_language(view, i);
            elem = staged_create(result, "div", limit);
            elem->add_class("md-code-block");
            if (!code_languages[i].empty())
                elem->add_class("lang-" + code_languages[i]);
            break;
        case UI_BLOCK_CODE_INDENTED:
            elem = staged_create(result, "div", limit);
            elem->add_class("md-code-block");
            break;
        case UI_BLOCK_CODE_SPAN:
            elem = staged_create(result, "span", limit); elem->add_class("md-code"); break;
        case UI_BLOCK_RULE:
            elem = staged_create(result, "div", limit); elem->add_class("md-hr"); break;
        case UI_BLOCK_LINE_BREAK:
        case UI_BLOCK_HARD_LINE_BREAK:
            elem = staged_create(result, "div", limit); elem->add_class("md-br"); break;
        case UI_BLOCK_MATH:
            elem = staged_create(result, "span", limit); elem->add_class("md-math"); break;
        case UI_BLOCK_MATH_BLOCK:
            elem = staged_create(result, "div", limit); elem->add_class("md-math-block"); break;
        case UI_BLOCK_HIGHLIGHT:
            elem = staged_create(result, "span", limit); elem->add_class("md-highlight"); break;
        case UI_BLOCK_SUPERSCRIPT:
            elem = staged_create(result, "span", limit); elem->add_class("md-sup"); break;
        case UI_BLOCK_SUBSCRIPT:
            elem = staged_create(result, "span", limit); elem->add_class("md-sub"); break;
        case UI_BLOCK_FOOTNOTE:
            elem = staged_create(result, "span", limit); elem->add_class("md-footnote"); break;
        case UI_BLOCK_FOOTNOTE_DEF:
            elem = staged_create(result, "div", limit); elem->add_class("md-footnote-def"); break;
        case UI_BLOCK_DEFINITION_LIST:
            elem = staged_create(result, "div", limit); elem->add_class("md-def-list"); break;
        case UI_BLOCK_DEFINITION_TERM:
            elem = staged_create(result, "div", limit); elem->add_class("md-def-term"); break;
        case UI_BLOCK_DEFINITION_DESC:
            elem = staged_create(result, "div", limit); elem->add_class("md-def-desc"); break;
        case UI_BLOCK_DIAGRAM:
            elem = staged_create(result, "div", limit); elem->add_class("md-diagram"); break;
        case UI_BLOCK_RAW_HTML_BLOCK:
            elem = staged_create(result, "div", limit); elem->add_class("md-raw-html");
            add_content(elem, semantic(view, block));
            break;
        case UI_BLOCK_DOCUMENT:
        case UI_BLOCK_LINK_TITLE:
        case UI_BLOCK_IMAGE_TITLE:
            break; // preflight and leaf handling already covered
        }
        if (elem) {
            // Preserve inline flow inside formatting that contains other
            // runs, such as bold text interrupted by a code span.
            if (elem->tag() == "span" && child_count[i] > 1u) {
                auto& style = *elem->computed_style;
                style.display = Display::Flex;
                style.align_items = AlignItems::Start;
                style.layout.has_flex_wrap = true;
                style.layout.flex_wrap = FlexWrap::Wrap;
                style.layout.max_width = {CssSizeKind::Percentage, 100.0f, {}};
            }
            if (block.parent_index == 0u)
                result.roots.push_back(elem);
            else if (parent->append(elem) != elem)
                throw std::logic_error("detached projection append rejected");
            owners[i] = elem;
        }
    }
}

} // namespace

std::size_t MarkdownViewport::prose_chunk_size(std::string_view text, std::size_t target) {
    if (text.size() <= target) return text.size();
    const auto space = text.substr(0, target).find_last_of(" \t\n");
    if (space != text.npos && space > target / 2) target = space + 1;
    // Keep malformed input together for the parser's normal validation.
    const auto prefix = detail::grapheme_prefix(text, std::max<std::size_t>(1, target));
    return prefix ? prefix : text.size();
}

MarkdownWidget::MarkdownWidget(const std::string& markdown,
                               std::size_t max_render_elements)
    : markdown_(markdown),
      max_render_elements_(std::min(max_render_elements, kMaxMarkdownNodes)) {}

void MarkdownWidget::set_markdown(const std::string& markdown) {
    if (markdown_ == markdown) return;
    markdown_ = markdown;
    needs_rebuild_ = true;
}

MarkdownAppendStatus MarkdownWidget::append_markdown(std::string_view delta) {
    if (delta.empty()) return MarkdownAppendStatus::NoChange;

    // The parser rejects sources at or above the same bound. Check before
    // subtraction to avoid overflow and reject before mutating the source.
    if (markdown_.size() >= kMaxMarkdownBytes ||
        delta.size() >= kMaxMarkdownBytes - markdown_.size()) {
        return MarkdownAppendStatus::CapacityExceeded;
    }

    // std::string::append has a strong exception guarantee: if allocation
    // fails, both the accepted source and the published projection stay valid.
    markdown_.append(delta.data(), delta.size());
    needs_rebuild_ = true;
    return MarkdownAppendStatus::Appended;
}

struct MarkdownWidget::PreparedDocument {
    std::string source;
    std::unique_ptr<ui_markdown_document, decltype(&ui_markdown_document_destroy)>
        owner{nullptr, &ui_markdown_document_destroy};

    bool parse(std::string_view input) {
        if (input.size() >= kMaxMarkdownBytes) return false;
        ui_markdown_document* document = nullptr;
        const auto status = ui_markdown_parse(
            input.data(), input.size(), kMaxMarkdownNodes, input.size() + 1u, &document);
        owner.reset(document);
        return status == UI_OK && document && preflight(ui_markdown_document_view(document));
    }
};

MarkdownWidget::Document MarkdownWidget::prepare(std::string source) {
    auto prepared = std::make_shared<PreparedDocument>();
    prepared->source = std::move(source);
    if (!prepared->parse(prepared->source)) return {};
    return prepared;
}

bool MarkdownWidget::apply_prepared(Element& elem, const Document& document) {
    if (!document || elem.widget != this) return false;
    return rebuild_elements(elem, document);
}

bool MarkdownWidget::rebuild_elements(Element& elem, const Document& prepared) {
    if (!elem.owner_box_ || rebuilding_ ||
        (!prepared && !needs_rebuild_ && pending_retirement_.empty())) return false;
    // Focus-out during retirement can synchronously invoke application
    // callbacks. Defer any reentrant update to the next outer UI update.
    rebuilding_ = true;
    struct RebuildExit {
        bool& flag;
        ~RebuildExit() { flag = false; }
    } reset{rebuilding_};
    // FocusOut/application callbacks may throw during Box retirement.
    // Hold one pending batch and refuse new projections until that batch can
    // be drained safely; retry on the next owner-driven widget update.
    if (!pending_retirement_.empty()) {
        if (!elem.owner_box_->retire_detached_elements(pending_retirement_))
            return false;
        pending_retirement_.clear();
    }
    if (!prepared && !needs_rebuild_) return true;
    PreparedDocument local;
    if (!prepared && !local.parse(markdown_)) return false;
    const auto& document = prepared ? *prepared : local;
    const auto view = ui_markdown_document_view(document.owner.get());
    std::string next_source;
    Projection staged;
    std::vector<Element*> next_projection;
    try {
        if (prepared) next_source = document.source;
        project(view, staged, max_render_elements_);
        next_projection.reserve(staged.elements.size());
        for (const auto& element : staged.elements)
            next_projection.push_back(element.get());

        // Box reserves and validates the whole detached forest before taking
        // sole ownership; a failed stage leaves the old view untouched.
        elem.owner_box_->adopt_detached_elements(std::move(staged.elements));
    } catch (const std::exception&) {
        return false; // no legacy parser and no partial publication
    }

    try {
        // Group now prepares all child storage before committing one topology
        // replacement, so even bad_alloc preserves the prior visible tree.
        elem.replace_children(staged.roots);
    } catch (const std::exception&) {
        // Adoption succeeded but publication did not: explicitly reclaim the
        // detached batch to avoid persistent orphan nodes in the Box.
        if (!elem.owner_box_->retire_detached_elements(next_projection))
            pending_retirement_ = std::move(next_projection);
        return false;
    }

    elem.set_text("");
    if (elem.computed_style)
        elem.computed_style->flex_direction = FlexDirection::Column;
    if (prepared) markdown_.swap(next_source);
    needs_rebuild_ = false;
    elem.mark_style_dirty();

    // Once the new view is published, retire precisely the old projection.
    // All released Nodes are id-less, application-owned descendants; Box
    // first clears focus/capture, animation, style, and container caches.
    std::vector<Element*> previous = std::move(published_projection_);
    published_projection_ = std::move(next_projection);
    if (!elem.owner_box_->retire_detached_elements(previous))
        pending_retirement_ = std::move(previous);
    return true;
}

void MarkdownWidget::emit_render_commands(const Element&, RenderCommandList&) {}

bool MarkdownWidget::handle_event(const Event&, Element&) { return false; }

void MarkdownWidget::update(float, Element& elem) { rebuild_elements(elem); }

} // namespace gUIkits
