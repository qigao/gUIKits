# gUIkits 架构

## 下一版的模块边界

**架构决策 · 2026-12-27**　下一版删除旧应用接口，应用分别升级。已删除的应用接口不提供旧头文件转发、
别名、兼容开关或双轨执行。[Motion](../modules/motion/README.md) 与
[Interaction](../modules/interaction/README.md) 已独立构建。Core、Components、Tailwind、Application、Toad 和桌面窗口适配也已分成单独目标。
[应用迁移清单](APP_MIGRATION.md)列出删除项、替换方式和逐个应用的验收步骤。

判断代码归属时，先问两个问题。拿掉全部内置控件，核心还能否装载一棵普通元素树、
完成布局和动画、分发事件并生成绘制命令？拿掉旅行、聊天等应用，组件还能否独立测试？
两者都应成立。

### 职责与依赖

| 分类 | 拥有的职责 | 依赖边界 |
| --- | --- | --- |
| 核心 · 文档和运行时 | `Element`、`Box`、句柄与生命周期、XML 结构校验、绑定投影、焦点、命中、事件分发、布局和绘制命令 | 依赖抽象的控件、属性和渲染契约。仅有普通容器和文本时也能无窗口运行 |
| 核心 · 样式与呈现 | 计算样式、属性类型和失效范围、轨道与元素的关联、滚动来源、布局测量、减少动态效果策略 | 每个 Box 独立保存节点与播放组的映射。把时间和数值交给 Motion，让绘制和命中测试读取同一份采样 |
| 核心 · 组件契约 | `Widget`、`WidgetRegistry`、节点描述、值读写、编辑观察、激活语义、只读进度、生命周期检查 | 负责协议和注册表机制。具体标签、工厂、默认外观由组件包提供 |
| Motion · 独立静态库 | 时间轴、过渡、关键帧定位、并行与顺序编排、缓动、弹簧、速度、惯性和矩形插值 | 只依赖 C++17 标准库。接受数值、时间和参数，返回进度或采样结果 |
| Interaction · 独立头文件目标 | 轴向拖动、吸附、平移缩放、滑动返回和导航栈 | 只依赖 Motion。调用者选择输入来源、外部返回结果和目标页面 |
| 组件 | 输入、选择、日历、表格、轮播、排序、浮层等控件的值模型、操作、键盘语义、测量和专用绘制 | 依赖核心契约和所需交互。向外发布语义事件或只读进度。组件可接受样式参数，不导入应用脚本 |
| 样式工具与主题 | Native Tailwind 编译、工具类目录、主题和组件预设 | 编译器只生成样式数据。核心负责应用样式。daisy、shadcn 的配色、密度和组合范例留在预设或示例 |
| [Presets](../modules/presets/) · 独立静态库 | DaisyUI、shadcn、Mobile UI 的 `StyleLayerSpec` | 每套预设独立编译。应用按需链接 `gUIkits_presets`。默认主题由核心提供，组件库无需依赖预设 |
| 应用运行时与扩展 | 文档装载、组件包组装、控制器、Toad 事件和变更、服务与插件桥接 | 在核心外连接所选组件与控制器。纯 C++ 使用者可不装载脚本引擎 |
| 渲染后端 | gCanvas、Tango、图层、字体资源、裁剪与绘制命令回放 | 消费绘制契约和能力描述，保持 UI 状态、样式解释和路由独立于后端 |
| 系统宿主 | 桌面窗口、Android/iOS 生命周期、输入法、显示时钟、系统返回、文件选择和权限 | 宿主将系统事件交给应用，再按需请求显示帧。核心不持有 Activity、窗口或系统回调 |
| 媒体与设备 | 摄像头、音频输入输出、屏幕采集、视频帧和设备会话 | 媒体设备可独立使用。媒体视图消费帧，设备模块管理采集，普通控件无需链接设备实现 |
| 应用 | 页面结构、数据、导航规则、品牌、动效编排和业务服务 | XML 组织元素，Toad 处理离散事件和业务状态，样式定义表现。应用 C++ 处理专用画布和宿主集成 |

依赖箭头由使用方指向提供方。框中名称表示职责，具体链接目标见[迁移清单](APP_MIGRATION.md)。

```text
应用 ───→ 选用的组件与注册表 ──→ Core ──→ Motion
  │                └────────→ Interaction ──→ Motion
  │                              Core ──→ Tailwind
  ├────→ Application ─→ Core
  ├────→ Toad 适配 ───→ Application + Toad 运行时
  └────→ 桌面窗口适配 → Application + gCanvas
```

### 如何区分组件和应用

| 场景 | 核心或交互提供 | 组件提供 | 应用或平台决定 |
| --- | --- | --- | --- |
| 消息弹窗、气泡提示 | 计时、定位、命中、淡入淡出 | `toast`、`tooltip` 的显示、关闭、可访问语义 | 文案、撤销操作、何时出现；系统通知另走平台服务 |
| 下拉选择、步进器 | 指针捕获、[点按与拖动判断](../modules/interaction/include/gUIkits/interaction/list_drag.h)、动画采样 | [下拉列表](../src/components/common/combobox_parts.h)的可见行和命中范围、步进器的数值边界 | 应用提供选项、步长与业务处理，样式控制[部件尺寸和展开动画](APP_MIGRATION.md#下拉选择与步进器) |
| 搜索面板、验证码 | 焦点、文本编辑、绑定、键盘事件 | `command-palette`、`input-otp` 的选项导航、分格、粘贴 | 数据查询、验证码校验、重试和提交 |
| 数字滚动、轮播 | 时间轴、插值、弹簧、惯性 | `number-flow` 的字形测量、`carousel` 的分页与进度 | 金额来源、图片内容、数字节奏、视差 |
| 拖拽排序、日期选择 | 捕获、坐标、布局、焦点 | `sortable-list` 的落点和键盘排序、日历与 `date-range` 的日期语义 | 是否允许换位、保存顺序、可订日期和价格 |
| 上传、表格 | 事件、滚动、绑定、绘制 | `dropzone` 的拖放状态、`data-table` 的行列与选择 | 系统文件选择、传输服务、实际进度、远端分页 |
| 手册返回、酒店地图 | 可取消的进度、吸附与矩形交接 | `bottom-sheet` 的停靠和手势仲裁 | 宿主报告边缘和返回结果，应用选择目标页、地图内容与转场样式 |

例如旅行手册从右边缘返回时，Android 宿主提供边缘与进度，应用决定预览哪一层，
交互算法处理接管和回弹，核心采样位移和遮罩，Toad 收到完成事件后更新页面状态。
取消保留阅读位置。增加另一种品牌动效只需更换应用资源，核心不增加旅行专用 API。
实现示例见[动效设计](MOTION_DESIGN.md#侧滑返回与可取消的交互转场)。

### 已建立的构建边界

[Slate 清单](../module.json)分别编译六个共享库。Motion 是静态库，Interaction 是头文件目标。
Core 使用 Tailwind 的原生样式程序、默认工具类目录与编译器。关掉 Utility JIT 只影响运行时，
当前仍须部署 Tailwind 库。Tailwind 可以独立构建和使用。

| 边界 | 实现与验收 |
| --- | --- |
| 注册表 | [Core 注册表](../src/core/widget_registry.cpp)只提供普通元素和模板指令。[组件注册](../src/components/registry.cpp)提供五组 schema 和工厂。应用选择注册表，编译、挂载、重载与重复项使用这份选择 |
| 绑定 | [值投影](../src/document/binding_runtime.cpp)使用 [Widget](../include/gUIkits/core/widget.h) 的投影契约、`CheckedValueWidget`、`SelectedValueWidget` 和 [TextValueWidget](../include/gUIkits/text_value_widget.h)。程序写值和用户编辑分开 |
| 键盘与样式 | [事件分发](../src/core/event_dispatcher.cpp)配对按键、处理失焦和取消。按钮报告能否激活，编辑器报告占位符是否显示 |
| 引用与挂载 | [Box](../src/core/box.cpp)通过组件报告的页面引用与编辑观察状态做卸载检查。无法检查时保留未知状态。[文档挂载](../src/document/ui_document.cpp)把子节点交给组件完成页签关联 |
| 动效 | [Motion](../modules/motion/README.md)按时间采样，[呈现适配器](../include/gUIkits/core/presentation.h)读取样式，Box 管理节点寿命、失效和完成事件 |
| 无窗口测试 | [Core](../tests/core/test_core_only.cpp)只链接基础运行时，验证普通 XML、自定义控件和双向绑定。[C++ 应用](../tests/application/test_cpp_application.cpp)验证未装配组件与脚本时的行为 |

## 当前实现

gUIkits 使用同一棵 Element 树描述并绘制界面。元素通过 Tailwind 工具类和原生样式程序设置外观。
参见[原生样式迁移](APP_MIGRATION.md#原生样式迁移)、[原生样式与后端效果设计](TAILWIND_NATIVE_BACKENDS_DESIGN.md)
及 [XML 组件模块 Schema 提案](XML_COMPONENT_MODULE_SCHEMA_DESIGN.md)。
现有应用迁移时，请核对[控件部件尺寸](APP_MIGRATION.md#控件部件尺寸)和[按钮与文本编辑控件](APP_MIGRATION.md#按钮与文本编辑控件)。

## 分层

1. Element tree
   管理节点、属性、伪类、widget 绑定和事件命中所需状态。标签在构造时确定，计算样式通过[只读引用](APP_MIGRATION.md#element-访问与标识)提供。它是 UI 状态的入口。
   Widget 的可独立样式化视觉部件也必须是这棵树中的真实 Element，不维护平行的私有视觉树。

2. StyleEngine
   编译 `.styles.json` 和活跃工具类，按目标、环境条件、容器查询和动画声明计算 `ComputedStyle`。

2.1 Utility JIT 与默认 theme
   Tailwind-like 编译能力的源码位于
   `gUIkits/modules/tailwindcss/`，公开入口为 `gUIkits/tailwindcss.h`。编译器负责
   目录校验、活跃工具类排序、版本号和资源上限，不读取或
   修改 Element 树。旧的 Utility JIT 转发头已删除。

   `Box(renderer)` 会在内建 widget 规则之后加载内嵌 theme，并预留默认 Utility JIT
   样式层位置。utility 定义的唯一事实源是
   `gUIkits/assets/utility_whitelist.json`；构建时将其内嵌，运行时多个 Box
   共享同一个不可变 `UtilityCatalog`，但 active token、revision 和样式层仍由
   各 Box 独立拥有。应用随后加载的原生样式位于工具类层之后，可以正常覆盖 utility。
   可通过 `BoxOptions{UtilityJitMode::Disabled}` 显式关闭 JIT。默认构造不读取源码树
   或当前工作目录。

2.2 C++ binding runtime
   管理类型化输入与 Element target 的单向投影。数值/布尔表达式在绑定创建时编译为
   immutable AST program，输入版本变化后才重新求值；class、attribute、text 和 inline custom
   property 的最终状态仍写回 Element 树。每个 target 在绑定期间只有一个 owner，解除绑定时
   恢复创建绑定前的值；仍被引用的输入不可删除。可编辑文本控件通过窄接口
   `TextValueWidget` 适配真实 value model，用户编辑回写同一个 `UiDataContext`，不占用应用
   callback。binding runtime 不持有 CSS 或渲染状态。

2.3 Keyed collection reconciliation
   `UiKeyedRepeater` 按应用稳定 key 显式协调一个容器的直接子 Element。它只负责创建、复用、
   排序和退役节点，不拥有业务集合、CSS 或每帧更新。条目仍是普通 Element/Widget 子树，class、
   attribute、事件和 binding 继续走同一矩形树。

2.4 CMeta 属性类型
   `shared/graphics/include/graphics/cmeta_types.h` 定义 Color、Vec2、String 的语义身份；gUIkits 属性 registry
   通过 `cmeta_type_equal()` 比较语义身份，再由 `style_value_type_matches()` 校验 native
   kind/size/alignment。描述符地址不是跨翻译单元的类型身份，语义相等不代表存储布局兼容。
   属性读写、compound write preflight、typed transition/animation 的准入与查询共享这一规则。
   非法布局不会覆盖已有轨道。轨道借用 property/type metadata，直至移除；复制值不延长这些
   metadata 的生命周期。公开这些头文件的 target 显式
   PUBLIC 链接 `CMeta::CMeta`。
   描述符只提供类型信息；`AnimValue`、`TransitionValue` 继续拥有值存储，gUIkits 继续拥有 CSS
   解析、插值与 dirty impact。元数据不授予对象构造、写入、销毁或模块保留权限。

3. ViewPipeline
   调度一帧更新的生命周期：style -> layout -> semantics -> positioning -> render。
   它只通过 `ViewPipelineHost` 请求阶段执行，不依赖具体的 `Box` 实现；
   它只表达阶段顺序，不拥有 Element、CSS、layout 或 backend 状态。

4. LayoutManager
   把 `ComputedStyle` 同步成布局输入，执行 flex/layout，并把布局结果写回 Element。

5. RenderManager
   接收 `RenderFrame`，拥有 backend frame lifecycle，读取布局后的 Element 树和
   `ComputedStyle`，生成 `RenderCommandList` 并回放到后端。

6. Renderer backend
   实现实际绘制目标，例如 2D、3D 或 terminal。backend 不重新解释 CSS 语义。

## 约束

- CSS 语义只在 StyleEngine 和 LayoutManager 层落地。
- Tailwind 编译器不依赖 Element 树。当前 Utility JIT 由核心调用编译器。
  Element 扫描、样式层位置 和 cascade 状态仍归 `Box` / `StyleEngine` 所有。
- `UiKeyedRepeater` 独占其容器的直接子节点顺序；应用不得绕过 repeater 增删或重排这些节点。
  集合变化时由应用显式调用 `reconcile()`，不得在每帧无条件扫描。退役节点保留稳定身份，但会清除
  focus、capture、交互伪状态、transition 和 animation；历史 key 数量受容量上限约束。
- Widget 通过 `build_semantic_tree()` / `create_part()` 创建稳定的内部部件；部件使用
  `[part=name]` 标识，并参与普通 selector、cascade、布局、查询和 RenderManager。
- 内部部件的结构所有权属于 Widget。应用可以用 `Box::query_selector()` /
  `query_selector_all()` 查询并修改其 class、attribute 或 inline style，但不能重新挂载、删除或清空部件。
- Widget-owned 部件命中 pointer event 时，EventDispatcher 把交互路由回宿主 Widget；部件默认使用
  `pointer-events: none`，即使 CSS 显式启用 pointer events，也不改变 Widget 的状态所有权。
- Widget 状态是动态几何和语义属性的主事实源。布局后的 `semantics` 阶段把状态同步到部件几何；
  RenderManager 只读取结果，渲染阶段不得再修改 Element 布局或脏标记。
- 新 Widget 的稳定视觉部件优先使用普通 CSS 属性，例如 `background-color`、`border`、`width` 和
  `height`。下一版删除仅为旧控件保留的样式回退路径。语义明确的主题变量和动效参数仍由组件声明。
- 样式基线、容器查询宽度等跨帧 UI 状态归属 `Box`，不放入进程级静态 registry。
- RenderManager 不修改布局和样式状态。
- Box 和 ViewPipeline 不直接 begin/end backend frame。
- Box 只在实际传入 backend 时创建 Renderer/RenderManager；layout-only 更新停在 pipeline 的
  layout 边界，不持有包着空 backend 的渲染适配器。
- 一帧渲染输入通过 `RenderFrame` 表达，不把 root、viewport、clear color 分散传递。
- RenderManager 每次树渲染只采样一次 backend capabilities，并用它创建本次递归内的
  `RenderCommandList`。
- 后端无关绘制操作通过 `RenderCommandList` 表达，再由 Renderer 适配到实际 backend。
- `RenderCommandList` 必须携带 renderer capabilities 构造；widget 只接收上层传入的命令列表，
  不自行创建无上下文命令列表。
- 嵌套复用 widget 发命令时，调用方必须同时维护 backend transform 命令和
  command-list transform prefix。直接 draw 命令依赖 transform stack；
  Group/Shape 的 `set_transform` 命令依赖 prefix 组合。
- 滚动内容同样遵循这条规则：CSS overflow scroll 和 `ScrollViewWidget::begin_scroll()`
  都必须同时推进 backend translate 和 command-list prefix。
- `RenderCommandList` 只承载已解析的低层绘制与状态命令，例如 frame、transform、
  clip、path、rect、line、circle、ellipse、text、image、svg、shadow 和 blur；CSS 选择器、动画采样、
  布局判定和 backend capability 分支仍属于上层语义。
- 完整帧在清屏和修改 retained cache 前校验命令结构、数值、payload 限额与当前后端能力。
  内置控件根据能力决定是否生成可选装饰，并以相关能力作为命令缓存键。直接提交的非空
  path、图像与显式变换命令需要通过后端准入。失败时恢复录制清除的存活元素 Visual 标记。
- 共享文本布局只生成命令：调用方使用 `emit_segmented_text_line` 和 `emit_text_block`
  写入 `RenderCommandList`，不再通过 Renderer 直绘包装函数绕过命令层。
- 当前迁移采用增量方式：frame lifecycle、元素 transform/opacity/overflow clip、
  filter/backdrop blur 状态、实体背景填充、伪元素 rect、普通文本块、共享分段文本、
  shadow、复杂背景、border/ring/outline，以及 Image/Badge/Panel/ListView/Sidebar
  /Divider/Tooltip/Toast/Select/Dropdown/Accordion/Table/Tree/Calendar/DatePicker/Spinner/Tabs/Splitter
  /ScrollView/VirtualizedList/Notification/Toolbar/Menu/SearchBox/Dialog/Popover/TimePicker/Modal
  /ColorPicker/GradientEditor/Input/TextArea 等 widget 绘制已经通过
  `RenderCommandList` 回放；Group/Shape 组合层也只生成 command list，再由 widget 统一
  replay 到 Renderer。
- Renderer backend 只消费绘制命令，不拥有 UI 状态。
- 新增后端时优先补 backend 能力和绘制映射，不复制 CSS/layout 逻辑。
- 测试可以停在 layout 阶段；这不是 fallback，而是无 backend 的确定性管线截断。
