# Explicit native isolated layer commands — P4e.1

This increment connects the existing backend-neutral RenderCommandList and
Flex renderer facade to the gCanvas isolated Layer API. It does not introduce
a new tree, shader system, effect registry, XML property, or CSS opacity
interpretation.

* BeginLayerCommand carries an immutable normalized group opacity; EndLayerCommand
  closes it. Commands participate in the existing frame signature and preserve
  paint order through command fragments and transform-prefix append.
* The replay backend exposes an explicit immediate isolated-layer capability and
  a read-only frame budget preflight. The gCanvas Context exposes its supported
  target profile, depth/count, aggregate pixels, per-frame work pixels, and
  retained frame slots. Admission uses actual borrowed physical dimensions or
  intended external OpenGL dimensions. It does not promise GPU allocation,
  resource decode, or complete material/geometry admission.
* All layer-bearing lists must be complete immediate frames. Validate balanced
  scopes, opacity, save/restore boundaries, root-only clear, target capability,
  and budgets before begin_frame or retained-cache mutation. The RenderManager
  replays the complete list in this case rather than separately replaying
  frame fragments. Retained mode rejects; no per-draw alpha fallback.
* The gCanvas adapter saves an implicit state boundary at each begin, inherits
  paint/transform state, starts with an independent source clip, and restores
  the immediate parent's state at end. Native layer composition applies opacity
  exactly once and restores the parent clip. Ordinary set_global_alpha remains
  per-draw; ordinary CSS opacity semantics are unchanged.
* Existing RenderCommandList tests check replay order/signature, unsupported
  target, incomplete frame, invalid snapshot, unbalanced restore, depth and
  retained rejection before frame mutation. The existing Flex/gCanvas GPU test
  exercises nested groups, independent source/final clipping, transform and
  state restoration, sequential reuse, and pixel expectations on OpenGL/Vulkan.

Require exact-HEAD existing CI. No claim of full XML/Toad/visible application
group opacity, GPU resource transaction, damage, filter graph or M0 completion.
No new executable or CI workflow.
