# gUIkits DaisyUI gallery

Run from the repository root.

```powershell
slate run --target guikits_daisy_gallery
```

The gallery covers the 68 components documented for DaisyUI 5.8.3. Use **Category** to browse the native examples and **Theme** to choose any of the 35 upstream presets. **Workspace example** shows themed controls working together with two-way bindings.

## Use in a gUIkits application

Link `gUIkits_presets` for the DaisyUI theme layer. Load it first, then add
the application's concrete Tailwind CSS.

```cpp
#include <gUIkits/presets/daisyui.h>

builder.xml_entry(xml_source)
    .style_layer(gUIkits::daisyui_style_layer())
    .css_entry(css_source);
```

Load `daisyui_style_layer()` first and append application overrides from a
concrete `.css` file such as [gallery.css](gallery.css). Set `class="daisy-ui"`
and `data-theme` on the XML container. Its descendants can use DaisyUI classes,
Tailwind utilities, and the upstream `--color-*`, `--size-*`, and `--radius-*`
tokens.

```xml
<ui name="Preferences">
  <main class="daisy-ui flex flex-col gap-3 p-6" data-theme="nord">
    <button class="btn btn-primary">Save</button>
    <progress class="progress w-full" value="72" aria-label="Storage used"/>
  </main>
</ui>
```

[components.xml](components.xml) shows the gUIkits markup for each component. Interactive examples use gUIkits widgets, [Toad](gallery.toad), and native adapters for the modal, file picker, and timers. The radial progress example registers its widget in [catalog.cpp](catalog.cpp). Browser effects such as pointer-following 3D tilt and image masks use simpler native equivalents in this catalog.

The [Desktop Editor](../desktop_editor/editor.xml) uses the `business` theme for toolbar controls and document surfaces. The [XML/Toad chart integration test](../../tests/charts/test_guikits_chart_toad.cpp) uses `nord` and shares the theme's primary color between its Save button and chart.

## Refresh and verify the upstream presets

The checked-in [theme definitions](../../modules/presets/src/daisyui_themes.h) and [component inventory](../../assets/daisyui/catalog.json) come from the pinned npm archive. The refresh script verifies its SHA-512 digest and preserves the [MIT license](../../assets/daisyui/LICENSE). The [component rules](../../modules/presets/src/daisyui.cpp) are maintained separately. Slate compiles both into the DaisyUI object in `gUIkits_presets`.

```powershell
python tools/daisyui/import.py
python tools/daisyui/import.py --check
slate test --filter test_guikits_daisy_gallery
```
