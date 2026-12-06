# Native subtree group opacity (P4e.2 candidate)

The native property `group-opacity` is a normalized, non-inherited float
in the existing canonical StylePropertyRegistry. The Stun Native Tailwind
paint profile accepts `group-opacity-50` and arbitrary normalized values,
including conditional rules. Mounted XML admits unconditional/hover rules:

```xml
<div id="scene" native-paint="group-opacity-50 hover:group-opacity-75">
  <div id="first"/>
  <div id="second" native-paint="group-opacity-25"/>
</div>
```

The mounted program requires the existing immediate isolated-layer
capability, even for identity or conditional-only rules. Raster image tint
still requires the raster image widget/source and tint capability. Programs
and their retained bytes use the existing compiled XML admission.

The existing computed-style baseline and typed Binding/Toad overrides own
the parameter. Group opacity is separately sampled by the existing typed
transition/animation managers. There is no CSS literal or keyframe parser
extension in this slice. The existing `opacity` stays per-draw, and group
opacity does not affect layout/hit testing. One is identity (no Layer);
other values record one begin/end around the normal paint subtree, including
own background, shadow, content, pseudo-elements and sorted children.
The existing independent popup/tooltip overlay traversal is outside this
domain. Nested subtrees record nested groups. No per-child alpha substitute.
Complete-frame preflight from #431 applies before replay.

Tests exercise native compiler and registry, mounted XML target rejection
before publication, real Box hover/style recomputation, normal paint
subtree/sibling ordering, immutable command signatures and Binding updates,
and Toad interpreter/JIT typed mutation rejection. Existing #431 GL/Vulkan
GPU command tests qualify the lower execution path independently. This
increment has no new visible-editor screenshot evidence yet; it does not
claim full GPU allocation transaction, CSS opacity replacement, overlay
isolation, multipass filters or completed #412 M0. Require exact-HEAD CI.
