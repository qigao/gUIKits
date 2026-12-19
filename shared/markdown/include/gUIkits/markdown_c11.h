#ifndef UI_MARKDOWN_C11_H
#define UI_MARKDOWN_C11_H

#include <gUIkits/ui_core.h>

#ifdef __cplusplus
extern "C" {
#endif

/* gUIkits API over the single SaltsBase C11 Markdown grammar.
 *
 * Since Stun PR #231, MarkdownWidget calls ui_markdown_parse() directly. There
 * is no alternate C++/MD4C parser or error fallback in that production path.
 * Other consumers (including Tango) retain separate migration boundaries.
 *
 * A successful parse owns the raw Markdown, decoded semantic text, metadata
 * and nodes. The returned view borrows that document and expires on destroy.
 * Failed parses leave *out NULL and release partial state; callers MUST NOT
 * publish a partial or legacy-parser substitute.
 *
 * CommonMark/GFM feature and compatibility claims must be established by
 * independent fixtures; this API does not promise universal conformance.
 */
typedef md_document ui_markdown_document;

/* Bounded node and source admission; zero budgets are invalid.
 * Input is an exact-length byte sequence, not a NUL-terminated string.
 * ASCII syntax delimiters are recognized without modifying UTF-8 payloads.
 * Strict Unicode validation remains at the Salts::Unicode admission boundary.
 */
ui_status ui_markdown_parse(const char *input, size_t length,
                            size_t max_nodes, size_t max_source_bytes,
                            ui_markdown_document **out);

/* No-fail cleanup; NULL is accepted. */
void ui_markdown_document_destroy(ui_markdown_document *doc);

/* Borrowed immutable view. Empty view returned for NULL. */
ui_rich_document_view ui_markdown_document_view(const ui_markdown_document *doc);

#ifdef __cplusplus
}
#endif

#endif /* UI_MARKDOWN_C11_H */
