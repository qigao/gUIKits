# Vulkan Layer P4d.3: nested and sequential external capture

Extends #428's native single-group compositor on explicitly premultiplied,
fixed-extent linear external Vulkan targets, with Shader/Material enabled.
The ordinary managed swapchain and additive external contexts still reject
Layer API calls; no FlexUI capability is published yet.

* Existing sequence/instance records are split by a bounded ordered list of
  begin/end boundaries. Each open scope retains its immediate parent's clip
  and group opacity. CLEAR enters an isolated child; LOAD resumes its immediate
  parent and reconstructs retained convex geometry or scissor.
* Each simultaneously live depth has a private color/stencil image pair,
  framebuffer and immutable texture descriptor. Sequential siblings reuse
  their depth's allocation. Depth, aggregate pixels, per-frame count and
  work-pixel limits are independently admitted; depth has a hard cap of 16.
  The existing frame slot owns the pool. Growth prepares all candidates
  before recording; failure preserves already prepared targets.
* Associated source RGB uses ONE / ONE_MINUS_SRC_ALPHA; the existing generated
  default-image fragment multiplies RGBA by the group opacity once. All
  intermediate and root targets in this restricted profile are source-over.
* On leaving each child, attachment writes become sampled reads and the
  parent color is preserved via STORE/LOAD. Before reuse of a depth, a
  fragment-read/attachment-write dependency orders prior sampling and
  stencil writes before new attachment use. CLEAR and LOAD passes retain
  the same attachment/subpass dependency contract. No per-pass submit or
  CPU wait. The external host's existing completion requirement applies
  before the next frame or destruction.
* Existing Vulkan GPU fixture keeps #428 cases and adds nested translucent
  overlap, immediate-parent convex clip and root scissor, sequential reuse
  at both depths, empty sibling, and independent depth/pixel/work/count
  budget rejection. Final GPU readback is the test oracle only.

Require exact-HEAD CI and Vulkan pixel evidence. Not yet qualified: managed
swapchain slot resources and additive root pipeline variant, resize and
device loss, bounded subextents, FlexUI RenderPlan/admission, filter graph,
backdrop or damage. Driver allocation bytes and GPU time remain unmeasured.
