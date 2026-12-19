/* Real Stun public C11 API consumption of the single SaltsBase Markdown
 * library. Never links the original Stun parser or a test-only grammar.
 */
#include <gUIkits/markdown_c11.h>
#include <gUIkits/markdown_html.h>
#include <markdown.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__,__LINE__,#x); return 1;} } while(0)

typedef struct visit_data { unsigned count; } visit_data;
static ui_status visitor(const ui_block *node,
                              const char *span, size_t n, void *user) {
    visit_data *v=(visit_data*)user;
    if (!node || (!span && n)) return UI_INVALID_ARGUMENT;
    ++v->count;
    return UI_OK;
}

int main(void) {
    static const char raw[]="# A &amp; B\n\n- [x] done\n";
    ui_markdown_document *doc=NULL;
    REQUIRE(ui_markdown_parse(raw,sizeof(raw)-1u,128u,sizeof(raw),&doc)==UI_OK);
    REQUIRE(doc!=NULL);
    ui_rich_document_view view=ui_markdown_document_view(doc);
    REQUIRE(view.raw_markdown_bytes==sizeof(raw)-1u);
    REQUIRE(memcmp(view.raw_markdown,raw,sizeof(raw)-1u)==0);
    REQUIRE(ui_rich_document_validate(&view,128u)==UI_OK);
    REQUIRE(view.document.block_count>2u);
    REQUIRE(view.document.blocks[1u].kind==UI_BLOCK_HEADING);
    REQUIRE(view.document.blocks[1u].heading_level==1u);
    visit_data user={0};
    REQUIRE(ui_document_visit(&view.document,128u,visitor,&user)==UI_OK);
    REQUIRE(user.count==view.document.block_count);
    REQUIRE(ui_document_visit(&view.document,128u,NULL,&user)==UI_INVALID_ARGUMENT);
    size_t required=0u;
    REQUIRE(ui_markdown_render_html(&view,128u,NULL,0u,&required)==UI_OK);
    REQUIRE(required>0u && required<2048u);
    char html[2048];
    memset(html,0x5a,sizeof(html));
    REQUIRE(ui_markdown_render_html(&view,128u,html,required,&required)==
            UI_CAPACITY_EXCEEDED);
    REQUIRE((unsigned char)html[0]==0x5au);
    REQUIRE(ui_markdown_render_html(&view,128u,html,sizeof(html),&required)==UI_OK);
    REQUIRE(strstr(html,"A &amp; B")!=NULL);
    REQUIRE(ui_markdown_html_safe_href("/docs/readme.md",15u));
    REQUIRE(!ui_markdown_html_safe_href("javascript:evil()",17u));
    ui_markdown_document_destroy(doc);

    doc=(ui_markdown_document*)(uintptr_t)1u;
    REQUIRE(ui_markdown_parse(raw,sizeof(raw)-1u,1u,sizeof(raw),&doc)==
            UI_CAPACITY_EXCEEDED);
    REQUIRE(doc==NULL);
    puts("Stun Markdown forwarding adapter: PASS");
    return 0;
}
