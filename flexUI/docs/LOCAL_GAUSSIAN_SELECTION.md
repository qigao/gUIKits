# P4i.4a — conservative FlexUI local Gaussian selection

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
Unproven geometry (text, arbitrary paths, images/tints, strokes, rounded
rects, gradients, shadow/primitive blur, nontranslation transforms) or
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


## P4i.4b — bounded analytic rounded fills and ordinary image quads

Stacked on #456 exact HEAD `b4dc43c908752267f19b9c2ce03c8cf9c6b756d6`.
This increment extends the same single-scope preflight, not a second
paint tree, bounds cache, effect registry or rendering path.

* Admit finite nonnegative analytic rounded-rect radius up to the smaller
  dimension, solid fill only, no stroke or active primitive shadow/blur.
  GL/GLES and Vulkan emit the same bounded quad as fill_rect; rounded
  coverage is within that quad.
* Admit ordinary raster image commands with positive finite dimensions and
  exact translation. The Flex gCanvas adapter uses the renderer-owned default
  image Material and the native ImageQuad with fixed vertices/UV. No texture
  or font is loaded during proof. Custom tint Material still selects full;
  arbitrary shaders may depend on framebuffer origin and are not equivalent.
* ImageQuad composes scale into its transform before vertex mapping. Bound
  untransformed coordinates, far edges and translation operands by eight
  times the maximum absolute translated edge. The existing adapter admits
  only physical edges within 65536; the scaled image operands are therefore
  bounded within 524288 (up to binary32 rounding). This avoids catastrophic
  cancellation invalidating the existing two-pixel physical guard. Extreme
  cancellation, unsupported effects or geometry select the declared full
  profile before admission, never after a GPU or allocation failure.
* Keep the existing rectangle-only GPU fixture. Extend the existing Flex
  GL/Vulkan GPU fixture with an overlapping rounded fill and a nonuniform
  actual image, translated at fractional coordinates with alpha. Compare
  all RGBA components (existing tolerance 2) at 1/1.25/2 DPI, assert visible
  image contribution and actual retained local pixels. Extend the existing
  RenderCommand fixture for rounded-only, image-only and mixed selections,
  root/stack independence, custom tint, large cancellation, path/SVG and
  out-of-profile radius. No new workflow or executable, no larger budget.
  These are new test cases, not a native/GPU pass until exact-head CI.

## Further proof sequence (not implemented)

| Increment | Required authoritative proof |
| --- | --- |
| P4i.4c text | Use the exact resolved Font generation, glyph run, baseline, bearings, glyph atlas quads and raster padding from the native draw path. Do not use layout advance or nominal font size as ink bounds. Freeze the same run/metrics for admission and replay; no atlas mutation during read-only preflight. Cover combining marks, overhang, fallback, multiline and DPI. |
| P4i.4d paths/gradients/strokes | Reuse native parsed path/tessellation, transformed coverage vertices and AA/stencil support. Bound Bezier extrema or conservative control hull; include actual cap/join/miter/dash geometry and sample fringe. Gradient geometry uses the real coverage path, not color-stop extent. No second SVG parser. |
| P4i.4e shadows/primitive blur | Derive support from actual analytic quad or sampled offsets/spread/radius and union with source. Preserve inset vs outer, transparency and sampled source-over semantics; do not substitute Gaussian for existing shadow algorithms. Include clip-after-effect and offscreen input. |
| P4i.4f mixed scopes | Admit multiple/nested bounded layers only after dependency/halo/liveness and peak in-flight allocation are proven with the existing IR and resource owner. Each scope has separate source/pass/read/write/composite regions. |
| P4i.5 real application | Use the existing desktop editor with actual text, images, rounded controls and native effects, normal GUI screenshot and actual input; compare full vs auto-local across movement/scroll/resize and measure allocation/work pixels plus CPU/GPU separately. Android Surface replacement and device/context generation remain independent gates. |

Backdrop/damage requires paint-order dependencies and old/new output/input
regions; bounded source selection alone is not incremental whole-frame
damage or evidence of speedup. Keep #412 OPEN until its remaining original
gates are satisfied. No merge, SDK release or production budget changes.


### P4i.4b raster lattice correction

Native GUI #169 on `0440ef36c9c3be12fbb8485b531d5f3e90c779df` isolated
the mismatch to ordinary analytic rounded rectangle coverage. GL at 1x:
rounded-only 8 RGBA components outside tolerance 2, image-only 0;
Vulkan at 1.25x: rounded-only 63, image-only 0. Enlarging the conservative
source rectangle without changing paint changes the mismatch. The actual
shader has derivative-dependent and degenerate edge expressions; these
results do not prove which expression is causal.

Keep the existing Shader and raster algorithms unchanged. The shared
region planner now expands only the allocated attachment to preserve the
root 2x2 raster lattice: even x0 and y0, and even (surfaceHeight-y1) for
the GL/GLES bottom-left origin. This also handles odd root heights. No
change to source support, capture, pass dependencies, pass output, or
final composite bounds. Extra transparent storage and clear work are
included in exact admission/retained-pool costs; production limits are
unchanged. The largest shared external GPU case now charges 392 retained
pixels and 8428 work pixels, with exact/one-below checks on that case.
Managed Vulkan accounts for actual padded sizes of both live slots.
All mixed, rounded-only, image-only, alternate-origin and shifted-edge
comparisons now execute at all three DPI values, even if the first
comparison is green. Original tolerance 2 is unchanged.

This is a causal candidate, not a verified fix until the exact-head
native GL/GLES/Vulkan results are available. If still RED, distinguish
undefined degenerate smoothstep/coverage expressions from viewport
rounding using the isolated cases; do not silently relax the oracle.


### P4i.4b compiler-qualified rounded coverage

After root-lattice alignment, GUI #176 established all 18 OpenGL probes
green, but Vulkan at 1.25x still differed on rounded-only coverage.
The Vulkan legacy fill evaluated smoothstep with equal edges (zero
stroke width); the actual embedded SPIR-V contained the same expression.
The revised GLSL uses the existing GL/GLES guarded derivative width
and plain-quad coverage rule. GUI #179 on
`ff706c5047b61d8625964af1184e9ac416262aa2` compiled the actual asset
with the pinned vcpkg glslang[tools] 15.1.0 and ran the real native
GL/Vulkan tests. All 18 comparisons per backend have zero components
outside tolerance 2 (maximum observed delta 1), including 1.25x,
rounded-only, image-only and alternative origins.

The compiler-produced include was recovered from existing GUI artifact
15297509315, verified against the job's SHA-256
`90c3b894617e578aaa30717d5572cdfa9c29a16e1bbef293485d0a1a320f3454`
and committed byte-for-byte (Git blob
`c30ee0f3781721bde85573738f27cd3d7798e467`, commit `0e91ee94`).
The temporary regeneration step and dependency were removed; ordinary
builds consume the checked-in include as before. Final exact-head
standard CI still required. No runtime shader compilation, tolerance
change, budget increase or new CI workflow.


## P4i.4c.1 — shared native glyph geometry (independent preparation)

Base #456 exact all-green HEAD `b4dc43c908752267f19b9c2ce03c8cf9c6b756d6`.
The image expansion #457 still has a real full/local pixel failure.
This branch deliberately does not depend on or replace that RED gate.

The actual GL/GLES and Vulkan text paths previously duplicated glyph lookup,
line advance, bearing, baseline offset, quad dimensions and cursor advance.
Both now consume one allocation-free native glyph placement visitor. The
same `make_image_quad` projects each ordinary glyph to root NDC; atlas UV,
color/mask/shadow behavior and draw ordering remain unchanged. The visitor
preserves the current missing positive codepoint behavior (empty glyph),
explicit codepoint-zero fallback, and newline reset; it does not introduce
new shaping, font fallback, bidi or HarfBuzz semantics.

`Context::text_quad_bounds` consumes the same visitor and actual quad
projection with an explicit context-owned Font, size, transform and
published metrics. It returns root-space half-open physical bounds,
outward-rounded with a two-pixel guard for the admitted extent domain
(positive dimensions up to 32768), clipped to the root. It does not load
or realize fonts, access/modify the atlas, change active font/size, enqueue
commands, or derive coverage from advance/layout boxes. Empty means no
intersecting quad bounds. Ordinary text only: sampled blur/shadow must
extend support using the actual sample geometry separately.

Existing core contract covers exact placement (negative bearings, empty
advancing glyph, absent glyph, newline, explicit zero fallback) and
no glyph map mutation. Existing Flex GPU suite checks every visible
actual default-font pixel for multiline fractional-position text is
contained at 1/1.25/2 DPI and verifies the query leaves measurement state
unchanged. The existing native GL/GLES/Vulkan/Android suites remain the
regression gate for draw behavior. No new CI or executable.

This is not yet automatic text local admission, proof of full/local raster
equivalence or a font-generation snapshot. In particular Font currently
exposes mutable glyph metadata; Flex font resolution may lazily create
resources. Next stage must guarantee the same resolved font, size,
glyph data and metrics for proof and replay (freeze or an owner-thread
immutable lifetime contract), and resolve #457's origin-dependent pixel
failure before enabling text capture. No local GPU execution or
performance claim. Keep #412 open.


## P4i.4c.2 — immutable font geometry before proof/replay

P4i.4c.1 #458 exact HEAD `daebb778fc420e2d812143878a2696fddb086e76`
has all six native workflows green. This independent child removes a real
state mutation: Font measurement and wrapping used map operator[] for
missing characters, even though native drawing used find. All three now
use the same read-only lookup. Missing positive codepoints still produce
empty glyphs, and codepoint zero uses the existing zero glyph when present.
Glyph metadata is private with a const accessor; backend constructors may
initialize metadata before publication. Context-owned fonts cannot be
reloaded. Measurement and wrapping are const and never add missing glyphs.

Actual source review corrects an earlier assumption: the gCanvas Flex
adapter's resolve_font already only looks up registered faces/default
fallback, and register_font explicitly creates the resource. There is no
lazy font creation in that resolver. However existing immediate rendering
deliberately permits changing family registrations mid-frame; do not
globally forbid this or reinterpret the existing fallback contract.
The next automatic local-text admission must retain the exact resolved
Context-owned face (not just a family string), size, placement/projection
and surface metrics in the selected plan and consume that same proof at
replay. Context ownership preserves the old face after alias removal.
Do not add an independent glyph cache or re-resolve an admitted run.

Existing native contract and GPU tests check const metadata, missing-glyph
measure/wrap nonmutation, and real text pixel containment. The existing
RecordingFont fixture initializes its metadata through the construction
path. No new executable, CI, visual algorithm or resource budget changes.
Text automatic local admission remains disabled until the actual proof/
replay integration and full/local pixel equivalence are qualified. No
local native execution or speedup is claimed for this new HEAD.


## P4i.4c.3 — freeze the resolved text proof in immediate replay

Based on all-green #459 `e1decb3531fe12cf3ed81b31bf2688c5b4c5b43d`.
This child remains independent of #457 until its final ordinary-build
gate passes; rounded/image admission and the raster-lattice/Shader fixes
must be integrated before the combined mixed UI claim.

A backend-neutral ephemeral LocalTextProof contains conservative source
edges and an owner-bound replay closure. gCanvas resolves the same
registered/default face and integer font size as ordinary draw_text,
queries actual glyph quads at the captured transform and borrowed metrics,
and freezes the exact owned face, string, x/y, transform, dimensions and
metrics. The physical proof is converted outward to logical edges for
the existing union; final physical outward rounding/guard remains.
Replay checks the same owner, transform, surface metrics and ordinary
effect state, then uses the exact frozen face and bytes, not the family
alias. It is synchronous frame-plan state, not an externally retained
font handle, additional glyph cache or registry. Existing mid-frame
registration behavior for ordinary draws is unchanged.

The actual RenderCommandList preflight keeps these proofs by captured
command index only for a selected local plan, then replays that same
plan. Root text and unsupported or unprofitable profiles remain on the
ordinary path. Proof/selection failures occur before begin_frame; a
selected resource-admission error is not a full-frame retry. The current
admission remains one borrowed-surface Gaussian layer, exact translation,
plain rectangles and ordinary nonempty proven text without stroke,
primitive shadow or blur. Empty or fully clipped native text bounds are
conservatively not admitted in this increment. Other unsupported geometry
still selects full; no partial or nested layer admission.

Existing RenderCommand tests cover root/captured text, union, save/restore,
unproven content, rejected selection and budget error. Existing recording
gCanvas renderer proves the exact old font remains selected after alias
replacement; ordinary draw resolves the new face, and transform mismatch
rejects. Existing native GPU test compares a real multiline text and
rectangle with the ordinary full-frame result at 1/1.25/2 DPI, unchanged
component tolerance 2, positive glyph signal and retained local pixels.
No local build/native pass claimed yet, no new executable/workflow,
resource-budget increase or merge.


## P4i.4c.4 — combined mixed native command qualification

Integrates the exact qualified branches #457 (`bf21db6f0c1cfc95078115ba5bc2d5e59004f99d`) and #460 (`27483d736a51f560333eb102ed5219cb12c9db8f`). Both previously passed their existing CI (6/6 and 3/3 respectively).
Keep the single-layer translation profile and common source union:
analytic solid rectangles, ordinary image quads with existing operand
bounds, and frozen native text proofs by command index. Retain all prior
isolated GPU cases and actual padded-pool budget regressions. The existing
GUI build links FlexUI into its existing test_gcanvas_gpu target to
exercise the actual RenderCommandList automatic selection and replay.
No production dependency from Flex back to FlexUI and no new workflow or
test executable. Compare a rounded fill, fractional translated image,
multiline glyph run, parent clip and root marker against the same scene
emitted directly through the ordinary full-frame native adapter at 1,
1.25, and 2 DPI and two translated origins on GL and Vulkan. Check
nontrivial paint signals, actual local retained pixels, and all RGBA
components at the unchanged tolerance of 2. Combined exact-head native
qualification is required; this does not imply path/stroke/shadow,
multiple layer, damage/backdrop or performance qualification.


### P4i.4c.4 physical scissor correction

GUI #184 on `84cb42fdc57ebf4b28b70d55567430a666a473ab` passed the
previous isolated source cases and all six new Vulkan mixed command
comparisons (max channel delta 1). GL passed both 1x mixed comparisons
but the independent red-source visibility assertion failed at 1.25x
before the remaining comparisons could be reported. This exposed an
existing root clip projection bug: GL converted top-left to bottom-left
with the logical metrics height, not the physical framebuffer height.
For the 160px root at 1.25x the error is 32 physical pixels.
A full/local equality alone cannot detect a clip that is equally wrong
in both executions.

Replace both native rectangle clip projections with the shared
Context::project_rect_mask, yielding a top-left physical half-open
rectangle from the logical coordinates, published canvas offsets and
DPI. GL alone converts to its native bottom-left Y with the actual
framebuffer height. Vulkan consumes the same rectangle directly.
Zero-area masks remain empty, and invalid projected coordinates fail
before enqueue. The original mixed fixture and all visibility/pixel
assertions are retained. Add an independent exact rectangle-coverage
test at 1/1.25/2 DPI, nonzero offsets, and an empty clip on both native
backends in the existing GPU executable. No new CI, test executable,
pixel tolerance change or budget increase. The new HEAD must pass all
existing native gates before mixed UI qualification is claimed.


## P4i.4d.1 — authoritative prepared path geometry

The next increment moves the existing ordinary path tessellation into a
single Context preparation step, used by both direct fill/stroke and
explicit prepared-path replay. The backend receives the actual immutable
PathGeometry and performs the same stencil and paint submission as
before. No extra parser, parallel shape implementation, shader, texture
cache or compatibility override. The Vulkan recording quad budget remains
checked before tessellation and at actual enqueue (other commands may
consume capacity between preparation and replay).

The tessellator already computes min/max while emitting mask quads.
Publish those real mesh bounds, not control-point or nominal stroke
bounds. The physical proof normalizes through the same root NDC mapping
and outward-rounds with a two-pixel guard. The stencil restricts paint
coverage to that mesh even when the gradient paint quad is larger.
Existing stroke geometry uses round segments/joins/caps; this does not
claim arbitrary cap/join/miter/dash support. Curves, arcs, fill rules,
gradient UVs and stencil semantics are the existing implementation.

Context::PreparedPath pins the actual CPU geometry and solid/gradient
paint, owner and root metrics. Context::submit_prepared_path submits the
same geometry without parsing/tessellating again or realizing resources
at preparation time. A changed owner or physical projection is rejected.
Prepared paths are synchronous owner-lifetime snapshots; aggregate CPU
prepared-geometry admission must be addressed before admitting arbitrary
numbers of such commands in an automatic plan. Image-pattern snapshots,
sampled shadows/blur and automatic path admission are not part of this
increment. Direct ordinary paths keep their existing resource behavior.
Existing recording test adapters migrate to the one mesh-submission
hook.

The existing GPU suite checks real cubic/quadratic contours with a hole,
gradient and round stroke under affine transform at 1/1.25/2 DPI:
all visible unfiltered pixels within the mesh proof; then compare
ordinary full Gaussian capture with actual prepared local replay at
unchanged tolerance 2, positive fill/stroke signals and measured retained
local pixels. Changed metrics reject prepared submission. This is native
explicit preparation/replay, not yet automatic FlexUI path selection.
Based on #461's scissor correction HEAD; both the corrected mixed-frame
gate and this new exact-head gate must pass. No local native execution,
new workflow/executable, budget increase or merge.


## P4i.4d.2 — automatic bounded path admission

The explicit native prepared path gate #462 on `19502b1a` passed
GUI #186: six GL/Vulkan comparisons at 1/1.25/2 DPI have maximum
component delta zero, with real unfiltered containment and fill/stroke
signals. All five retained native workflows passed. The requested
retirement of the Windows/macOS FlexUI Tango headless workflow is
carried into this development base (`9f96c204`); master retirement
is tracked independently in #463.

Replace LocalTextProof with a single LocalPaintProof containing source
edges and a backend-owned immutable replay closure. Both actual glyph
runs and prepared fill/stroke paths use the same command-index proof
list and replay dispatch; no old text-only proof or compatibility alias.
A path proof parses once with Path::from_svg and prepares the existing
stencil mesh and solid/gradient paint. Replay submits the same mesh,
checks owner, exact projection, transform and inherited alpha/effect
state, and does not parse/tessellate again. Match immediate renderer
alpha inheritance across saves and layer scope before freezing paint.

Initialize one aggregate path quad budget from the existing native
Context limit before planning. Each successful preparation charges
retained mask-vector capacity plus its paint quad. Tessellation itself
is bounded by the remaining budget and existing native quad capacity.
A rejected allocation propagates before begin_frame, with no partial
submission or full-frame retry. Existing parser/flattening and gradient
stop limits remain independent. This bounds retained prepared mesh
storage, not all CPU heap bytes. Ordinary direct paths still consume
the existing per-draw resource and native recording capacity limits.

Automatic admission is still the existing single isolated Gaussian
scope, borrowed uniform surface and translation-only recorded transforms.
Ordinary SVG Path fill/stroke (solid and gradient, existing round stroke
geometry) can now share one local source union with qualified text,
rounded fills and images. Other shape gradients/strokes, SVG images,
sampled primitive effects and general automatic affine transforms remain
outside this profile. Preserve prior test cases. Existing native GPU
fixture additionally executes mixed automatic commands with actual
gradient cubic/quadratic fill, stroke and inherited alpha at both
origins and all three DPIs. Existing renderer fixture tests cumulative
quad exhaustion before native enqueue. No new workflow or executable,
resource-limit increase, tolerance change or local execution claim.
Exact-head qualification is required.


## P4i.4d.3 — GL/GLES frame sampler ownership

Historical GUI #189 and #191 completed all 24 mixed-command pixel
comparisons within tolerance 2, but later GL scene rendering exhausted
the ten-slot legacy texture sampler array. The original GL/GLES code
stored the sampler index permanently on ImageImplGl and appended images
for the Context lifetime. Font upload also reserved a permanent slot.
That conflated owned texture lifetime with the binding capacity of one
recorded draw queue: newly cached gradient textures could exhaust all
samplers across frames, even when the next frame needed very few.

Remove permanent sampler identity and the mutable duplicate slot cap.
GL/GLES now use a non-owning frame_images table; recording a sampled
draw resolves its slot, with reuse inside the same draw queue. Uploading
an owned image or font does not consume a binding. Initialize the existing
ten shader sampler uniforms once and bind actual frame textures before
submission. Clear the frame table with the existing draw queue (including
discard); resource ownership and texture cache lifetime remain unchanged.
The exact ten-slot simultaneous recording bound remains enforced. No
shader, resource-limit increase, extra resource cache or per-frame
re-upload of already owned textures.

Extend the existing shared material pixel case (GLES/Android/manual GL):
use the twelve already-created images to fill all ten rounded-image
samplers in one actual frame, reject the eleventh before enqueue and
verify the rejected rectangle stays background. Then render two new
bindings and a previously used image with an intervening material draw.
Actual color readback verifies correct table reuse; retain previous tests.
Vulkan sampler lifetime is unchanged in this increment. The user retired
the dedicated desktop GUI workflow; GLES and Android native evidence
cannot establish a fresh desktop OpenGL/Vulkan mixed-frame pass.


## P4i.4e.1 — automatic affine path and text proofs

The retained four native workflows passed #466 at
`4dd30cb6145746e96baff2e52b2f5b829220e5b8` (GLES #417,
Android EGL #409, Android runtime #392, Runtime #1606).
The actual GLES material/capacity/reuse pixel suite passed. CI cleanup
#465 was squash merged to master at `04ea7ee1ad8caf09f0dbf58e4fc371d190339aea`.

Replace the automatic local planner's scalar translation tracking with
the exact Flex Transform. SetTransform captures the matrix; translate,
rotate and scale postmultiply the same existing canonical matrices as
the immediate gCanvas renderer. Remove the renderer's duplicate rotation
builder. Save/restore and the layer floor retain the full state.
The old translation-only admission remains for rectangles and ordinary
images. Path and glyph proofs already come from actual device-space
geometry, so admit finite affine transforms for those two prepared paint
families. Non-affine matrices and unproven primitives still select the
existing full-frame profile. No new parser, geometry model, compatibility
alias, resource-budget increase or speculative retry. Retained-mode
transform bookkeeping is not changed in this increment.

Extend the existing RenderCommand fixture to verify a composed
90-degree rotation, nonuniform scale, local-space translation, inherited
alpha, and restoration to an analytic rectangle. The existing native
renderer fixture replays frozen glyph/path proofs after actual
rotate/scale/translate calls and retains the cumulative path budget and
font alias assertions. The retained desktop GPU mixed command fixture
also adds real shear/rotation/nonuniform scaling for paths and text at
both origins and three DPI settings, with unchanged pixel tolerance and
visibility assertions. The dedicated desktop workflow has been retired:
this GPU test is for manual execution, not newly verified desktop
coverage. No workflow or executable is added.

General affine analytic primitives, SVG image paths, sampled shadows
and primitive blur remain outside this increment. Exact-head native
CI and manual desktop evidence are still required for their respective
claims.


## P4i.4e.2 — authoritative rectangle and image coverage

#467 at `63add0bd199d93a1488836ef816310a907c2576d` passed
Runtime #1609 (all three actual jobs). Continue from this qualified
affine path/text base.

Move rectangle and ordinary image preparation into the actual renderer.
All admitted captured paint kinds now use one LocalPaintProof list;
remove the planner's separate translated-edge/operand estimates.
Context::image_quad_bounds projects the same four emitted vertices as
the native image/material path and text uses the same quad projection.
Context::rect_quad_bounds shares the analytic quad builder with the
GL/GLES and Vulkan rounded fill. Plain fill uses that same zero-radius
implementation, preserving the original binary32 normalization order.
The existing two-pixel outward guard, half-open root clipping and
physical extent contract remain unchanged.

For solid fill-only rectangles, the ordinary renderer and preparation
share the same analytic-vs-path predicate, transformed rectangle and
Path builder. Uniform axis-aligned fills keep the analytic draw; rotation,
shear and nonuniform scale use the existing prepared stencil mesh,
charged to the same aggregate quad budget. Ordinary affine images use
their actual quad proof without loading a source during preflight, then
the existing lazy image/material draw. The proof checks exact renderer,
surface, affine state, and alpha before submission. Shared borrowed
projection selection and replay checks replace repeated adapter logic.
No secondary shape parser, guessed transformed layout box, fallback
geometry, new resource cap or compatibility alias.

Existing command fixture checks mixed affine path/text/rect/image
union, inherited alpha, restore and unavailable-proof full profile.
Existing native renderer fixture exercises both rectangle branches,
actual mesh budget charging and affine image replay. Existing shared
material GPU test adds actual rotated default-image and analytic
rounded-rectangle pixels; every changed pixel must lie in the native
proof union, with positive independent visible samples. The retained
manual desktop mixed command fixture includes affine rounded fills and
ordinary images alongside paths and glyphs. No new executable or CI.
Desktop GL/Vulkan execution remains manual and is not yet qualified.
Gradient/stroked analytic shapes, tinted images, sampled effects and
multiple layers remain subsequent work.


## P4i.4e.3 — gradient and stroke rectangle coverage, fixed image tint

#468 at `015b509d881ca64460ec64627302b23509f001bf` passed all four
actual native workflows: Runtime #1611, GLES #419, EGL #411 and Android
runtime #394. The GLES native quad coverage/material/resource test passed.

Admit solid and gradient rectangle fills, strokes and their combinations.
The unchanged ordinary renderer predicate still decides analytic versus
path drawing. Analytic strokes occupy the same submitted rectangle quad
as fills. Plain/rounded GL/GLES and Vulkan stroke draws now reuse the
existing shared native rectangle quad builder, rather than keeping a
second coordinate implementation. Plain stroke projection adopts the
same binary32 metric multiplication order as rounded stroke/fill.
There is no increase in the physical coverage guard.

The one prepared-path proof can own a fill mesh and a stroke mesh,
prepared using the existing path tessellator and shared aggregate quad
budget. Its source is the union of the actual physical bounds. Replay
submits the two existing stencil/paint operations in ordinary fill then
stroke order; never replace them by a merged approximate shape.
Explicit single fill/stroke paths use this same proof implementation.

Replace the local image proof signature with the existing optional tint
value. Default images and the fixed gCanvas color-matrix tint Material
use the same actual affine image quad, with tint captured before replay.
No image or Material is loaded/realized during preflight. Replay uses
the existing draw methods. Arbitrary coordinate-sensitive custom
Materials, SVG, primitive blur and sampled shadows remain unadmitted.

Extend the existing RenderCommand and renderer fixtures for admitted
tint, gradient fill plus stroke, analytic fill/stroke ordering and
path budget. Extend the existing GLES/Android material pixel case:
tinted rotated image, analytic rounded stroke and actual prepared
gradient/stroke meshes, positive color samples and complete coverage
scan. The retained manual desktop mixed command case also includes
gradient/stroke and tint under affine transforms. No new workflow,
executable, resource limit or pixel tolerance change. Exact-head native
validation pending; desktop GL/Vulkan pixel evidence remains manual.


## P4i.4e.4 — native circle, ellipse and line coverage

#469 at `7e9e1f1c3263e2642076c9bfc77d9b653d0bb643` passed all four
actual native workflows: Runtime #1613, GLES #421, Android EGL #413
and Android runtime #396. GLES real material and local effect pixels passed.

Extend the same automatic captured LocalPaintProof dispatch to circles,
ellipses and lines. The native Context shares centered quad generation
between circle/ellipse fill and stroke in GL/GLES/Vulkan, and shares
physical quad normalization with analytic rectangles. Circle keeps its
existing rounded-box coverage shader and resolution convention; ellipse
keeps the analytic ellipse shader. Their centered geometry now uses the
ellipse binary32 metric multiplication order. The physical proof comes
from those actual vertices, not a separately estimated logical box.

Circle and rectangle retain their uniform-axis analytic predicate;
ellipse retains its axis-aligned nonuniform analytic predicate. The
ordinary renderer and local planner share one shape predicate and the
actual ellipse/segment Path builders. Gradients and transformed shapes
that require a path use the existing ordered fill/stroke prepared meshes.
A line always prepares the existing stroke mesh, including real round
caps. Both operations consume the same aggregate path quad budget.
No change to shader semantics, bounds guard, resource caps, or admission
of sampled primitive effects. Absent radius_y denotes the existing circle
draw in the shared round-shape preparation API.

Extend the existing command and renderer fixtures with circle/ellipse/line
dispatch, affine union, analytic versus mesh replay, inherited alpha,
and actual aggregate budget. Extend the existing GLES/Android material
pixel case with independently visible circle/ellipse fill and stroke,
transformed ellipse path and round-capped segment; all changed framebuffer
pixels must remain within the union of the actual native proofs. Extend
the retained manual desktop mixed scene. No new executable or workflow.
Fresh native CI remains required; desktop GL/Vulkan pixel execution is
manual and not yet verified. Sampled shadows/primitive blur remain open.


## P4i.4f.1 — sampled text and image support

#470 at `88e0656819c496972a3e1a71e0579e1e9670bb51` passed
all four actual native workflows (Runtime #1616, GLES #424, EGL #416,
Android #399). The previous circle fixture's pure-color sample was
corrected without changing the production shader or tolerance.

Retain complete shadow and blur values through local plan save/restore.
For ordinary images and text, use the actual native glyph/image quad
projection at each offset of the existing bounded ShadowKernel.
Outer shadow support includes the transformed shadow offset and actual
tap offsets; project before root clipping, including offscreen
sources whose shadows enter the root. Inset masks sample inside the
original emitted quad; their support cannot exceed it. Existing
kernel validation and sample caps remain in force. A conservative
unshifted contribution is retained in the union. No new kernel, guessed
halo, resource cap or independent replay implementation. Text shares its
ordinary draw path with frozen-font replay and the renderer checks
captured alpha, transform and complete effect values. Images retain
ordinary lazy realization. Fixed Tint with active sampled effects is
not admitted; production already rejects that combination.

Extend the existing renderer and command tests for frozen effect state,
save/restore, offscreen shadow admission and sampled replay. The
existing native material pixel suite verifies sampled image shadow,
blur and inset coverage and an independently visible shadow from an
offscreen base. The retained manual desktop mixed scene includes
sampled image and text effects. No new CI or executable. The new
exact-head native CI and manual desktop pixel evidence remain pending.

Analytic shape shadows, sampled path effects and multiple layers remain
future work. Path blur requires its actual pre-clipping mesh support,
backend-specific sample offset order, and existing command/storage
admission, rather than translating already clipped bounds.
