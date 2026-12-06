# Stun UI Markdown forwarding adapter

The canonical parser, semantic RichDoc model and official CommonMark/GFM
suite belong exclusively to **Salts::MarkdownParser** in SaltsBase
`parser/markdown`. The separate SAFE/SPEC HTML renderer is
**Salts::MarkdownHtml**. Migration tracking: Stun #368 and SaltsUtils #722/#724.

Stun retains `Stun::UICore` and the `stun_md_*` public C API through
`shared/markdown/src/markdown_adapter.c`. It forwards to exactly one
SaltsBase parser, reusing the same opaque owner/document-view types.
There is no local grammar, HTML writer, fallback parser or duplicate AST.

## Installed SDK

Stun requires installed `Salts::MarkdownParser` and `Salts::MarkdownHtml`
targets from the published SaltsBase package, plus `CMeta::CMeta` for the UI
state projection. Select the matching installations with `SALTS_BASE_ROOT`
and `CMETA_ROOT`; the CMeta package enforces its producer's Base dependency.
The standalone adapter and Tango builds use the same official packages as
the full Stun build. Missing dependencies fail the normal CMake package or
target resolution.

The current parser headers are `<markdown.h>` and `<markdown_html.h>`.
Their functions and types use `md_*`; the published `SALTS_MD_*` constants
remain unchanged. Stun's forwarding functions keep ownership in that parser,
and introduce no additional parsing or compatibility implementation.

See the [SaltsBase parser](https://github.com/qigao/salts-base/tree/v0.1.8/parser/markdown)
and [CMeta SDK](https://github.com/qigao/cmeta/tree/v0.1.7) for the selected
public package contracts. SaltsUtils remains a separate full-application
dependency where its own modules are used; it no longer owns Markdown.

## Test ownership

Stun-specific tests remain in Stun: UI/CMeta/Rect, the public C11 forwarding
adapter, real Tango and FlexUI MarkdownWidget. Parser-specific C11 tests,
CommonMark 0.31.2 official `spec.txt`, pinned SAFE/SPEC baselines, cmark-gfm
and Mistune independent oracles live in SaltsBase `parser/markdown/tests`.

RichDoc node offsets refer to decoded semantic text, not original raw
Markdown bytes. TurboAgent raw-source evidence requires SaltsUtils #725.
