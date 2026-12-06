# Explicit XML native raster paint admission

This increment mounts the existing immutable NativeProgram on the existing
Box-owned Element/Widget tree. Example:

```xml
<image id="preview" src="photo.png"
  native-paint="image-tint-strength-50 hover:image-tint-strength-100 image-tint-color-[#3366FF80]"/>
```

This is a deliberate opt-in Stun authoring extension during the #17 migration.
It is not a second utility compiler, and it does not reinterpret the existing
class/utility layout path. The mounted profile admits only the two registered
image tint properties and unconditional/hover rules, using literal colors
because XML typed Theme injection is not yet wired. Other native compiler
properties and state variants remain available only in the CPU compiler API.
Compilation returns a diagnostic with the owning node/attribute location and
decoded value offset. It freezes the program and bounds per-program compiler
resources plus aggregate retained bytes across the document (default 8 MiB).
Composition recompiles from the authored property; it never trusts a caller's
injected native program. Legacy raw-definition mounting cannot bypass compile
or target admission.

Before building any live tree, the mount requires immediate raster/tint
capability and a compiled WidgetRegistry path. Even identity/hover-only
effect declarations require support. Detached factories must produce an
actual ImageWidget with a nonempty raster source (same extension
classification as ImageWidget). Only after these checks does the ordinary Box
publication proceed. No CSS attribute is emitted for the compiled property.

The existing StyleEngine computes the baseline, applies the immutable native
program using the host's hover state/capability, then applies existing typed
Binding/Toad overrides. Hover change requests style/paint on the existing
Element; layout semantics are unchanged. The renderer still snapshots the
resolved tint and uses the existing Context-owned color matrix Material.
The frame checks that the declared raster profile is still supported even
when the multiplier is identity.

Tests extend actual XML and RenderCommandList suites: compile/reject cases,
aggregate budget, no-publication on unsupported backend/source, real Box
hover entry/exit and disabled hover capability, typed override precedence.
Recording-renderer command tests are not native GPU pixel evidence.

Remaining #17/#97/#100/#414: full effect registry/EffectId/version, asset
and image decode/realization preparation, full atomic style/layout/hit/render
publication and resource retirement, composition graph, wider native profile
and Theme inputs, direct Toad and real native-window animation/pixels.
The new attribute is immutable authoring, not an ordinary mutable CSS
attribute; changing its source requires recompilation/remount.
