# Lightweight desktop controls and on-demand rendering

**Status** — The opt-in desktop controls, [Vulkan incremental rendering pilot](INCREMENTAL_RENDERING_DESIGN.md#implemented-api) and NED editor’s clamped-wheel fix are implemented. The host scheduling proposals remain separate.

## Decision

Keep the gUIkits element tree for layout, styling, focus, input and accessibility. Give desktop apps a small set of composable controls and one way to bind actions to them. Draw dense content such as an editor or chart inside one custom widget. Let the host decide **when** to paint and the renderer decide **what** can be reused.

Start by fixing redundant paints in NED. For [active scrolling](#active-scrolling), prioritize showing the latest position at the next refresh. Measure the whole workbench and use the toolbar dock as a small test of GPU surface reuse. Keep the control work independently shippable. A renderer experiment should require no rewrite of the workbench XML.

| Approach | Effect on this workload | Decision |
|---|---|---|
| Convert the workbench to immediate mode | Can reduce widget and recording overhead. Submitting the same visible geometry every frame still incurs GPU work. NED already draws visible editor rows in one widget. | Keep custom drawing for dense content. |
| Add WTL-style command and control conveniences | Lets menus, shortcuts and toolbars share behavior and refresh only changed state. | Reuse existing widgets and make desktop registration explicit. |
| Skip unchanged paints and reuse stable pixels | Addresses stationary wheel input and active scrolling separately. Reuse adds texture memory and a composition pass. | Ship the first fix independently. Gate reuse on measurements. |

## Evidence and scope

The local probe used NED's release workbench, gUIkits 0.3.1 and gCanvas 0.0.18. It opened 1,800 generated lines in a hidden 1160 × 760 Vulkan window with VSync off on a GeForce RTX 4060 Laptop GPU. The editor measured 908 × 601. Each run targeted three seconds. The prototype changed the wheel handler in a test copy.

| Workload | Baseline paints | Prototype paints | Process 3D busy, baseline → prototype |
|---|---:|---:|---:|
| Unfocused idle | 0 | 0 | <0.1% → 0.2% |
| Focused idle, blinking caret | 6 | 6 | 5.5% → 5.7% |
| 360 wheel events clamped at top | 360 | 0 | 87.6% → 3.1% |
| 360 wheel events clamped at bottom | 360 | 0 | 96.2% → 7.4% |
| 360 wheel events moving 600 rows | 360 | 360 | 97.5% → 89.7% |
| Same movement, two events per frame | 180 | 180 | 90.6% → 91.0% |

The moving test took 3.00 s on the baseline and 3.99 s on the prototype. These samples support suppressing stationary paints. They do not establish a speedup during movement or a utilization target for a visible app. The 3D figure uses the busiest per-process Windows 3D engine counter. Queued work and sampling lag can leave a nonzero reading after the last paint.

At 60 paints/s, the full workbench recorded 1,458–1,459 UI commands. With siblings hidden and editor geometry preserved, it recorded 94. GPU p95 was 5.62 and 9.25 ms in two full runs, versus 1.44 and 4.10 ms with siblings hidden. The root plus **`toolbar-dock-top`** recorded 648 commands, including state changes and clips. The root alone recorded eight. GPU draw counts and compositing costs still need measurement.

The local diagnostic files under `out/ned-render-review` are optional, untracked evidence. To recreate the workload independently, drive `Workbench::tick` and `pump_once` with a fresh session, 40 logical pixels per wheel step and 120 events/s. Compare one and two steps per paint. Record elapsed time, final offsets and actual submitted frames.

## Desktop controls

The [desktop registry](../src/components/desktop/desktop_registry.cpp) lives in `gUIkits`. Enable it for each window that uses these controls. Registration checks every tag for conflicts before adding any. Existing apps can continue using `standard_registry()` and their own widget tags.

```cpp
#include <gUIkits/components/registry.h>
#include <gUIkits/components/command_bar_widget.h>

using namespace gUIkits;
auto commands = std::make_shared<DesktopCommands>();
auto widgets = components::standard_registry();
if (auto error = components::register_desktop_controls(widgets, commands))
  throw std::runtime_error(error.message);

commands->define("file.save", {"Save", save_active_document, true, false,
    {KeyCode::S, int(KeyMod::Control), "Ctrl+S"}});
commands->set_enabled("file.save", document.modified());
```

Use the same registry for `compile_ui_xml` and `UiDocumentInstantiator::instantiate`. This example uses a single command in a menu and toolbar.

```xml
<ui name="Workbench">
  <main>
    <desktop-menubar id="menus">
      <desktop-menu label="File"><desktop-action command="file.save"/></desktop-menu>
    </desktop-menubar>
    <desktop-rebar id="dock">
      <desktop-band name="files" size="160">
        <desktop-action command="file.save"/>
      </desktop-band>
    </desktop-rebar>
    <desktop-virtual-tree id="changes" row-height="22">
      <desktop-node value="modified" label="Modified files" expanded="true">
        <desktop-node value="src/main.cpp" label="main.cpp"/>
      </desktop-node>
    </desktop-virtual-tree>
    <desktop-status id="status">
      <desktop-field name="message" label="Ready"/>
      <desktop-field name="branch" label="main" size="120"/>
    </desktop-status>
  </main>
</ui>
```

| Tags | C++ API and behavior |
|---|---|
| `desktop-command-bar`, `desktop-toolbar` | [CommandBarWidget](../include/gUIkits/components/command_bar_widget.h) accepts actions, separators and popup headings. The existing icon-based `ToolbarWidget` remains available to C++ callers. |
| `desktop-menubar`, `desktop-menu` | `MenuBarWidget` uses `MenuWidget` for the overlay. A standalone menu is a single heading. Popup children are `desktop-action` and `desktop-separator`. Use the arrow keys to navigate, Enter to invoke and Escape to close. |
| `desktop-rebar` | `ReBarWidget` lays out one row of named `desktop-band` groups. Drag a left grip to reorder, drag a right edge to resize. `size` is the preferred width in pixels. Call `dock_band(index, destination)` to move a group between rows sharing a command table. Floating windows and automatic overflow menus are outside this implementation. |
| `desktop-status` | [StatusBarWidget](../include/gUIkits/components/status_bar_widget.h) accepts named fields. Call `set_text("branch", branch_name)`. Fields without a positive `size` share the remaining width. |
| `desktop-virtual-tree` | [VirtualTreeWidget](../include/gUIkits/components/virtual_tree_widget.h) accepts nested `desktop-node` elements or a C++ preorder vector with unique IDs and depths. `value` selects a node and reveals its ancestors. Use `set_row_painter` to draw custom content and `on_activate` for Enter. |
| `desktop-list` | `ListViewWidget` accepts `desktop-list-item` children with a unique `value`, optional `label`, `secondary` and `selected`. Set `multiple="true"` on the list for multiple selection. |
| `desktop-popup-menu` | [PopupMenuWidget](../include/gUIkits/components/popup_menu_widget.h) hosts one level of a cascading menu. Populate the menu at opening time. |
| `desktop-toolbar-grip` | [ToolbarGripWidget](../include/gUIkits/components/toolbar_dock.h) handles pointer capture, the drag threshold, double clicks, keyboard input and drag cancellation. |
| `desktop-virtual-list` | `VirtualizedListWidget` accepts `row-height`. Supply `set_create_row_fn`, `set_bind_row_fn` and `set_item_count` after mounting. Set a viewport height and clip overflow in the host style. |
| `desktop-splitter` | `SplitterWidget` resizes the previous or next sibling. Use `orientation="horizontal"` for width, `vertical` for height. Set `target="previous"` or `next` and specify the bar thickness in CSS. |
| `desktop-dialog` | `DialogWidget` takes a title, optional message and type (`info`, `confirm`, `warning` or `error`). Set `on_action` and call `show()` after mounting. Enter chooses the primary button, Escape dismisses. |

### Interactive status bars

For a status bar with clickable fields, register a widget factory that constructs `StatusBarWidget(StatusBarWidget::ChildControls{})`. Use a distinct XML tag for this factory. The built-in `desktop-status` tag consumes its children as a field model.

Lay out the child controls with CSS. Give each actionable `StatusItemWidget` a focusable host with `role="button"` and attach an `on_click` callback. Enter and Space use the same callback as a pointer click. Left, Right, Home and End move between visible, enabled status items, including items in nested groups. Inline editors keep their own navigation keys. Use ordinary labels for passive metrics and mark only messages that should be announced as live regions.

### Command and paint contracts

The window owns a UI-thread [command table](../include/gUIkits/components/desktop_commands.h). Undefined IDs remain disabled until defined. Use `set_enabled`, `set_checked` and `set_label` to update bindings. The application controls checked state. Destroying a bar disconnects its observer. Keep service requests in the existing [ApplicationCommand](../include/gUIkits/application_command.h) path.

Give the focused control input first with `box.dispatch_event(event)`. When the host allows accelerators under its modal, editing and IME policy, call `commands->dispatch_shortcut(event, active_view)` with an optional view table. Handled events are ignored. A disabled view match consumes the shortcut. Repeated keydowns do not invoke commands again. Each painted bar has one focus stop. The item models do not expose separate native accessibility nodes.

The tree builds its visible index on structural changes. Wheel handling uses the index without scanning descendants. Drawing visits just the viewport. Call `set_label` for a single changed row or `invalidate_row` when custom row content changes. Replacing the model with unchanged IDs, depths and expansion flags compares labels in one pass. Enabled [incremental rendering](INCREMENTAL_RENDERING_DESIGN.md#implemented-api) can constrain damage to a clipped row, button, field or viewport. Changes to layout, selectors, popup overlays or effects can still require a full frame. The tree makes no pixel-copy assumption about custom paint.

See [desktop control tests](../tests/components/test_desktop_controls.cpp) and [renderer tests](../tests/render/test_render_semantics.cpp) for complete examples. NED still owns its Magit view. Adopting this model requires mapping its section IDs, folded state, highlights and actions in that app.

### Cascading menus

Register desktop controls with `components::register_desktop_controls`. Mount
one `desktop-popup-menu` sibling per depth in a common positioned overlay.
Give each host a unique ID, `focusable="true"` and the initial class `hidden`.
Style `.hidden` with `display: none`. Bind absolute left, top, width and height
to `--menu-x`, `--menu-y`, `--menu-width` and `--menu-height` respectively.
Set the child z-index above its parent. The widget sets these lengths in CSS
pixels and sets `--listview-item-height` from `row_height`.

Link the hosts once. The viewport and command table must live for the whole
open menu. A builder runs when its parent row opens. Capture any temporary
input by value.

```cpp
using namespace gUIkits;
auto& menu = *box.get_by_id("commands")->widget_as<PopupMenuWidget>();
auto& child = *box.get_by_id("export")->widget_as<PopupMenuWidget>();
menu.set_submenu(child);

PopupMenu model;
model.command("Save", "Ctrl+S", "save");
model.submenu("Export", [] {
  PopupMenu choices;
  choices.command("PDF", "", "export-pdf");
  return choices;
});
menu.open(std::move(model), *box.root(), x, y, &commands);
```

The coordinates are local to the viewport. Each submenu anchors to the
scrolled parent row and opens to the left if the right edge would clip it.
Right or Enter opens a branch. Left or Escape returns focus to its parent.
Closing the root restores the originating control if it is still visible.
Use `dismissed` and `cancelled` to release application overlays. Supply
`set_render_item` for custom icon and shortcut drawing.

### Dockable toolbars

Use `CommandBarWidget::ChildControls` with `CommandBarWidget` or
`MenuBarWidget` to keep real button elements in a CSS layout. Share a
`DesktopCommands` table, give each button its command ID and wire its click
to `invoke`. The bar navigates visible enabled buttons with the arrow keys,
Home and End. For a vertical toolbar set `aria-orientation="vertical"`.

[ToolbarDockLayout](../include/gUIkits/components/toolbar_dock.h) takes the
viewport, four edge containers, a floating layer and optional top and bottom
insets. Keep one `ToolbarPlacement` per bar and a `ToolbarDrag` for the
current gesture. Set the floating size before hit testing. A contextual bar
sets `home` to its original parent so detaching preserves its exact slot.

1. Call `ToolbarDrag::begin` on drag start. Pass render-space coordinates.
2. Call `preview` on movement and use the returned viewport-local rectangle
   for the drop indicator.
3. On release, pass the index returned by `commit` to `place`. Call
   `constrain` to keep a restored floating bar within the available area.
4. On cancellation, call `ToolbarDrag::cancel` and repaint the saved position.
   Use `detach` and `dock_back` with `place` for double-click toggling.

The application owns the toolbar contents, drop indicator, sizing styles
and persistence. Register `.hidden` for collapsed containers and slot markers.

### Motion and desktop input

The [default theme](../src/style/default_theme.cpp) gives desktop disclosures,
menu openings and toolbar highlights a 120 ms transition. Dialogs and list
reordering use 160 ms. Tab indicators use 180 ms. Set
`transition: motion-progress 100ms ease-out` on a desktop control to customize
its timing or `transition: none` to turn it off. Style the `arrow` part of a
standard tree and the `indicator` part of tabs. The [Motion guide](MOTION_DESIGN.md#桌面控件的交互过渡)
lists the selectors.

Expanding a branch updates hit testing and the visible index immediately.
Only the disclosure mark animates. Incremental rendering can limit each
subsequent update to that mark. Menus and dialogs release input on dismissal.
The shared Motion clock stops requesting frames when the transition settles.

Pass the new order to `ListViewWidget::set_items` with stable, unique IDs.
When the list length and visible ID set stay the same, the control interpolates
from the current painted positions. It picks rows in reverse paint order
during overlaps. Scrolling settles the transition immediately.

## When to paint

### 1. Stop stationary scrolling at the source

In NED's `guikits/views/editor_widget.cpp`, take the effective offsets before the wheel operation. Run normal hover cancellation, scroll clamping and observer callbacks. Consume the event as today. Skip the unconditional paint request when both offsets and all visible state remain unchanged.

- Keep the normal path for pending cursor reveal or centering, fold changes and uncertain state. A blink reset that makes the caret visible needs a paint.
- Let hover dismissal and synchronized panes invalidate themselves. Apply the same effective-offset check to synchronized scrolling. Never clear another component's dirty flag.
- Preserve horizontal and fractional deltas. When several events arrive in one frame, process each in order. Summing deltas before clamping changes behavior at an edge.

This change can ship on NED's existing SDK. Test it independently before introducing framework changes.

### 2. Separate servicing the app from presenting a frame

The [desktop host](../modules/desktop/gcanvas_window_host.cpp) defaults to
`GCanvasWindowHostFrameMode::Adaptive`. Adaptive and EventDriven call `present_frame()`
only when the view pipeline painted. Continuous presents on each pump.
From an owner-thread hook, use `request_wake_at(deadline)` for one-shot work such
as autosave. Requests coalesce to the earliest deadline. Reschedule outstanding
work on each pump. For a manually pumped secondary window, include its
`next_visual_wake()` and any application timers in that calculation. Set
`continuous_interval_seconds` to zero to follow the monitor. Use
`adaptive_idle_interval_seconds` for application timers that must run even
without a visual change. Worker completions wake the host independently.

```text
input, service completion, timer or surface event
    → dispatch in order, update time, widgets and bindings
    → resolve pending style and layout, synchronize input state
    → clean                         → wait for next event or deadline
    → dirty, before frame deadline  → retain request, schedule wake
    → surface unavailable           → preserve dirty state until recovery
    → dirty and due                 → render once on a valid surface
                                     → submit and present if required
```

[Box::update_view](../src/core/box.cpp) returns the [view pipeline result](../include/gUIkits/view_pipeline.h).
The pipeline reconciles bindings, style and layout before checking paint admission.
When `paint_deferred` is true, it retains damage until the next slot, including
the final sample of a completed animation. The existing `Box::update()` allows
immediate paint. The [scheduler](../include/gUIkits/detail/adaptive_frame_schedule.h)
uses elapsed time from the host clock or explicit pump deltas. In adaptive mode
`frame_stats().samples` counts recent calls to present, up to the sample window.
GPU submission and display latency still require backend measurements.

The adaptive loop processes native input in order, sleeps between display slots,
and preserves IME and capture synchronization on clean ticks. It suspends
painting while minimized and requests a fresh frame on restore. See the
[host tests](../tests/hosts/test_gcanvas_window_host.cpp) for pacing, recovery,
clean pumps and asynchronous service delivery.

## Active scrolling

**Target the next available display refresh.** At 60 Hz the interval is 16.67 ms. At 120 Hz it is 8.33 ms. Budget less than the interval for application work so the compositor has time to display the result. Never hold the first wheel step for a timer or add easing after the last step. The 50 ms service timeout in NED already allows early wakeup on native input.

### What the active test found

The follow-up probe scheduled 360 wheel events over three seconds independently of frame completion. Before each paint it dispatched every event due in order. Both passes ended on row 600 in all configurations. This was a hidden, focused window with VSync off. The editor stayed at (222, 128) with the same 908 × 601 bounds. The test order was full window, dock hidden, editor and ancestors only, then the reverse.

| Visible content | Commands | Host pump p95, two runs | Latest scheduled event to pump return p95, two runs |
|---|---:|---:|---:|
| Full workbench | 1,438–1,439 | 33.43 / 36.44 ms | 38.92 / 44.31 ms |
| Only top dock hidden | 798 | 34.82 / 26.17 ms | 40.13 / 32.07 ms |
| Editor and ancestors | 94 | 19.27 / 13.42 ms | 25.64 / 19.17 ms |

Event dispatch and `Workbench::tick` each stayed below 0.7 ms at p95. The expensive interval was inside `pump_once`, which includes update, rendering and possible waits. The toolbar result was mixed. Even the isolated editor missed 16.67 ms in one run. Hiding siblings removes CPU and GPU work and cannot predict cache savings. These timings end at host return, before we know when pixels became visible. The local diagnostic is `out/ned-render-review/active-scroll/run.ps1 -Scope`.

### Scheduling an interactive frame

1. **Apply input now.** Use the normal event dispatcher and update the authoritative editor offset immediately. Process each delta with clamping and preserve fractional input, direction changes and pane synchronization. Pointer hit testing, text selection and IME positioning must agree with the new offset.
2. **Keep only one pending visual update per window.** Use the paint revision to represent the latest state. Start the first frame as soon as a presentation slot is available. If rendering falls behind, consume outstanding native events before the next recording and draw the latest state once. Retire submitted frames normally. Never enqueue one render job per wheel event or spin waiting for a GPU fence.
3. **Keep the frame small.** For pure movement, reuse valid style, layout and wrapping results. Draw the current visible editor rows and changed overlays. Retain ordinary binding and widget updates. If text, wrapping, layout or resources changed, run their normal invalidation path. Never delay input to prepare offscreen content.
4. **Finish exactly.** If a newer revision arrived during the frame, request another wake at the next presentation opportunity. Otherwise return to normal service and caret deadlines immediately. A reversal or stop must leave no old positions to play back.

The existing native loop may already dispatch multiple events per wake. Trace its actual behavior before adding a scheduler. Compare input sequence numbers and offset revisions at native receipt, dispatch, recording, submission, presentation and display. Track time waiting for a back buffer or fence separately from traversal, validation, replay and GPU execution. If a wait dominates, fix frame availability first. A pixel cache alone cannot remove a queue of stale frames.

### Reducing the work per frame

The [incremental rendering algorithm](INCREMENTAL_RENDERING_DESIGN.md) defines how to reuse visible pixels, handle simultaneous edits and scrolling, and recover from a lost reference image.

Profile the static UI around the editor first. If it dominates, preserve identical content in bounded surfaces using the pilot below. If command recording dominates, measure pure subtree reuse separately and retain all observable recording behavior. If editor rasterization still dominates, test a persistent editor surface with a small overscan margin.

For example, scrolling 40 physical pixels in a 601-pixel viewport leaves 561 pixels of vertical overlap. Reuse that overlap and rasterize the newly exposed 40-pixel strip, roughly 6.7% of the height, plus glyph overhang and any changed rows. The whole viewport still needs composition. This ratio describes area, with no implied GPU speedup.

For this second experiment, clip to the document viewport, keep fixed chrome separate and preserve selection, text, decorations, caret and popup ordering. Reuse only exact whole-device-pixel translations with unchanged row identities and rendering inputs. Keep the logical offset precise. Fall back to visible-row rendering on fractional pixel phases, large jumps, edits, wrap or fold changes, scale changes and ambiguous overlap. Use the same memory limits and retirement rules as the dock pilot. Measure the two experiments independently.

**Acceptance.** Replay single steps, sustained motion, abrupt stops and reversals in a visible window. Check the first displayed change, missed refreshes, age of the newest input shown and time to the final displayed offset. Aim to hit the next refresh when input arrives before the measured submission cutoff. Target at least 95% of active refresh deadlines at each supported rate, with no stale position after the final offset has appeared. Verify final offsets against event-by-event execution. Report latency with GPU utilization, never in its place.

## What to reuse during active scrolling

### 3. Pilot one persistent GPU surface

The unit of reuse is NED's top toolbar dock, including its background. The editor, menus, tooltips, drag indicators and other overlays still draw in normal order. The window is fully composed on every painted frame. There is no dependency on previous swapchain contents.

```text
Observe   earlier draws → replay dock normally, remember inputs   → later draws
Admit     earlier draws → render dock into texture, composite it   → later draws
Hit       earlier draws → sample unchanged texture at same position → later draws
Hover     earlier draws → replay changed dock normally             → later draws
```

**First prove backend support.** The current [renderer interface](../../shared/graphics/include/graphics/renderer.h) supports immediate layers. [gCanvas](../../shared/graphics/src/backends/gcanvas_renderer.cpp) disables retained primitive replay. Neither supplies the cross-frame surface contract required here. Test an optional desktop Vulkan extension with allocation, offscreen rendering, GPU sampling, completion tracking and deferred release. Measure a standalone draw versus a cached draw including composition. If this requires a CPU readback, a per-frame GPU wait or changes to unsupported backends, stop the pilot and keep direct replay.

**Admission and replay**

1. Nominate the dock using a live [UiHandle](../include/gUIkits/ui_handle.h) scoped to its Box and document generation. Record a side table of command offsets during ordinary traversal. Never put GPU handles into public commands. Keep the complete command stream available to widgets, including NED's `guikits/workbench/fallback_fonts.h`, which scans previously recorded text.
2. Run the existing full-frame, backend and layer validation in [RenderManager](../src/render/render_manager.cpp) before any cache mutation. Preserve all limits and validation failures. Bypass the pilot for backdrop, isolated-layer and retained-replay paths.
3. Admit one contiguous, balanced span whose entry and exit drawing state match. Require an opaque, pixel-aligned rectangular fill covering its bounds, an equivalent clip and no output beyond those bounds. Reject unproven coverage, rounded edges exposing the scene, inherited transparency, nontrivial transforms, shadows crossing the boundary, filters, dynamic media and unversioned resources. Record each rejection reason. Check the actual dock after layout and styling.
4. Compare the span with an owned snapshot of its last stable contents. Include all command values and payloads, inherited state, clip, physical bounds, DPI, format, color space, theme, font and image versions, and device generation. A hash can reject a match early. Require exact equality for a hit. Admit after two identical painted frames to avoid allocating on each hover or drag.
5. On a hit, replace only that span during backend replay with a 1:1 sample in painter order. On admission, render it once to the texture with the original pixel origin preserved, composite it and publish only after successful submission. Otherwise replay normally. Preserve command recording, hit testing and diagnostics. Measure the CPU cost of comparison and recording separately.

### Invalidation contract

| Change | Required work |
|---|---|
| Clamped scroll with no visual change | Consume the event. Leave unrelated pending requests intact. |
| Editor moves, caret blinks or selection changes | Paint the editor. Reuse a matching dock. |
| Hover, focus, checked state or icon changes in dock | Replay changed dock. Admit again after it stabilizes. |
| Dock moves, wraps, hides or changes size | Recompute layout as needed. Invalidate old and new coverage. |
| Popup crosses the dock | Draw the popup at its original position in the overlay pass. Bypass reuse if it samples the scene. |
| Theme, DPI, resource replacement, reload or device change | Invalidate dependent snapshots. Force full paint when the dependency scope is uncertain. |

For later regional invalidation, take the union of old and new painted bounds, include effect extents, round outwards in device pixels and intersect with the relevant clip. Escalate to the enclosing group or full window for unknown bounds. Keep CPU subtree skipping out of this pilot. It would require explicit dependency tracking and proof that recording has no observable side effects.

### Ownership, limits and failure handling

The render owner manages entries per window. The backend owns textures and tracks the last GPU use of each. A candidate owns its comparison data. No borrowed element pointers, command payloads or new worker threads cross frames.

| Risk | Evidence | Policy and verification |
|---|---|---|
| **High** — stale pixels or invalid GPU access | GPU work may outlive a window or document | Use `observing → building → ready → retiring → free`. Stop new lookups on detach, release after the last GPU use completes, and test close and device loss with frames in flight. |
| **High** — skipped application work | NED reads previously emitted commands during recording | Preserve complete recording and validation. Compare mixed CJK text, IME, focus and popup output with direct replay. |
| **Medium** — memory growth | A 1160 × 760 RGBA8 surface costs 3.36 MiB before padding, or 13.45 MiB at 2× scale | Allow one candidate per window. Start with 8 MiB GPU per window, 32 MiB per device and 512 KiB CPU comparison data per window. Include pending and retiring allocations. Stress resize and multiple windows. |
| **Medium** — composition costs more than direct drawing | Hiding siblings excluded composition | Compare identical visible output. Keep direct replay if the measured gain misses the gate. |

Use checked size arithmetic and actual allocation charges, including alignment and temporary resources. On capacity pressure, skip admission and continue direct drawing without waiting. A ready entry must have a valid GPU write-to-read dependency. Never overwrite it while a frame may still sample it. On an aborted build, discard unpublished state and retire any submitted resources. If an error occurs after drawing begins, abort the frame through the existing error path and request a full repaint on recovery. Preserve dirty requests raised during the failed frame. On device loss discard the device generation through backend teardown. On close stop admissions and drain or transfer outstanding retirements to the device owner.

## Delivery and acceptance

NED currently uses the monolithic SDK. Run the wheel fix against that package first. For framework experiments, build a matched set of split libraries and client following [app migration](APP_MIGRATION.md). Establish a fresh baseline on that build with each option disabled. Keep the last working package available for rollback.

| Step | Independently testable deliverable | Proposed gate |
|---|---|---|
| 1 | NED wheel and synchronized-scroll fix | Zero wheel-induced paints for 360 clamped events at each end. Same final offsets, observer events, caret and hover behavior during movement. |
| 2 | Host counters and opt-in scheduling | Meet the active scrolling acceptance checks. No optional submissions on clean idle ticks. No missed service deadlines, IME updates, final animation frames or first paint after restore. |
| 3 | One dock cached on one backend, disabled by default | Match direct-render pixels on deterministic frames. Reduce median paired GPU p95 by at least 20% at equal cadence. Keep CPU and input-to-present p95 within 5% of baseline and stay within memory limits. |
| 4 | Opt-in desktop controls and local command bindings | One Save handler works from menu, toolbar and keyboard. Disabled and modal states agree. Existing registries and NED XML still load. This step can proceed independently of step 3. |

Run five alternating baseline/experiment pairs after warm-up, 30 seconds per run. Use a visible window, equal frame counts and the same scroll trace with reversals away from the edges. Check 60 and 120 Hz where supported, normal and high DPI, a second window, resize, minimize/restore and a second adapter where available. Report missed deadlines, paint and submission counts, GPU time, CPU time, input-to-present latency, cache hits, misses, bypass reasons and peak allocated bytes. Sample process 3D utilization separately. A percentage alone cannot establish responsiveness or power savings.

Extend the existing [host](../tests/hosts/test_gcanvas_window_host.cpp), [render semantics](../tests/render/test_render_semantics.cpp), [command validation](../tests/render/test_render_command.cpp), [registry](../tests/components/test_widget_registry.cpp), [widget contract](../tests/components/test_widget_contracts.cpp) and [GPU](../../shared/graphics/tests/test_gcanvas_gpu.cpp) tests. Include malformed commands on a would-be hit, allocation failure, in-flight replacement, document ID reuse, and a paint request raised during rendering.

**Release rule.** Enable only improvements that pass their own gate. If the dock is ineligible or GPU time does not improve, retain the wheel fix and profile the background, clipping and editor draws separately before expanding caching. Keep scheduling and surface reuse independently switchable.
