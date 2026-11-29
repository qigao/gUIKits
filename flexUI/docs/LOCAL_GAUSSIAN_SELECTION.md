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
