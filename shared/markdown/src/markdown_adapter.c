/* The UI Markdown entrypoints forward to the installed SaltsBase C11 libraries.
 * SaltsBase owns the grammar, document lifetime, RichDoc validation and HTML writer.
 */
#include <gUIkits/markdown_c11.h>
#include <gUIkits/markdown_html.h>
#include <markdown.h>
#include <markdown_html.h>

_Static_assert((int)UI_OK == (int)SALTS_MD_OK, "status ABI changed");
_Static_assert((int)UI_INVALID_ARGUMENT == (int)SALTS_MD_INVALID_ARGUMENT,
               "status ABI changed");
_Static_assert((int)UI_CAPACITY_EXCEEDED == (int)SALTS_MD_CAPACITY_EXCEEDED,
               "status ABI changed");
_Static_assert((int)UI_OUT_OF_MEMORY == (int)SALTS_MD_OUT_OF_MEMORY,
               "status ABI changed");

static ui_status to_ui_status(md_status code) {
    return (ui_status)code;
}

ui_status ui_markdown_parse(const char *input, size_t length,
                             size_t max_nodes, size_t max_source_bytes,
                             ui_markdown_document **out) {
    return to_ui_status(md_parse(input,length,max_nodes,max_source_bytes,out));
}

void ui_markdown_document_destroy(ui_markdown_document *doc) {
    md_document_destroy(doc);
}

ui_rich_document_view ui_markdown_document_view(const ui_markdown_document *doc) {
    return md_get_document_view(doc);
}

ui_status ui_document_validate(const ui_document_view *view,
                                         size_t max_blocks) {
    return to_ui_status(md_document_validate(view,max_blocks));
}

typedef struct visit_thunk {
    ui_document_visit_fn visit;
    void *user;
} visit_thunk;

static md_status visit_adapter(const md_block *node,
                                     const char *text, size_t length,
                                     void *context) {
    visit_thunk *state = (visit_thunk *)context;
    return (md_status)state->visit(node,text,length,state->user);
}

ui_status ui_document_visit(const ui_document_view *view,
                                      size_t max_blocks,
                                      ui_document_visit_fn visitor,
                                      void *context) {
    if (!visitor) return UI_INVALID_ARGUMENT;
    visit_thunk state = {visitor,context};
    return to_ui_status(md_document_visit(view,max_blocks,visit_adapter,&state));
}

ui_status ui_rich_document_validate(
    const ui_rich_document_view *view, size_t max_blocks) {
    return to_ui_status(md_rich_document_validate(view,max_blocks));
}

ui_status ui_rich_document_metadata(
    const ui_rich_document_view *view, size_t index,
    const char **out, size_t *bytes) {
    return to_ui_status(md_rich_document_metadata(view,index,out,bytes));
}

bool ui_markdown_html_safe_href(const char *decoded, size_t bytes) {
    return md_html_safe_href(decoded,bytes);
}

bool ui_markdown_html_safe_image_src(const char *decoded, size_t bytes) {
    return md_html_safe_image_src(decoded,bytes);
}

bool ui_markdown_html_safe_title(const char *decoded, size_t bytes) {
    return md_html_safe_title(decoded,bytes);
}

ui_status ui_markdown_render_html_with_policy(
    const ui_rich_document_view *view, size_t max_nodes,
    ui_markdown_html_policy policy, char *buffer, size_t capacity,
    size_t *required) {
    return to_ui_status(md_render_html_with_policy(
        view,max_nodes,(md_html_policy)policy,buffer,capacity,required));
}

ui_status ui_markdown_render_html(const ui_rich_document_view *view,
                                   size_t max_nodes, char *buffer,
                                   size_t capacity, size_t *required) {
    return to_ui_status(md_render_html(
        view,max_nodes,buffer,capacity,required));
}
