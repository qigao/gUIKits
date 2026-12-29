# 信息图解析、布局与输出

`FlexInfographic` 的实现位于 `src/flexinfographic.cpp`。调用 `parse` 得到
`UnifiedInfographic`，再调用 `render_svg` 或 `to_flex`。两种输出共用
`compile_infographic_scene`，布局结果包含画布尺寸、图形、已分行的文字和交互区域。

## 输入语法

下面两段输入使用相同的模板和数据。缩进语法由
`src/parser/unified_parser.cpp` 处理。

```text
infographic list-grid-badge-card
data
  title Metrics
  items
    - label Revenue
      value 42
    - label Users
      value 18
```

花括号语法由 `src/parser/infographic_lexer.re` 和
`src/parser/infographic_grammar.y` 定义。Slate 使用 re2c 和 Lemon 在构建目录
生成 C++ 源码。修改语法时只编辑源文件。

```text
infographic list-grid-badge-card
data {
  title: "Metrics"
  items: [
    { label: "Revenue", value: 42 },
    { label: "Users", value: 18 }
  ]
}
```

`UnifiedParser` 默认根据首个区块的写法选择解析器。调用方可以指定
`SyntaxFlavor`，也可以用 `format_as_brace_dsl` 导出花括号语法。
两种语法都通过 `src/ir/template_resolver.cpp` 解析内置模板、别名和组合模板。

## 文件分工

| 目录或文件 | 职责 |
| --- | --- |
| `include/infographic/ir/scene_ir.h` | 定义场景节点、交互区域以及布局和输出接口 |
| `src/layout/text_measurer.cpp` | 文字测量和分行 |
| `src/layout/track_layout_solver.cpp` | 网格、行列、时间线等布局 |
| `src/layout/proportional_layout_solver.cpp` | 扇区、漏斗以及独立使用时的图表布局 |
| `src/layout/glayout_adapter.cpp` | 把树和流程图交给 gLayout 求解 |
| `../gChart/src/integration/infographic_adapter.cpp` | 由桌面端 gCharts 目标编译，将图表转换为场景节点 |
| `src/renderer/rough_stylizer.cpp` | 按主题和场景种子生成手绘效果 |
| `src/renderer/emitters/*_emitter.cpp` | 分别输出 SVG、PlotScene 和 gCanvas 绘制命令 |

链接 gCharts 的应用可以向 `FlexInfographic` 构造函数传入
`build_gchart_delegated_scene`，或设置组件选项的 `chart_builder`。
独立使用时采用内置布局。直接调用 `RendererFactory` 或
`LayoutRendererFactory` 的代码仍可使用原有 SVG 和场景渲染类。
新模板应接入共享场景流程。

## 测试与本地联调

在 NanoGUI 根目录运行 `slate test --preset native --filter Infographic`
检查解析与输出。运行 `slate test --preset native --label charts` 还会检查
图表适配、真实树节点和图库预览。

在 Windows x64 上，先在 gCanvas 仓库按其构建说明准备 SDK 依赖，
再执行以下 PowerShell 命令。`$nano` 指向本仓库根目录。
Tango 和渲染器需使用同一份 SaltsBase，避免重复部署 DLL。

```powershell
$env:SALTS_BASE_ROOT = "$PWD/build/desktop-shader-sdk/windows-llvm-mingw-x64/salts-base"
slate install --preset sdk --prefix "$nano/out/gview-local-sdk"
Set-Location $nano
$env:GCANVAS_SDK_ROOT = "$nano/out/gview-local-sdk"
slate test --preset native --label charts
```
