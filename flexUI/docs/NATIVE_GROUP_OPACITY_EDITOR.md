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
transition interval. Launch the desktop editor with `--native-paint` to inspect the preview
on OpenGL. For pixel verification, capture the client area alongside the
full desktop and record the tested commit and pointer positions.
