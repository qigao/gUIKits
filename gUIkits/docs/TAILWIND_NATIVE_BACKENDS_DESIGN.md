# 原生 Tailwind 与多后端效果 / Shader 契约

- 决策日期：2026-10-29。
- 状态：目标架构与验收计划。当前实现进度见第 2 节；概念接口不属于现有公开 ABI。
- 原始设计基线：[`5ef5d4428bbad4256986240b17a3662c379e3222`](https://github.com/qigao/gUIKits/tree/5ef5d4428bbad4256986240b17a3662c379e3222)。
- XML 组件/模块 Schema 评审：[XML_COMPONENT_MODULE_SCHEMA_DESIGN.md](XML_COMPONENT_MODULE_SCHEMA_DESIGN.md)（React / Qt .ui / QML 对照；当前是设计提案，未实现）。
- 唯一实施 tracker：[#17](https://github.com/qigao/gUIKits/issues/17)；XML schema 见 #16，平台交付见 #31，真实 GUI 验收见 #330。
- 本文给出原生样式的迁移目标。[XML/CSS/Toad 架构](XML_CSS_TOAD_ARCHITECTURE.md)与[Utility JIT 设计](TAILWIND_JIT_DEFAULT_DESIGN.md)记录现有兼容路径、UI 所有权、控制器、服务和组件退休契约。

## 0. 开发模型：像现代 HTML 一样编写原生 gUIkits（2026-10-30）

**目标作者模型：gUIkits = XML + CSS/Native Tailwind + Toad。** 类似现代 HTML 应用的开发体验，不是 HTML/CSS/JavaScript 浏览器兼容性承诺。XML 遵循严格 XML 语法；具体 `.css` 文件通过 `DesktopApplicationBuilder::css_entry()` 进入有界 `compile_css_style_layer()` 前端，支持语义 selector、声明、响应式及 reduced-motion media rule、typed keyframes、`@import "tailwindcss"` 与 `@apply`。XML `class` 仍可直接使用 Native Tailwind utility。两条入口都降低为同一个不可变 `StyleLayerSpec`，CSS 文本不会进入布局、绘制或后端。事件由 `on:*`、数据投影由 `bind:*` 接入现有编译器/Controller；业务应用逻辑、状态变更和服务调用使用受控 Toad。不得新增 JavaScript/DOM 引擎、第二套布局树或脚本直写 GPU/TTY 的路径。

### 0.1 DOM-like Element 与 Widget 的职责边界

- **`div` 就是默认的通用容器 Element。** 行/列 Flex、Grid、Stack、内容尺寸、绝对定位、间距、裁剪、滚动和层叠等来自其原生 Tailwind 属性与唯一 Layout/Compositor；它们**不是**独立的 `ContainerWidget`/`FlexPanel`/`GridPanel`/`LinearLayout`。除非拥有无法表达为普通布局属性的独立行为/资源契约，不新增布局同义 Widget。
- `span`、`main`、`section`、`header`、`footer`、`nav`、`form` 等是普通 Element/结构语义标签；标签不隐式创建第二套布局器或 OS Window。语义/无障碍角色可显式附着于现有 Element，具体平台投影须独立验收。
- `button`、`input`、`tree`、`table`、`tabs` 等 **Widget** 拥有真正的控件交互状态、专用内部模型与可样式化 parts；Widget 的宿主及公开 parts 仍属于同一棵 Element/Box 树。结构标签与 Widget 标签均必须通过同一个严格 `WidgetRegistry` 声明/验证，未知标签不自动当成 `div`。
- 控件内部数据结构与 XML 子节点有明确类型化内容模型。特别是 `tabs`/`tree`/`table`/`accordion` 的 C++ `add_tab/add_node/add_row/add_section` **不能被误认为已支持 XML 子节点自动装配**；见 #16。保持现有 C++ API 的行为，逐项迁移到声明式模型并做同一语义差分验收。

### 0.2 单个应用的作者体验（目标示意，不是已完整交付的运行截图）

~~~xml
<ui name="Studio"
    xmlns:on="urn:guikits:event"
    xmlns:bind="urn:guikits:binding">
  <main id="app" class="flex h-full flex-col">
    <header id="toolbar" class="flex items-center gap-2 p-2">
      <button id="save" on:click="save_document">Save</button>
      <label id="status" bind:text="$status"/>
    </header>
    <div id="workspace" class="flex min-h-0 flex-1">
      <div id="sidebar" class="w-64 overflow-auto">
        <tree id="files"/>
      </div>
      <div id="editor" class="min-w-0 flex-1">
        <textarea id="source"/>
      </div>
    </div>
  </main>
</ui>
~~~

- XML 编译为有界不可变的 `CompiledUiProgram`；`WidgetRegistry` 审核标签、属性、子节点内容模型和可绑定能力；只在目标 UI owner 上实例化和提交同一棵 Element/Box 树。
- Native Tailwind 直接编译 `class` token、variant、Theme/Preset、状态和约束，降低为**同一个** typed property/layout/text/paint/hit-test/effect 管线消费的数据；后端只接收已求值/已准入的语义绘制计划，不重新解析 Tailwind。
- Toad handler、application input、CMeta/Binding 与服务在同一作用域/修订协议内工作；不暴露可长期保存的 Element 裸指针给脚本。可编辑控件的值回写/两向绑定、可观察集合和模板是需要明确语义与回归测试的目标，不能宣称从 `bind:text` 已自动得到。
- 组件复用使用明确的 scoped XML component、slot 和稳定身份，组合进**同一个** compiled program/runtime tree。数据驱动重复视图在现有 `UiKeyedRepeater` 的 owner/Key 机制上扩展，而非创造第二套 Virtual DOM 或重复生命周期管理。动态物理 `unmount(scope)` 必须遵守 #298/#302 的观察者、回调、worker join 与借用退休门禁。
- 具体 `flex/grid/overflow` token 和动态绑定是否可用，必须分别通过当前 Native Tailwind profile 与真实运行时测试；以上示意不能作为 M1–M5 已实现或浏览器级 CSS 等价的证据。

### 0.3 与网页开发相似的体验、不同的运行时

~~~text
author XML + class + Toad
           |
           v
strict XML compile + WidgetRegistry + typed bindings
           |
           v
native TailwindProgram + Theme/Preset + semantic property registry
           |
           v
one Element/Box tree, layout, text, focus, event, hit geometry
           |
           v
explicit backend admission and owned render plan
      /            |            \
     D2D        gCanvas       TangoTTY / TangoOpenGL
~~~

必须保留现代应用所需的声明式组合、事件、绑定、路由/服务接口与热重载的失败原子性；**不要求**实现浏览器 HTML 解析、CSSOM、JavaScript 或浏览器 DOM 全量 API，也不因 `div` 的通用性而取消结构语义或专用 Widget。

### 0.4 XML 工作流与完成门禁（均未因本设计完成）

- [ ] **#16：完整注册表类型契约。** 统一 `compile_ui_xml` 和 registry-aware semantic admission；验证 property 类型/单位/取值、事件/绑定目标、允许的子节点类型；补齐真正的 Text/mixed content、源码 span，错误发生在 Box/Widget mutation 之前。
- [ ] **#16/#275：复合组件声明。** 通过同一 XML/Element 树定义 Tabs 页、Tree 节点、Table 列与数据项、Accordion Section；静态组件/slot 与可编辑 value、绑定/事件的装配必须无重复模型。
- [ ] **#16/#275：数据驱动 UI。** 规范化 `bind:value`、列表的 `items`/`item template`、稳定 Key 与局部作用域，不把 C++ Repeater 已存在误认为 XML ItemTemplate 已存在。
- [ ] **#16/#31：Designer/Runtime 同一种 XML。** 历史 Designer 导出曾使用独立的 `<widget type=...>` 格式。目标是让 Designer 产物由生产 `compile_ui_xml` 和 WidgetRegistry 直接加载，完成 Save→Compile→Mount→Reload/Export 真实回归。
- [ ] **#17：原生 Tailwind 完整迁移。** 保留旧 CSS 控件行为的迁移清单，但目标运行时不得存在 CSS/JS 生产 fallback；异常和不支持 token/effect 需要结构化诊断。
- [ ] **平台验收。** 相同 XML/输入在 D2D、gCanvas 和 Tango 目标分别执行可支持的语义；TTY 使用字符网格和能力门禁，GPU 使用真实窗口/像素与事件验收；禁止因不支持效果而隐式切换 backend。

当前应用保留 CSS/JIT 样式入口，部分绘制属性已经走原生 Tailwind 路径，XML 组件契约仍在分阶段迁移。**设计决策与已运行的生产功能必须分开记录**。跟踪：[#1](https://github.com/qigao/gUIKits/issues/1)、[#16](https://github.com/qigao/gUIKits/issues/16)、[#17](https://github.com/qigao/gUIKits/issues/17)、[#275](https://github.com/qigao/gUIKits/issues/275)、[PR #302](https://github.com/qigao/gUIKits/pull/302)。

### 0.5 P0 产品门禁：XML 是否能完整描述一个应用

**正式完成标准：一套真正可操作的应用，其整个 UI 结构、布局、控件组合、数据/资源绑定、事件入口和状态映射由 XML 声明；Tailwind 原生编译布局与样式；Toad 实现应用行为与服务编排。应用作者不得为了拼装 UI 而额外编写 C++。**

这里的“完整描述一个应用”是**完整的应用界面和交互连接关系**，而非将文件系统、数据库、网络、GPU、算法实现硬塞进 XML。通用宿主可负责窗口/TTY 生命周期、后端选择、资源权限与原生 Service 注册，但不应知道具体应用的按钮、Tab、Table、Tree、Popup 或脚本 handler。

#### P0 真实验收应用：Studio

作者只提交 `app.xml`、`components/*.ui.xml`、`app.toad`、原生 Theme/Preset 和资源文件（无 CSS/JavaScript），通用 Host 加载、编译、安装和运行。需由 XML/WidgetRegistry 严格声明和验证：

1. 根界面、通用 `div` 实现的 Flex/Grid 容器、工具栏、文件树、Tabs/页面、编辑区、数据表、弹出搜索面板、Modal、状态栏；Scroll/Clip/Resize/Z-order 与焦点均可表达。
2. Tabs Page、TreeNode、Table Column/Row、Accordion Section 等有明确 XML 内容模型和类型化装配。若必须在应用 C++ 中调用 `add_tab/add_node/add_row/add_section` 才能完成声明，该验收**失败**。
3. `bind:text`、真正的双向 `bind:value`、状态 class、可观察 Items/ItemTemplate、稳定 Key，以及数据编辑、插入、删除、排序与选择都能连接同一 UI owner 和 Binding/Controller；现有 C++ UiKeyedRepeater 不自动等于 XML 模板支持。
4. `on:*` 调用已注册 Toad handler，通过正式 native Service/Command 运行打开、保存、搜索、提示等业务操作；不写应用专用 C++ 控件回调。
5. 组件/slot/ID、静态和动态实例、真实资源、主题与装配失败回滚统一属于一份 compiled UI program 和一棵 Box/Element 树；按 #298/#302 的观察者/worker/资源门禁安全退休。
6. 后端显式选定并验证相应 Native Tailwind profile。D2D/gCanvas 用真实窗口与像素/事件验收；TangoTTY 用真实 PTY/ConPTY 和独立可见 cell 还原；TangoOpenGL 另行受 #342 的独立 GPU 验收约束。缺少能力要明确 Unsupported，不得回退到 CSS、JS、假 UI 或其它 renderer。

#### 可执行验收门禁（全部未完成）

- [ ] **A Compile**：直接编译作者文件成不可变 candidate，经同一个 registry-aware XML/类型/子节点/绑定/事件/服务/资源预检；未知属性、错误子节点、非法绑定、缺资源、重复 ID 必须在 Box 变更前报源位置。
- [ ] **B Mount**：使用一个通用 Host 装配完整 Studio；独立检查不存在应用专有的 C++ Element/Widget/Tab/Tree/Table/Overlay 手工构造。
- [ ] **C Interact**：真实键鼠/焦点/输入法驱动编辑、保存、搜索、Tab 切换、Tree 展开、Table 选择和 Modal 开合；Toad、数据绑定和可见效果与语义一致。
- [ ] **D Dynamic**：数据集合增删改排、Tab/组件生命周期、load/reload/失败原子性、旧 generation 结果、cancel/close overlap、in-flight observer/worker/borrow 安全。
- [ ] **E Present**：实际 D2D/gCanvas 可见 GUI 截图和输入命中；TTY 真实 PTY/ConPTY 字节流及独立终端画面 oracle。精确 HEAD、后端能力、正常和错误路径证据。
- [ ] **F Designer**：Designer 产物经过 Save → `compile_ui_xml` → Registry → Mount → Reload → Export → Compile，结构与绑定不丢失。该验证覆盖历史导出的文法差异。
- [ ] **G 真实下游应用/库 SDK 验证**：在**已经存在的真实下游应用或库**中，利用它们原本的构建/CI 与正式 SDK 运行同样通用 app loader 和作者文件；不依赖源码树路径、Mock renderer、硬编码应用 ID 或二次 UI runtime。SDK 经 Slate 安装，验证使用下游现有的真实应用或库。上游保留原生行为与 sanitizer 验收。

**DoD：对这个 Studio 的容器、Widget、界面结构、Tab/Tree/Table 内容、绑定、事件及 Theme 的一般改动，开发者只修改 XML + Tailwind + Toad 作者文件，不需改应用专有的 C++ 视图代码。** 新增真正的通用原生 Widget/Service 能力可以改 SDK，但必须同时增加版本化 XML/脚本契约和独立测试，不能给单一 Demo 开后门。

本节只是 P0 产品门禁设计，**不是功能完成声明**。当前 master 中的完整控件属性 Schema、复合组件 XML、`bind:value`、ItemTemplate、物理 `unmount(scope)`、Designer 格式仍有缺口。#1、#16、#17、#275/#298、#31/#330、#342 保持其独立验收范围。

## 1. 决策与范围

应用的目标作者模型是 **XML + Tailwind + Toad**：XML 描述结构，标准 `class` 承载 Tailwind，Toad 通过有界命令修改状态。主题和控件默认样式分别使用原生类型化 Theme 与 Tailwind Preset。

Tailwind 原生编译器直接生成不可变 `TailwindProgram`，供统一的属性、条件、布局、文字和绘制管线消费。目标运行时删除手写 CSS、`.css` 资源、`style="..."` 声明、CSS 加载 API、CSS 解析前端、生成 CSS 的中间格式及其 fallback。也不把 CSS 内容搬进 JSON 字符串。

一个语义效果可以有不同后端实现。**EffectId 表达效果；shader、D2D effect graph 和终端 cell 操作表达实现。** 后端不重新解释 Tailwind，不拥有另一棵 UI 树。

TangoTTY 没有可编程 GPU shader；另有独立的 TangoOpenGL cell-grid GPU presenter 目标（#341/#342），尚无合格的生产实现，不能当成通用 gCanvas OpenGL 或 TerminalCell Shader。D2D 与 gCanvas 的 shader 格式、能力与资源生命周期也不同。任何能力未实现、参数超限或设备失效都必须产生明确结果，不能静默丢掉效果、切换 renderer、降低效果质量或重试另一个 provider。

本设计不引入样式字节码 VM，不修改 chart DSL / Mermaid grammar，不以新 workflow 或 ruleset 代替已有后端验收。

## 2. 实现进度与设计基线

gUIkits 通过 XML 编译器、单一 Box 和 Toad controller 装配当前的桌面应用。现有应用
继续使用 CSS/Utility JIT 处理布局与通用样式。原生 Tailwind 的已交付绘制范围见
[原生绘制 profile](TAILWIND_NATIVE_PAINT_PROFILE.md)与
[编辑器示例](../examples/desktop_editor/editor_native_paint.xml)。
该示例的 `native-paint` 属性覆盖图像 tint、组透明度和 Gaussian blur。

已发布的 [gCanvas Slate SDK](https://github.com/qigao/gView/releases/tag/v0.0.9)
提供桌面 OpenGL/Vulkan Shader/Material 与 Gaussian runtime。gUIkits 已在这两个后端
验证编辑器绘制以及有界局部重放，详见[局部 Gaussian 选择](LOCAL_GAUSSIAN_SELECTION.md)。
完整原生布局、通用效果资源契约、组合 XML schema 和 Studio P0 仍按相关议题推进。
下表保留原始设计基线，后续章节描述迁移目标。

以下是基线源码事实，不代表新的接口已经完成：

| 范围 | 基线事实 | 迁移目标 |
| --- | --- | --- |
| Tailwind | `UtilityCatalog` 精确 token 查找，生成 CSS 后进入 StyleEngine | 原生 utility / variant / value 编译，直接生成类型化程序 |
| 属性 | 已有 `StylePropertyDesc`、CMeta 类型与 layout/text/paint/hit-test/composite impact；typed value 覆盖仍有限 | 扩展同一个 registry 和求值器，覆盖布局、主题、动画和效果所需类型 |
| 能力 | `RendererCapabilities` 主要是 shadow、blur、rotation 等布尔值 | 可查询的效果、参数域、格式、资源与设备契约 |
| D2D | 借用 `ID2D1RenderTarget*`；基础图形/文字/图片；shadow/blur 为 false，非空请求抛错 | 基础绘制 profile 加经过单独实现与验收的 D2D effect profile |
| TangoTTY | 当前为 8×16 逻辑像素到 cell 的适配；若干不支持的操作是 no-op，圆角和部分 alpha 行为不完整 | 显式 TerminalCell profile，严格准入与完整终端语义；TTY 不支持 GPU shader |
| TangoOpenGL | 已有独立选择/CPU 契约的 Draft（#341），未注册生产 GL presenter | 消费既有 C11 cell-grid 快照；明确 cell→pixel 投影、GLSL/glyph atlas/资源与真实窗口验收，详见 #342 |
| gCanvas | 已有 GL/GLES/Vulkan 实现和参数化 shader；部分效果有输入/变换限制；当前 renderer 不支持 retained mode | 分别声明每个 API profile 和效果域，建立有界程序/资源缓存 |

源码证据：[utility 编译器](https://github.com/qigao/gUIKits/blob/5ef5d4428bbad4256986240b17a3662c379e3222/flexUI/modules/tailwindcss/compiler.cpp)、[属性 registry](https://github.com/qigao/gUIKits/blob/5ef5d4428bbad4256986240b17a3662c379e3222/flexUI/include/flexUI/detail/style_property_registry.h)、[RendererCapabilities](https://github.com/qigao/gUIKits/blob/5ef5d4428bbad4256986240b17a3662c379e3222/flex/include/flex/core/renderer.h)、[D2D](https://github.com/qigao/gUIKits/blob/5ef5d4428bbad4256986240b17a3662c379e3222/flex/backends/d2d/renderer.cpp)、[Tango adapter](https://github.com/qigao/gUIKits/blob/5ef5d4428bbad4256986240b17a3662c379e3222/flex/backends/tui/renderer.cpp)、[gCanvas adapter](https://github.com/qigao/gUIKits/blob/5ef5d4428bbad4256986240b17a3662c379e3222/flex/render/engines/gcanvas/renderer.cpp)。

现有 no-op、采样近似和粗粒度能力标志是迁移审计对象，不能直接成为新能力声明的证据。[CSS_SUPPORT_MATRIX.md](CSS_SUPPORT_MATRIX.md) 保留为功能迁移清单，防止删除 CSS 时丢失已经存在的行为。

## 3. 编译与执行分层

```mermaid
flowchart TD
    X["XML 元素树"] --> S["原生样式与状态求值"]
    T["Tailwind classes / Preset"] --> P["不可变 TailwindProgram"]
    P --> S
    H["类型化 Theme / 绑定输入"] --> S
    S --> L["布局 / 文字 / 共享交互几何"]
    S --> E["语义效果需求与参数域"]
    L --> A["目标能力与资源准入"]
    E --> A
    C["显式 TargetProfile / 设备快照"] --> A
    A --> R["后端拥有的 RenderPlan"]
    R --> D["D2D draw / effect graph"]
    R --> G["gCanvas GL / GLES / Vulkan"]
    R --> U["TangoTTY terminal cell program"]
    R --> TG["TangoOpenGL: qualified cell-to-pixel presenter (future)"]
```

这是逻辑分层，不要求每帧重建所有对象。静态规则、类型与常量可提前编译；状态、主题、文本、viewport 和 container 变化按依赖更新。容器条件可以要求布局后的有界重算，沿用单一布局事实源。

| 对象 | 内容与所有权 | 不得包含 |
| --- | --- | --- |
| `TailwindProgram` | 共享不可变；候选、条件、类型化声明、来源与依赖 | CSS 文本、Element 指针、设备对象、可变脚本状态 |
| `UiInputSnapshot` | 准备事务拥有；候选 class、Theme、Binding 输入和 viewport 的不可变快照 | 提前写入 live Box 的候选 mutation |
| `EvaluatedStyleSnapshot` | Box/目标实例拥有；特定 UI/theme/viewport revision 下的结果 | 后端 shader ID |
| `EffectRequirements` | 效果语义、参数域、输入、输出范围与预算 | 未经验证的“所有后端支持”结论 |
| `RenderCommandList` | 布局后的几何和语义绘制/合成请求 | Tailwind 字符串、CSS 选择器、脚本求值 |
| `BackendRenderPlan` | 单一 backend owner 拥有；已准入计划和资源租约 | 任意跨后端 handle、失败后的隐式降级路径 |

普通属性、动画、Binding 和 effect 参数共用 `StylePropertyDesc` / CMeta 语义类型。单位、有限性、范围和 native storage 必须同时验证；类型描述符地址不是持久身份。不得再造第二套 Tailwind property evaluator。

## 4. 作者输入与兼容范围

### 4.1 Tailwind 与主题

- utility 作者入口只有 XML `class` 与具体 CSS 中的 `@apply`；退役 `utility` / `utilities` 平行属性。
- `group` / `peer` 等合法 marker 由 Tailwind grammar 识别；业务身份使用 ID、part、role 或 data 属性。未知 class 不静默保留给不存在的应用 CSS。
- 固定上游版本及 NativePixel 兼容 profile，记录覆盖顺序、important、theme、base defaults、单位、variant 组合和 arbitrary syntax 的语义。不可用 markup class 顺序替代 utility 优先级。
- 类型化 Theme 保存颜色、长度、字体、断点、阴影和动画定义；Preset 只组合 utility 和控件 part 的默认 class。具体 CSS 接受 `@apply`，但不接受运行时 `@theme` / `@utility` 扩展。
- 支持范围内的 arbitrary value、变量、`calc()`、关系条件由有界 CSS/Tailwind 前端直接编译成类型化表达式/条件节点。未实现语法或语义返回明确诊断。
- 自定义视觉效果引用注册的、版本化 EffectId 和参数 schema。其 utility 扩展必须在 profile 显式声明；XML/Toad 不提供任意 HLSL、GLSL 或设备指针。本文不新增尚未定义的 `d2d:` / `tango:` 伪标准 variants。

570 个精确 token 的当前 catalog 只能作为迁移覆盖数据，不能冒充完整 native compiler。测试工具可以使用固定上游工具链产生离线参考数据；安装运行时和产品输入不依赖 Node/npm 或浏览器，具体 CSS 由内建有界前端处理。

### 4.2 Pixel 与 Terminal 是不同目标契约

应用显式选择目标配置，而不是在绘制失败后选择备用目标：

| 目标 | 坐标与主题 | 后端 |
| --- | --- | --- |
| `NativePixel` | 明确 logical/device 单位、DPI、字体度量、颜色与 alpha 契约 | D2D 或某个 gCanvas API profile |
| `TerminalCell` | 明确 row/column、grapheme 宽度、整数间距 token、可用颜色/文本属性和边框字符 | TangoTTY；TangoOpenGL 的源 cell-grid 需额外投影才能进入 NativePixel |

同一个应用可共享 XML 结构、业务状态和 controller，并显式提供不同目标的 Theme/Preset。终端 profile 不声称与桌面有相同像素几何或完整 Tailwind v4 CSS 输出等价性。

例：桌面 preset 可以要求 `shadow-md`；终端 preset 可以明确选择已支持的背景、边框或文本强调。后者是作者声明的终端设计，不能作为 shadow 失败后的自动替代。没有已声明单位映射时，`w-[13px]` 不得偷偷四舍五入为列；无法实现的圆角、透明合成、blur、任意旋转必须拒绝。16/256/truecolor、Unicode 宽度和终端图像协议也需要各自能力声明，不能因终端能输出字符就默认支持。

## 5. 后端实现与 shader 产物

| 后端 profile | 实现与产物契约 | 重要限制 |
| --- | --- | --- |
| D2D primitives | D2D 原生几何、文字、图像和 clip 操作；无需应用 shader | 当前 adapter 的已支持范围须独立记录 |
| D2D effects | `ID2D1DeviceContext` 内置 effect graph，或注册的 custom effect / transform + D2D 兼容 HLSL 编译字节码 | 待实现；必须验证 context、feature level、shader model 和 effect 属性布局；不假设任意 DXIL 可载入 |
| gCanvas desktop GL | desktop GLSL program，当前模板为 `#version 410 core`；GL 参数/实例布局 | 记录 GL 版本、扩展、uniform/texture 限制及编译链接结果 |
| gCanvas GLES | 独立 ESSL profile，当前生成器使用 `#version 300 es` 和精度声明 | precision、UBO 容量与纹理限制独立检查；不是 desktop GL 产物直接复用 |
| gCanvas Vulkan | SPIR-V modules + descriptor/pipeline layout | 记录 SPIR-V/Vulkan 目标、格式、资源布局、特化值与设备特性 |
| TangoTTY | 原生 cell、文本属性、边框、滚动与 VT/ConPTY 输出批次 | 无 GPU shader；无对应 terminal 语义的效果返回 Unsupported |
| TangoOpenGL（待实现） | 基于 Tango cell-frame 的有界 cell→pixel 投影、字形图集、GLSL 与窗口呈现 | 独立 GLSL、设备、资源、生命周期和实际截图/输入验收；CPU 枚举不等于生产支持 |

原始基线中的 gCanvas shader 证据：[GL/GLES 源转换](https://github.com/qigao/gUIKits/blob/5ef5d4428bbad4256986240b17a3662c379e3222/shared/gcanvas/src/backends/opengles/gles_shader_source.cpp)、[GL 编译与实例绘制](https://github.com/qigao/gUIKits/blob/5ef5d4428bbad4256986240b17a3662c379e3222/shared/gcanvas/src/backends/gl/context_impl_gl.cpp)、[Vulkan module 与提交](https://github.com/qigao/gUIKits/blob/5ef5d4428bbad4256986240b17a3662c379e3222/shared/gcanvas/src/backends/vulkan/context_impl_vulkan.cpp)、[圆角/阴影 shader](https://github.com/qigao/gUIKits/blob/5ef5d4428bbad4256986240b17a3662c379e3222/shared/gcanvas/src/shaders/rounded_rect.frag)。

基线 GL 和 Vulkan 的这条绘制管线只注册 vertex/fragment 阶段，不能据此声明 compute 已接入。GLSL 410 / ESSL 300 es 也不提供 core compute 保证；Khronos 分别在 [OpenGL 4.3](https://www.khronos.org/news/press/khronos-releases-opengl-4.3-specification-with-major-enhancements) 和 [OpenGL ES 3.1](https://www.khronos.org/news/press/khronos-releases-opengl-es-3.1-specification) 引入 core compute 能力。

Microsoft 的 [custom effects](https://learn.microsoft.com/en-us/windows/win32/direct2d/custom-effects) 文档定义了 HLSL effect/transform 的加载和设备检查方式。这证明该目标可实现，不证明 Stun 当前已接入。D2D native effect 注册所需元数据属于后端 API，不是应用 CSS。

### 5.1 语义效果注册

一个 `EffectId + SemanticVersion` 至少定义：

- 输入种类：元素内容、子树合成图、明确捕获的 backdrop、纹理或几何；backdrop blur 与普通 blur 是不同请求。
- 参数类型、单位、有限范围、动态范围与结构/特化/pipeline-key 参数。
- 输入/输出格式、颜色空间、premultiplied alpha、采样和混合规则。
- 输出 bounds、滤波采样范围、clip、离屏扩张和嵌套合成规则。
- 对 layout、text、paint、hit-test、composite 的影响，以及可验收的数值/图像误差界。

组 opacity 必须保持对子树整体合成的语义，不能直接替换成每个图元各乘 alpha。语义 transform 同时更新绘制与命中几何。纯装饰效果可以扩大 paint bounds，但不得暗中扩大点击区域；改变交互几何的自定义效果必须声明一致的几何映射。

跨后端可以采用不同的、预先注册并通过同一语义契约的算法。声明的数值容差是效果定义的一部分，不能在资源紧张时临时降低质量。现有采样近似未经对应验收前不能登记为支持。

### 5.2 原生产物包

每个 `BackendProgramVariant` 必须具有明确 manifest：

- EffectId/语义版本、backend family/API、target profile 及实现版本。
- artifact 类型、源码/编译产物 hash、生成工具版本、目标 shader profile；D2D/HLSL、GLSL、ESSL、SPIR-V 不可互换。
- 每个 shader module 的 stage、entry point 和目标 profile；native builtin 登记原生 effect 绑定。
- 参数 ABI、布局/对齐、sampler/texture/descriptor 要求、输入输出格式和资源访问方式。
- 支持的参数/变换域、pass 图和中间 surface 预算，以及依赖资源的版本。

多 pass 实现必须声明 graphics/compute/native-effect pass 图、各 pass 的资源读写及区域、先后依赖、初始化与别名约束。后端据此生成自身的可见性、同步和状态转换操作，并按活跃区间计算中间资源预算。未声明的反馈、读写冲突或循环依赖不得通过准入；D2D native effect graph 按其原生图契约验证，不强行展开成通用 GPU 指令。

原生 builtin 不需要伪造 shader blob；其 manifest 登记实现标识与能力域。编译时的共享源生成可以存在，但每个输出 profile 都需独立构建和验收，不承诺一份任意 shader 自动跨所有后端执行。

每个效果与目标域必须确定唯一实现绑定；冲突、缺包、hash/ABI 不匹配均拒绝。不能在绑定或设备编译失败后自动尝试另一个实现。GL/GLES 需要的设备端 shader 编译属于该明确实现的初始化，不是 Tailwind 每次状态变化时重新编译 shader。

颜色、时间、普通半径和透明度等数据尽量通过有界 instance/uniform 参数更新。显式声明为结构、特化或其他 pipeline-key 变化的参数，必须通过准备与准入路径取得相应程序/管线；其余参数使用已验证范围内的数据更新。动画每帧不能生成无界 shader variants。

## 6. 能力准入：实现存在不等于当前设备支持

有效能力是 **已实现且已验收的 adapter 能力、已安装产物、当前设备能力和应用预算的交集**。未知能力按不支持处理。

准入逐项验证 shader stage、资源访问方式和 adapter 已实现的执行路径；API/backend 可用不代表任意 stage 可用。Compute 只有在 adapter 执行路径、设备能力、dispatch/workgroup/shared-memory 限额全部通过验证后才能登记。TangoTTY 和 terminal-native builtin 不需要伪造 GPU stage；TangoOpenGL 只有实际合格的 pixel GLSL stage 才能准入。

现有 `supports_blur=true` 无法描述普通 blur 与 backdrop、非均匀变换、离屏大小和半径限制，不能继续作为充分准入证明。建议接口如下，所有类型均为设计示意：

```cpp
struct EffectSupport {
    EffectId effect;
    SemanticVersion version;
    ParameterDomain parameters;
    UnitDomain units;
    SurfaceFormatDomain surfaces;
    CompositeDomain compositing;
    ShaderStageDomain stages;
    ResourceAccessDomain access;
    ExecutionLimits execution;
    ExtentLimits extents;
    ResourceLimits resources;
};

AdmissionResult admit_effects(
    const EffectRequirements& requirements,
    const TargetProfile& target,
    const BackendCapabilitySnapshot& capabilities,
    const ResourceBudget& budget);
```

诊断结果至少区分 `UnsupportedEffect`、`UnsupportedParameterDomain`、`UnsupportedUnit`、`UnsupportedFormat`、`UnsupportedStage`、`InvalidPassGraph`、`InvalidValue`、`MissingProgramVariant`、`ArtifactHashMismatch`、`ProgramAbiMismatch`、`BudgetExceeded`、`StaleGeneration` 和 `DeviceLost`。

错误携带 XML/source span、class token、EffectId、目标 profile，以及 required/available 的具体差异。缺少 blur 不能转换成无 blur 的成功结果；终端不支持 image 不能成为一个成功的空 draw。

## 7. 发布、动态状态与失败语义

### 7.1 准备后发布

1. 捕获候选 `UiInputSnapshot`，编译和验证 Tailwind program、主题、Preset 与类型化输入；候选 mutation 不进入 live Box。
2. 对显式目标求值，获得布局、文字和效果需求。
3. 校验静态可达条件的效果并集、参数域和资源预算。
4. 在 backend resource domain 中取得预算 reservation，再由 backend owner 创建必需程序与资源，生成候选 render plan。
5. 核对预期 UI revision、viewport/capability revision 和 device generation。
6. 将相应输入 mutation、program、style snapshot、布局/命中几何、资源租约和计划绑定到同一 `UiRevision`，作为一个准备完成的事务发布。

```cpp
// Proposed API shape, not an existing implementation or stable ABI.
auto prepared = prepare_tailwind_update(
    program, input_snapshot, target, capability_snapshot, resource_budget);
if (!prepared) return prepared.error;
return commit_prepared_update(
    std::move(prepared.update), expected_revisions);
```

准备阶段失败时，旧输入、程序、样式、布局/命中几何与旧计划保持一致；不能先更改 class/theme 再发现 shader 无法建立。失败候选通过所属 owner 的清理/退休路径释放资源和 reservation，不能自动换后端或重复尝试。

### 7.2 动态可达范围

准入覆盖当前程序内所有对选定目标可达的 hover/focus/active/disabled、group/peer/data、light/dark、responsive/container、动画和 Widget overlay/part 状态。使用条件需求的保守并集和范围分析，不枚举所有状态组合。

普通 hover 不应第一次触发 shader 创建或发现后端根本不支持效果。动画的 overshoot 可能超过端点，bounds/预算必须覆盖实际采样域；blur/shadow 的离屏扩张也不能仅按原始控件矩形预算。

运行时新增 class、Preset、Theme 定义或超出既有参数域的值必须进入新的准备/发布事务。脚本输出和动态内容不能绕过此流程。仅修改已验证范围内的 uniform/instance 数据时，可使用预留资源的参数更新路径。

参数块按提交形成不可变快照，或使用受 completion 保护的有界 buffer slots，不得覆盖在途数据。更新仍需核对 revision，并按属性 impact 更新受影响的布局、paint bounds、clip 和命中几何；只有纯绘制参数才可以跳过几何重算。

### 7.3 外部变化和绘制失败

viewport、终端尺寸、颜色能力或设备能力变化需要重新验证受影响的计划。外部变化导致不再满足预算时，返回明确错误并停止提交无效计划，不能静默裁掉效果。

上述事务保证是 CPU/UI 状态与资源准入保证，**不保证 GPU submit/present 或终端输出失败可以回滚已经显示的像素/字节**。提交失败必须返回独立的运行时错误，记录计划/提交身份，并进入显式暂停或宿主恢复流程。

## 8. 资源所有权、代际与缓存

| 对象 | 所有者与退休条件 |
| --- | --- |
| Tailwind/Theme/Preset 程序 | 不可变共享 CPU 数据；不引用设备或窗口 |
| UI 状态、Binding、命中几何 | Box/UI owner；遵守现有 Widget/组件借用契约 |
| D2D graph、brush、bitmap、临时 surface | D2D render owner；遵守目标资源域和设备代际 |
| GL/GLES program、texture、buffer | 对应 context/share-group owner；在正确 current context 中释放 |
| Vulkan pipeline、descriptor、image | device owner；在引用它们的提交完成后释放 |
| TangoTTY cell program、buffer borrow | terminal owner；遵守 frame/resize generation 和输出完成协议 |
| TangoOpenGL glyph atlas、program、GPU buffers（待实现） | GL context/share-group owner；遵守 cell-frame revision、device generation 与真实 GPU completion |

`ProgramRevision`、`UiRevision`、`ViewportRevision`、`CapabilityRevision` 和 `DeviceGeneration` 是不同身份。普通 resize 不必销毁所有 shader；设备重建后不得复用旧 GPU handle。异步准备结果必须携带所有输入 revision，过期结果只清理，不发布。

native resource cache 必须按 `BackendOwnerId / ResourceDomainId` 隔离；`DeviceGeneration` 只在对应资源域内解释。跨域只共享不可变 CPU 源/产物，不共享 native handle。

缓存键包括资源域身份、effect/语义版本、实现 hash、参数 ABI、目标 profile、能力指纹、device generation、结构/特化/pipeline-key 参数、格式与颜色/alpha 契约。普通动态颜色和时间不作为无限增长的程序键。

必须限制候选字节数/数量、variant 深度、编译工作量、程序/缓存条目与字节、并行准备任务、effect 节点、pass、texture/sampler、临时 surface 像素/字节、活动实例、在途帧和 retirement queue。不能只限制 active token 而保留无界历史缓存。

同一资源域使用统一预算账本，按实际资源身份计费，覆盖 live、candidate、cached、in-flight 与 retiring 的交叠峰值。分配前取得有界 reservation，提交时转移，失败清理或实际退休后恰好释放一次。多个准备任务只检查预算快照而不保留额度，不算完成准入。

只有未被计划或在途提交引用的资源才可回收。GPU（包括未来的 TangoOpenGL）使用相应 completion/fence；TangoTTY 使用终端输出完成及 owner retirement，不伪造 GPU fence。Widget 逻辑删除不等于 GPU 资源可立即销毁，不能绕过现有组件 unmount 门禁。

device loss 后保留逻辑 UI 和 CPU program，但旧设备计划进入不可用状态。宿主显式重建设备并重新准入成功后才恢复绘制；不自动换 backend，也不宣称旧画面仍可正常渲染。D2D 的 `D2DERR_RECREATE_TARGET` 和 Vulkan swapchain out-of-date 必须分别处理，不能混为已验收的通用恢复能力。

提交完成协议必须有独立的 `Lost/Aborted` 终态。backend owner 按平台失效/销毁契约终结旧提交并清理旧代际资源，不无限等待正常 fence，也不伪造绘制成功。旧代际 reservation 在实际资源域清理完成后释放；过期异步结果回到对应 owner 的清理路径。

参考：[Microsoft device loss](https://learn.microsoft.com/en-us/windows/win32/learnwin32/drawing-with-direct2d)、[ID2D1EffectContext 资源域](https://learn.microsoft.com/en-us/windows/win32/api/d2d1effectauthor/nn-d2d1effectauthor-id2d1effectcontext)。

## 9. 迁移清单与实施顺序

| 当前入口/资源 | 目标处理 |
| --- | --- |
| `emit_css()`、`UtilityCompileResult.stylesheet`、CSS token cache | 已删除。通过 `UtilityJit::replace_tokens` 更新有序工具类列表 |
| `load_css` / `load_stylesheet` / `replace_stylesheet` | 旧的可变字符串 stylesheet API 保持删除。用 `compile_css_style_layer()` 编译具体 CSS，再通过 `load_style_layer(spec, id)` 原子发布 typed layer |
| Lexbor CSS 前端、无界 stylesheet records | 不恢复。新的有界 CSS 前端直接生成 `StyleTarget`、typed declaration、media condition 与 `@apply` token，不在运行时保存 CSS parser tree |
| Widget 内建 CSS、`default_theme.css` | 类型化 Theme 和每个 part 的 Tailwind Preset |
| CSS custom-property Binding / 字符串 style mutation | 对应类型化 token/property 输入与受控 mutation；迁移现有行为 |
| CSS selector 查询 API | 使用 ID、part 和明确类型化查询契约，迁移消费者后退役字符串 CSS 查询 |
| 示例/应用/ChartFrame 的 C++ 样式头文件 | 迁移为 XML + 具体 `.css`；CSS 使用 `@import "tailwindcss"` / `@apply`，编译后仍走同一 typed effect/style pipeline |
| 粗粒度 capabilities、Tango no-op | 可查询的效果域、明确拒绝和真实目标验证 |

各阶段完成条件：

- **M0 设计与清单**：更新唯一决策、旧文档入口和 #17；精确记录现有功能/后端缺口。本次文档修改仅完成这一阶段的决策部分。
- **M1 原生编译与属性**：固定 profile，完成 parser、类型化/延迟值、Theme/Preset、状态和覆盖顺序；保留现有功能的逐项迁移记录。
- **M2 准入与目标**：实现 capability snapshot、参数域、资源预算、完整状态预检、事务发布、TerminalCell 契约与 no-op 退役。
- **M3 后端效果**：分别实现并验收 D2D graph/HLSL、GL、GLES、Vulkan 产物；TangoTTY 只登记已实现的终端效果；TangoOpenGL 另行证明 cell→pixel、GLSL、glyph atlas 和实际 GPU 退休；建立代际、缓存、提交和退休协议。
- **M4 消费者与删除**：迁移 Widget、ChartFrame、示例、controller mutation 和测试；删除 CSS API、资源、parser 及无剩余用途的依赖。不得仅删除文件来宣称功能迁移完成，也不得在新运行时保留兼容 fallback。
- **M5 原生验收**：同一 HEAD 的功能、生命周期和实际后端证据完整后，才发布对应 profile 的支持声明。

迁移分支中尚未完成的阶段保持明确未完成状态。本文不授权提前合并未通过验证的实现，不把设计矩阵当成现有支持矩阵。

## 10. 验收矩阵

| 范围 | 必需证据 |
| --- | --- |
| Native compiler | 正/负候选，反转 class 顺序，variant 组合，Theme/单位/表达式，错误来源；不生成/解析 CSS 的实际调用证据 |
| 状态与功能 | hover/focus/disabled、dark、resize/container、动画范围、Widget part/overlay、文字/滚动/命中；迁移清单无丢失行为 |
| 准入与事务 | 不支持的 effect/参数/格式/stage、非法 pass 依赖/别名、越界 dispatch/资源、缺产物、ABI/hash 错误、交叠峰值/并发 reservation 预算耗尽；失败前后输入/style/布局/命中/plan 一致 |
| D2D | 当前 primitives 与新 effects 分开；实际设备绘制和输入，HLSL/effect 属性与区域映射、设备资源重建 |
| GL / GLES / Vulkan | 每个 API/profile 分别构建、实际绘制、格式/alpha/clip/nesting/参数边界、多 pass 执行顺序与资源可见性；对应资源和在途提交退休 |
| TangoTTY | 实际 PTY/ConPTY 的 cells、颜色/属性、grapheme、输入、resize、滚动、输出失败；不支持请求必须失败 |
| TangoOpenGL（待实现） | 真实 GL 窗口的 cell→pixel、字体/emoji、glyph atlas、GLSL manifest、截图/鼠标命中、设备失效/资源退休证据 |
| 缓存与生命周期 | 重复 distinct arbitrary values、跨资源域隔离、在途参数更新、stale generation、device loss 的 Lost/Aborted 终态、卸载时在途资源、缓存/退休队列上限 |
| 应用 | 真实 native 应用截图和交互，记录输入命中；终端按 cell 语义验收，不要求与像素后端截图一致 |

图像结果按效果契约、字体、DPI、颜色空间和 driver/profile 定义容差；跨所有后端逐像素相同不作为未经证明的承诺。图像正确也不能代替输入/命中/生命周期正确。

证据记录 exact source HEAD、构建配置、backend/API、设备/driver、shader/profile/manifest hash、字体/DPI 或终端能力、命令/截图/PTY 输出以及结果。软件驱动结果与物理 GPU 结果分开标注。shader 编译成功、headless 命令快照、hidden-window smoke 或截图 harness 自检均不能替代真实目标验收。

复用现有 CI、缓存和运行范围；本设计文档 PR 不新建 runner 矩阵、ruleset 或生产运行时。#17 的关闭要求上述实现与证据完成，不能因文档合并而关闭。
