# Shared feature layout

`shared/` is organized by feature. Each feature owns its public API,
implementation, tests and Slate manifest.

```text
shared/<feature>/
  include/   public headers with stable include paths
  src/       private implementation files
  tests/     tests owned by the feature
  module.json
```

## Where to make a change

| Area | Implementation | Slate targets |
| --- | --- | --- |
| Expressions and the C API | [expression/src](expression/src/) | `expression` |
| Renderer contracts and graphics types | [graphics/include](graphics/include/graphics/) | `graphics` |
| gCanvas, Direct2D and Tango | [graphics/src/backends](graphics/src/backends/) | `gcanvas_renderer`, `d2d_renderer`, `tango_renderer` |
| SVG path formatting | [graphics/src/geometry](graphics/src/geometry/) | `vector_geometry` |
| Flex layout | [layout/include](layout/include/layout/) | `layout` |
| Node and group behavior | [tree/src/core](tree/src/core/) | `gUIkits` |
| Scene components, shapes, text and images | [tree/src/scene](tree/src/scene/) | `scene` |
| Executor and latest-task helpers | [runtime](runtime/README.md) | `guikits_runtime` |
| Markdown C API and document projection | [markdown/src](markdown/src/) | `ui_core` |
| [Markdown previews and chart fences](markdown/README.md#native-preview) | [markdown/renderer](markdown/renderer/) | `markdown` |

The [root manifest](module.json) registers each feature. The Markdown renderer
has its own [manifest](markdown/renderer/module.json) and [tests](markdown/renderer/tests/).
[OpenUI](../openui/README.md) wraps this renderer, gUIkits and gCharts for agent responses.
Its desktop dependencies stay separate from the C adapter.

Filesystem organization does not change consumer contracts. Public includes
remain namespaced (`<graphics/...>`, `<expression/...>`, `<gUIkits/runtime/...>`,
and `<gUIkits/tree/...>`), and existing Slate target names remain stable.

Run the shared tests from the repository root. The GPU test needs a display
and a Vulkan driver.

```sh
slate test --label shared
python -B shared/markdown/tests/verify_single_markdown_parser.py
```
