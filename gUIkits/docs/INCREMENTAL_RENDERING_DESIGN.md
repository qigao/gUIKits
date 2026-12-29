# Incremental rendering for a moving viewport

**Status — opt-in Vulkan pilot.** Keep the last valid view in GPU memory. On a scroll, change which rows are displayed. Draw newly visible content and any changed content still in view. The existing direct renderer remains the default, correctness reference and fallback.

## Implemented API

The [Box API](../include/gUIkits/core/box.h) accepts explicit damage from an owner that knows the complete visible change. Use a dedicated window renderer. The following calls illustrate separate frames in the host's usual update loop.

```cpp
box.set_incremental_rendering(true);  // Next paint establishes a full reference.
box.update();

// After changing a control, include all of its old and new ink in device pixels.
box.invalidate_region({20, 8, 90, 24});
box.update();

// After scrolling an unobscured document down by 40 physical pixels,
// the overlap moves up. Supply the whole scrolling viewport and signed delta.
box.invalidate_region({222, 128, 908, 601, 40});
box.update();
```

The host retains responsibility for presentation after each rendered frame. The hint replaces the generic paint request for the same change. Only submit a scroll hint when every overlapping pixel translates exactly. For a stationary popup, caret change, translucent overlay or fractional translation, invalidate the whole affected rectangle without a delta, or call `box.invalidate()` when coverage is uncertain. Call `box.set_incremental_rendering(false)` to return to direct rendering.

- [Box](../src/core/box.cpp) merges ordinary regions into one bounding rectangle. It sums vertical deltas for the same viewport. Unknown invalidations, style or layout changes, mixed operations, conflicting viewports and large jumps force a baseline. Paint requests raised during submission survive.
- [RenderManager](../src/render/render_manager.cpp) still records and validates the entire stream and keeps fallback drawing available. The [gCanvas adapter](../../shared/graphics/src/backends/gcanvas_renderer.cpp) uses the optional `gcanvas/backends/vulkan_damage.hpp` API when built with matching updated gCanvas headers and library. Rebuild the application and all consumers of modified C++ types together. Older gCanvas packages use direct drawing.
- gCanvas uses one resolved GPU buffer for the **full window**, up to 8 MiB per window and 32 MiB across contexts. A 1160 × 760 window uses about 3.36 MiB before allocation padding. Vulkan clips rasterization, copies the patch into the buffer and restores the acquired image with up to six GPU copy regions. A change inside or outside the wrapped viewport can preserve its row mapping. Straddling its edge resets the reference. Unsupported formats, transfer flags, layers or allocation limits fall back to direct drawing.
- The NED wheel handler now skips redundant paint at a clamped edge. NED's pinned 0.3.1 SDK predates the Box API. The workbench experiment used its matching renderer adapter with the new gCanvas submission call on a controlled trace. General application enablement still requires migration and trustworthy invalidation for overlays and editing.

The tile grid, automatic collection of widget ink bounds, multiple simultaneous patches and CPU subtree reuse described below are follow-up work. The pilot currently optimizes GPU rasterization.

## Clipping within a frame

The gCanvas adapter skips duplicate clips in both direct and incremental rendering.
It compares the transformed polygons exactly, so a paint or transform change inside
a saved scope can reuse the parent mask. An empty intersection uses a zero-area
scissor. Vulkan can also skip the stencil pass when a rectangle covers the entire
physical target after applying the canvas offset, scale, DPI and outward rounding.
The logical polygon remains available for nested clips. Smaller rectangles retain
the stencil path for multisample coverage, as do rounded and rotated boundaries.

## What moves, what changes, what appears

Think of the viewport as a camera over a document. Three questions determine the work.

| Question | Test | Action |
|---|---|---|
| Is it visible? | Intersect painted bounds with the viewport and ancestor clips. | Cull content outside the view. Retain its current model state. |
| Can we reuse the previous pixels? | Map the new coordinates to the last valid view. Verify the same content, scale and pixel phase. | Sample the overlapping region from the previous image. |
| What is missing or stale? | Find newly exposed strips and changed paint bounds in the overlap. | Rebuild those regions from the current scene in painter order. |

The useful 3D analogy is visibility culling plus reprojection. For a scrolling document we know the exact translation from the two scroll offsets. No motion estimation or blending with old text is needed.

**Keep two regions separate.** Raster damage describes where the retained image needs new pixels. Display damage describes which screen pixels may differ. Scrolling can require rasterizing a narrow strip while changing the entire viewport on screen. The first version composites a complete window and does not assume preserved swapchain contents or partial presentation.

## What to borrow from Switchboard

In the adjacent `remote/switchboard` project, `src/dive_video.cpp` implements `DiveVideo::submit` and `decode`. It compares 32 × 32 luma tiles plus chroma with a reference image. Deltas carry a base sequence and ordered tile indices. Missing references require a new baseline. Large updates can use a full media frame.

| Switchboard | Local renderer |
|---|---|
| Known reference image, generation and base sequence | Valid GPU surface, resource generation and last successfully rendered camera position |
| Compare already captured pixels | Record invalidations before rasterization. Avoid GPU readback and whole-image comparison. |
| Send changed tiles | Merge dirty tiles into clipped render regions. Keep exposed scroll strips exact. |
| Missing base or expensive patch | Redraw the affected surface, escalating to the window if necessary. |
| Keep newest input while busy | Consume every event in order. Draw the latest viewport once when a frame slot opens. |

The network protocol's corner tiles, compression, acknowledgement window, one-second expiry and 29-delta limit have no role in a local, lossless surface. An unchanged valid view can remain idle.

## The scroll algorithm

Use integer device pixels, half-open rectangles and positive scroll offset for moving down the document. Let `H` be the height of the viewport, `W` its width, and `dy = newScrollY - renderedScrollY`. Compute this delta from the last committed image, even when several input events arrived in between.

For each new screen row `y`, the previous screen row is `y + dy`. Reuse is possible exactly where that row lies in `[0,H)` and its contents remain valid.

```text
Example                       NED viewport, 908 × 601 physical pixels
Previous screen rows          0 .......... 39 | 40 .................... 600
New screen rows               0 .................... 560 | 561 ........ 600
New contents                  reuse 561 rows             | draw 40 new rows

Backing texture after scroll  [new 40 rows][previous rows 40 to 600]
Sampling order                [previous rows 40 to 600] then [new 40 rows]
```

Store the viewport in a texture whose rows wrap around. Keep a row index `head` corresponding to the first row on screen. Advancing the index reuses the overlap without copying 561 rows or shifting pixels in place.

```text
plan(base, current, edits):
    if base is invalid or reuse conditions fail:
        return rebuild_visible_surface(current)

    dy = current.scrollY - base.scrollY
    if abs(dy) >= H:
        return rebuild_visible_surface(current)

    head = positive_mod(base.head + dy, H)
    overlap = [0, W) × [max(0, -dy), min(H, H - dy))
    exposed = viewport minus overlap
    tiles = mark_changed_tiles(edits, current.camera, viewport)
    patches = exposed plus (merge(tiles) intersect overlap)

    if patch work would exceed direct rendering:
        return rebuild_visible_surface(current)

    for each patch:
        split where (head + y) wraps past H
        restore background and repaint intersecting content within each clip
    sample rows [head, H) then [0, head)
    composite independent overlays in their original order
    publish the candidate only after successful submission and safe ordering
```

For a pure 40-pixel scroll, this writes **36,320 of 545,708 pixels** in the document texture, or 6.66%. Extra changes, effects, composition and presentation add work. The percentage represents raster area only. For upward motion the newly exposed strip is at the top. A jump of at least the viewport height requires a fresh view.

## How to identify changes before drawing

1. **Collect.** Extend [Element paint invalidation](../src/core/element.cpp) with an optional local ink rectangle. Keep the existing no-argument call conservative. A known widget with unknown internal damage invalidates its painted bounds. Unknown external effects invalidate its enclosing surface. Capture old bounds before movement, removal or visibility changes.
2. **Project.** After layout, transform both the old and new document-space ink bounds into the **new** camera coordinates. Include glyph overhang, antialiasing, shadows and filter dependencies. Round outwards and clip. Fixed window elements use screen coordinates. A scroll itself is a camera change, so do not mark every moved row dirty.
3. **Group.** Mark a 32 × 32 device-pixel grid for ordinary edits. Merge horizontal runs and join identical runs on adjacent rows. Intersect these rectangles with the reusable overlap to avoid drawing the exposed strip twice. A 908 × 601 editor has 29 × 19 tiles. A packed bitmap needs 69 bytes before alignment. Keep exact rectangles for the caret and narrow strips where tile rounding is costly.
4. **Replay.** Restore the background inside each damaged patch, then redraw all intersecting contributors in original paint order with correct ancestor state. This restores pixels uncovered by moved or removed objects. Skip a covered object only if a later opaque draw provably covers the complete region. Use a row index for editor content. Avoid a full tree walk per tile.
5. **Commit.** Preserve [Box paint revisions](../src/core/box.cpp). New requests during rendering remain pending. Coalesced edits accumulate from the last valid base, even if the final scroll offset returns to its starting point. Preserve full [command validation](../src/render/render_manager.cpp) and NED's fallback-font scan during the first pilot.

| Change | Suggested unit of work |
|---|---|
| Static, no timer or surface event | No drawing |
| Caret blink, tooltip or pointer hover | Update an independent overlay or repaint old and new ink bounds |
| Edit one line without reflow | Repaint its affected visual rows and dependent gutter or syntax decorations |
| Insert text with wrapping or downstream syntax changes | Invalidate through the first proven stable row, otherwise the remaining visible block |
| Scroll and edit together | Newly exposed strip plus edits in the overlap |
| Unchanged toolbar during scrolling | Reuse its own valid surface if enabled. Keep it outside the scrolling texture. |
| Zoom, DPI, theme, font fallback or wrap-width change | Rebuild affected surfaces |

## Safety and cost limits

- **Eligibility.** Start with an opaque rectangular viewport, exact integer translation and stable drawing state. Keep fractional logical offsets precise. Use direct rendering when device-pixel phase changes, an axis is unsupported, a dependency is unknown or a translucent group samples the backdrop. Keep horizontal scrolling, arbitrary transforms and independent panes out of the first pilot.
- **Layers.** Cursor and popup pixels must never scroll with the document. Preserve the original order of backgrounds, selections, glyphs, diagnostics and IME. If a decoration cannot be separated safely, invalidate its old and new bounds within the document. Draw a fixed gutter separately if it moves differently.
- **Backend.** Require persistent render targets, preservation of pixels outside the write clip, exact sampling without seam bleed and GPU read/write ordering. The existing [renderer interface](../../shared/graphics/include/graphics/renderer.h) needs an optional capability for this. A generic clip and a full-target clear are insufficient. Validate that partial passes actually reduce GPU work.
- **Lifetime.** The render owner owns the base identity, head, extent, committed scroll offset and revision. The backend owns the texture. Order writes after previous reads and subsequent sampling after writes. If safe reuse would block, defer the update or use direct replay. A partial in-place write followed by failure invalidates the base. Never reuse it by rolling back only the row index. Retire storage after GPU completion.
- **Bounds.** The example RGBA8 editor texture takes about 2.08 MiB before alignment. Charge allocations against the [existing pilot budget](DESKTOP_CONTROLS_AND_RENDERING_DESIGN.md#ownership-limits-and-failure-handling), including retiring surfaces. Test this pilot separately from the dock. Limit patch count and compare measured patch setup plus redraw cost against full-surface cost. On overflow, allocation failure or a missing capability, render directly.

## Verification and rollout

An isolated integer-pixel model compared 2,547 frames across 908 × 601, 97 × 73 and 128 × 96 views against direct reconstruction. All 36,305,853 pixel positions matched, including wrapped rows, reverse scrolling, simultaneous edits, overlay changes, removed objects, resets and large jumps.

The [Box tests](../tests/render/test_render_semantics.cpp) check coalescing and conservative fallback. The [GPU tests](../../shared/graphics/tests/test_gcanvas_gpu.cpp) compare pixel output against ordinary rendering, including a patch across the row wrap and loss of the previous reference. A separate gCanvas test exercises queued submissions without an intervening readback. The isolated NED workbench comparison matched all 20 tested frames with text and direction changes. Native display latency and sustained power remain unverified.

### Pilot results

The final local run used a hidden 1160 × 760 Vulkan window, VSync off, a GeForce RTX 4060 Laptop GPU and NED's 1,966-element workbench. Each of five alternating pairs moved a generated plain-text file by 300 rows using 180 wheel events of 40 pixels each, targeting 60 Hz. The adapter received the known viewport and translation for each step. All 900 incremental steps used the patch path. This measures backend reuse under a controlled input trace and excludes native input, clipboard and accessibility hooks.

| Median over five runs per path | Direct | Incremental |
|---|---:|---:|
| GPU p95 per frame | 5.588 ms | 1.526 ms |
| Wheel dispatch through presentation return p95 | 14.792 ms | 13.485 ms |
| Process 3D busy | 76.8% | 48.6% |
| Time for 180 events | 3.00 s | 3.00 s |

The busiest incremental run reached 65.8% 3D utilization. One incremental run took 3.20 s and had a 25.115 ms host p95. An earlier trial also missed deadlines under contention. In a simpler synthetic scene the added GPU copies increased GPU p95 from about 0.069 to 0.084 ms. These results justify a workload-specific option and further testing. They do not establish a 50% ceiling or guarantee refresh deadlines. The local, untracked diagnostic output is `out/ned-render-review/gpu-pilot/pilot.txt`.

### Remaining release checks

1. **Observe first.** Compute proposed patches alongside normal rendering. Log aggregated visible pixels, patch area, rectangle count, fallback reasons and timings. Compare predicted coverage with actual differences in deterministic test frames.
2. **Enable one viewport behind an option.** Compare full and incremental rendering on identical input, including one-pixel reversals, clipping, CJK fallback, fractional DPI, IME, focus, document reload, resize, failed submission and invalidation during paint. Require identical deterministic output. Disable on mismatch.
3. **Measure end to end.** Compare CPU recording, GPU raster and composition, missed refreshes and displayed input age on a visible window at equal cadence. Use the [active scrolling acceptance checks](DESKTOP_CONTROLS_AND_RENDERING_DESIGN.md#active-scrolling). Only extend to lists, trees, tables and other scroll containers after the pilot meets the performance and correctness gates.
