# P4h.3b — real desktop variable subtree blur

Stacked on #445, exact qualified HEAD `37f901f3781d46dc20780632bce52dcc3f7b9d1a`.
Extend the existing native-paint editor, not a second application.

The fourth black-backed swatch occupies client (408,24)..(504,60);
the preceding tint, group and Gaussian5 swatches and original Save bounds
are unchanged. Its red/half-opacity blue overlap and isolated white pixel
share the independent geometry contract of the fixed filter swatch.
Native XML sets logical radius 0, hover 4, and the real routed Toad JIT
clicks override it with radius 8 then 2. The prior Gaussian5 remains on.
The effect is evaluated at the existing native editor's 1x surface.

The X11 driver checks every RGB pixel of all four radius states against a
normalized CPU convolution with transparent-zero sampling and UNORM8
rounding per axis; group opacity is applied once after filtering.
Every accepted frame must distinguish all other states and simultaneously
match the already-enabled Gaussian5 swatch. Retain original root/client
capture pairs, region digest, per-state mismatch counts and probes.
Verify actual hover/leave, two routed clicks, hover override and persistence.
The existing fixed-filter/opacity/tint/Save gates and per-phase 3.5-second
deadline are unchanged; total native-paint deadline rises from 40 to 50
seconds for the additional real phases on each backend. Driver regression
checks wrong radii, H-only, support and full region. The controller test
verifies routing and the 8/2/8 values in the real source.

No new workflow or test executable, runtime compiler, fallback or budget
change. Require actual exact-HEAD OpenGL and Vulkan GUI CI. This is discrete
interactive endpoint acceptance, not a continuous blur animation, broader
DPI, performance, local extent, backdrop or damage qualification.
