# P4h.1 — bounded variable Gaussian asset and host kernel

Follow #412 / #414 and #17; keep the same associated-alpha profile and
immutable ShaderAsset model. Gaussian5 remains byte-identical and continues
to be the only admitted runtime layer filter in this slice.

## First slice

- Gaussian17 is a distinct offline source/asset/schema. Radius is an integer
  0..8 physical pixels and sigma is a finite double in [0.25, 8] physical
  pixels. Radius 0 yields identity; invalid inputs leave the output unchanged.
  Host computes normalized symmetric weights in double, then narrows to float.
- Pass parameters are texel_step, center_weight, weights_1_4 and weights_5_8.
  Generated CMeta layout and final backend reflection must agree; only the
  ordinary existing packing function is used.
- Use the same nearest physical-center, linear associated RGBA and
  transparent-zero replacement semantics. No edge renormalization.
  The shader always issues 17 samples; charge the full worst-case work and
  radius-eight halo even when some weights are zero. Future specialization
  requires its own admission/evidence.
- No runtime compiler, generated binary fabrication, new executable,
  new workflow, implicit fallback, or change to primitive blur.
- Existing compiler/model CTests validate three emitted target payloads,
  identity, packing, normalization, bounded inputs, unchanged output on
  rejection and equivalence of the radius-2/sigma-1 weights to Gaussian5.
  Actual GPU pixels and runtime admission are not claimed here.

## Next increments

1. Embed verified offline artifacts only after exact-head compiler CI;
   generalize existing layer filter admission to explicit immutable typed
   parameters and account for fixed worst-case taps, H/V scratch and work.
2. Qualify GL/GLES and Vulkan on independent quantized RGBA8 oracles for
   different radii and sigmas, transparent edges, nested layers, budget
   rejection, retained generations and actual Android Surface replacement.
3. Expose a native typed subtree blur property in logical pixels with explicit
   DPI conversion, state admission and Toad mutation; preserve existing
   fail-fast behavior. Prove live editor on GL and Vulkan.
4. Reuse #17's pass graph and #407's damage/Surface model for bounded local
   extents, halos and lifetime aliasing. Backdrop is a separate paint-order
   input, not an alias for source blur. Full-frame/partial/tile oracles and
   #159 resource completion must precede capability claims.

No #412 M0–M3 closure; no claim of variable blur runtime support, physical
GPU speedup, or full effect-graph execution.
