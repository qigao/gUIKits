# Native Tailwind examples

For Android and iOS, follow the [mobile porting guide](../docs/MOBILE_PORTING.md)
and [feature recipes](../docs/MOBILE_FEATURES.md). Try [Pocket Notes](android_notes/README.md)
for native text editing or [Telemoji](telemoji/README.md) for a chat UI.
[Pocket UI](mobile_patterns/README.md) demonstrates ten interactive patterns on
Android and in a responsive desktop travel board.

Run these commands from the repository root after setting up the desktop dependencies.

```sh
slate run --preset native --target widget_demo
slate run --preset native --target guikits_tango_demo
slate test --preset native --label example
```

The desktop SDK disables the legacy stylesheet reader. The applications use Tailwind classes directly on elements or apply them to structured targets. The following recipe styles a toolbar and hides its labels at narrow widths.

```json
[
  {"targets":[[{"id":"toolbar"}]],"apply":"flex items-center gap-[8px] h-[44px]"},
  {"targets":[[{"id":"toolbar"},{"class":["label"]}]],"maxWidth":480,"apply":"hidden"}
]
```

Use `apply` for unconditional utilities from the built-in catalog and bracketed dimensions or colors. Put state and media conditions on the target or recipe. Ordered `set` assignments follow the utilities and can supply widget-specific properties or theme variables. Each `native_styles()` call appends a layer, so an application can load [DaisyUI](daisy_gallery/) or [shadcn](shadcn_gallery/) before its own overrides. [Vector Gallery](vector_gallery/) shows animation tracks and reduced motion.

| Example | Slate target |
| --- | --- |
| Widgets, Vulkan and Windows Direct2D | `widget_demo`, `vulkan_demo`, `direct2d_demo` |
| Charts and diagrams | `guikits_live_chart_demo`, `guikits_chart_gallery` |
| Component themes | `guikits_daisy_gallery`, `shadcn_gallery`, `guikits_shadcn_dashboard` |
| [Mobile patterns](mobile_patterns/README.md) | `guikits_mobile_patterns` |
| Editor and tools | `guikits_desktop_editor`, `guikits_inspector`, `guikits_streamflow` |
| Communications | `guikits_telemoji`, `guikits_softphone`, `guikits_nexusrtc` |
| Vector animation | `guikits_vector_gallery` |
| Terminal controls | `guikits_tango_demo` |

## Markdown with Lucid

Build Lucid with its Markdown grammar plugins. Set `LUCID_SOURCE_ROOT` to its checkout and `LUCID_BUILD_DIR` to the matching build directory containing `lib` and `bin/ts`. These two examples use the optional Lucid preset.

```sh
slate exec with-options -- run --preset native --features lucid-embed --target markdown_demo
slate exec with-options -- run --preset native --features lucid-embed --target tango_markdown_demo
slate exec with-options -- test --preset native --features lucid-embed --filter test_guikits_markdown_demo
```

## Android and iOS

See [Pocket Notes](android_notes/) and [Telemoji](telemoji/) for the mobile examples.
The [mobile design](../docs/MOBILE_APP_DESIGN.md) proposes a reusable screen host
and an app runtime that handles [notifications, push, power and lock changes](../docs/MOBILE_SYSTEM_EVENTS.md)
even when a screen is absent.
