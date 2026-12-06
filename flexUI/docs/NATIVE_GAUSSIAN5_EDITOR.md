# Native Gaussian5 real editor qualification — P4g.2

Extend the same opt-in native-paint editor on both GL and Vulkan, preserving
the original tint, group-opacity, and Save/service gates. Add a 96x36 black
backed swatch at client (296,24). It contains red, nested half-opacity blue
overlap and a separate white one-physical-pixel impulse. Outer group opacity
is .75. Native Tailwind selects the fixed Gaussian5 off/on on real hover.
The existing Toad JIT controller toggles exact typed 0/1 on the routed group,
not the child. First click overrides hover to off, next click enables it
persistently after leaving. No synthetic event or renderer fallback.

The independent X11 driver evaluates all 3456 RGB pixels of the swatch
against a discrete sigma-one, radius-two, H/V separable reference with
UNORM8 intermediate quantization and final associated group opacity.
Check overlap and both directional halos, diagonal impulse, transparent
support, and untouched backing; reject wrong one-axis/unfiltered frames.
Require stable frames for initial/hover/leave and both routed writes,
including off overriding hover and on persisting after hover. Retain
matching full desktop/client images, region digest, selected probe RGBs,
opposite-state errors, exact HEAD and existing asset/binary hashes.
Unit tests exercise the oracle independently of the real app. No new
workflow or executable; existing native-paint phase deadline expanded to
40 seconds for the added phases, not for a failing individual phase.

Require actual exact-HEAD OpenGL and Vulkan screenshots. No local full
application run claimed. The fixed kernel is not a general blur radius
or CSS filter, and software-driver evidence is not physical GPU timing.
