# Optional style layers

Add `gUIkits_presets` to your Slate target's dependencies. Each style layer
has its own object file in the static library. The linker can select a
single layer without pulling in the other two. The default theme stays in
`gUIkits`.

| Header | Function in `gUIkits` | Result |
| --- | --- | --- |
| `<gUIkits/presets/daisyui.h>` | `daisyui_style_layer()` | Cached read-only layer |
| `<gUIkits/presets/shadcn.h>` | `shadcn_style_layer()` | Cached read-only layer |
| `<gUIkits/presets/mobile_ui.h>` | `mobile_ui_style_layer()` | Editable value |

Load the selected layer before application overrides.

```cpp
#include <gUIkits/presets/shadcn.h>

builder.style_layer(gUIkits::shadcn_style_layer()).css_entry(css_source);
```

Run `slate test --target test_presets` from the repository root.
The [DaisyUI refresh instructions](../../examples/daisy_gallery/README.md#refresh-and-verify-the-upstream-presets)
cover the generated palette header. Keep custom component rules in `src/daisyui.cpp`.
