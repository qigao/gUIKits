# Streaming Agent UI demo

The desktop demo runs entirely on local sample data. A v2 form submits
filters to a host-owned confirmation panel. The local simulator reads the
confirmed JSON and streams a new Markdown response with a gCharts bar chart,
a native progress bar and a table. It needs no credentials or network access.

## Run on Windows

Use the [desktop SDK](../../../README.md#desktop-sdk) specified by the repository.
On Windows with Vulkan available, run these commands from the repository root.

```powershell
$env:GCANVAS_SDK_ROOT = (Resolve-Path 'build/dependencies/gcanvas-sdk-0.0.18/windows-x64').Path
slate build --preset windows-llvm-mingw --target guikits_agent_stream
.\out\windows-llvm-mingw\windows-x64\llvm-mingw-x64\bin\guikits_agent_stream.exe
```

The latency report sidebar uses the v2 form protocol. Two options select a raw
[OpenUI Lang](../../docs/agent_streaming_ui/openui.md) response.

| Option | Component library | Report controls |
| --- | --- | --- |
| `--openui` | Native gUIkits | Live refresh, threshold and table visibility checkboxes |
| `--react-ui` | OpenUI `openuiLibrary` positional signatures | Refresh and sample selectors, metric cards, a `BarChart` and a column-based `Table` |

For `--react-ui`, wait until the last sample arrives, choose **≥ mean** under
**Samples**, then select **Every 2 s** under **Refresh**. The two selectors,
cards, plot and table are native widgets. **Find peak** freezes the selected
samples for review. **Add latency range**, **Save report** and **Restore**
work with either library. See the [gallery](../../docs/agent_streaming_ui/openui_gallery.md)
for standalone programs. The executable needs no browser or Node.js.

### Stream a Markdown document

```powershell
$app = '.\out\windows-llvm-mingw\windows-x64\llvm-mingw-x64\bin\guikits_agent_stream.exe'
& $app --markdown
& $app --markdown openui/docs/agent_streaming_ui/streaming.md
```

The [sample response](../../docs/agent_streaming_ui/streaming.md) combines
prose and a read-only OpenUI block. Select **复查流程** to watch a Mermaid
decision tree appear one edge at a time. Keep it open as the readings arrive.
The progress bar, badge and table update together. Pause at two sites, then
resume to see the third reading exceed the 80 ms target. Select **延迟对比**
to see the bar chart with all readings so far. Replay starts a new response
on the first tab. Pass a UTF-8 document smaller than 1 MiB to use your own text.
`--markdown` keeps the document intact, including plain Markdown without any
UI fences. `--gallery` runs individual OpenUI programs as interactive pages.

Scroll up in `--markdown` to inspect earlier results while the response
continues to arrive. **Jump to latest** returns to the bottom, restores
focus to the document and resumes following. It also works during a pause
without restarting playback. When the document has focus, Home and End
move to the start and end.

To check reflow, pause the report and scroll up to the diagram. Enlarge the
window until the entire report fits. **Jump to latest** disappears. Shrink
the window again to return to the same reading position. Activate the button
and repeat the resize to keep the latest reading in view instead.

For a text example, open a long paragraph with `--markdown`. Scroll halfway
down the paragraph and widen the window. The word that started the top line
should still be on that line, even if earlier words now fit beside it.
Restore the original width to return to the original line break.

Applications can use the [standard streaming library](../../README.md#streaming-markdown-and-openui)
directly. The player uses the same preset with a single-message transcript
window so it can replay and preserve the reader's scroll position.
For one mounted response, see [Follow a single response](../../README.md#follow-a-single-response).

### Browse the component gallery

```powershell
$app = '.\out\windows-llvm-mingw\windows-x64\llvm-mingw-x64\bin\guikits_agent_stream.exe'
& $app --gallery
& $app --gallery openui/docs/agent_streaming_ui/analytics.openui
```

Choose one of 18 streamed programs. During automatic playback, the gallery
returns to the program title on completion. Scroll up while data arrives
to keep reading at that position through the final update.

Page 2 streams eight readings into
three metrics, three charts and a table. Press **Pause** to inspect a
partial report, switch charts, then **Resume** to receive the next row.
The current tab stays selected. Use the arrow keys to choose a priority
on page 5. On page 6, pause while region chips and sample cards arrive.
After playback, try the switch, select multiple regions, or click the
active card again to clear it. Edit stock on page 7 or open details on
page 8. On page 12, reverse the sort and edit
the first ticket, then sort again to locate the change by ticket number.
The bundled task list on page 13 lets you add, rename, complete and remove
items. Try a duplicate title to see a failed mutation preserve the draft.
Page 14 streams a regional baseline point by point. Use **下一站** to move
from Singapore to Tokyo. The P95 alert, chart, table and **分析此站** message
all use the newly selected region. **上一站** cycles back.
Page 15 uses the Native library and the [gCharts world map](../../../charts/README.md#regional-maps).
Watch four regional readings arrive, then use **仅告警** to keep the
two at or above 100 ms. Drag to pan, zoom at the pointer, or use
**看全球** and **看亚太** to switch views. **分析** previews a message
about the displayed rows.
Page 16 [combines ReactUI and native components](../../docs/agent_streaming_ui/openui_gallery.md#分区发布进度)
in one session. The same four simulated rollout records feed the regional
map, progress bar and bar chart. Select **仅未完成** to see the two unfinished
regions and an average of 72%. **看明细** switches to a ReactUI table.
Page 17 shows [release diagrams](../../docs/agent_streaming_ui/openui_gallery.md#发布流程与依赖).
Pause after the first Mermaid edge, then resume to see both branches.
Switch to the service dependencies to watch the DOT graph grow, then
open the last tab to see the Infographic test results arrive in order.
Page 18 uses `@Each` to build [one tab per site](../../docs/agent_streaming_ui/openui_gallery.md#逐站生成趋势图).
On narrow screens, use the arrows at the ends of the tab strip to page
through the eight sites. Focus the strip and press End to select **孟买**,
then press **延迟优先**. The tabs and table reorder together while the same
site stays selected. Press **原始顺序** to restore arrival order.
**Replay** resets the active page, including its in-memory task list.
The gallery previews messages locally. Only the bundled task list receives
simulated tool replies. The host never contacts a server or sends a chat
turn. It accepts a raw program or a Markdown file with 1–128 top-level
program fences, up to 64 KiB per program and 1 MiB per file. The gallery
uses ReactUI for `.openui` files and `openui` or `openui-lang` fences.
The gallery host uses the standard extensions `Chart`, `Mermaid`, `Graphviz`,
`Infographic`, `Progress`, `Badge` and `Checkbox` for these programs.
Other hosts select their own components before streaming.
Choose Native with a `.native.openui` file or an `openui-native` fence.
Slate copies the gallery, a fallback CJK font and the
[Studio Emoji assets](../../../gUIkits/examples/fonts/prepare_emoji.py) beside the executable.
Page 9 shows a flag, a skin tone and a joined sequence. The desktop
renderer uses a bundled map of 3,759 combinations, keeping the original
UTF-8 in the message. If the pair is missing, interactive runs try the
system emoji font. Smoke tests require the bundled pair.

### Use the latency report

For `--openui`, follow the checkbox workflow below.
Once the OpenUI stream finishes, check **At or above average**.
The API report keeps two of six samples (156 ms and 124 ms), ordered by
latency in both the chart and table. Uncheck it to restore chronological
order. Toggle **Table** to hide or restore the table. Both controls
work locally without starting another report.

Select **Find peak**. The host panel shows which samples the button
selected. Choose **Apply locally** to find the maximum in that frozen set.
For the initial API report the result is 156 ms at 10:04. **Cancel** returns
to the report without computing the result. Live updates pause during review.

With the two slower samples visible, select **Add latency range**. The local
agent sends two assignments while the current report remains interactive.
After the second one arrives, the report shows 124–156 ms. Select **Save
report**, clear the filter and watch the range change to 48–156 ms. Select
**Remove latency range**, then **Restore**. A fresh session reopens the
saved range, chart and table with the filter checked. The example holds one saved
message in memory until the window closes. The separate request form
keeps its own values.

Choose **Refresh every 2 seconds** to follow a six-minute
window of simulated measurements. Each tick advances one simulated minute.
The chart, average, range and table use the same rows. Clear the checkbox
to return to the original streamed samples. Restoring a saved live report
starts a new read using the saved filters.

Combine `--openui --smoke` for the hidden Vulkan run.

1. Watch six API samples arrive in the chart and table.
2. Choose **Worker**, check **Only samples over 100 ms** and select **Review filters**.
3. Change the checkbox again. The confirmation panel retains the values at submission.
4. Choose **Apply locally** to start a new report with four worker samples. **Cancel** keeps the current report running.

## Integration

[demo.cpp](demo.cpp) mounts a fixed trusted form in `AgentPreview`.
It grants only `filter_latency` with the `service` and `slow` fields.
The host displays the submitted values outside the generated content.
A decision on the displayed sequence is processed between dispatches.
`Demo::receive` is the local receiver for the [confirmed JSON](../../README.md#confirming-and-forwarding-events).

Each response has its own `AgentStreamSession`. The host maps the Markdown
image key `pulse` to a local inline SVG when the response first mounts.
See [host-approved images](../../README.md#host-approved-images).
A one-message
`AgentTranscriptWindow` replaces a previous report and reuses its detached
controls. The form stays mounted across reports. `Demo::tick_at` publishes
one chunk at a time. The [frame hook](main.cpp) calls `box.update_view(false)`
to resolve layout, then `after_layout()` restores the reading position
before the host paints the frame.
`Demo::next_wake` gives the adaptive window the next chunk, edit or query
deadline. With a finished report and refresh turned off, the demo requests
no periodic wakeups.

In OpenUI mode, `register_library` supplies a pure `@FormatLatency`
formatter for table cells and declares `@FindPeak(service, samples)`.
The host checks the current button and revision before granting it.
`Demo::review_peak` takes a native click, starts the action and projects
only the `high` control. In Native mode this is a checkbox under
`formState.filters.high`. In ReactUI mode it is a selector under
`formState.high`. The simulator validates
the selected samples in `params` separately. Only one confirmation can be
active across the form and report. On a narrow window the whole review
panel scrolls into view and a confirmed result stays visible.
`Demo::refresh_samples` accepts only the local
`demo_latency` query with validated arguments and a two-second period.
Polling waits during a report edit so the timer cannot invalidate the edit.

## Verify

The integration test drives the application without a native window.
The optional smoke run uses the same event loop in a hidden Vulkan window.
In OpenUI mode it also toggles live samples, waits for the next real deadline
and verifies two reads on the same chart, then reviews and confirms a peak.

```powershell
slate test --preset windows-llvm-mingw --targets test_guikits_agent_stream openui_agent_stream_test openui_library_test
.\out\windows-llvm-mingw\windows-x64\llvm-mingw-x64\bin\guikits_agent_stream.exe --smoke
.\out\windows-llvm-mingw\windows-x64\llvm-mingw-x64\bin\guikits_agent_stream.exe --openui --smoke
.\out\windows-llvm-mingw\windows-x64\llvm-mingw-x64\bin\guikits_agent_stream.exe --react-ui --smoke
.\out\windows-llvm-mingw\windows-x64\llvm-mingw-x64\bin\guikits_agent_stream.exe --gallery --smoke
```
