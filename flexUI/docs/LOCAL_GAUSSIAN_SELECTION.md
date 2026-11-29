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
