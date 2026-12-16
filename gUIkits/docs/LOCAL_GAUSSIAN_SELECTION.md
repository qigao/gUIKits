# P4i.4a — conservative gUIkits local Gaussian selection

Advances #412/#407/#17 on #455 HEAD `9e0a4e75f6a2e0f9b409f1b15490fbec00454af4`.
Parent exact-head GUI and Headless qualification remains a separate gate
until verified.

The complete immediate RenderCommand frame chooses a rendering profile
before begin_frame, not after a native failure. The first automatic local
profile requires exactly one nonempty Gaussian5 or Gaussian17 layer, a
backend that explicitly admits local selection, and a proven source bound.
Compute the union of recorded plain solid fill rectangles in logical
surface space, using the actual translation state and save/restore/layer
stack, including cached/appended command fragments. Root draws are not
captured. Parent and source clip are not used to shrink this bound. This
preserves halo contributions from source paint outside the final clip.
Unproven geometry (custom image tint, strokes,
gradients, shadow/primitive blur, nontranslation transforms) or
multiple/nested scopes explicitly selects the existing full-frame profile
before any budget admission; no exception-driven fallback. No layout
rectangle is treated as a paint bound.

The gCanvas adapter initially selects only a borrowed, already-published
surface with uniform positive scale, zero surface offset and bounded
coordinate/extent domain. Convert logical support with the actual
surface metrics, outward rounding and a two-physical-pixel guard for
binary32 rectangle normalization/raster coverage. Request the whole root
output; do not crop to viewport layout or parent clip. Use the same native
Gaussian parameter conversion and asset as replay. Native read-only
Context::select_local_effect_layer consumes the existing IR/region planner,
checks strict reductions in both target pixels and work (including
replacement clears), and calls the same factored recording admission
as actual begin_local_effect_layer. Invalid or over-budget selected local
plans reject before begin_frame. A non-profitable/empty tile is an
explicit full-profile selection, not a resource failure retry. Neither
selection nor preflight allocates GPU resources or pins assets. Submission
still validates backend dimensions, resources and ownership.

The selected physical source and root extent are returned from preflight
and used directly by the only BeginLayer replay; gCanvas reuses its
existing scope/state restore. Owned resize surfaces remain full profile.
No new CSS/native property, shader registry, workflow, executable,
or production budget increase. Test existing RecordingRenderer with
translated/save-restored source union, root/clip independence, explicit
full choices and denied preflight; existing GL/GLES/Vulkan capture
fixtures check read-only exact and one-below budget, and Flex GPU fixture
compares full/local whole-frame pixels and retained local pool at
1x/1.25x/2x. No local native/GPU pass claimed. Real Editor auto-selection,
broader paint bounds, multiple/nested local scopes, Android local Surface
validation, backdrop and damage remain open.

## Local text replay

For ordinary text inside the selected Gaussian layer, the gCanvas adapter
resolves the same Context-owned face and integer size as ordinary drawing.
It uses the installed SDK's glyph bounds at the current placement and
surface metrics, then adds those conservative bounds to the command-source
union. The plan retains the source command index, font face, text, placement,
and surface metrics until replay.

Replay checks the renderer and surface state and draws with the frozen face.
Root text and unsupported paint profiles keep the ordinary draw path.
Registered font aliases can change between proof and replay because the
Context keeps the original face alive.

## Mixed local paint

The same command-source union now covers analytic rounded fills, ordinary
raster quads, and frozen text proofs inside one Gaussian layer. The
gCanvas 0.0.9 SDK aligns cropped allocations with the root pixel grid to
preserve rounded-edge coverage on OpenGL and Vulkan. Storage and clear
work are charged for the aligned tile.

The existing GPU test runs actual gUIkits RenderCommandList preflight and
replay for mixed scenes at 1×, 1.25×, and 2×. It compares the whole frame
to ordinary rendering and checks that local target allocations are used.

## Prepared SVG paths

The local source decision can include SVG path fills and round strokes.
Preflight captures the prepared mesh, immutable paint, current transform,
and inherited alpha. The selected replay uses the prepared resource and
checks that the renderer state still matches.

One frame-plan budget charges retained quad storage and the paint quad.
The budget is checked before render submission. Reaching the limit
leaves the frame pending for the caller to handle.

## Affine text and path replay

Prepared paths and glyphs use the same finite affine transform during
preflight and drawing. The proof comes from the gCanvas device geometry.
Simple analytic rectangles and images still require exact translation for
local capture.

## Affine rectangles and images

Local preflight uses the same native quad projection as ordinary image and analytic rectangle draws. Other finite affine rectangle fills reuse the prepared path mesh and its frame budget.

## Styled rectangles and tinted images

Gradient fills and stroke meshes retain their ordinary paint order and share the prepared path budget. Fixed image tint uses the same native image quad and material as replay.

## Round shapes and capped lines

Round shapes use native analytic coverage or prepared meshes according to the ordinary drawing rules. Capped lines reuse the ordinary round stroke geometry and the shared frame budget.

## Sampled text and image effects

Text and image preflight use the actual native sample kernel and projected quads to bound shadows and blur. The replay proof retains the same effect state, transform, and alpha.
