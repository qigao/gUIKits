# Shared Markdown

## Streaming Markdown and OpenUI

Use `markdown` for [document previews](#native-preview) and
[streaming charts](#streaming-charts-on-desktop). Agent responses with
embedded controls use the separate [OpenUI library](../../openui/README.md).
Applications using the previous agent headers should
[migrate to `openui::Stream`](../../openui/README.md#migrating-from-the-markdown-sdk).

## Parsing

The canonical parser, semantic RichDoc model and official CommonMark/GFM
suite belong exclusively to **Salts::MarkdownParser** in SaltsBase
`parser/markdown`. The separate SAFE/SPEC HTML renderer is
**Salts::MarkdownHtml**. Migration tracking: Stun #368 and SaltsUtils #722/#724.

The `ui_core` Slate target provides the `ui_markdown_*` public C API through
`shared/markdown/src/markdown_adapter.c`. It forwards to exactly one
SaltsBase parser, reusing the same opaque owner/document-view types.
There is no local grammar, HTML writer, fallback parser or duplicate AST.

## Native preview

The desktop `markdown` shared library sits above gUIkits and gCharts.
The dependency direction keeps the C adapter usable by Tango without a
desktop renderer. Applications using only `gUIkits::MarkdownWidget` can
still display prose and source blocks without loading the chart libraries.

Use `<markdown/renderer.h>` and keep one `markdown::Renderer` per preview.
Call `detach()` before replacing projected elements. After the widget
updates its tree, call `rebuild(host, load_image, hints)`. Call `resize(host)`
on layout changes and `paint(host, commands)` when recording the widget.
Replace the renderer when the asset directory changes.

The application supplies a loader that returns image dimensions and a
local raster path or inline SVG. Returning an empty image keeps the label.
The renderer shares assets across the current projection and its chart
markers. Markers require a local raster path.

Supported fences include `gcharts`, `charts`,  `echarts`, `mermaid`, `info`, `infographic`,
`dot`, `dotgraph` and `graphviz`. Each chart is limited to 64 KiB.
A preview processes up to 24 charts and caches up to 64 distinct images.
Style `.md-chart-block` with a height and hide its `.md-code-line` children.
Preserve source lines on `.md-chart-error`. Use `--md-img-w` and `--md-img-h`
to size `.md-img-loaded`. Lucid provides an example in `35-markdown.css`.

## Streaming into MarkdownWidget

On the UI owner, call `append_markdown(delta)` for each byte chunk and
check `MarkdownAppendStatus`. Call `Box::update_time()` once per batch before
layout. The widget accepts split UTF-8 and coalesces edits. `published()`
reports whether the projection matches the current revision. An incomplete
or rejected revision leaves the last good tree in place and waits for an
edit. A transcript window returns `QueryRejected` for a rejected document
before assigning a new message ID.

Each revision passes through the full canonical parser so later reference
definitions can change earlier links. The widget retains the unchanged
prefix of top-level blocks by comparing decoded content, metadata and
structure. Detach any preview renderer before publication and rebuild it
afterwards, even when some element identities survive.

To prepare off-thread, call `begin_prepare()` on the owner after appending
a batch. This defers synchronous parsing for that revision. Send the returned
snapshot to a worker and run `MarkdownWidget::prepare(std::move(snapshot.source))`.
Deliver the document and revision to the UI owner and call
`finish_prepare(host, revision, document)`. It returns false for superseded
or rejected results. If a worker cannot be scheduled, prepare the snapshot
on the owner or resubmit it. The widget creates no threads.

For long documents, pass a prepared document and a `MarkdownViewport` to
`apply_prepared(host, document, window)`. Supply block positions to
`window.select_range()` using `MarkdownWidget::block_count(document)`.
The projection covers whole top-level blocks in `[first, end)`. The host
maintains spacer heights and scroll position. Use the two-argument overload
to restore the full document.

Unicode emoji such as 🇸🇬, 👍🏽 and 👩🏽‍💻 stay in the source as UTF-8. The
text renderer keeps each extended grapheme together across wrapping,
highlighting, caret movement and font fallback. The desktop examples
[load a paired font and sequence table](../../gUIkits/examples/fonts/emoji_font.h)
with `box.register_emoji_font(font_path, tsv_bytes)`. Pass the bytes of
`studio-emoji.tsv` alongside `studio-emoji.ttf`. The font has color glyphs
for 3,759 mapped combinations. Only measurement and drawing use the glyph
aliases. Source, selection, clipboard text and event values retain the
original Unicode sequences. The examples fall back to an installed emoji
font if the bundled pair is unavailable. Coverage and color then depend
on the font and backend.

## Streaming charts on desktop

Link the `markdown` target and mount `markdown::StreamingWidget` from
`<markdown/streaming_widget.h>` for automatic chart recording. Plain
`gUIkits::MarkdownWidget` continues to render code without a chart dependency.
Set the CSS height of `.md-chart-block` and hide only its `.md-code-line`
descendants. Reserve top padding on `.md-chart-error` for the diagnostic.
The [desktop demo](../../gUIkits/examples/markdown_demo_application.hpp)
includes the style rules and an XML factory.

```cpp
auto* host = box.create_widget<markdown::StreamingWidget>("div", "preview");
box.set_root(host);
auto& preview = *host->widget_as<markdown::StreamingWidget>();
preview.begin_stream();
auto result = preview.append_markdown("~~~gcharts\n{\"series\":[{\"type\":\"bar\",\"data\":[12,");
// Check result against gUIkits::MarkdownAppendStatus::Appended.
box.update_time(16);
box.update();
result = preview.append_markdown("24,36]}]}\n~~~\n");
preview.finish_stream();
box.update_time(16);
box.update();
```

Call `begin_stream()` for a new message. Append on the UI owner and let its
normal frame loop call `update_time(delta_ms)` and `update()`. The animation
uses elapsed milliseconds and honors reduced motion and `"animation":false`.
Call `finish_stream()` at EOF even when no more bytes arrive. A closed fence
is final as soon as the Markdown parser recognizes its closing line.

| Fence attribute `data-chart-state` | Preview |
| --- | --- |
| `pending` | Waiting for enough chart data or a drawable diagram prefix |
| `ready` | First usable gCharts snapshot |
| `updating` | More data or a changed configuration in the open fence |
| `completed` | Complete source validated at fence close or EOF |
| `error` | Original code and a diagnostic |

During an open JSON fence, a comma or closing bracket commits whole
`series.data` items. A partial number, string, tuple or object stays buffered.
The preview synthesizes closing delimiters only for a temporary snapshot.
The final validation always uses the actual code. If just one series grew
and all preceding values and settings match, the plot uses `appendData`.
Other changes replace the option on that plot. The `data-chart-update`
attribute reports `created`, `cached`, `appended` or `replaced`.

Mermaid, Graphviz/DOT and Infographic can draw before the fence closes.
Each frame tries the complete lines received so far. A partial line stays
buffered. If the new lines are part of an unfinished statement, the last
usable drawing remains visible. A DOT draft can use a temporary outer
closing brace. Closing the fence or reaching EOF always validates the
original input. Unchanged closed diagrams reuse their recorded drawing.

Diagram fences also receive `.md-diagram-block`. Once a drawing is
available, `--md-diagram-ratio` gives its aspect ratio and
`--md-diagram-max-h` gives its height at maximum zoom. Hosts can override
the fixed chart height with `height: auto` and use these values for
`aspect-ratio` and `max-height`. The [OpenUI preview](../../openui/src/agent_preview.cpp)
does this for Mermaid, DOT and Infographic.

For custom hosts with image loaders, call `Renderer::detach()` before
replacing elements and `rebuild_stream(host, finished, load, hints)` after
publication. Drive `Renderer::update(delta_ms)` while `needs_frame_update()`
is true and record `paint()` as usual. Call `reset()` between unrelated
messages or asset roots. The Tango terminal continues to show fence source.

## Installed SDK

Slate imports `markdown_parser` and `markdown_html` from the installed
SaltsBase SDK and `cmeta_cmeta` for the UI state projection. Select matching
installations with `SALTS_BASE_ROOT` and `CMETA_ROOT`. The adapter and Tango
builds use the same packages as the main project.

The current parser headers are `<markdown.h>` and `<markdown_html.h>`.
Their functions and types use `md_*`; the published `SALTS_MD_*` constants
remain unchanged. The gUIkits forwarding functions keep ownership in that parser,
and introduce no additional parsing or compatibility implementation.

See the [SaltsBase parser](https://github.com/qigao/salts-base/tree/v0.1.17/parser/markdown)
and [CMeta SDK](https://github.com/qigao/cmeta/tree/v0.1.15) for the selected
public package contracts. SaltsUtils remains a separate full-application
dependency where its own modules are used; it no longer owns Markdown.

## Test ownership

The [C adapter tests](tests/) exercise the public API and Tango consumer.
The [preview tests](renderer/tests/) belong to the renderer's Slate project.
Run both from the repository root with
`slate test --targets markdown_adapter_test ui_core_test markdown_tango_candidate_test markdown_renderer_test`.

The gUIkits tests also exercise the Markdown widget. Parser-specific C11 tests,
CommonMark 0.31.2 official `spec.txt`, pinned SAFE/SPEC baselines, cmark-gfm
and Mistune independent oracles live in SaltsBase `parser/markdown/tests`.

RichDoc node offsets refer to decoded semantic text, not original raw
Markdown bytes. TurboAgent raw-source evidence requires SaltsUtils #725.
