# Native fixed Gaussian5 subtree filter — P4g.1

Use the existing native style registry, RenderCommandList, Flex adapter
and gCanvas layer execution. No new effect registry or CSS parsing.
The non-inherited numeric property group-gaussian5 is a discrete switch
(0 or 1 exactly, checked in source precision before narrowing), not a
blur strength. No interpolation/transition flag. Native Tailwind accepts
group-gaussian5-on and group-gaussian5-off, including mounted XML hover.
The compiled XML program requires isolated Gaussian capability even if
the current value is off. Binding and Toad use the same typed mutation
path; invalid fractional writes reject. CSS opacity and primitive blur
are unchanged.

```xml
<div native-paint="group-opacity-75 group-gaussian5-off hover:group-gaussian5-on">
  <div/>
</div>
```

One immutable BeginLayerCommand carries the existing opacity and Gaussian5
intent. Identity opacity still captures if the filter is enabled. Normal
subtree paint uses the existing save/clip/overlay boundary. Validate the
whole frame before begin_frame, including all appended fragments. Renderer
capabilities distinguish ordinary isolation and Gaussian5. Resource
preflight accounts for retained depth, retained/new one-scratch-per-slot
and two additional full-target work units per filtered group; no unsafe
per-draw blur fallback. The gCanvas adapter dispatches to the same
embedded Gaussian5 asset on GL/GLES/Vulkan. Actual native allocation and
the full material/geometry transaction are still separately bounded.
On a proposed owned GL extent change old resources retire before new ones;
borrowed dimensions match the existing metrics. Overlay remains separate.

Tests extend native compiler/style, mounted XML/hover and Binding,
interpreter/JIT mutations, command order/signature, unsupported and
work-budget rejection before begin_frame, and the existing actual
Flex/gCanvas GL/Vulkan impulse pixel oracle. No new executable or workflow.
Fixed physical-pixel radius 2, sigma 1 only. Actual editor screenshot of
this new filter, general graph, variable sigma, masks, backdrop, damage
and full update admission remain open. Require exact-head CI.
