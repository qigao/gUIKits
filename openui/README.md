# OpenUI

`openui` is a C++17 desktop library for agent responses. It interprets a
[native subset of OpenUI Lang](docs/agent_streaming_ui/openui.md) and
maps component calls to the existing libraries in this repository.

| Responsibility | Implementation |
| --- | --- |
| Message assembly, OpenUI expressions, component bindings and action review | [OpenUI](src/) |
| Native controls, layout, focus and input | [gUIkits](../gUIkits/README.md) |
| Charts, diagrams, geographic projection and regional lookup | [gCharts](../charts/README.md) |
| Document ranges, inline images and chart fences | [Markdown renderer](../shared/markdown/README.md#native-preview) |

The [Slate target](module.json) links these libraries in one direction.
The widgets, chart engine and Markdown renderer can each run without OpenUI.
The ReactUI profile selects argument conventions. It requires no React or
JavaScript runtime.

## Streaming Markdown and OpenUI

Link the C++17 desktop target `openui` and include
[`<openui/openui.h>`](include/openui/openui.h). Start one
`openui::Stream` per assistant response. The default accepts Markdown text,
Unicode emoji and top-level `openui`, `openui-lang`, `gcharts`, `mermaid`,
`dot`, `infographic` and `guikits` fences. See a [complete document](docs/agent_streaming_ui/streaming.md)
and the [desktop player](examples/agent_stream/README.md#stream-a-markdown-document).

Use `Tabs(@Each(rows,"r",TabItem(r.id,r.name,[Label(r.note)])))` to add
a page per incoming record. `Accordion` supports the same pattern with
`AccordionItem`. Give each of the eight possible pages a unique string key
that stays with its record through sorting. The [site trends example](docs/agent_streaming_ui/openui_gallery.md#逐站生成趋势图)
streams native line charts and a summary table from the same records.

```cpp
#include <openui/openui.h>

int main() {
  openui::Stream response;
  if (response.append("## Rollout\n\n~~~openui\nroot = Stack([meter])\n")
      != openui::AgentAppend::Accepted) return 1;
  if (!response.flush()) return 1;
  if (response.append("meter = Progress(75,\"3 of 4\")\n~~~\n")
      != openui::AgentAppend::Accepted || !response.finish()) return 1;
  const auto page = response.snapshot();
  const auto* meter = page->find("meter");
  return meter && meter->value == 75 ? 0 : 1;
}
```

The [model-only consumer](tests/consumer/stream.cpp) runs without a
window. A [mounted consumer](tests/consumer/view.cpp) also links
`gUIkits`. Load `box.load_style_layer(openui::agent_preview_styles())` once
for the starter theme, then construct `openui::Stream response(box, host)`
on the UI thread. Reserve an empty element for `host`. Destroy the stream
before the element or Box. A model-only stream can run on a worker and
send immutable snapshots to an [AgentTranscriptWindow](#a-bounded-conversation-window).

| `openui::StreamFormat` | Input | Standard component set |
| --- | --- | --- |
| `Markdown` (default) | Prose with fenced programs | Display-capable ReactUI components, `Chart`, `Mermaid`, `Graphviz`, `Infographic`, `Progress` and `Badge` |
| `OpenUI` | Raw OpenUI Lang assignments | 82 ReactUI signatures plus the six native display components above and `Checkbox` |
| `OpenUIMessage` | An OpenUI message with a content section | Same interactive components as `OpenUI` |

Pass the format to the constructor, for example
`openui::Stream response(openui::StreamFormat::OpenUI)`. For a mounted
view pass it as the third argument. The format stays fixed for the response.

1. Use `response.session()` to register any extra native components. Markdown
   accepts display components only. Interactive formats also allow custom
   functions and actions. Check registration results before reading
   `response.system_prompt()` and `response.schema()` for this session.
   The schema describes OpenUI arguments in positional order. Preserve JSON
   property order when passing it to a reference parser with the root `Stack`.
2. Append copied chunks with `append(bytes)`, or use `append(byteOffset, bytes)`
   to detect retransmission, gaps and conflicts. Only `Accepted` changes the
   source. `Duplicate` is a harmless retry.
3. Call `flush()` once per frame, between event dispatch and Box update.
   In Markdown mode the complete UTF-8 prefix is ready to display, even if
   a character spans chunks. The byte offset includes any buffered suffix.
   Call `finish()` at EOF to publish the final frame or `cancel()` to withdraw
   provisional controls. If the input contains malformed UTF-8 or ends partway
   through a character, `finish()` returns false and keeps the last usable
   snapshot. Inspect block errors and diagnostics even when publication succeeds.
4. After an interactive program finishes, keep calling `flush()` to synchronize
   native edits. `preview()` returns the mounted view or null. Host-reviewed
   actions and tool calls use the existing [OpenUI API](docs/agent_streaming_ui/openui.md).
   Parsing and rendering perform no network calls.

For existing `AgentStreamSession` or `AgentPreview` integrations, select an
OpenUI protocol and call `use_standard_openui_library()` on the session before
registration or the first byte. The low-level constructors keep their
original defaults. For exact ReactUI or Native signatures, see
[customizing the registry](#streaming-native-controls-on-desktop).

### Follow a single response

By default the application controls scrolling. For a chat view, bind a
mounted `Stream` to its host or to an ancestor with a bounded height and
vertical scrolling. The starter class `agent-viewport` fills its parent and
enables scrolling. Existing scroll containers can keep their own styles.

```cpp
box.load_style_layer(openui::agent_preview_styles());
auto* host = box.create("div", "answer");
host->add_class("agent-viewport");
box.set_root(host);
openui::Stream response(box, *host);
if (!response.set_scroll_viewport(host)) return false;

auto layout = [&] {
  box.update_time(16);
  box.update_view(false);   // Measure and lay out without painting.
  response.after_layout();
  box.update();             // Paint at the restored position.
};
auto present = [&](std::string_view bytes, bool last) {
  if (response.append(bytes) != openui::AgentAppend::Accepted) return false;
  if (!(last ? response.finish() : response.flush())) return false;
  layout();
  return true;
};
```

An initially empty viewport follows the first frame to the bottom. Scrolling
up keeps the top Markdown block or named control in place as new content
arrives. Scroll back to the bottom to resume following. Multiple publications,
image changes and OpenUI patches before the next layout share one reading
position. A newer scroll takes priority over a pending update.

Run `layout()` on scroll and resize frames too, even during a pause or
after `finish()`. Calling `after_layout()` between layout and paint avoids
showing the old scroll offset for one frame. A host that paints automatically
can run `box.update_view(false)` and `response.after_layout()` in its
[before-frame hook](examples/agent_stream/main.cpp) and leave painting to
the host. You can resize without calling `flush()`.

In a long paragraph, the first visible line can start with a different
word after resizing. OpenUI keeps the original word on that line and
preserves the vertical offset within the line. This works for Markdown
paragraphs and headings, `MarkDownRenderer` and `TextContent`. The same
gUIkits layout that draws the text determines the line breaks, including
for flags, skin tones and joined emoji. Other blocks, including diagrams,
keep their pixel offset. If the whole reply temporarily fits, shrinking
the window restores the reading position. Readers at the bottom stay there.

Keep the viewport alive while bound. Call `response.set_scroll_viewport(nullptr)`
to stop following and discard pending positioning. An unrelated element is
rejected without disturbing the current binding. Model-only streams return
`false`. The same methods are available on `AgentPreview`.

### Configure scrolling

Use `set_scroll_options()` on a mounted `Stream`, its `AgentPreview` or
an `AgentTranscriptWindow`. For a 16-pixel overlay and a 32-pixel zone
where new content should follow the bottom, configure the view as follows.

```cpp
openui::ScrollOptions options;
options.anchor_offset = 16.0f;
options.tail_threshold = 32.0f;
options.follow_tail = true;
if (!response.set_scroll_options(options)) return false;
```

| Setting | Default | Behavior |
| --- | --- | --- |
| `anchor_offset` | `0` | Measure and restore the reading point this many logical pixels below the viewport top. |
| `tail_threshold` | `2` | Follow when the distance to the bottom is at most this many logical pixels. Zero requires the exact bottom. |
| `follow_tail` | `true` | Set to `false` to start a mounted reply at the top and keep the reading point even at the end. |

You can configure a preview before binding its viewport. The options survive
unbinding. A model-only stream returns `false`. Configure its transcript
window instead. Negative or non-finite distances return `false` and leave
the previous settings intact. Pass `{}` to restore defaults.

Changing the inset while reading moves the current reading point once at
the next `after_layout()`. Later updates sample at that same inset, so the
offset does not accumulate. The inset stays inside the viewport and adds
no padding. Scroll limits still apply. A pending jump to the bottom can be
cancelled by disabling following before layout. A newer manual scroll wins.

### Migrating from the Markdown SDK

Link `openui` for agent responses and include `<openui/openui.h>`.
Use `openui::Stream` and the `openui::` namespace for agent and protocol types.
Install into a fresh SDK prefix and rebuild the application. The previous
Markdown headers for agent responses have been removed.

Applications using only `markdown::Renderer` or `markdown::StreamingWidget`
continue to link `markdown`. The standalone Markdown package has no OpenUI
dependency.

### Install and test the SDK

Use the [desktop build prerequisites](../README.md#build-with-slate)
and a matching compiler and runtime. The standalone install includes
OpenUI, the Markdown renderer, the gUIkits SDK and the gCharts runtime.
The [consumer project](tests/consumer/slate.json) imports the
installed packages and the matching Salts, CMeta and gCanvas SDKs. It has
no include path to this workspace and uses no JavaScript runtime.

For the separate consumer project, set `SALTS_BASE_ROOT`, `SALTS_UTILS_ROOT`,
`CMETA_ROOT`, `GCANVAS_SDK_ROOT` and on Windows `LLVM_MINGW_ROOT` to absolute
paths in the process environment. The root project's `.env` applies only to
the producer. Run these commands from the repository root.

```powershell
slate install --preset windows-llvm-mingw --target openui --components runtime,dev --prefix out/openui-sdk
python -B tools/slate/check_shared_sdk.py --openui-only out/openui-sdk
$env:OPENUI_SDK_ROOT = (Resolve-Path 'out/openui-sdk').Path
slate test --root openui/tests/consumer --build-dir "$PWD/out/openui-consumer"
```

For in-tree development run
`slate test --preset windows-llvm-mingw --label openui`.

## Streaming native controls on desktop

For the opt-in [OpenUI Lang subset](docs/agent_streaming_ui/openui.md)
select `AgentProtocol::OpenUI` for raw assignments, or
`AgentProtocol::OpenUIMarkdown` for display-only `openui` or `openui-lang` fences mixed
with Markdown and v1 controls. The native component registry exports
`openui_schema()` and `openui_prompt()`. The default protocol stays unchanged.

When consuming the positional signatures of `@openuidev/react-ui`, call
`session.set_openui_library(OpenUILibrary::ReactUI)` before registering
extensions, appending input or restoring an archive. This is an explicit
choice because `Card`, `Table` and form arguments differ between libraries.
Use the selected session's schema and system prompt. The [component
gallery](docs/agent_streaming_ui/openui_gallery.md) exercises
the native adapters for all 82 signatures of `openuiLibrary` 0.20.8. The
presentation differs for several controls, including inline dialogs and
tabbed carousels. See the [compatibility notes](docs/agent_streaming_ui/openui.md).

To use gCharts options alongside ReactUI components, register the native
names you need before the first byte and before reading the session schema.

```cpp
AgentStreamSession session(AgentProtocol::OpenUI);
if (!session.set_openui_library(OpenUILibrary::ReactUI) ||
    !session.register_openui_native_component("Chart") ||
    !session.register_openui_native_component("Progress") ||
    !session.register_openui_native_component("Table", "DataTable")) return false;
auto schema = session.openui_library_schema();
auto prompt = session.openui_system_prompt();
```

Here `Table([Col(...)])` keeps the ReactUI signature, while
`DataTable(columns, rows)` takes native row data. Registration rejects
duplicates, reserved names and unknown native targets. Recreate the same
registry before restoring an archive. Embedded Markdown accepts display
extensions only. The [rollout dashboard](docs/agent_streaming_ui/openui_gallery.md#分区发布进度)
uses the existing gCharts region registry, a ReactUI bar chart and native
gUIkits controls in one stream.

The standard preset and the Native library accept [three diagram
components](docs/agent_streaming_ui/openui_gallery.md#发布流程与依赖).
Pass source as a quoted string with `\n` for line breaks. Put each edge
or item on a separate line. A `flush()` after `A[Build] --> B[Test]\n`
can already show the first edge while the string is still open.

```openui
root = Stack([flow,services])
flow = Mermaid("flowchart LR\nA[Build] --> B[Test]\nB --> C[Deploy]")
services = Graphviz("digraph G {\nAPI -> Cache;\nAPI -> Database;\n}")
```

`Infographic(source)` accepts the gCharts Infographic format. Standalone
Markdown also accepts `mermaid`, `dot` or `graphviz`, and `infographic`
fences. Both paths use the same gCharts recorder. Charts and diagrams
share the limit of 24 per response. A model-only stream exposes the
source in `AgentControl::text` and the format in `diagram_language`.
While `diagram_draft` is true, `text` contains only complete source lines.
The mounted view keeps its last usable drawing across incomplete syntax.
Closing the call or fence validates the full input, including the final
line. For DOT, a temporary closing brace is used only during preview.

With `agent_preview_styles()`, both the components and their Markdown
fences fit the recorded diagram to the available width. The default
height ranges from 96 to 360 px. Resizing reuses the recorded drawing.
DOT accepts chains such as `digraph G { API -> Queue -> Worker }`.
Trailing attributes apply to each link in the chain.

For early previews, declare `root` and its components first, then
stream their shared data in a named array such as `samples = [{time:"10:00",ms:42}, …]`.
With each outer comma or closing bracket, a flush can update the metrics,
charts and table together. Both libraries support this in raw programs and
stored message content. The [Native map example](docs/agent_streaming_ui/openui_gallery.md#区域延迟地图)
plots region names against the gCharts registry. Chart hover, selection
and geographic pan and zoom stay local to completed programs.
For an inline `Chart` assignment, put `type` before `series.data` or
declare `series` before `dataset.source`. Each comma or closing bracket
can publish a complete literal row. A partial coordinate or exponent
stays buffered. This also works with a registered chart alias in ReactUI.

In ReactUI, all nine charts and `Table` also support inline
arrays. For example, `LineChart(["a","b"], [Series("Q",[12,3` can show 12
while waiting for the second number to finish. A new `Stack` or `Card`
can display completed children and a growing text literal. Form options,
steps, tabs, cards and list items can also appear progressively. Fields
stay disabled while the stream is open. Long component
previews batch up to 512 bytes at a time within the 64 KiB program and
rendered tree limits. `finish()` validates the original bytes and exact
series lengths. Redefinitions, state and host functions wait for a complete
statement. Queries and actions stay inactive until `finish()`.

Use `rows.length` for the count, `rows[$i].name` to read a row, `rows.name`
for a whole column and `row["unit price"]` for a key containing a space.
String lengths and indices count UTF-16 code units. A missing item or a
single surrogate maps to `null`. Concatenation converts null to empty text,
arrays to comma-separated text and objects to `[object Object]`. Pass an
object directly as an action context to keep its fields. Try **Live metrics**
and **Region explorer** in `--gallery`.

In raw mode, call `AgentPreview::flush()` after input dispatch to publish
bound field edits. Multi-step actions pause at each external request or
event until the host explicitly resumes or declines the step.
Claim approved writes with `start_openui_mutation` and report the outcome
against the running snapshot with `complete_openui_mutation`. The program
can display `status` and read `data` or a host-supplied `error`.
Register trusted, synchronous data functions with `register_openui_function`
and typed event declarations with `register_openui_action` before the first
chunk. The session's `openui_library_schema()` and
`openui_system_prompt()` include their typed signatures. Use
`openui_system_prompt(true)` for subsequent edits.

For `@ToAssistant(message, context?)` or a custom action, inspect the current
`pending_effect` after `begin_openui_action`. Preview the full event with
`openui_event_json(*paused, {"fieldId"}, "formName")`. The field list is
optional and defaults to an empty form. To include selected state variables,
pass their names at the start of the action, e.g.
`begin_openui_action(*basis, "ask", {"$index"})`. The session captures
these values at each event in the sequence, preserving their `$` names at
the top level of `formState`. Other clicks start with no selection.
Check `params` separately because
expressions can put data there, including in `params.context`. For
`@ToAssistant`, `openui_user_message` builds a framed chat turn from the same
selection. Call `start_openui_event(*paused)` before delivery. Only dispatch
the reviewed payload if the claim succeeds. Use `resume_openui_action` with
the new running snapshot to report delivery success or failure. URL proposals
require an explicit `enable_openui_url_events()` before streaming. The
renderer never opens links or dispatches custom actions.

The optional fourth `Query` argument requests a refresh interval in seconds.
Use `next_openui_refresh()` and `poll_openui_queries()` on the session owner
to drive reads. Check each tool and its arguments before dispatching it.
Return the ticket and JSON via `complete_openui_query`, or pass `std::nullopt`
if the read fails or is declined. For mounted forms, use the preview or
transcript window's completion method so pending edits take precedence.
Use `request_openui_refresh` to retry a specific query. Mutations are never
scheduled. See the
[local example](examples/agent_stream/demo.cpp).

Use `AgentProtocol::OpenUIMessage` to stream a framed program without
applying its context. Save a finished snapshot with `save_openui_message`.
For trusted archives, `restore_openui_message` restores declared state in
a fresh raw OpenUI session. Pass `OpenUIStateFormat::Chat` as the third save
argument to write the react-ui assistant context array. Both state formats
restore automatically on explicit import. Register required functions and
actions again before restoring. Use `parse_openui_message(stored).content`
for the assistant history sent to a model.

For follow-up edits, use `openui_edit_prompt()` with the current program
from `stream.openui_content()`. Buffer the new response in `OpenUIPatch`
and commit with `view.finish_openui_patch(edit)` after the final chunk.
A stale patch leaves the user's latest edits intact.

Link `openui` and include `<openui/agent_preview.h>`. Use one
`openui::AgentPreview` per generated message on an empty, application-owned
container in a dedicated Box. The Box must outlive the preview. Only opt in
for streams that should produce UI. The ordinary Markdown widget, chart
preview and Tango still display `guikits` as source.

```cpp
box.load_style_layer(openui::agent_preview_styles());
auto* message = box.create("div", "answer");
box.set_root(message);
openui::AgentPreview preview(box, *message);
auto& stream = preview.stream();
auto frame = [&] {
  if (!preview.flush()) return false;
  box.update_time(16);
  box.update();
  return true;
};

auto status = stream.append(0, R"(~~~guikits
{"type":"table","id":"log","columns":["Step"],"rows":[["Build"],
)");
if (status == openui::AgentAppend::Accepted) frame(); // first row visible
status = stream.append(stream.source().size(), "[\"Test\"]]}\n~~~\n");
if (status == openui::AgentAppend::Accepted && stream.finish()) frame();
```

Call `append` on the owner with the transport byte offset. A matching
overlap is safe to retry. Treat `Gap` and `Conflict` as resynchronization
requests and `CapacityExceeded` as a rejected chunk. Coalesce chunks and
call `preview.flush()` outside dispatch, before the usual frame update.
Call `stream.finish()` at normal EOF or `stream.cancel()` on interruption,
then flush the preview. The host can [bind a scroll viewport](#follow-a-single-response)
or apply `gUIkits::StreamScrollFollow` around the frame. Images require explicit
[host approval](#host-approved-images).

Each top-level `guikits` fence holds one v1 JSON object. All controls and
layout containers share a message-local ID namespace. Follow-up `update`
and `append` blocks modify the original control, including hidden tabs.
Use `preview.find(id)` on the owner for a borrowed native element. Protocol
IDs are never Box IDs. A complete array item followed by a delimiter can
appear before the closing fence. The current provisional control has
`data-agent-state="preview"`. A rejected command restores committed data and
shows its source with an `agent-error` class and diagnostic title.

For model-only use, serialize calls to `openui::AgentStreamSession` on
one owner and retain `snapshot()` after a successful `flush()`. The snapshot
contains the immutable Markdown document, command states and typed controls.
Controls share unchanged data between revisions. Windowed widgets share the
prepared source until edited. For a conversation use the bounded window
below instead of creating another preview in the same Box for every response.

See the [example message](docs/agent_streaming_ui/example.md),
[JSON Schema](docs/agent_streaming_ui/v1.schema.json) and
[design](docs/AGENT_STREAMING_UI_DESIGN.md).

### Composing a dashboard

Use `row` for equal-width siblings, `column` for a vertical stack or
`grid` for one to four equal-width columns. Each accepts up to 16 children.
Cards accept the same layout types and cannot directly contain another card.
Set `columns` before `children` for early grid previews.

```guikits
{"type":"grid","columns":2,"children":[
  {"type":"progress","id":"cpu","label":"CPU","value":20},
  {"type":"progress","id":"ram","label":"Memory","value":48}
]}
```

```guikits
{"op":"update","id":"cpu","value":72}
```

`tabs` and `accordion` accept one to eight panels in `children`. Each
panel has a unique local `key`, a nonempty `title` of up to 64 Unicode
scalars and one `content` control. Wrap multiple controls in a `column`.
The first page is selected or expanded by default. The user can navigate
tabs with the arrow keys and toggle sections independently with Enter or
Space. These local actions send no data to the Agent.

The outer array previews each complete child or panel at a delimiter.
For large tables inside a panel, start with `rows: []` and stream rows
through subsequent `append` fences. This keeps the table visible as data
arrives. A control tree may reach six levels including the root, subject
to the 64-control message budget and 24-level JSON container limit.
Only the root can declare `v`. The [dashboard example](docs/agent_streaming_ui/layouts.md)
combines all five layouts with nested data updates.

### A bounded conversation window

`openui::AgentTranscriptWindow` in `<openui/agent_preview.h>` mounts
1–64 messages in one Box, depending on the capacity chosen by the host.
Give it an empty viewport with a constrained height. Keep the window alive
across frames and destroy it before the Box. Sessions can prepare snapshots
on workers. Send only their immutable snapshots to the UI owner.

```cpp
box.load_style_layer(openui::agent_preview_styles());
auto* viewport = box.create("div", "conversation");
box.set_root(viewport);
openui::AgentTranscriptWindow window(box, *viewport, 8);

// Each frame, supply the ordered slice of history to display.
auto present = [&](const std::vector<openui::AgentTranscriptWindow::Snapshot>& slice) {
  if (!window.show(slice)) return false;
  box.update_time(16);
  box.update_view(false);
  window.after_layout();
  box.update();
  return true;
};
```

Call `present({previous.snapshot(), live.snapshot()})` after successful
session flushes. Submit a new slice when the user pages through history.
The host owns history, pagination and any full-history scrollbar model.
Use `show({})` to clear the window. You can batch several `show()` and
`set_images()` calls before updating the Box. Call `window.after_layout()`
after layout and before paint to apply the position in the same frame. Keep
doing this on scroll and resize frames even when the slice is unchanged.

When a reader scrolls up, the window tracks the Markdown block or named
control at the top of the viewport. Paragraphs follow the same
[line positioning rules](#follow-a-single-response) as a mounted stream.
For example, a Mermaid diagram that
arrives above a visible chart moves the scroll offset to keep the chart in
place. Give controls stable IDs across revisions. If a block disappears
or a control becomes hidden, the window falls back to the offset within
the message. If that message leaves the window, the next overlapping
message keeps its position. A disjoint slice starts at the top.

By default, readers at the bottom follow new content while the previous
last message stays mounted. Use `window.set_scroll_options(options)` to
[configure scrolling](#configure-scrolling) for the entire window.
For a single mounted `Stream`, [opt in to following](#follow-a-single-response)
if the application wants the same reading behavior.

Each session gets a process-local `generation()`. Overlapping generations
retain their native controls and selection. Use `window.find(generation, id)`
for a borrowed element until the next `show()`. Do not attach persistent
bindings, handlers or IDs to pooled elements. The window rejects null
snapshots, duplicate generations, oversized slices and revisions older than
the current visible revision. Keep the latest revision in the host's history
for messages outside the window.

The pool grows on demand up to twice the visible capacity so a complete
replacement can be projected offscreen. New-message projection failures
leave the previous window mounted. An update of an overlapping message
changes its controls in place. The window does not roll back all in-place
updates on allocation failure. Eviction releases snapshots, list binders
and plots, clears interaction state and retains reusable Box-owned elements.
Reopening an evicted snapshot starts with fresh selection and expansion.
The pool bounds message slots, while element counts depend on the mix of
controls and Markdown ranges encountered in those slots.

### Host-approved images

The host supplies a per-message table mapping exact source keys to trusted
assets. This works with either Agent protocol. Markdown images accept local
raster paths or inline SVG supplied by the host. gCharts markers require a
raster path. The renderer never opens the source key as a file or URL.
Missing keys leave Markdown alternative text visible. A completed chart
with an unavailable marker shows its source and an error.

```cpp
openui::ImageMap images{
    {"logo", {"assets/logo.png", {}, 96, 48}},
    {"status", {{}, R"(<svg viewBox="0 0 16 16"><circle cx="8" cy="8" r="6"/></svg>)", 16, 16}}
};
// Before the first chunk or after a trusted asset becomes available.
bool accepted = preview.set_images(images);
// For a transcript, call after window.show(...) mounts this generation.
bool attached = window.set_images(generation, images);
```

For example, `![Service](logo)` and a gCharts data point with
`"image":"logo"` share one entry, even across separate Markdown ranges.
Keep the paths and SVG content under application control. The host is
responsible for verifying the actual assets and keeping them available.
The map accepts at most 64 keys, each nonempty, with positive dimensions
and exactly one of `path` or `svg_data`. Embedded NUL bytes are rejected.
Invalid entries reject the replacement and preserve the previous map.

Replace the whole map between dispatches and before layout. The change
redecorates mounted ranges without waiting for another source revision.
Pass `{}` to revoke all images. The map survives normal EOF and subsequent
chunks in an open stream. Publishing cancellation, eviction or teardown
releases the bindings. Remounting a history entry requires fresh approval.
The [desktop demo](examples/agent_stream/README.md) binds
an inline SVG once per response.

### Interactive forms and host actions

The default `DisplayV1` session rejects interactive commands. Opt into
`AgentProtocol::InteractiveV2` to accept [v2 forms and buttons](docs/agent_streaming_ui/forms.md)
alongside separate v1 data fences. Each interactive fence requires `"v":2`
and a message-local `id`. The complete fence must be admitted before any
interactive control mounts. Normal EOF counts as completion, cancellation
does not. See the [v2 schema](docs/agent_streaming_ui/v2.schema.json).

| Type | Fields | Local behavior |
| --- | --- | --- |
| `button` | `text` | Disabled until authorized by the host |
| `input` | `label`, optional `placeholder` and `value` | Plain text only |
| `select` | `label`, 1–32 `options` with unique `key` and nonempty `text`, optional `value` | Value is an option key |
| `checkbox` | `label`, optional boolean `checked` | Unchecked by default |
| `form` | Optional `title`, `submit` caption, 1–16 direct fields in `children` | Disabled submit button until authorized |

Child fields omit `v`. Standalone fields stay local. V1 operations cannot
modify interactive values. Edits survive unrelated streamed updates while
the message stays mounted. `find(form_id)` returns the submit button.
Do not use this surface for passwords or credentials.

```cpp
openui::AgentPreview preview(box, *message, openui::AgentProtocol::InteractiveV2);
auto& stream = preview.stream();
// Append and flush as above. After inspecting the committed controls in
// the forms.md example, authorize each intended action once on the UI owner.
const auto generation = stream.generation();
bool enabled = preview.authorize(
    {generation, "filter", "review_filter", {"query", "service", "failed"}});
bool refresh = preview.authorize({generation, "refresh", "refresh_list", {}});

// After native event dispatch, copy the request into trusted host UI.
// Display the host-selected destination, action and exact field values.
if (const auto* pending = preview.pending_event()) {
  openui::AgentEvent review = *pending;
  // Save review.sequence with the panel. Do not read a newer sequence
  // from preview when the user eventually clicks Confirm or Cancel.
}
```

The application chooses the action and field allowlist. A button accepts
no fields. A form requires a nonempty subset of its own field IDs without
duplicates. In the example `memo` never enters the request. Inputs and
selected keys are strings, checkbox values are booleans. Fields retain
the order specified by the host. Input values exceeding 1024 Unicode
scalars or containing invalid UTF-8 or NUL reject the entire submission.

An event records kind, generation, revision, process-local sequence,
control ID, action and fields. Each mounted message holds at most one
pending request. Further activations while it is pending or within 250 ms
of Box time are ignored. `revoke(id)` disables that button and drops its
pending request. Reauthorization replaces the previous grant. Cancellation
followed by publication, eviction and teardown clear all grants. Already
consumed requests belong to the host. Recheck their validity before acting.

### Confirming and forwarding events

`pending_event()` borrows an immutable request until the next mutation.
Use the sequence saved by the review panel. Call `reject_event(sequence)`
to discard it or `confirm_event(sequence)` to consume it and obtain UTF-8
JSON. A stale decision leaves any newer pending request untouched. Failed
serialization returns an empty optional and leaves the request available.
`take_event()` remains an alternative for hosts implementing their own
confirmation flow. It consumes the same slot immediately.

An example confirmed payload from the filter above follows.

```json
{
  "v": 2, "kind": "submit", "generation": "7", "revision": "12", "sequence": "3",
  "control_id": "filter", "action": "review_filter",
  "fields": {"query": "错误 🇸🇬", "service": "worker", "failed": false}
}
```

The three counters are decimal strings to preserve 64-bit precision. A
`click` carries an empty `fields` object. JSON object order is immaterial.
The host must bind the generation to the original conversation and destination
and revoke grants on disconnect or route changes. Counters are process-local.
Keep any network delivery, retry and deduplication state in the host.
The [desktop example](examples/agent_stream/README.md)
uses a local simulator to stream a new report after confirmation.

For history, prepare `AgentStreamSession(AgentProtocol::InteractiveV2)`
snapshots and use `window.authorize(permission)`, `window.pending_event(generation)`,
`window.confirm_event(generation, sequence)`, `window.reject_event(generation, sequence)`
and `window.revoke(generation, id)`. Authorize afresh after remounting.
Do not authorize a control solely because its ID matches a known string.
Verify its context, labels, field kinds and intended action. The host
owns event dispatch and can simulate input. Native activation is not
independent proof of a physical gesture. The renderer performs no network
request or tool invocation.

## OpenUI streaming benchmark

Build `slate build --preset windows-llvm-mingw --target openui_benchmark`
and run `openui_benchmark.exe` from the preset's `bin` directory.
Each TinyTest sample creates a `openui::Stream`, appends and flushes a
report, then calls `finish()`. The benchmark counts source records as
operations. It checks that the table and row count advance together, even
with single-byte delivery. Compare the same 512 rows delivered one at a time
in raw OpenUI and in a Markdown document with prose around the fence.
Both formats use the same ReactUI `Table`, gCharts `Chart` and gUIkits `Badge`.
The Markdown case also verifies that the fence commits at the end. The
timings cover CPU parsing and projection. Layout and graphics run separately.
Compare the same optimized build, machine, workload and delivery pattern.

The session's owner thread appends literal rows in source order. A draft
can reuse up to 64 KiB of encoded flat records until the current statement
ends. Nested values use the general evaluator. Both paths enforce the same
expression and expansion limits. If the encoded array exceeds the limit,
the preview keeps its last usable frame and the final parse reports the
error. The original stream remains authoritative. No pointers into the
draft escape to a snapshot, callback or worker. Closing the statement,
restarting the message, cancelling or destroying the session drops this
temporary storage. A caller can keep any already published snapshot.
