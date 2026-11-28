# Native group opacity in the actual desktop editor (P4e.3)

Extend the existing opt-in editor native-paint scene, not a separate app.
The normal editor and original Save geometry/service behavior remain unchanged.
The native toolbar includes the existing white/tint image and a 144x36 black
backing containing an isolated red/blue subtree. Opaque red and a nested blue
group at 0.5 overlap. Outer group opacity begins at 0.5 and hovers to 0.75,
with the existing 800ms typed transition. Actual X11 mouse clicks route to
the group and Toad JIT alternates persistent 0.25/0.75 typed overrides.
No child opacity override, simulated event or screenshot fallback.

For the fixed Linux client layout, independent ROIs in red-only, overlap,
blue-only and untouched backing use expected RGB values:
- outer .5: (128,0,0), (64,0,64), (0,0,64), black;
- outer .75: (191,0,0), (96,0,96), (0,0,96), black;
- outer .25: (64,0,0), (32,0,32), (0,0,32), black.

Individually faded red and blue would yield a different overlap. Require
spatially uniform ROIs, at least two distinct intermediate samples with
consistent group opacity, stable endpoints and persistence beyond the
transition interval. Retain client images only from their matching full
X11 desktop capture at the nonzero placed origin; preserve source HEAD,
asset/binary hashes, observed mouse positions and phase evidence. Existing
driver unit tests reject wrong overlap, inconsistent interpolation and
nonuniform/missing regions, not a substitute for the visible application.

The same production executable can explicitly select Vulkan via
`--native-paint-vulkan`, with no backend fallback. Extend the existing GUI
workflow step to run both OpenGL and Vulkan native-paint profiles, while
keeping ordinary Save positive/negative evidence. CI runs real renderer
backends under X11 with software drivers; physical-device performance is
not established. No new workflow, executable, consumer or installer test.
Require exact-HEAD visible screenshot evidence before claiming acceptance.
