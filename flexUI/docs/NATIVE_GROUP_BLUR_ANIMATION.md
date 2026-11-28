# P4h.3c — continuous typed group blur and fractional DPI

Stacked on #446 exact qualified HEAD `f68a6f4e09c87d7a1b23a726c552619b59e0709e`.
The real desktop editor's fourth swatch now uses an ordinary typed
`transition: group-blur 1600ms linear`. Hover and routed Toad still supply
the same 0/4/8/2 endpoints; no synthetic input or scripted intermediate values.
The fixed Gaussian5 swatch must remain correct throughout.

The screenshot driver requires two interior samples separated by at least
0.12 progress for every changing-radius phase, matching no stationary
0/2/4/8 state. It ranks independent 1/32-pixel candidate kernels by red/blue
edge and impulse probes, then compares every pixel of the 96x36 swatch
against the selected two-axis UNORM8 reference. A sample is an inferred
radius on a bounded grid, not an exact introspected application value.
The analytic profiles are regression-checked against the original discrete
convolution for integral and fractional radii. Wrong horizontal-only,
out-of-interval and non-probe corruptions reject. All accepted intermediate
and endpoint images retain root/client capture pairs and SHA-256. No
change to the 4-channel-delta RGB tolerance, per-phase deadline or
production resource budgets. This is actual 1x desktop UI evidence;
separate GPU fixtures exercise 2x and 1.25x borrowed surface metrics
and noninteger physical supports (ceil radius, unrounded sigma), with
above-bound and anisotropic scale rejection.

Typed transition easing now bounds GroupBlurRadius progress to authored
endpoints, just as the existing unit interval domain does; invalid authored
values remain rejected rather than clamped. Existing native transition
and keyframe managers are tested for retarget, overshoot, alternate,
pause/resume and atomic invalid replacement. No new workflow, executable,
runtime compiler or fallback.

Require exact-head existing CI; no local GPU success or physical GPU
performance claim. General effect graph, wider kernels, local extents,
backdrop and damage remain open.
