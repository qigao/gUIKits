/* Shared C11 UI semantic projection. This is not a new CSS/Markdown parser. */
#ifndef UI_CORE_H
#define UI_CORE_H

#include <cmeta/object.h>
#include <markdown.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ui_status {
    UI_OK = 0,
    UI_INVALID_ARGUMENT = -1,
    UI_CAPACITY_EXCEEDED = -2,
    UI_OUT_OF_MEMORY = -3
} ui_status;

/* Owned by the application. Reflection borrows this live native record.
 * Mutations must go through the application owner thread, using explicit
 * revision notifications. Reflection does not observe changes itself. */
typedef struct ui_runtime_state {
    float viewport_width;
    float viewport_height;
    int scroll_row;
    int focused_index;
    uint64_t revision;
} ui_runtime_state;

ui_status ui_runtime_state_init(
    ui_runtime_state *state, float width, float height);
ui_status ui_runtime_state_set_viewport(
    ui_runtime_state *state, float width, float height);
ui_status ui_runtime_state_set_scroll(
    ui_runtime_state *state, int scroll_row);
ui_status ui_runtime_state_set_focus(
    ui_runtime_state *state, int focused_index);

/* Canonical CMeta read-only view over the four primitive native fields.
 * The revision remains an application-owned explicit invalidation token.
 * The returned descriptor has static lifetime, but does not own state. */
const cmeta_data_desc *ui_runtime_state_data(void);
cmeta_status ui_runtime_state_borrow(
    ui_runtime_state *state, cmeta_object_ref *out);

/* Immutable borrowed snapshots from the one active layout engine. Values
 * are float-space positions, not terminal cells or font glyph advances. */

typedef struct ui_rect {
    uint64_t stable_id;
    uint32_t parent_index;
    float x, y, width, height;
} ui_rect;

typedef struct ui_rect_view {
    const ui_rect *nodes;
    size_t count;
} ui_rect_view;

/* No allocation. Caller limits the worst-case quadratic duplicate-ID check.
 * A node's parent must precede it in the immutable preorder projection.
 * Rectangles may legitimately extend outside their parent (scroll/clip).
 */
ui_status ui_rect_view_validate(
    const ui_rect_view *view, size_t max_nodes);

/* Markdown syntax and immutable RichDoc now belong exclusively to
 * Salts::MarkdownParser. Alias the actual public C types: no duplicate AST,
 * no layout casts, no second parser and no gUIkits-owned parser allocations.
 * The numeric gUIkits enum spellings are retained for existing consumers.
 */
typedef md_block_kind ui_block_kind;
typedef md_block ui_block;
typedef md_document_view ui_document_view;
typedef md_list_semantics ui_list_semantics;
typedef md_table_alignment ui_table_alignment;
typedef md_line_break_origin ui_line_break_origin;
typedef md_line_break_semantics ui_line_break_semantics;
typedef md_block_metadata ui_block_metadata;
typedef md_rich_document_view ui_rich_document_view;
#define UI_PARENT_NONE SALTS_MD_PARENT_NONE
#define UI_BLOCK_DOCUMENT SALTS_MD_BLOCK_DOCUMENT
#define UI_BLOCK_PARAGRAPH SALTS_MD_BLOCK_PARAGRAPH
#define UI_BLOCK_HEADING SALTS_MD_BLOCK_HEADING
#define UI_BLOCK_TEXT SALTS_MD_BLOCK_TEXT
#define UI_BLOCK_CODE_FENCE SALTS_MD_BLOCK_CODE_FENCE
#define UI_BLOCK_CODE_SPAN SALTS_MD_BLOCK_CODE_SPAN
#define UI_BLOCK_LIST SALTS_MD_BLOCK_LIST
#define UI_BLOCK_LIST_ITEM SALTS_MD_BLOCK_LIST_ITEM
#define UI_BLOCK_QUOTE SALTS_MD_BLOCK_QUOTE
#define UI_BLOCK_TABLE SALTS_MD_BLOCK_TABLE
#define UI_BLOCK_TABLE_ROW SALTS_MD_BLOCK_TABLE_ROW
#define UI_BLOCK_TABLE_CELL SALTS_MD_BLOCK_TABLE_CELL
#define UI_BLOCK_ORDERED_LIST SALTS_MD_BLOCK_ORDERED_LIST
#define UI_BLOCK_EMPHASIS SALTS_MD_BLOCK_EMPHASIS
#define UI_BLOCK_STRONG SALTS_MD_BLOCK_STRONG
#define UI_BLOCK_LINK SALTS_MD_BLOCK_LINK
#define UI_BLOCK_IMAGE SALTS_MD_BLOCK_IMAGE
#define UI_BLOCK_STRIKETHROUGH SALTS_MD_BLOCK_STRIKETHROUGH
#define UI_BLOCK_UNDERLINE SALTS_MD_BLOCK_UNDERLINE
#define UI_BLOCK_RULE SALTS_MD_BLOCK_RULE
#define UI_BLOCK_ENTITY SALTS_MD_BLOCK_ENTITY
#define UI_BLOCK_LINE_BREAK SALTS_MD_BLOCK_LINE_BREAK
#define UI_BLOCK_TASK_ITEM SALTS_MD_BLOCK_TASK_ITEM
#define UI_BLOCK_CHECKBOX SALTS_MD_BLOCK_CHECKBOX
#define UI_BLOCK_MATH SALTS_MD_BLOCK_MATH
#define UI_BLOCK_MATH_BLOCK SALTS_MD_BLOCK_MATH_BLOCK
#define UI_BLOCK_HIGHLIGHT SALTS_MD_BLOCK_HIGHLIGHT
#define UI_BLOCK_SUPERSCRIPT SALTS_MD_BLOCK_SUPERSCRIPT
#define UI_BLOCK_SUBSCRIPT SALTS_MD_BLOCK_SUBSCRIPT
#define UI_BLOCK_FOOTNOTE SALTS_MD_BLOCK_FOOTNOTE
#define UI_BLOCK_FOOTNOTE_DEF SALTS_MD_BLOCK_FOOTNOTE_DEF
#define UI_BLOCK_DEFINITION_LIST SALTS_MD_BLOCK_DEFINITION_LIST
#define UI_BLOCK_DEFINITION_TERM SALTS_MD_BLOCK_DEFINITION_TERM
#define UI_BLOCK_DEFINITION_DESC SALTS_MD_BLOCK_DEFINITION_DESC
#define UI_BLOCK_DIAGRAM SALTS_MD_BLOCK_DIAGRAM
#define UI_BLOCK_CODE_INDENTED SALTS_MD_BLOCK_CODE_INDENTED
#define UI_BLOCK_HARD_LINE_BREAK SALTS_MD_BLOCK_HARD_LINE_BREAK
#define UI_BLOCK_LINK_TITLE SALTS_MD_BLOCK_LINK_TITLE
#define UI_BLOCK_IMAGE_TITLE SALTS_MD_BLOCK_IMAGE_TITLE
#define UI_BLOCK_RAW_HTML_INLINE SALTS_MD_BLOCK_RAW_HTML_INLINE
#define UI_BLOCK_RAW_HTML_BLOCK SALTS_MD_BLOCK_RAW_HTML_BLOCK
#define UI_BLOCK_URI_AUTOLINK SALTS_MD_BLOCK_URI_AUTOLINK
#define UI_TABLE_ALIGN_NONE SALTS_MD_TABLE_ALIGN_NONE
#define UI_TABLE_ALIGN_LEFT SALTS_MD_TABLE_ALIGN_LEFT
#define UI_TABLE_ALIGN_CENTER SALTS_MD_TABLE_ALIGN_CENTER
#define UI_TABLE_ALIGN_RIGHT SALTS_MD_TABLE_ALIGN_RIGHT
#define UI_LINE_BREAK_TRAILING_SPACES SALTS_MD_LINE_BREAK_TRAILING_SPACES
#define UI_LINE_BREAK_BACKSLASH SALTS_MD_LINE_BREAK_BACKSLASH

ui_status ui_document_validate(const ui_document_view *view,
                                         size_t max_blocks);

typedef ui_status (*ui_document_visit_fn)(
    const ui_block *block, const char *source_span, size_t span_bytes,
    void *context);

ui_status ui_document_visit(const ui_document_view *view,
                                      size_t max_blocks,
                                      ui_document_visit_fn visit,
                                      void *context);
ui_status ui_rich_document_validate(
    const ui_rich_document_view *view, size_t max_blocks);
ui_status ui_rich_document_metadata(
    const ui_rich_document_view *view, size_t node_index,
    const char **out_bytes, size_t *out_length);

#ifdef __cplusplus
}
#endif

#endif /* UI_CORE_H */
