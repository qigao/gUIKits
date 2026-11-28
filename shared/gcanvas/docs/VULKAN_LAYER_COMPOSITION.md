# Vulkan Layer P4d.2: isolated external capture group

Follows #427's explicit linear premultiplied external-target mode. This
candidate deliberately admits one non-nested full-target group per external
frame, with Shader/Material enabled. The host-managed swapchain and additive
external contexts reject begin/end. No feature is advertised to FlexUI yet.

- Record one group boundary and the parent's existing clip sequence, then a
  separate child sequence beginning without a parent mask. At end, append
  a private associated-source composite draw and restore the parent sequence.
  The replay uses explicit sequence/instance ranges so original mask geometry
  can be reconstructed without accidentally becoming paint.
- On the same device, Context, fixed extent and external frame slot, allocate
  one private color/stencil target compatible with the current render pass.
  The child uses existing source-over primitive/path and Material pipelines.
  A compatible parent LOAD render pass replays its clip from retained geometry.
- Reuse the existing generated image vertex and default-image fragment
  artifacts; a private texture descriptor and associated-source pipeline
  (ONE/ONE_MINUS_SRC_ALPHA) multiply all four channels by group opacity.
  No CPU-backed Image, new public shader ABI or shader compiler is required.
- Prepare target, descriptors, and composite pipelines before any parent
  rendering. Record root CLEAR, isolated child CLEAR, an explicit attachment
  write -> sampled read barrier and parent attachment dependency, then root
  LOAD/composite/subsequent draws. No per-pass submit, fence wait, or CPU copy.
- Private target and descriptors live for the external Context. Existing host
  completion rule applies before reuse or destruction. Pixel/work/count/depth
  limits apply at recording; allocation failure does not clear the parent.
  Nominal extra attachment payload is format dependent (RGBA/BGRA8 + D24S8
  or D32S8); driver heap consumption and aggregate device budget are unmeasured.

Existing Vulkan GPU test extends #427's actual external RGBA8 fixture with
parent/child clip and opacity, a translucent parent, retained convex mask,
later sibling order, target reuse, empty/zero opacity and invalid scope tests.
Only the final test oracle copies pixels to CPU. Require exact-head CI and
validation; local GPU execution not claimed.

Remaining: multiple/nested groups, per-swapchain-slot target/pipeline variants
for additive root and source-over child, resize/device-loss lifecycle, bounded
subextents, full FlexUI transactional admission, filters/backdrop/damage.
