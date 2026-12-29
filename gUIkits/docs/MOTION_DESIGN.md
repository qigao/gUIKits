# gUIkits 动画设计与应用边界

2026-12-27 · 实现与后续设计。下文区分当前实现与计划新增的接口。范围包括
[Pocket UI](MOBILE_PATTERNS_DESIGN.md)、桌面应用和自定义组件。

[Motion](../modules/motion/README.md) 和 [Interaction](../modules/interaction/README.md)
已按[模块边界](ARCHITECTURE.md#下一版的模块边界)独立构建。旧动效聚合头已删除。
各应用按[迁移清单](APP_MIGRATION.md#动画代码怎么迁)独立更新。

## 设计原则

让应用作者用 XML、Toad 和 CSS 描述动效。更改品牌、调整节奏、增减阶段或改变触发条件，
应当只改应用资源。运行时负责逐帧采样，脚本只在状态变化、操作和必要的完成事件上执行。
这遵循 [XML、CSS 与 Toad 的职责划分](XML_CSS_TOAD_ARCHITECTURE.md#决策)。

| 层 | 作者在这里决定什么 | 示例 |
| --- | --- | --- |
| XML | 元素、层次、绑定、交互目标、可访问名称 | 飞机图形、字标、背景和首页是独立图层 |
| Toad | 触发条件、业务状态、跳过与取消策略、完成后的动作 | 首次打开时显示启动层，点击跳过，完成后移除 |
| 样式与 Tailwind | 初末状态、持续时间、延迟、缓动、关键帧、减少动态效果时的呈现 | 图标上浮、字标淡入、圆环扩散 |
| Motion | 时间轴、过渡、关键帧采样、分步编排和物理量 | 由调用方提供时间，独立计算下一帧的位置 |
| Core | 类型化样式校验、节点与轨道关联、失效范围、命中测试、生命周期 | 绘制和命中使用同一份采样，空闲时停止请求动画帧 |
| 组件、渲染器和平台 | 控件语义、专用绘制、图层合成、输入和系统界面 | 数字字形、地图投影、背景模糊、Android 系统启动页 |

优先用状态和 class 触发。只有需要重播、交互控制或等待一组动作结束时，才引入显式播放控制。
Tailwind 工具类与样式声明共用同一份属性定义和采样结果。每种品牌效果都无需注册一个新控件。

### 动效边界

* **Motion** 提供 `Timeline`、`Animation`、`Transition`、`StepSchedule`、弹簧和惯性。调用方传入时间和参数，算法不读 Element、CSS 或系统设置。
* **Core** 保存每个 Box 的轨道表与目标句柄，调用 Motion 并将结果应用到类型化属性。布局提供几何，渲染与命中测试使用同一时刻的结果。Box 投递完成或取消事件。
* **Interaction** 复用 Motion 的速度和弹簧，处理拖动、停靠、缩放和导航状态。应用或系统决定最终的页面切换。
* **组件**维护手势、选中项、数值和测量。可以提供只读进度，不在采样时触发脚本或修改其他控件。
* **平台与应用**提供帧时间和系统手势结果，选择返回目标和取消策略。样式负责轨道，Toad 负责离散状态。减少动态效果仍需提交正确的业务结果。

同一属性在同一时刻只有一个呈现值来源。例如手册的滑动距离交给交互算法，页面位移和遮罩
交给两条样式轨道，阅读位置交给滚动容器。应用无需在 C++ 中再次计算并写入页面位移。

## 当前代码可以做到什么

| 场景 | 现有能力 | 边界 |
| --- | --- | --- |
| 主题切换、选中、错误提示、预订成功 | Toad 修改绑定，XML 切换 class，样式对可插值属性做 transition | 目标必须有前后两个计算样式。立即隐藏或销毁元素会失去退场画面 |
| 按钮反馈、文字更新、同一节点换位 | [XML 动效属性](MOBILE_FEATURES.md#animate-a-mobile-screen) 提供 `pulse`、`rise`、`fade`。布局动效通过 `data-motion-layout` 选择 `position` 或 `bounds` | 同一 Box 内的两个页面可用 `data-motion-key` 交接矩形。接管时沿用目标父级的裁剪 |
| 菜单滑入、分批出现、循环移动、退出 | [Vector Gallery CSS](../examples/vector_gallery/gallery.css) 演示命名关键帧和延迟。[启动层](../examples/mobile_patterns/ui/app.xml) 演示播放组和完成通知 | 组内每个元素的每个属性同时只有一条关键帧轨道 |
| 数字滚动、轮播、拖拽排序、底部面板 | [自由行 XML](../examples/mobile_patterns/ui/app.xml) 已经能绑定控件的值和事件 | 内部测量、手势仲裁、惯性和键盘行为由控件负责。轮播和面板已提供连续进度，数字和排序仍用控件内部时钟 |
| 照片展开、地图缩放、侧滑回弹 | [Motion](../modules/motion/README.md)、[导航](../modules/interaction/include/gUIkits/interaction/navigation.h) 和 [详情交互](../examples/mobile_patterns/details.cpp) 已有原生能力 | 自由行相册用 XML 交接。看板内的自定义地图、照片缩放和下拉返回仍由应用 C++ 管理 |

Pocket UI 通过 [Gallery::builder](../examples/mobile_patterns/gallery.cpp) 加载移动端预设和 CSS。
[看板样式](../examples/mobile_patterns/styles/board.css) 提供弹簧参数，
[旅行页面样式](../examples/mobile_patterns/styles/trip.css) 指定动画时序和进度来源。
[关键帧](../examples/mobile_patterns/styles/motion.css) 通过 `@keyframes` 定义。
[CSS 编译器](../src/style/css_stylesheet.cpp) 将声明编译为样式层，
[样式适配层](../src/style/style_motion.cpp) 根据 [Motion](../modules/motion/README.md) 的进度插值。

| 轨道 | 值 |
| --- | --- |
| `translateX`、`translateY`、`rotate` | 位移用逻辑像素数值或百分比字符串，旋转用角度数值 |
| `scale` 或 `scaleX`、`scaleY` | 缩放倍数。单个关键帧定义中统一缩放与分轴缩放互斥 |
| `opacity`、`motion-progress` | 0 到 1。自定义画布在绘制时用 `gUIkits::motion::progress(element)` 读取后者 |
| `background-color`、`border-color`、`outline-color`、`box-shadow-color` | 具体 CSS 颜色字面量，例如 `#1377ff`。关键帧中不解析 `var()` |
| `box-shadow-offset-x`、`box-shadow-offset-y`、`box-shadow-blur`、`box-shadow-spread` | 外阴影的水平偏移、垂直偏移、模糊半径和扩展量，使用逻辑像素数值 |

### 复用移动端的反馈和列表效果

`components::standard_registry()` 已包含以下控件。按组注册时，脉冲和电平表属于
`Feedback`，两个堆叠容器与列表属于 `Collections`，数字滚动属于 `Basic`。

| XML | 生效条件 | 静止时的行为 |
| --- | --- | --- |
| `<pulse rings="2"/>` | `data-active="true"` 或 CSS 指定 `motion-progress` 轨道。环数为 1 到 6 | 默认播放一次，结束后不绘制。减少动态效果时跳过脉冲，状态文字仍由应用提供 |
| `<level-meter bars="12"/>` | `data-level` 接收 0 到 1 的实测值，未提供时采样 CSS 的 `motion-progress`。柱数为 1 到 64 | 保留最后一个读数，控件不产生音量数据 |
| `<number-flow duration="260"/>` | 数字文本变化时滚动有变化的位 | 初次赋值和非数字文本直接显示 |
| `<animated-list/>` | 直接子节点在布局中换位时使用位置过渡，可在子节点上显式指定 `data-motion-layout` | 节点保留自身身份。重建列表会丢失上一次布局 |
| `<animated-stack step="6"/>` | `data-expanded="true"` 展开，步长为收起时相邻卡片的纵向偏移 | 最后一个可见子节点在前，原布局空间和焦点顺序保留 |
| `<notification-stack/>` | 同一套堆叠算法，直接子节点使用 `part="notice"` 启用入场效果 | 默认使用 `role="log"` 和 `aria-live="polite"`。应用按消息生命周期移除卡片 |

下面的 `run` 是字符串绑定，初始为空。Toad 可在收到新事件时用
`set_binding_string` 写入事件编号。相同编号不会重播，清空编号可取消。实际示例见
[人数控件](../examples/mobile_patterns/ui/app.xml)、[Toad 报价逻辑](../examples/mobile_patterns/scripts/board.toad)
和 [CSS](../examples/mobile_patterns/styles/board.css)。

```xml
<pulse id="signal" data-active="true" aria-hidden="true" bind:attr_data-motion-run="$run"/>
<level-meter id="level" bars="12" bind:attr_data-level="$level" aria-label="麦克风输入"/>
```

```css
#signal {
  width: 40px;
  height: 40px;
  color: #45d9bf;
  pointer-events: none;
  animation: guikits-pulse 480ms ease-out both;
}
#level { width: 96px; height: 16px; color: #45d9bf; }
```

自绘画布可直接复用 [stack.h](../modules/motion/include/gUIkits/motion/stack.h)。
`stack_placement` 返回偏移、顶部位置和透明度。`NotificationSequence` 以毫秒记录批次进度。
宿主在入场结束后用 `next_delay` 等待下一条通知或过期时间，恢复时传入实际经过的时间。
旅行示例中的票面、手势和通知文字留在示例内。

### 播放组与退场

下面的面板在整个退场过程中仍然挂载。宿主声明字符串输入 `run` 和布尔输入
`hidden`。Toad 通过 `set_binding_string` 设置新的非空标识即可重播。处理完成时
检查 `event.value` 与当前退场标识一致，再把 `hidden` 设为真并清空 `run`。

```xml
<div id="panel" bind:attr_data-motion-run="$run" bind:class_offstage="$hidden"
     on:animation_end="finish_exit" on:animation_cancel="cancel_exit"/>
```

```css
@keyframes exit {
  100% { translateY: 16; opacity: 0; }
}
#panel { animation: exit 160ms ease-out both; }
#panel.offstage { @apply hidden; }
```

* 分组根元素需要稳定的 `id`。每次播放使用不同的标识，例如 `exit-3`。
  空字符串停用该组的关键帧，保持属性绑定。没有这个属性的普通页面仍按样式自动播放。
  组覆盖根和后代，嵌套组独立。显式 0 帧决定起点，省略时从当前可见的关键帧采样值续播。
* CSS 关键帧的偏移量为 0% 到 100%，同一属性的偏移量严格递增。未写结束值时回到基础样式。
  有限轨道全部结束后通知一次，计入延迟和迭代。暂停的有限轨道等待恢复，无限轨道不参与等待。
  没有有限轨道时立即排队。替换正在播放的标识或将其清空会产生取消通知。
* 使用 `DesktopApplication` 的宿主每个显示帧调用 `frame(seconds)`，再推进 Box 和绘制。
  通知由下一次 `frame` 在 UI 线程派发，事件只送达组根。不要在绘制中调用脚本。
  自行驱动 Box 的原生应用可在事件阶段调用 `take_animation_events()`。
  等待退场时应先停用对应输入，再由应用决定何时恢复焦点、隐藏或移除节点。
* 组内减少动态效果时，保留向前填充的有限轨道直接取最终值，其余恢复基础样式。
  保留正常完成路径。用 [Toad 集成测试](../tests/application/test_toad_application.cpp) 查看重播、
  中断、过期通知、减少动态效果与重复派发检查。

### 用 Toad 控制时间轴

播放组共用一个时钟。下面的输入都声明为字符串，Toad 通过已有的
`set_binding_string` 更新它们。按钮可以一次提交多个变化。

```xml
<div id="intro" bind:attr_data-motion-run="$run"
     bind:attr_data-motion-state="$state" bind:attr_data-motion-seek="$seek"
     bind:attr_data-motion-rate="$rate" on:animation_end="finished"/>
```

```toad
function scrub(event) {
  return map {mutations:list(
    map {type:"set_binding_string", name:"state", value:"paused"},
    map {type:"set_binding_string", name:"seek", value:"75"},
    map {type:"set_binding_string", name:"rate", value:"2"}
  )};
};
```

* `state` 用 `paused` 暂停，改回 `running` 后继续。单条 CSS 轨道自己的暂停仍然有效。
  暂停时不申请连续帧，定位到末尾也会等恢复后再通知。
* `seek` 是从组起点算起的毫秒数，包含延迟，范围 0 到 3600000。
  开始新一轮或值变化时读取一次。无效或空值保持当前位置。需要再次定位到同一个值时，
  先清空绑定并使其生效。播放中回拖可以找回已播完且未填充的短轨道。
* `rate` 支持 0.05 到 8 倍，缺省或无效值按 1 倍处理。变速只影响之后的播放。
  有限轨道完成后使用新标识重播。无限轨道仍响应暂停、恢复和变速。
  [集成测试](../tests/application/test_toad_application.cpp) 演示了真实点击、回拖和完成通知。

### 桌面控件的交互过渡

桌面控件与移动端的 Tab 指示条共用 Motion 的 `Transition` 和 Box 时钟。
点击、键盘操作或数据更新改变控件状态时，控件读取 `transition` 的时长、延迟和缓动。
一次交互只需提交一次状态变化。Toad 可以处理选择或数据更新，不需要用 `on_frame` 推送进度。

| 控件 | 样式位置 | 默认效果 |
| --- | --- | --- |
| `desktop-virtual-tree` | 宿主 | 120 ms，展开时缩短加号的竖线，折叠时恢复 |
| `tree` | `[part="arrow"]` | 120 ms，箭头转动，支持中途反向 |
| `desktop-menu`、`desktop-menubar` | 宿主 | 120 ms，菜单展开时淡入，关闭时立即释放输入 |
| `desktop-toolbar`、`desktop-command-bar`、`desktop-rebar` | 宿主 | 120 ms，悬停高亮和下拉菜单淡入 |
| `tabs` | `[part="indicator"]` | 180 ms，指示条从当前位置滑到新的选项 |
| `desktop-dialog` | 宿主 | 160 ms，打开时淡入，关闭时立即恢复焦点 |
| `desktop-list` | 宿主 | 160 ms，同一组可见行按稳定 ID 平移到目标位置 |

默认缓动为 `ease-out`。系统启用减少动态效果时直接显示终态。下面的样式可以缩短菜单动画、
调整 Tab 指示条的曲线，或对频繁更新的树单独关闭过渡。

```css
desktop-menubar { transition: motion-progress 90ms ease-out; }
tabs > [part="indicator"] { transition: motion-progress 160ms ease-in-out; }
#changes { transition: none; }
```

* 大型树用 `VirtualTreeWidget::set_expanded` 更新一次可见索引。箭头过渡只请求重画标记区域。
  修改文件名用 `set_label`，不会重启动画。滚轮输入直接更新偏移。
* 桌面列表通过 `ListViewWidget::set_items` 提交新顺序。请给每行提供稳定、唯一的非空 ID。
  只有列表长度和可见 ID 集合都保持不变时才做重排过渡。滚动、新旧行无法匹配或尺寸变化时
  直接使用目标布局。重排过程中点击按当前绘制位置命中，上层行优先。
* 直接创建 `MenuWidget`、`ToolbarWidget`、`DialogWidget` 等 C++ 实例时，
  可在自定义宿主上声明同样的 `transition`。没有匹配的过渡规则时立即显示终态。

实现见[桌面过渡](../src/components/common/widget_transition.cpp)，
验证用例见[桌面控件测试](../tests/components/test_desktop_controls.cpp)。

### 让 gChart 和说明文字同步播放

桌面图表可以沿用 Mobile UI 的播放组。Toad 决定何时开始，CSS 声明每个元素的时长和缓动，
Motion 采样进度。把 `sales_rows` 和 `sales_run` 注册为字符串绑定，初始值为空。

```xml
<div id="sales-group" bind:attr_data-motion-run="$sales_run">
  <chart id="sales" class="sales-plot" motion="progress" bind:value="$sales_rows"/>
  <p class="sales-caption">本月销售额</p>
</div>
```

```css
.sales-plot {
  motion-progress: 1;
  animation: sales-update 320ms ease-out both;
}
.sales-caption { animation: sales-caption-in 220ms ease-out both; }
@keyframes sales-update {
  from { motion-progress: 0; }
  to   { motion-progress: 1; }
}
@keyframes sales-caption-in {
  from { opacity: 0; }
  to   { opacity: 1; }
}
```

在数据请求成功后调用下面的函数。`payload` 是图表命令 JSON 字符串。把命令和新的播放标识
放在同一次提交中，第一帧就能使用新数据。请求失败时保留原标识。只追加一个实时点或缩放时，
只更新命令，避免整张图重播。

```toad
var sales_revision = 0;
function show_sales(payload) {
  sales_revision = sales_revision + 1;
  return map {mutations:list(
    map {type:"set_binding_string", name:"sales_rows", value:payload},
    map {type:"set_binding_string", name:"sales_run", value:to_str(sales_revision)}
  )};
};
```

* `motion="progress"` 让图表读取当前元素的 `motion-progress`。样式中把静止值设为 1，
  确保没有轨道时也能显示完整图表。此模式优先于 `animate` 和 `duration`。
* 需要在两批数据之间平滑切换时，为系列设置 `universalTransition: true`，让同一数据项保留
  相同的 `id` 和系列位置。矩形、圆和扇形可以从上一次绘制的位置过渡到新位置。
* K 线的实体和上下影线随进度从开盘价展开。地图、热力图等只需淡入的图表，
  直接使用 `opacity` 轨道即可，省去每帧重新计算图形的开销。
* 在父元素上绑定前一节的 `data-motion-state`、`data-motion-seek`、`data-motion-rate`
  可同时控制图表和说明文字。启用减少动态效果后图表直接显示终态。
* 其他自绘控件也可以在绘制和命中测试时读取 `gUIkits::motion::progress(element)`，
  由样式系统安排动画帧，避免控件重复申请帧或让 Toad 逐帧提交数据。

参考[图库控制器](../examples/chart_gallery/chart-gallery.toad)、
[仪表盘](../examples/shadcn_dashboard/shadcn-dashboard.toad)和
[使用 C++ 关键帧的实时图表](../examples/live_chart_demo.cpp)。

### 把并行和顺序动作放在同一条时间线上

在同一个播放组或进度组中，用 `--motion-step` 给元素分步。相同步号的有限轨道一起开始，
每步的长度由这一步最晚结束的轨道决定。步号按数值升序处理，空号跳过。
组的暂停、定位、速率和完成事件仍然作用于整条时间线。

```json
[
  {"keyframes":"appear","tracks":{"opacity":[[0,0],[1,1]]}},
  {"keyframes":"lift","tracks":{"translateY":[[0,24],[1,0]]}},
  {"targets":[[{"id":"cover"}]],"set":[["animation","appear 120ms ease-out both"]]},
  {"targets":[[{"id":"article"}]],"set":[["animation","lift 150ms ease-out both"]]},
  {"targets":[[{"class":["stop"]}]],"set":[["--motion-step","1"],["animation","appear 120ms ease-out both"]]},
  {"targets":[[{"id":"last-stop"}]],"set":[["animation-delay","60ms"]]}
]
```

假设 `last-stop` 也有 `stop` 类。时间线从 0 开始，封面与正文同时播放，到 150ms 时进入
第 1 步。最后一站在 210ms 开始，330ms 结束。修改正文时长后，后续动作自动重新排期。
[旅行手册样式](../examples/mobile_patterns/styles/trip.css) 用这个方式安排了三个站点。

* 步号是 0 到 255 的十进制整数，缺省或无效按 0 处理。自定义属性会继承，
  子元素可声明自己的步号。一个元素的所有轨道共用这个步号。不同步的效果可用容器拆分。
* 每步按声明的延迟和有限迭代时长排期。单条轨道暂停不会推迟后续步骤，暂停整组请用
  `data-motion-state`。无限循环与时间组一起开始，不占步骤时长，进度组仍忽略无限轨道。
* 进度组把 0 到 1 映射到排好序的总时长。向后拖动可再次经过前面的步骤。
  `both` 用于在播放区间外保持端点。嵌套播放组和进度组各自排期。
* 位移轨道可以写 `"translateX":[[0,0],[1,"100%"]]`。百分比参照目标自己的布局宽或高，
  在呈现、命中测试和共享元素交接时使用当前尺寸。百分比轨道需要显式的 0、1 端点，
  可以混用数字 0。需要换成逻辑像素轨道时，可在下一次播放中省略起点，从当前坐标接续。

### 让一组关键帧跟随手势

[自由行页面](../examples/mobile_patterns/ui/app.xml) 的照片和遮罩共同读取底部面板的实际高度。
只需在目标容器声明源元素的 ID。面板自身也可以作为目标。示例按 `data-nearest-index`
预览最接近的档位，样式决定人数、航班入口和行程的显示时机。`data-index` 和
`on:change` 表示已提交的选择。下面省略布局和业务内容。

```xml
<div id="scene" data-motion-source="sheet">
  <div id="photo"/>
  <div id="shade" aria-hidden="true"/>
</div>
<bottom-sheet id="sheet" snap-points="34%,52%,83%" on:change="sheet_changed"/>
```

```json
[
  {"keyframes":"lift","tracks":{"translateY":[[0,0],[0.37,-12],[1,-68]]}},
  {"keyframes":"dim","tracks":{"opacity":[[0,0],[0.37,0.04],[1,0.36]]}},
  {"targets":[[{"id":"photo"}]],"set":[["animation","lift 1s linear both"]]},
  {"targets":[[{"id":"shade"}]],"apply":"pointer-events-none bg-[#091729]","set":[["opacity","0"],["animation","dim 1s linear both"]]},
  {"targets":[[{"id":"sheet"}]],"set":[["--spring-frequency","24"],["--spring-damping","0.82"]]}
]
```

* `bottom-sheet` 从最低到最高档映射为 0 到 1。中间档按真实距离计算，
  本例是 (52 − 34) / (83 − 34) ≈ 0.367。`carousel` 按第一页到最后一页之间的
  连续位置计算，单页为 0。自定义控件实现只读的 `Widget::motion_progress()` 即可提供新来源。
* 组内各步时长相加得到总长，包含延迟和迭代次数。进度乘以总长后，各轨道按自己的
  延迟、方向、缓动和填充采样。上例的 1 秒是映射标尺。用户按住手指时画面停在当前位置。
  使用 `both` 保留两个端点。源组忽略无限轨道，不派发播放结束和取消事件。
* `data-motion-run` 和 `data-motion-source` 分别定义时间驱动和位置驱动。在同一节点同时声明时
  前者优先。来源缺失、未提供有效进度或开启减少动态效果时，联动层显示基础样式。
  停靠、键盘操作和 `on:change` 继续生效。
* 面板和轮播均在松手或切换目标时读取 CSS 变量。`--spring-frequency` 是角频率，单位为
  弧度每秒，范围 4 到 80，默认 26。`--spring-damping` 是阻尼比，范围 0.2 到 2，
  默认 1。超出范围或包含单位的值使用该项默认值。小于 1 可以产生回弹，面板在物理边界停止。
  [面板](../modules/interaction/include/gUIkits/interaction/snap_sheet.h) 继承最近的有效释放速度，再次按住时从当前显示高度接管。
  控件仍负责几何和输入。业务脚本只接收选中结果。

### 侧滑返回与可取消的交互转场

[旅行手册](../examples/mobile_patterns/ui/app.xml) 在返回按钮下方、正文左侧三分之一接收右滑。
正常阅读时竖向拖动继续滚动，右滑时手册保持原来的阅读位置。松手后返回相册或回弹。
回弹途中可以再次按住。Android 14 及以上开启手势导航后，还能从屏幕左右边缘开始
[预测性返回](https://developer.android.com/guide/navigation/custom-back/predictive-back-gesture)。
从右边缘滑动时，样式类 `from-right` 让正文向左移。两侧共用同一条遮罩轨道。

```xml
<div id="scene" data-motion-source="scene">
  <div id="scrim" aria-hidden="true"/>
  <div id="page"/>
</div>
```

```json
[
  {"keyframes":"reveal","tracks":{"opacity":[[0,0.32],[1,0]]}},
  {"keyframes":"slide","tracks":{"translateX":[[0,0],[1,"100%"]]}},
  {"targets":[[{"id":"scene"}]],"apply":"relative w-full h-full overflow-hidden",
   "set":[["--spring-frequency","29"],["--spring-damping","1"]]},
  {"targets":[[{"id":"scrim"}]],"apply":"absolute top-0 left-0 w-full h-full pointer-events-none bg-[#081424]",
   "set":[["opacity","0"],["animation","reveal 1s linear both"]]},
  {"targets":[[{"id":"page"}]],"apply":"absolute top-0 left-0 w-full h-full",
   "set":[["animation","slide 1s linear both"]]}
]
```

宿主在 `scene` 上调用 `set_motion_input(progress)`。该值会限制在 0 到 1，优先于同一来源的
控件进度。传入 `std::nullopt` 或非有限值可清除。它只影响未指定滚动轴的进度组。
同一份输入可以驱动多组轨道。滚动、入场和侧滑分别放在独立容器上，避免争用同一个属性。

[SwipeProgress](../modules/interaction/include/gUIkits/interaction/swipe_progress.h) 接收单轴坐标、手势距离和毫秒时间戳，
复用已有速度采样与弹簧。应用决定手势方向、触摸范围与页面切换。默认松手阈值为 45%，
短时间内的速度可影响判断。取消始终回到当前页，已提交的操作只报告一次完成。
[示例](../examples/mobile_patterns/gallery.cpp) 确认返回后触发 `swiped` 播放标识，
用无附加轨道的完成事件交给 [Toad](../examples/mobile_patterns/scripts/trip.toad) 隐藏手册。
取消时不派发完成事件。减少动态效果时保留方向判断，松手后直接执行结果。

系统已经给出返回结果时，用 `settle(commit, config)` 直接指定弹簧的终点。
[Android 宿主](../examples/mobile_patterns/src/main/java/org/guikits/patterns/PatternsActivity.java)
用 [BackGesture](../modules/mobile/android/java/org/guikits/mobile/BackGesture.java)
接收边缘与进度。手册接管时先停止滚动惯性，复用当前画面到终点之间的剩余距离。
即使滑过一半也能取消，短滑也能确认。取消后保留阅读位置，确认后焦点回到原照片的手册按钮。
应用退到后台或绘图表面被替换时取消预览并注销回调。看板没有可关闭内容时由系统接管返回。
Android 13 使用确认回调，更早的版本与工具栏按钮保留普通返回。

### 用滚动距离驱动关键帧

在「自由行」全屏相册打开「旅行手册」，向上拖动，再反向拖回。封面、紧凑标题和阅读进度
都使用同一个滚动容器。Toad 选择目的地文案并管理打开、关闭与焦点交还的时机。
每次滚动只改变呈现位置，无需通过绑定逐帧传值。

```xml
<div id="reader">
  <div id="article" tabindex="0">
    <div id="story"/>
  </div>
  <div id="reading-bar" aria-hidden="true" data-motion-source="article" data-motion-axis="y"/>
</div>
```

```json
[
  {"targets":[[{"id":"reader"}]],"apply":"relative w-full h-full"},
  {"targets":[[{"id":"article"}]],"apply":"w-full h-full overflow-y-auto flex flex-col"},
  {"targets":[[{"id":"story"}]],"apply":"w-full h-[1600px] shrink-0"},
  {"keyframes":"read","tracks":{"scaleX":[[0,0],[1,1]],"opacity":[[0,1],[1,1]]}},
  {"targets":[[{"id":"reading-bar"}]],"apply":"absolute top-0 left-0 w-full h-[3px] pointer-events-none bg-[#1377ff]",
   "set":[["opacity","0"],["transform-origin","left center"],["animation","read 1s linear both"]]}
]
```

* 在动画组根上设置 `data-motion-axis="y"` 或 `"x"`，读取来源元素在对应轴上的滚动距离。
  来源可用 `overflow-y-auto`、`overflow-x-scroll` 等启用原生滚动。省略轴时仍读取控件进度。
* 在同一个组根用 `--motion-start` 和 `--motion-end` 指定区间，默认从 0 到 100%。
  两端可分别写非负逻辑像素（`64px`）、0 到 100% 的百分数，或无单位的 0。
  百分比参照该轴的最大滚动距离，内容和视口尺寸改变后重新计算。像素值始终指实际距离。
  起点大于终点可倒放。区间外停在最近端点，轨道本身仍遵循填充规则。
* 同一个来源可以驱动多个组。手册封面从 0 开始变化，标题栏只在封面即将滚出时出现，
  阅读进度使用全文范围。[页面样式](../examples/mobile_patterns/styles/trip.css)
  通过 `--guide-cover` 同步短屏的封面高度和结束位置。
* 来源不可见、该轴没有可滚距离、端点重合、轴或区间无效、开启减少动态效果时显示基础样式。
  给装饰性进度条设置基础透明度 0，可以避免静态时显示满格。缩放到零时该子树跳过绘制与命中。
* [Box](../src/core/box.cpp) 在布局修正滚动范围后、绘制前采样。触摸、滚轮、键盘和程序滚动使用
  同一条路径，不占用页面的 `on_scroll` 回调。手指停住时，滚动轨道本身不继续申请帧。
  [Android 宿主](../examples/mobile_patterns/android_host.cpp) 使用已有的速度采样和惯性滚动，
  新触摸、系统返回、减少动态效果或离开页面时停止惯性。

### 在两个页面之间交接元素

在 [自由行](../examples/mobile_patterns/ui/app.xml) 点击全屏按钮，封面会展开为可左右滑动的相册。
报价单从当前档位滑出，目的地和报价在返回后保持同步。这里用了四种不同的动效。

| 元素 | 声明 | 行为 |
| --- | --- | --- |
| 封面与相册 | 不同 `id`，相同 `data-motion-key="destination"`，各自声明 `data-motion-layout="bounds"` | 交接上一次显示的屏幕矩形，轮播按当前比例重新裁切照片 |
| 报价单容器 | `data-motion-layout="position"` | 同一节点换位，不缩放文字和按钮。面板内部的手势和弹簧独立运行 |
| 页码指示器 | `indicators` 部件设 `height: 0px`，XML 共用一个容器和三个圆点 | 容器用 `position` 跟随页面切换，圆点用 `bounds` 响应选中页码 |
| 相册说明 | `bind:class_entering="$viewing_photos"` | CSS 延时淡入。切换图片时只改文本，说明不重复入场 |

给两个页面的图片绑定相同的业务值。可见性由一次绑定更新切换。下面用色块演示最小结构。
宿主在根节点声明 `bind` 和 `on` 命名空间，并声明名为 `full` 的布尔输入，初值为假。

```xml
<div id="cover" data-motion-key="landscape" data-motion-layout="bounds"
     bind:class_offstage="$full" on:click="open_photo"/>
<div id="viewer" data-motion-key="landscape" data-motion-layout="bounds"
     bind:class_offstage="${!full}" on:click="close_photo"/>
```

```json
[
  {"targets":[[{"id":"cover"}]],"apply":"absolute top-[24px] left-[16px] w-[132px] h-[96px]"},
  {"targets":[[{"id":"viewer"}]],"apply":"absolute top-0 left-0 w-full h-full"},
  {"targets":[[{"id":"cover"}],[{"id":"viewer"}]],"set":[["background-color","#1377ff"],["--layout-duration","340ms"],["--layout-easing","ease-out-cubic"]]},
  {"targets":[[{"class":["offstage"]}]],"apply":"hidden"}
]
```

```toad
function show_photo(value) {
  return map {mutations:list(map {type:"set_binding_bool", name:"full", value:value})};
};
function open_photo(event) { return show_photo(true); };
function close_photo(event) { return show_photo(false); };
export("open_photo"); export("close_photo");
```

* 同一 `Box` 内，每个键在交接前后都要有唯一可见、已布局、有稳定 ID 的元素。保持原节点挂载，
  同一轮更新隐藏原节点并显示目标。切换时由目标绘制并接收输入。框架只存矩形和带代数的句柄。
  没有前一帧、同时出现多个来源、原节点已移除、空尺寸和减少动态效果都会跳过交接。
* 位置和尺寸在布局结束后采样，计入祖先滚动和正向缩放。立即返回时从上一次已显示的位置接管。
  `position` 只转移左上角，`bounds` 同时转移宽高。默认时长 200ms，默认缓动 `ease-out-cubic`。
  `--layout-duration` 可写 `ms` 或 `s`，范围 0 至 60 秒。0 表示直接到位。
  `--layout-easing` 使用[已有缓动函数](../modules/motion/include/gUIkits/motion/easing.h)，例如 `linear`、`ease-in-out`。
* 目标沿用自己的图层顺序和父级裁剪。需要覆盖页面时把目标放在能容纳整个路径的父级内。
  当前交接适用于轴对齐的矩形。旋转、镜像、跨窗口、截取已销毁页面和自动穿越裁剪层不在这版范围内。
  控制焦点、返回、数据同步与可访问性仍由宿主和应用负责。布局动效不参与 `animation_end` 计数。
* [Motion 测试](../modules/motion/test_motion.cpp) 验证关键帧、时钟、分步编排与物理计算。
  [Interaction 测试](../modules/interaction/test_interaction.cpp) 验证导航和侧滑返回的提交、取消与接管。
  [事件测试](../tests/core/test_event_dispatcher.cpp) 验证滚动、坐标变换、命中、歧义与取消。
  [页面测试](../examples/mobile_patterns/test_gallery.cpp) 验证中途返回、相册选择和焦点恢复。

### 现在就能采用的写法

[trip.toad](../examples/mobile_patterns/scripts/trip.toad) 在确认预订后更新 `reserved`，
[app.xml](../examples/mobile_patterns/ui/app.xml) 用 `bind:class_saved="$reserved"` 控制
按钮，[trip.css](../examples/mobile_patterns/styles/trip.css) 已定义默认和成功背景色。
要让成功和取消两个方向都有过渡，可以在基础规则上增加以下声明。此处为示例。

```json
{"targets":[[{"id":"trip-reserve"}]],"set":[["transition","background-color 180ms ease-out"]]}
```

预订结果在业务确认时立即生效。即使用户关闭动画、快速撤销或离开页面，预订状态也保持正确。

## 能力分期

### P0 · 样式驱动的进退场

上面的播放组、类型化轨道和完成通知已接入 [Box](../src/core/box.cpp) 和
[Toad 事件](../modules/controller/application.cpp)。稳定的绑定值控制播放，
无需引入独立脚本计时器或通用 DOM。分组仅跟踪命名关键帧，普通 transition、
控件内部动画和业务进度独立运行。

### P1 · 让控件、手势和自定义画面共享进度

当前已接入播放组的暂停、定位和变速。自由行面板与轮播提供只读进度，
样式可以把它映射到任意数量的后代轨道。旅行手册已接入原生横纵滚动来源中的纵轴。
手册侧滑使用外部进度输入。排序手势仍使用控件自己的动画。
酒店地图面板仍在原生画布内绘制，尚未迁移到 XML。
普通样式规则可直接声明 `motion-progress`，也可引用 `var(...)`。值域为 0 到 1，
无效值保留已有结果。每个部件独立采样过渡和关键帧。复选框、单选框和开关用选中状态
驱动部件进度，按钮加载图标与未确定进度条使用循环关键帧。详见[控件交互动画](APP_MIGRATION.md#控件交互动画)。

自定义画布可以读取一个归一化的 `motion-progress`。需要多个独立参数时，再为组件提供
声明参数名称、类型、范围和默认值的机制。按路径运动有第二个使用场景后，再决定是否
提供通用路径采样。

### P2 · 让布局和跨页面转场可声明

* 同节点布局动效与同一 Box 内的跨页面矩形交接已接入自由行相册。列表换位先复用稳定节点和
  `position`。登机牌、跨裁剪层和页面卸载后的图层保留仍待单独验证。
* 播放组和进度组已支持分步并行、顺序执行和整组定位。固定错峰用步内延迟。
  倒计时、上传进度和真实播放位置继续由各自的数据源推进。

## 首批迁移与验收

| 试点 | 可以移给应用资源的部分 | 保留在原生层的部分 | 验收 |
| --- | --- | --- | --- |
| 外观面板 | Toad 管理打开和关闭，样式定义遮罩与面板进退 | 焦点、命中测试、键盘、系统 Back | 关闭完成之前禁用面板并保留遮罩，结束后焦点回到原按钮 |
| Pocket UI 启动动画 | XML 拆分标志和字标，样式负责时序，Toad 决定是否播放及何时移除 | Android 首帧交接，应用自定义航迹与遮罩绘制 | 更换标志、节奏、文字和触发条件无需改框架。跳过不穿透，恢复不重播 |
| 自由行与轮播 | 样式控制景深、遮罩和弹簧参数，Toad 切换选中内容 | 速度采样、边界、命中和停靠 | 反向拖动、回弹接管、减少动态效果和静止时停止申请连续帧 |
| 自由行全屏相册 | XML 配对封面、Toad 切换页面、样式控制时长与缓动 | 布局矩形、滚动坐标、相册裁切、系统返回和焦点 | 打开中途返回无跳变，横滑后返回对应报价 |
| 旅行手册 | Toad 切换文案和进退场，样式分别驱动封面、标题和阅读进度 | 滚动距离、松手速度、惯性及页面焦点 | 反向滚动回到同一帧，退出后回到相册，减少动态效果时正文仍可滚动 |
| 侧滑返回 | 样式按边缘方向移动页面、淡出遮罩，Toad 在确认后隐藏手册 | 应用内拖动按速度和距离判断，Android 预测性返回服从系统结果 | 左右边缘都能预览，回弹能接管，取消保留阅读位置，提交仅返回一层 |
| 酒店列表与地图面板（计划） | 样式将滚动或展开进度映射到标题、透明度和背景 | 手势仲裁、速度采样、地图绘制和裁剪 | 拖动中反向、松手回弹和再次按住均无跳变 |

启动画面首先采用了这一方案。[样式](../examples/mobile_patterns/styles/trip.css) 定义时序，
[Toad](../examples/mobile_patterns/scripts/app.toad) 收到结束或点击事件后隐藏启动层。
[示例 C++](../examples/mobile_patterns/native/widgets.cpp) 只根据进度绘制飞机、裁剪和航迹。
宿主仍负责决定是否首次启动，以及处理系统返回键、触摸流和减少动态效果。
外观面板使用同一套接口。点击完成与系统返回都将 `appearance_run` 改为 `close`，
退出轨道省略第 0 帧。Toad 的 `appearance_settled` 收到关闭完成通知后才隐藏面板。
测试应覆盖中间帧、打断、卸载、减少动态效果、重复触发与最终空闲。独立验证样式入口、
Toad 事件和真实渲染结果，避免用底层插值测试代替整条链路。
