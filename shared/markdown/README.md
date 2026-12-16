# Stun UI Markdown forwarding adapter

The canonical parser, semantic RichDoc model and official CommonMark/GFM
suite belong exclusively to **Salts::MarkdownParser** in SaltsBase
`parser/markdown`. The separate SAFE/SPEC HTML renderer is
**Salts::MarkdownHtml**. Migration tracking: Stun #368 and SaltsUtils #722/#724.

The `ui_core` Slate target provides the `ui_markdown_*` public C API through
`shared/markdown/src/markdown_adapter.c`. It forwards to exactly one
SaltsBase parser, reusing the same opaque owner/document-view types.
There is no local grammar, HTML writer, fallback parser or duplicate AST.

## Installed SDK

Slate imports `markdown_parser` and `markdown_html` from the installed
SaltsBase SDK and `cmeta_cmeta` for the UI state projection. Select matching
installations with `SALTS_BASE_ROOT` and `CMETA_ROOT`. The adapter and Tango
builds use the same packages as the main project.

The current parser headers are `<markdown.h>` and `<markdown_html.h>`.
Their functions and types use `md_*`; the published `SALTS_MD_*` constants
remain unchanged. Stun's forwarding functions keep ownership in that parser,
and introduce no additional parsing or compatibility implementation.

See the [SaltsBase parser](https://github.com/qigao/salts-base/tree/v0.1.17/parser/markdown)
and [CMeta SDK](https://github.com/qigao/cmeta/tree/v0.1.15) for the selected
public package contracts. SaltsUtils remains a separate full-application
dependency where its own modules are used; it no longer owns Markdown.

## Test ownership

Stun-specific tests remain in Stun: UI/CMeta/Rect, the public C11 forwarding
adapter, real Tango and gUIkits MarkdownWidget. Parser-specific C11 tests,
CommonMark 0.31.2 official `spec.txt`, pinned SAFE/SPEC baselines, cmark-gfm
and Mistune independent oracles live in SaltsBase `parser/markdown/tests`.

RichDoc node offsets refer to decoded semantic text, not original raw
Markdown bytes. TurboAgent raw-source evidence requires SaltsUtils #725.
