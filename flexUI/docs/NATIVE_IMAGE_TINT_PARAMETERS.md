# Native image tint parameter foundation (P3a)

Tracks #100, #97 and #414. This increment starts from the merged #417
Shader/Material implementation, not the unmerged #334–#339 native Tailwind
draft stack. It adds a bounded built-in parameter pair to the existing
StylePropertyRegistry and ComputedStyle, using the existing CMeta float and
Color descriptors. It does not introduce another property registry, CSS
parser, evaluator, GPU ABI, or shader compiler.

| Registry property | Semantic storage | Domain | Initial value | Impact |
| --- | --- | --- | --- | --- |
| image-tint-strength | CMeta float | unitless [0,1], finite | 0 | paint |
| image-tint-color | flex CMeta Color | normalized RGBA [0,1], finite per component | (1,1,1,1) | paint |

The two fixed descriptors have stable IDs, are non-inherited, animatable,
transitionable, and share the image-tint transition group. They are not a
general dynamic registration facility. The optional domain metadata on
StylePropertyDesc is consumed by native writes and the existing transition
and animation admission paths. Unrestricted legacy properties keep their
previous behavior. Bounded transition easing interpolates between endpoints
rather than extrapolating outside the domain; invalid input is rejected
before replacing an existing track or field.

resolve_image_tint samples the existing transition then animation managers
at the provided element identity and time, using the same descriptors as
native writes. It returns the CPU semantic RGBA multiplier:
`m = (1 - strength) + strength * tint` component-wise. Strength zero is
identity; strength one applies the supplied multipliers. Invalid base or
sampled values do not publish an output.

The already merged color-matrix asset has reflected matrix and bias fields,
not a scalar strength or a Color field. The upcoming renderer bridge must
explicitly place the four multipliers on the diagonal of the generated
ColorMatrixParams matrix, set bias to zero, and invoke Material::set_parameters
with the generated CMeta record. Alpha is multiplied, not replaced; no
implicit sRGB conversion, source-over change or new shader variant is
implied. Do not reinterpret a UI Color as a shader float4 or GPU byte layout.

## Remaining integration

- Connect the immutable native Tailwind program (existing #334 stack) and
  the scoped mutation/controller boundary to these descriptors. Admit the
  selected effect and validate target capabilities before UI publication.
- Make ImageWidget / RenderCommandList carry a resolved value snapshot to
  the existing gCanvas renderer; reuse a Context-owned Shader and Material,
  never allocate them per image or frame.
- Exercise the real desktop application, Toad event, animation, pixel
  changes, invalid/stale updates, scope retirement, no pipeline growth,
  and backend qualification. This increment is CPU semantic admission only.
  It does not expose new CSS properties, claim GPU pixels, or complete #100.
- Keep #85's remaining built-in migration and #412 compositor work separate.

Tests extend the existing typed animation and transition suites, including
CMeta identity, domain metadata, default and animated multipliers, invalid
writes/keyframes/transition replacement, scope clearing and overshoot. No
new probe target, consumer project, or CI workflow is added.
