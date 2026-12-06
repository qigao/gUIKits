# Desktop editor native image preview

The existing visible editor supports an explicit application mode:

```
flexui_desktop_editor --native-paint
```

The mode uses the deployed editor_native_paint.xml, existing CSS layout and
Toad script, and a small ordinary white raster asset. It is not --smoke, a
second executable, a new renderer, an in-process event simulation or a
fallback when shader runtime is unavailable. It selects the existing host's
continuous clock to advance the existing typed transition manager. The default
editor, real Save service and negative Save scenarios remain unchanged.

The initial white preview transitions to green on XML hover, returns to white
on exit, and transitions to red on a real Toad click. The existing
generation-checked mutation commits strength and normalized RGBA atomically.
The explicit strength override survives hover exit. Further clicks toggle
the color. Timing is authored in the existing transition declaration, not
generated CSS; native timing utility authoring and general effect admission
are still future work.

The Box tick must publish the final sampled frame when elapsed time crosses
an animation/transition end. Mark active typed impacts using the preceding
sample before pruning; an exact endpoint must not depend on subsequent
input. The existing render-command suite advances past both forward and
reverse transition endpoints and checks the exact resulting multiplier.

The existing native GUI workflow keeps all original Save positive and
negative cases. It additionally invokes the same editor executable in its
visible preview mode. XTest moves the real pointer over and away from the
swatch and clicks the image, then Save. The pixel oracle uses an independently
fixed interior ROI, requires uniform RGB and two separated interpolation
samples per transition, stable expected endpoints and persistence beyond the
transition duration. Retain root/client screenshot pairs, mouse coordinates,
asset/binary/source identities and sample RGB/timing. The CPU oracle unit
tests are not native pixel evidence. Exact-head actual CI is required.

GPU qualification here is Linux X11 software OpenGL only; GLES/Android,
Windows/macOS hardware and full EffectId/resource preparation/atomic
publication are not implied. Preview has explicit continuous scheduling;
event-driven idle/wake optimization is separate.
