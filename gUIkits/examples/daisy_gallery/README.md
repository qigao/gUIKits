# gUIkits DaisyUI gallery

Run from the repository root.

```powershell
slate run --target guikits_daisy_gallery
```

The gallery covers the 68 components documented for DaisyUI 5.8.3. Use **Category** to browse the native examples and **Theme** to choose any of the 35 upstream presets. **Workspace example** shows themed controls working together with two-way bindings.

## Use in a gUIkits application

Add `gUIkits_daisyui` to your Slate target's `private.deps` and load the embedded stylesheet in the application builder.

```cpp
#include <gUIkits/daisyui.h>

builder.xml_entry(xml_source)
    .stylesheet(gUIkits::daisyui_stylesheet(app_css));
```

Pass `daisyui_stylesheet()` without arguments when the app has no custom CSS. The helper loads the theme definitions and component classes before app CSS, so selectors in `app_css` can override component defaults. Set `class="daisy-ui"` and `data-theme` on the XML container. Its descendants can use DaisyUI classes, Tailwind utilities, and the upstream `--color-*`, `--size-*`, and `--radius-*` tokens.

```xml
<ui name="Preferences">
  <main class="daisy-ui flex flex-col gap-3 p-6" data-theme="nord">
    <button class="btn btn-primary">Save</button>
    <progress class="progress w-full" value="72" aria-label="Storage used"/>
  </main>
</ui>
```

[components.xml](components.xml) shows the gUIkits markup for each component. Interactive examples use gUIkits widgets, [Toad](gallery.toad), and native adapters for the modal, file picker, and timers. The radial progress example registers its widget in [catalog.cpp](catalog.cpp). Browser effects such as pointer-following 3D tilt and image masks use simpler native equivalents in this catalog.

The [Desktop Editor](../desktop_editor/editor.xml) uses the `business` theme for toolbar controls and document surfaces. The [XML/Toad chart integration test](../../tests/test_guikits_chart_toad.cpp) uses `nord` and shares the theme's primary color between its Save button and chart.

## Refresh and verify the upstream presets

The checked-in [theme data](../../assets/daisyui/themes.css) and [component inventory](../../assets/daisyui/catalog.json) come from the pinned npm archive. The refresh script verifies its SHA-512 digest and preserves the [MIT license](../../assets/daisyui/LICENSE). Slate embeds the themes and [component stylesheet](../../assets/daisy_components.css) at build time and stages the vcpkg file-dialog library for the gallery.

```powershell
python tools/daisyui/import.py
python tools/daisyui/import.py --check
slate test --filter test_guikits_daisy_gallery
```
