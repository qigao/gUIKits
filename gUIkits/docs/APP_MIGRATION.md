# gUIkits 下一版应用迁移清单

**决策 · 2026-12-27**　下一版直接删除旧应用入口，不承诺旧源码或旧二进制可用。
应用按自己的发布节奏更新。框架交付新 SDK、接口说明和迁移清单，各应用维护自己的改动。
**已落地**　[构建目标](../module.json)、核心与组件头、组件注册和动画接口已拆分。
下文分别列出现行入口和后续计划。依赖方向见[架构](ARCHITECTURE.md#下一版的模块边界)。

## 应用如何独立升级

1. **固定当前版本。** 记录应用使用的 SDK、工具链、平台库、资源和插件版本。暂时不升级的应用继续使用自己原来的发行包。
2. **盘点直接依赖。** 列出实际用到的 XML 标签、控件、动画输入、控制器、服务、插件和平台特性。检查代码、生成模板、构建配置和测试驱动。
3. **切换整套 SDK。** 按下表选择目标，逐项替换旧入口，重新生成嵌入资源。用一套新头文件和库重编应用、原生扩展及依赖这些 C++ 类型的插件。避免混用两个版本的对象文件。
4. **单独验证和发布。** 在应用自己的构建目录运行对应回归，再验证实际平台。失败时回退该应用的完整发行包。其他应用可继续使用各自固定的版本。

框架与旧应用无需在同一提交中同步修改。框架的构建、安装和核心测试不得依赖旧应用通过编译。
仓库内示例也按消费者处理。尚未迁移的示例从新版默认构建和测试集合移出，保留独立的旧版构建记录。
新版发布时不安装旧头、不导出旧符号、不提供别名目标，也不按调用方版本选择执行路径。

## 选择构建目标

桌面应用默认链接 `gUIkits_platform`，它会把窗口宿主静态链接进应用，并使用共享的 UI 核心。需要共享宿主时改为链接 `gUIkits` 和 `gUIkits_host`，每个应用只选一个宿主。插件和无窗口程序可直接链接 `gUIkits`。使用脚本时再加 `gUIkits_toad`。升级时请安装到空目录，并重新编译应用和插件。

| 已实现的目标 | 选择条件 | 公开范围 |
| --- | --- | --- |
| `gUIkits` | 需要 UI 树时 | 元素、文档、绑定、Tailwind、布局、事件、控件、绘制命令、控制器与应用生命周期 |
| `gUIkits_motion` | 自绘或核心需要采样运动时 | 独立静态库，提供过渡、关键帧、时钟、分步调度、矩形插值与物理算法 |
| `gUIkits_interaction` | 需要拖动、吸附、缩放或导航时 | 独立头文件目标，依赖 Motion，可脱离 Box 使用 |
| `gUIkits_presets` | 使用 DaisyUI、shadcn 或 Mobile UI 时 | 可选静态库，每套样式层独立编译 |
| `gUIkits_toad` | 使用 Toad 脚本时 | 脚本加载、事件与变更适配。脚本运行时依赖限定在这一层 |
| `gUIkits_platform` | 应用入口 | 桌面选择静态宿主，Android 和 iOS 的 arm64 构建选择各自的原生显示适配器与静态 UI 核心 |
| `gUIkits_host` | 使用共享桌面宿主时 | gCanvas 输入、应用事件适配与窗口宿主 |
| `gUIkits_host_static` | 桌面默认实现 | 由 `gUIkits_platform` 引入，核心 UI 仍由 `gUIkits` 提供 |
| 所选后端、宿主和扩展 | 按输出、输入及设备需求选择 | gCanvas 或 Tango，桌面或移动宿主，可选媒体、插件、设备服务。详见[移动移植](MOBILE_PORTING.md)和[媒体能力](MEDIA_CAPABILITIES.md) |

最小无窗口程序只选核心。原生自绘应用按需增加交互和后端。带 XML、Tailwind、Toad 的
Pocket UI 还需要脚本适配器。相机、麦克风、通知服务不因选用
普通 UI 控件而加入应用。

### 已切换的 C++ 入口

直接包含声明所用类型和函数的头文件。使用 `Box` 时包含 `<gUIkits/core/box.h>`，
使用 `ButtonWidget` 时包含 `<gUIkits/components/button_widget.h>`。
`<gUIkits/components/registry.h>` 声明了 `standard_registry()` 和
`register_desktop_controls()`，后者用于注册桌面 XML 标签。

| 已删除 | 替换 |
| --- | --- |
| `gUIkits/` 根下的 `box.h`、`element.h`、`widget.h`、`widget_registry.h` | 改为 `gUIkits/core/` 下的同名头 |
| `<gUIkits/application.h>` | `<gUIkits/application/application.h>` |
| `<gUIkits/widgets/...>` | `<gUIkits/components/...>` |
| `<gUIkits/utility_jit.h>` | `<gUIkits/tailwindcss.h>` |
| `WidgetRegistry::builtins()` 和默认全量控件 | 结构标签用 `WidgetRegistry::elements()`。需要全量时显式调用 `components::standard_registry()`，也可以按组选择 |

### 选择组件

以下代码只注册基础控件和反馈浮层。构建器未指定注册表时仅接受普通元素与模板指令。
用自定义工厂扩展这份注册表后再交给构建器。未注册标签在文档装载时返回错误。

```cpp
#include <gUIkits/application/application.h>
#include <gUIkits/components/registry.h>

int main() {
  using namespace gUIkits;
  using components::Group;
  DesktopApplicationBuilder builder(nullptr);
  builder.widget_registry(components::registry({Group::Basic, Group::Feedback}));
  auto app = builder.xml_entry(R"(<ui name="Demo"><main><button>Save</button></main></ui>)").build();
  return app ? 0 : 1;
}
```

| 组 | 典型标签 |
| --- | --- |
| `Basic` | `button`、`label`、`input`、`input-otp`、`number-flow` |
| `Selection` | `checkbox`、`select`、`option`、`calendar`、`tabs` |
| `Collections` | `command-palette`、`carousel`、`sortable-list`、`data-table` |
| `Feedback` | `bottom-sheet`、`modal`、`tooltip`、`toast` |
| `Content` | `image`、`avatar`、`markdown`、`dropzone` |

分组决定可注册的标签和模型子节点。当前五组共用一个组件库，按组选择不会缩小该库的二进制体积。
参见[声明](../include/gUIkits/components/registry.h)、[注册实现](../src/components/registry.cpp)
和[按组验证](../tests/components/test_widget_registry.cpp)。

## 已切换的动效接口

自绘只需 `gUIkits_motion`，交互代码可直接依赖 `gUIkits_interaction`。两者由各自的
Slate 目标导出包含目录。使用现有 UI 目标时这两项依赖已自动传递。下列入口没有转发头。

| 旧写法 | 当前写法 |
| --- | --- |
| `<gUIkits/transition.h>` 中的时间轴、过渡与缓动 | 包含 `<gUIkits/motion/timeline.h>`，使用 `motion::Timeline`、`motion::Transition`、`motion::Animation` 和 `motion::StepSchedule`。单独使用缓动时包含 `<gUIkits/motion/easing.h>` |
| `<gUIkits/motion.h>` 中的时钟与物理算法 | 直接包含 `<gUIkits/motion/frame_clock.h>`、`<gUIkits/motion/spring.h>`、`<gUIkits/motion/fling.h>` 或 `<gUIkits/motion/drag_velocity.h>`。这些类型仍在 `gUIkits::motion` 下 |
| `SpringConfig::from_style(style)`、`fling.advance(viewport, ms)` | 包含 `<gUIkits/core/presentation.h>`，调用 `motion::spring_config(style)`、`motion::advance_scroll(fling, viewport, ms)`。同一头提供 `motion::progress(element)` 和 `motion::set_reduced_motion(box, reduced)` |
| `gUIkits::SharedElement` | 包含 `<gUIkits/motion/layout.h>`，使用 `gUIkits::motion::SharedElement` |
| 旧根目录的 `swipe_progress.h`、`navigation.h`、`snap_sheet.h`、`bottom_sheet.h`、`pan_zoom.h`、`refresh_scroll.h` 和聚合头里的 `SwipeReveal` | 将包含前缀改成 `gUIkits/interaction/`，使用 `gUIkits::interaction` 命名空间。`SwipeReveal` 独立在 `<gUIkits/interaction/swipe_reveal.h>` |
| `Box::animations()`、`Box::transitions()` 或按元素地址查询轨道 | 通过 `data-motion-run` 触发，`data-motion-source` 驱动，`on:animation_end` 接收完成。自绘使用 `motion::progress(element)`。不要在应用中依赖内部 `detail` 头 |

## 原生样式迁移

所有构建预设和测试都使用原生样式。`legacy-styles` 特性和 `GUIKITS_LEGACY_STYLES` 宏已删除。
升级时用新头文件重编应用和插件。加载前先把样式文件转成 JSON 数组，修改扩展名无法转换内容。

| 已删除 | 当前用法 |
| --- | --- |
| `Box::load_css`、`StyleEngine::parse_css`、`append_css`、`load_stylesheet` | 用 `load_native_styles(program)` 添加一层，返回 `StylesheetId`。需要完全重置独立引擎时先调用 `StyleEngine::clear()` |
| `replace_stylesheet`、`remove_stylesheet` | 用 `load_native_styles(program, id)` 替换指定层，`remove_styles(id)` 删除该层 |
| `DesktopApplicationBuilder::stylesheet`、`DesktopApplicationSources::stylesheet` | 构建器用 `native_styles(program)`，重载时填写 `sources.native_styles`。多次调用构建器按顺序合并数组 |
| `CssLoadOptions`、`CssLoadResult`、`CssDiagnostic`、`css_diagnostics` | 直接加载捕获 `std::exception`。应用构建或重载的样式编译错误检查 `InvalidNativeStyles`、`StyleLoad` 和 `error.message` |
| `emit_css`、`UtilityCompileResult::stylesheet`、`UtilityJit::stylesheet()`、`replace_native_tokens` | 用 `ensure_tokens` 追加或 `replace_tokens` 全量更新，读取 `active_tokens` 和 `missing_tokens`。独立引擎通过 `set_utilities(id, jit.catalog(), result.active_tokens)` 发布 |
| `utility_stylesheet_size()`、`cached_token_count()` | 监测 `active_utility_count()` 和 `utility_jit_revision()`，独立 JIT 提供 `active_token_count()` 和 `revision()` |

```cpp
const auto id = box.load_native_styles(R"([
  {"targets":[[{"id":"save"}]],"apply":"inline-flex rounded-md",
   "set":[["width","120px"],["transition","opacity 150ms linear"]]},
  {"targets":[[{"id":"save","state":["disabled"]}]],"set":[["opacity","0.5"]]}
])");
box.load_native_styles(R"([{"targets":[[{"id":"save"}]],"set":[["width","144px"]]}])", id);
box.remove_styles(id);
```

传入非零句柄会替换整层，保留在层叠中的次序。程序编译失败时旧层仍有效。
赋值使用 `[属性名, 字符串值]`，可加第三项 `true` 标记优先声明。属性值仍使用 CSS 单位、变量和过渡语法。
JSON 结构校验与属性值求值分开，旧加载器的严格模式和行列诊断已移除。

自定义 Tailwind 目录把 `selector` 改成 `target` 路径。用 `{"anchor":true}` 标记当前工具类，
用 `{"tag":"svg","via":"parent"}` 定位直接子节点。把 `media` 字符串拆为 `minWidth`、`dark` 等条件。
示例见[内置目录](../assets/utility_whitelist.json)、[移动端样式](../examples/mobile_patterns/styles/trip.css)
和[动画轨道](MOTION_DESIGN.md#当前代码可以做到什么)。Toad 负责驱动状态和完成事件。

## Element 访问与标识

`Element` 的布局已改变，所有依赖它的应用、控件和插件需要一起重新编译。

| 已移除的入口 | 迁移方式 |
| --- | --- |
| `tag()`、`set_tag()` | 创建时用 `box.create("button", "save")` 或 `Element{Symbol("button")}` 确定标签。通过 `tag_name()` 比较标签符号 |
| `id()`、继承的 `set_id()`、`set_element_id(Symbol)` | 用 `set_element_id("save")` 同步文本、符号和 Box 索引。清空时传入空字符串 |
| 公开的 `computed_style` 指针和 `style_` 字段 | 用 `const auto& style = element.computed_style()` 读取内嵌样式。用工具类、绑定、状态或原生样式层修改外观 |
| `dirty_style()`、`dirty_layout()`、`dirty_paint()` | 调用 `is_dirty(flag)`。三个标志依次为 `layout::DirtyFlags::Content`、`Layout`、`Visual` |

`element_id()` 返回用于快速筛选的 `Symbol`。不同文本可能得到相同符号，索引、日志、事件路由和无障碍属性使用
`element_id_text()`。引用随元素销毁而失效，若需跨更新比较值，应先复制所需字段。重命名后重新获取句柄。

```cpp
#include <gUIkits/core/box.h>

int main() {
  gUIkits::Box box(nullptr);
  auto* item = box.create("div", "card");
  box.set_root(item);
  box.set_viewport(320, 200);
  item->add_utility("rounded-md");
  box.update();
  const auto& style = item->computed_style();
  if (style.border_radius[0] <= 0) return 1;
  item->set_element_id("hero");
  if (box.get_by_id("hero") != item) return 2;
  return item->element_id_text() == "hero" ? 0 : 3;
}
```

## 控件部件尺寸

复选框、单选框、开关、滑块和进度条改用直接子部件的普通属性。默认主题和内置预设已迁移。
显式零尺寸有效。复选框、单选框和开关的内容测量也会使用对应部件的尺寸。
`RadioWidget` 改为持有三个子部件，使用它的 C++ 应用和插件需要重新编译。

| 控件 | 已删除的变量 | 设置位置 |
| --- | --- | --- |
| 复选框 | `--checkbox-size` | `part="box"` 的 `width`、`height` |
| 单选框 | `--radio-size` | `part="circle"` 的 `width`、`height`。`dot` 默认宽高各为外圈的一半 |
| 开关 | `--switch-thumb-size` | `part="thumb"` 的 `width`、`height`。`auto` 使用轨道高度减去 4px |
| 开关 | `--switch-width`、`--switch-height` | `part="track"` 的 `width`、`height` |
| 滑块 | `--track-height` | `part="track"` 和 `part="fill"` 的 `height` |
| 滑块 | `--thumb-size` | `part="thumb"` 的 `width`、`height` |
| 进度条 | `--progress-height` | `part="track"` 和 `part="fill"` 的 `height` |

## 控件颜色和边框

在宿主上使用 `accent-color` 可以统一选中色和填充色。需要定制单个部件时，使用下表的普通属性。
状态写在宿主上，`attrs` 中的 `part` 匹配其直接子部件。间距和过渡见[控件交互动画](#控件交互动画)。

| 控件 | 已删除的变量 | 设置位置 |
| --- | --- | --- |
| 复选框 | `--checkbox-bg`、`--checkbox-bg-checked` | `box` 的 `background-color`，后者匹配宿主的 `checked` 状态 |
| 复选框 | `--checkbox-border`、`--checkbox-radius`、`--checkbox-checkmark` | `box` 的 `border-color`、`border-radius` 和 `indicator` 的 `color` |
| 单选框 | `--radio-bg`、`--radio-bg-checked`、`--radio-border` | `circle` 的普通与选中 `background-color` 及 `border-color` |
| 单选框 | `--radio-dot` | `dot` 的 `background-color`。文字用 `label` 的 `color` |
| 开关 | `--switch-bg-off`、`--switch-bg-on`、`--switch-thumb` | `track` 的普通与选中 `background-color` 和 `thumb` 的 `background-color` |
| 滑块 | `--track-bg`、`--track-fill`、`--thumb-bg`、`--thumb-border` | `track`、`fill`、`thumb` 的 `background-color` 和 `thumb` 的 `border-color` |
| 进度条 | `--progress-bg`、`--progress-fill`、`--progress-border-radius` | `track`、`fill` 的 `background-color`，分别设置 `border-radius` |

以下规则将 `power` 开关的轨道设为 44 × 24，打开时变为绿色。Toad 只需更新选中状态。

```json
[
  {"targets":[[{"id":"power"},{"via":"parent","attrs":[["part","track"]]}]],
   "set":[["width","44px"],["height","24px"],["background-color","#64748b"]]},
  {"targets":[[{"id":"power","state":["checked"]},{"via":"parent","attrs":[["part","track"]]}]],
   "set":[["background-color","#16a34a"]]}
]
```

## 按钮与文本编辑控件

`ButtonWidget`、`InputWidget` 和 `TextAreaWidget` 已移除下表的专用样式变量。
`ComputedStyle` 和控件布局已有变更，应用、插件和自定义控件都需要重新编译。
宿主上的普通属性决定外观，部件规则可以覆盖对应内容。将原先写在容器上的变量改成指向具体控件的规则。
例如给表单里的输入框设置背景时，选择表单下的 `input`，保留容器本身的背景。

| 旧变量 | 现在的设置位置 |
| --- | --- |
| `--button-bg`、`--input-bg`、`--textarea-bg` | 宿主 `background-color` |
| `--button-bg-hover`、`--input-bg-hover`、`--button-bg-active` | 宿主 `hover`、`active` 状态的 `background-color`。需要两种反馈时分别定义 |
| `--button-border`、`--input-border`、`--textarea-border` | 宿主 `border-color` |
| `--button-border-focus`、`--input-border-focus`、`--textarea-border-focus` | 宿主 `focus` 状态的 `border-color`。键盘焦点可单独使用 `focus-visible` |
| `--button-border-width`、`--input-border-width`、`--button-radius`、`--input-radius` | 宿主 `border-width`、`border-radius`。显式 `0px` 有效 |
| `--button-font-size`、`--input-font-size`、`--input-padding-x` | 宿主 `font-size`、`padding-left` 和 `padding-right` |
| `--button-text`、`--button-icon-size`、`--loading-spinner-color` | 宿主 `color`。`label`、`icon`、`spinner` 可分别设置 `color`。用 `icon` 的 `width`、`height` 控制图标大小 |
| `--input-text`、`--textarea-text` | 宿主或 `text` 部件的 `color` |
| `--input-placeholder`、`--textarea-placeholder` | `placeholder` 部件的 `color` |
| `--input-cursor`、`--textarea-cursor` | 宿主 `caret-color` 或 `caret` 的 `background-color` |
| `--input-selection-bg`、`--textarea-selection-bg`、`--input-selection-color`、`--textarea-selection-color` | `selection-layer` 的 `background-color` 和 `color`，分别控制选区背景和选中文字 |
| `--input-error` | `text` 部件的 `text-decoration-color` 控制输入法错误下划线 |
| `--textarea-font-metrics` | 有渲染器时自动测量文本。无法测量时使用估算宽度 |

以下规则分别设置保存按钮的按下反馈、图标和搜索框的选区。按钮现在有 `ripple-layer`、`icon`、`label`、`spinner`
四个子部件，按名称访问，不依赖子节点顺序。图标默认绘制为 24 × 24，在加载时由 `spinner` 替代。

```json
[
  {"targets":[[{"id":"save"}]],"set":[["background-color","#2563eb"],["color","#ffffff"],["border-width","0px"]]},
  {"targets":[[{"id":"save","state":["active"]}]],"set":[["background-color","#1d4ed8"]]},
  {"targets":[[{"id":"save"},{"via":"parent","attrs":[["part","icon"]]}]],"set":[["width","20px"],["height","20px"]]},
  {"targets":[[{"id":"search"}]],"set":[["caret-color","#2563eb"],["padding-left","12px"],["padding-right","12px"]]},
  {"targets":[[{"id":"search"},{"via":"parent","attrs":[["part","selection-layer"]]}]],"set":[["background-color","#1e40af"],["color","#ffffff"]]}
]
```

可继续在 `var(...)` 中引用项目主题色。按钮按压和涟漪见[控件交互动画](#控件交互动画)。
自定义编辑控件调用
`resolve_editable_text_metrics(style, font_size, text_color, placeholder_color, line_height_multiplier)`，
直接传入两种计算后的颜色，删除原先的两个变量名参数。

### 下拉选择与步进器

`SelectWidget`、`DropdownWidget` 和 `StepperWidget` 已删除 20 个专用样式变量。
应用和插件需要重新编译。应用提供选项和数值范围，Toad 可以响应 `change`。控件设置 `data-state`、
`aria-expanded` 或 `aria-valuenow`，样式程序根据这些状态匹配部件。

| 旧变量 | 现在的设置位置 |
| --- | --- |
| `--select-bg`、`--select-border`、`--select-text` | 宿主 `background-color`、`border-color`、`color`。仅修改当前值时用 `label` 的 `color` |
| `--select-arrow` | `arrow` 的 `color`。`width` 和 `height` 控制箭头大小 |
| `--item-height` | `option` 的 `height`。要一起改变触发器高度，另设宿主 `height` |
| `--dropdown-bg`、`--dropdown-border`、`--dropdown-text` | `popup` 的 `background-color`、`border-color` 和 `option` 的 `color`。Dropdown 的触发器在宿主上单独设置 |
| `--dropdown-item-hover`、`--dropdown-item-selected` | `highlight`、`selection` 的 `background-color`。各自可设 `color`，禁用项使用 `disabled-option` |
| `--dropdown-max-height` | `popup` 的 `max-height`，使用长度值。`0px` 收起列表内容 |
| `--stepper-height`、`--stepper-button-width` | 宿主 `height`，`decrement` 与 `increment` 各自的 `width` |
| `--stepper-bg`、`--stepper-text`、`--stepper-border` | `value` 的 `background-color`、宿主 `color`、三个部件的 `border-color` |
| `--stepper-radius`、`--stepper-button-bg` | 两侧按钮的 `border-radius` 和 `background-color` |
| `--stepper-button-bg-hover`、`--stepper-disabled` | 按钮在 `hover` 状态的 `background-color` 和 `disabled` 状态的 `color` |

下拉列表只绘制可见行。`popup`、`option`、`highlight`、`selection` 和 `disabled-option`
是复用的样式部件，选项数量变化时不会增加子节点。`option` 控制统一行高、字体和水平内边距。
触发器与选项行高互相独立，滚轮和键盘选项定位都按行高计算。可滚动列表在松手时确认同一行上的点按。上下拖动会滚动列表并取消本次点选。

下面把触发器设为 48 px，列表最多显示三行。步进器让两侧按钮各占 44 px。
打开菜单时，`motion-progress` 决定列表显示的高度比例，`opacity` 控制透明度。
省略动画规则时列表直接打开。系统启用减少动态效果时，使用动画终值。

```json
[
  {"keyframes":"menu-reveal","tracks":{"motion-progress":[[0,0],[1,1]],"opacity":[[0,0.4],[1,1]]}},
  {"targets":[[{"id":"city"}],[{"id":"quantity"}]],"apply":"w-[180px] h-[48px]"},
  {"targets":[[{"id":"city"},{"via":"parent","attrs":[["part","option"]]}]],"set":[["height","40px"]]},
  {"targets":[[{"id":"city"},{"via":"parent","attrs":[["part","popup"]]}]],"set":[["max-height","120px"],["background-color","#ffffff"]]},
  {"targets":[[{"id":"city","attrs":[["data-state","open"]]},{"via":"parent","attrs":[["part","popup"]]}]],"set":[["animation","menu-reveal 150ms ease-out both"]]},
  {"targets":[[{"id":"quantity"},{"via":"parent","tag":"decrement"}],[{"id":"quantity"},{"via":"parent","tag":"increment"}]],"set":[["width","44px"]]}
]
```

步进器直接按按下位置判断加减，支持聚焦后按上下方向键。到达边界时，相应按钮进入
`disabled` 状态。调整上下限会立即修正当前值，只有值确实改变才触发回调与 `change`。
当设置的新下限超过上限时，上限同步提升。设置的新上限低于下限时，下限同步降低。

### 分页、头像、卡片、表格和选择器

本批删除 49 个专用变量，涉及八个控件。旧变量没有别名。重新编译应用和插件，
把原来写在容器上的控件变量改为匹配具体宿主或部件的规则。
共享的主题色（例如 `--card`、`--mobile-accent`）仍可用于 `var(...)`。
`part` 是控件子元素的属性。规则用 `via: parent` 和 `attrs` 匹配它。

#### 分页

| 旧变量 | 新设置 |
| --- | --- |
| `--pagination-size`、`--pagination-gap` | `page` 的 `width` 和 `height`，宿主的 `gap` 或 `column-gap` |
| `--pagination-radius`、`--pagination-border` | `page` 的 `border-radius` 和 `border-color`，`border-width: 0` 可关闭描边 |
| `--pagination-bg`、`--pagination-text` | `page` 的 `background-color` 和 `color` |
| `--pagination-bg-active`、`--pagination-text-active` | `current` 的 `background-color` 和 `color` |
| `--pagination-bg-hover`、`--pagination-disabled` | `highlight` 的 `background-color` 和 `disabled` 的 `color` |

`PaginationWidget` 另有 `previous`、`next` 和 `ellipsis` 三个部件。
按下即可翻页。聚焦后，左右方向键逐页移动，Home 和 End 跳到首页和末页。
`visible_pages` 是首尾之间最多显示的页数，最小为 1。总页数和当前页都从 1 开始。

#### 头像与卡片

| 旧变量 | 新设置 |
| --- | --- |
| `--avatar-size` | `face` 的 `width` 和 `height`。省略时使用宿主短边，图像与缩写随头像居中 |
| `--avatar-bg`、`--avatar-border`、`--avatar-border-width` | 宿主或 `face` 的 `background-color`、`border-color` 和 `border-width` |
| `--avatar-text` | 宿主或 `initials` 的 `color` |
| `--status-size` | `status` 的 `width` 和 `height` |
| `--status-online`、`--status-offline`、`--status-away`、`--status-busy` | 按宿主 `data-status` 的 `online`、`offline`、`away`、`busy` 设置 `status` 的 `background-color` |
| `--card-bg`、`--card-border`、`--card-border-width` | 宿主 `background-color`、`border-color` 和 `border-width` |
| `--card-padding`、`--card-radius` | 宿主 `padding` 和 `border-radius` |
| `--header-bg`、`--footer-bg`、`--subtitle-color` | `header`、`footer` 的 `background-color` 和 `subtitle` 的 `color` |

`AvatarWidget` 以 `face`、`image`、`initials`、`status` 的顺序绘制。有图片且后端支持对应格式时显示图片。
缺少图片时，从姓名的前两个单词各取一个完整字素。`CardWidget` 的 `header`、`footer` 高度可由样式覆盖，
`title` 和 `subtitle` 单独控制字体。应用插入的正文仍由应用管理。
旧尺寸包含描边时，给宿主设置 `box-sizing: border-box` 或使用 `box-border`，避免边框增加外部尺寸。

下例让分页按钮高 40 px，头像保持 48 px，在线状态使用绿色圆点。
表格的触摸命中和绘制共用表头高度与行高。

```json
[
  {"targets":[[{"id":"pages"}]],"apply":"w-[300px] h-[44px]","set":[["gap","4px"]]},
  {"targets":[[{"id":"pages"},{"via":"parent","attrs":[["part","page"]]}]],"set":[["width","36px"],["height","40px"],["border-radius","8px"]]},
  {"targets":[[{"id":"pages"},{"via":"parent","attrs":[["part","current"]]}]],"set":[["background-color","#2563eb"],["color","white"]]},
  {"targets":[[{"id":"person"}]],"apply":"w-[48px] h-[48px]"},
  {"targets":[[{"id":"person","attrs":[["data-status","online"]]},{"via":"parent","attrs":[["part","status"]]}]],"set":[["width","12px"],["background-color","#16a34a"]]},
  {"targets":[[{"id":"orders"}]],"apply":"w-[300px] h-[140px]"},
  {"targets":[[{"id":"orders"},{"via":"parent","attrs":[["part","header"]]}]],"set":[["height","36px"],["background-color","#e2e8f0"],["color","#334155"]]},
  {"targets":[[{"id":"orders"},{"via":"parent","attrs":[["part","row"]]}]],"set":[["height","44px"],["color","#111827"]]}
]
```

#### 表格与移动选择器

| 旧变量 | 新设置 |
| --- | --- |
| `--table-bg`、`--table-border`、`--table-text` | 表格宿主 `background-color`、`border-color`、`color`。正文可在 `row` 上单独设色 |
| `--table-header-bg`、`--table-header-text`、`--table-divider` | `header` 的 `background-color` 和 `color`，`divider` 的 `color` |
| `--table-selected`、`--table-hover`、`--table-stripe` | `selection`、`highlight`、`stripe` 的 `background-color` |
| `--table-accent`、`--table-muted` | `DataTableWidget` 的 `indicator` 和 `sort` 的 `color`，分别用于选中或聚焦标记和未激活的箭头、圆环 |
| `--command-bg`、`--command-muted` | `CommandPaletteWidget` 的 `field` 的 `background-color` 和 `hint` 的 `color` |
| `--command-accent`、`--command-selected` | `highlight` 的 `color` 和 `background-color` |
| `--range-accent`、`--range-on-accent`、`--range-fill` | `DateRangeWidget` 的 `endpoint` 的背景色和文字色，`range` 的 `background-color` |
| `--range-muted`、`--range-disabled` | `weekday` 和 `disabled-day` 的 `color` |
| `--picker-bg` | `ColorPickerWidget` 的宿主 `background-color` |

分页、表格、命令面板和日期范围使用固定数量的部件为重复内容提供样式。
这些部件带有 `hidden`，控件读取其计算样式后统一绘制可见项。不要把它们当作业务数据行。
`TableWidget` 和 `DataTableWidget` 都支持 `header` 与 `row` 的 `height`。
设为 `0px` 时对应区域不绘制，也不接受点按。移动示例可参考
[旅行页面的命令、日期和航班样式](../examples/mobile_patterns/styles/trip.css)。

### 切换组、徽标、文件选择与消息反馈

本批移除 23 个组件专用变量。旧变量没有别名。`Widget` 新增虚函数 `is_inert()`，
应用、插件和自定义控件需要用同一版 SDK 重新编译。自定义控件返回 `true` 时，
命中测试和 Tab 顺序会跳过该控件子树。宿主和祖先的 `inert` 属性仍由应用控制。
用标准属性设置宿主外观，用 `[part=…]` 设置局部样式。行为参数使用 XML 属性或 C++ 方法。

| 旧变量 | 新设置 |
| --- | --- |
| `--toggle-gap` | 宿主 `gap` 或 `column-gap`。间隙不会响应点击 |
| `--toggle-bg`、`--toggle-text`、`--toggle-border`、`--toggle-radius` | `item` 的 `background-color`、`color`、`border-color`、`border-radius` |
| `--toggle-bg-active`、`--toggle-text-active` | `selection` 的 `background-color`、`color`。另可用 `highlight`、`disabled` 覆盖交互状态 |
| `--badge-bg`、`--badge-text` | 宿主 `background-color`、`color`。默认胶囊形，可用 `border-radius` 调整。圆点模式用 `dot="true"` 或 `set_dot(true)` |
| `--drop-bg` | 宿主 `background-color`。按 `data-state` 的 `empty`、`dragging`、`ready`、`error` 切换 |
| `--drop-accent`、`--drop-icon-bg` | `icon` 的 `color`、`background-color` |
| `--drop-muted`、`--drop-error` | `hint`、`error` 的 `color`。`remove` 的 `width` 控制移除按钮点击范围，默认 48px |
| `--tooltip-bg`、`--tooltip-text`、`--tooltip-offset` | 宿主 `background-color`、`color`、`gap`。默认主题为 `tooltip` 标签设置 9px 间距 |
| `--tooltip-arrow` | `arrow` 的 `width` 和 `height` 分别表示底边长度和伸出距离，默认 12px 和 6px。任一设为 0px 即隐藏 |
| `--tooltip-delay` | `delay="500"` 或 `set_delay(500)`。单位为毫秒。锚点获得焦点或显式设置 `data-open="true"` 时立即显示 |
| `--toast-bg`、`--toast-text`、`--toast-action` | 宿主 `background-color`、`color` 和 `action` 的 `color`。`icon` 和 `close` 可分别设色 |
| `--toast-duration` | `duration="3000"` 或 `set_duration(3000)`。单位为毫秒，零表示常驻。`action` 和 `close` 的 `width` 同时控制绘制和点击范围 |

`toggle-group` 使用 Selection 组件组。`option` 由控件读取，不会成为布局子节点。
单选默认选中首个可用项，`selected` 可指定初值。多选设置 `multiple="true"`。
方向键跳过禁用项，多选时用空格或 Enter 切换。`on:change` 向 Toad 发送本次操作的
`event.value`，值为选项的 `value`。多选总数见 `data-selected-count`。
完整的脚本绑定示例见 [Toad 应用测试](../tests/application/test_toad_application.cpp)。

```xml
<ui name="Feedback">
  <main>
    <toggle-group id="view-toggle" tabindex="0">
      <option value="list" selected="true">List</option>
      <option value="grid">Grid</option>
    </toggle-group>
    <badge id="unread">3</badge>
    <dropzone id="proof" accept=".png,.jpg" max-bytes="5000000"/>
    <tooltip id="help" anchor="view-toggle" delay="240" side="bottom">Choose a view</tooltip>
    <toast id="result" type="success" duration="3200" action="Undo"/>
  </main>
</ui>
```

```json
[
  {"targets":[[{"id":"view-toggle"}]],"apply":"w-[240px] h-[44px]","set":[["gap","8px"]]},
  {"targets":[[{"id":"view-toggle"},{"via":"parent","attrs":[["part","item"]]}]],"set":[["border-radius","12px"],["border-width","0px"],["background-color","#e2e8f0"]]},
  {"targets":[[{"id":"view-toggle"},{"via":"parent","attrs":[["part","selection"]]}]],"set":[["background-color","#1d4ed8"],["color","#ffffff"]]},
  {"targets":[[{"id":"unread"}]],"apply":"w-[28px] h-[24px] rounded-full bg-[#dc2626] text-[#ffffff]"},
  {"targets":[[{"id":"proof"}]],"apply":"w-[288px] h-[80px] rounded-[16px] bg-[#eff6ff]"},
  {"targets":[[{"id":"proof"},{"via":"parent","attrs":[["part","error"]]}]],"set":[["color","#dc2626"]]},
  {"targets":[[{"id":"help"}]],"apply":"absolute w-[160px] h-[40px]","set":[["gap","10px"],["transition","opacity 120ms ease-out"]]},
  {"targets":[[{"id":"help"},{"via":"parent","attrs":[["part","arrow"]]}]],"set":[["width","14px"],["height","7px"]]},
  {"targets":[[{"id":"result"}]],"apply":"w-[288px] h-[48px] rounded-[18px]","set":[["background-color","#0f172a"],["color","#ffffff"]]},
  {"targets":[[{"id":"result"},{"via":"parent","attrs":[["part","action"]]}]],"set":[["width","72px"],["color","#93c5fd"]]}
]
```

默认主题为 `tooltip` 和 `toast` 标签提供 `opacity` 过渡。提示的 `delay` 控制打开前等待，
通知的 `duration` 控制自动关闭。二者都不包含 CSS 退场时长。关闭时 `data-state` 立即切换为
`closed`，Toast 清空绑定并释放焦点，退场画面不接收输入。CSS 过渡到零透明度时可保留退场画面。
若要立即移出布局，可以像[旅行示例](../examples/mobile_patterns/styles/trip.css)一样在关闭时设置
`display: none`。C++ 自建控件使用相应标签以匹配默认主题，使用 `div` 时请自行声明状态样式。

### 日历、选项卡、折叠面板、面包屑、分隔线和树

本批删除 25 个专用变量。使用新版 SDK 重编应用和插件。以下部件是控件拥有的样式节点，
带有 `hidden` 属性。读取当前页请用 `TabsWidget::get_tab_page`，不要依赖宿主的子节点下标。
`DividerWidget::Style` 和 `set_style` 已删除。横竖方向使用 XML 属性或 `set_orientation`。

下划线选项卡在窄屏上会按标题宽度分页。`TabsWidget::header_layout(element)`
返回与绘制、点击一致的布局。首个可见标签从 `inset` 开始，`widths` 按原始顺序排列，
不可见项宽度为零。`previous` 和 `next` 是左右翻页时会选中的可用项下标，
到达边界时为 `-1`。分段式和悬浮式选项卡仍然等宽。

| 删除的变量 | 新设置 |
| --- | --- |
| `--calendar-bg`、`--calendar-text`、`--calendar-muted` | 宿主 `background-color` 和 `color`，`weekday` 的 `color` 用于星期和箭头。`day` 可单独设置日期文字色 |
| `--calendar-selected`、`--calendar-selected-text` | `selection` 的 `background-color` 和 `color` |
| `--tabs-bg`、`--tabs-text`、`--tabs-active-text` | 宿主 `background-color`，`item` 和 `selection` 的 `color` |
| `--tabs-indicator` | `indicator` 的 `background-color`。下划线还支持 `height`。三种样式均支持 `border-radius` |
| `--accordion-bg`、`--accordion-text`、`--accordion-border` | `header` 的 `background-color`、宿主 `color` 和 `divider` 的 `color`。`header`、`panel`、`divider` 的 `height` 可独立设置 |
| `--breadcrumb-color`、`--breadcrumb-gap` | 宿主 `color`、`gap` 或 `column-gap`。分隔字符使用 `separator` 或 `set_separator` |
| `--breadcrumb-color-active`、`--breadcrumb-color-hover`、`--breadcrumb-separator-color` | `current`、`highlight` 和 `separator` 的 `color` |
| `--divider-color`、`--divider-thickness`、`--divider-style` | 宿主 `color`，`line` 的 `border-width` 和 `border-style`。可用 `border-color` 单独设置线条颜色。支持 `solid`、`dashed`、`dotted` 和 `none` |
| `--divider-orientation` | XML `orientation="horizontal"` 或 `orientation="vertical"` |
| `--tree-bg`、`--tree-text` | 宿主 `background-color` 和 `color`。`row` 的 `height` 控制行高，`arrow` 的 `width` 控制每层缩进 |
| `--tree-selected`、`--tree-hover` | `selection` 和 `highlight` 的 `background-color`，可单独覆盖 `color` |

`breadcrumb`、`tabs`、`accordion` 和 `calendar` 属于 Selection，`divider` 属于 Basic，
`tree` 属于 Collections。`crumb` 和 `tree-item` 是模型节点。树中每项需要唯一、非空的 `value`。
面包屑仅允许激活前面的路径，`on:submit` 将该项的 `value` 送入 Toad。
日期、树节点和折叠标题的 `on:change` 分别发送 `YYYY-MM-DD`、节点值和本次开关的分区标识。
折叠状态在宿主的 `data-expanded-count` 和 `data-expanded-id` 上读取，后者仅在展开一项时存在。

```xml
<ui name="Navigation">
  <main>
    <breadcrumb id="trail" separator="/">
      <crumb value="home">Home</crumb>
      <crumb value="library">Library</crumb>
    </breadcrumb>
    <divider id="rule" orientation="horizontal" label="Today"/>
    <tabs id="mode" variant="segmented">
      <tab id="recent" title="Recent"/>
      <tab id="saved" title="Saved"/>
    </tabs>
    <accordion id="folders">
      <accordion-item id="details" title="Details" content_height="64"/>
    </accordion>
    <tree id="files" value="guide">
      <tree-item value="docs" label="Docs" expanded="true">
        <tree-item value="guide" label="Guide"/>
      </tree-item>
    </tree>
    <calendar id="dates"/>
  </main>
</ui>
```

```json
[
  {"targets":[[{"id":"trail"}]],"apply":"w-[288px] h-[40px]","set":[["gap","6px"]]},
  {"targets":[[{"id":"trail"},{"via":"parent","attrs":[["part","current"]]}]],"set":[["color","#0f172a"]]},
  {"targets":[[{"id":"rule"}]],"apply":"w-[288px] h-[28px]"},
  {"targets":[[{"id":"rule"},{"via":"parent","attrs":[["part","line"]]}]],"set":[["border","2px dashed #94a3b8"]]},
  {"targets":[[{"id":"mode"}]],"apply":"w-[288px] h-[44px]"},
  {"targets":[[{"id":"mode"},{"via":"parent","attrs":[["part","indicator"]]}]],"set":[["background-color","#dbeafe"],["transition","motion-progress 160ms ease-out"]]},
  {"targets":[[{"id":"folders"}]],"apply":"w-[288px] h-[108px]"},
  {"targets":[[{"id":"folders"},{"via":"parent","attrs":[["part","panel"]]}]],"set":[["background-color","#f1f5f9"],["transition","motion-progress 200ms linear"]]},
  {"targets":[[{"id":"files"}]],"apply":"w-[288px] h-[80px]"},
  {"targets":[[{"id":"files"},{"via":"parent","attrs":[["part","row"]]}]],"set":[["height","40px"]]},
  {"targets":[[{"id":"dates"}]],"apply":"w-[288px] h-[280px]"},
  {"targets":[[{"id":"dates"},{"via":"parent","attrs":[["part","selection"]]}]],"set":[["background-color","#1d4ed8"],["color","#ffffff"]]}
]
```

`indicator` 和 `panel` 使用 `transition` 中 `motion-progress` 的时长、延时与缓动。
控件提供起点和目标几何，Motion 按 Box 时钟计算进度。默认主题分别使用 180ms 和 220ms。
用 `transition: none` 关闭过渡。减少动态效果时直接到达目标。折叠项可以同时展开，
每一项保留独立进度。`content_height` 设置展开空间，当前折叠控件只绘制标题和面板背景，
不会加载任意内容子树。

## 控件交互动画

应用和插件需要用新头文件重新编译。`ComputedStyle::accent_color` 是可继承的可选颜色。
`accent-color: auto` 清除继承的强调色。默认主题和组件主题用 `AccentColor`
读取当前强调色，没有强调色时保留前一条背景色声明。应用可以直接覆盖部件背景色。

| 删除的键 | 迁移方式 |
| --- | --- |
| `--accent-color` | 设置标准属性 `accent-color`。选择控件的选中背景、滑块和进度条的填充色都可继承它 |
| `--label-spacing` | 在 `checkbox`、`radio`、`switch` 宿主上设置 `gap`，默认 8px |
| `--hover-scale`、`--active-scale` | 在按钮宿主的 `hover`、`active` 状态上设置 `transform: scale(...)`。默认不缩放 |
| `--ripple`、`--ripple-color` | 在 `ripple-layer` 上设置 `transition: motion-progress 300ms ease-out` 和 `color`。省略过渡或设置 `none` 关闭涟漪 |
| `--transition-duration` | 按钮宿主和滑块 `thumb` 使用 `transition: transform …`。复选框 `indicator`、单选框 `dot`、开关 `thumb` 使用 `transition: motion-progress …` |
| `--show-value` | 滑块 `value` 部件默认 `display: none`。设置 `display: block` 常显，或只在宿主具有 `data-dragging` 时显示 |
| `--indeterminate-animation-duration` | 在 `progress` 的 `indeterminate` 状态下对 `fill` 设置 `animation`。通过 `motion-progress` 关键帧控制往返位置 |

以下示例需要 Basic 和 Selection 两组组件。默认主题在选中时将进度设为 1，取消选中后回到 0。
Toad 只需更新选中、加载和业务进度。原生层负责命中测试、捕获指针和记录每次涟漪的起点。
按钮的 `spinner` 和独立的 `spinner` 使用同一组默认关键帧。

```xml
<ui name="Interaction">
  <main id="settings">
    <checkbox id="alerts">Alerts</checkbox>
    <radio id="daily" group="schedule">Daily</radio>
    <switch id="sync">Sync</switch>
    <slider id="level" min="0" max="100" value="25" aria-label="Volume"/>
    <progress id="transfer" value="40" aria-label="Upload"/>
    <button id="apply">Apply</button>
  </main>
</ui>
```

```json
[
  {"keyframes":"transfer-sweep","tracks":{"motion-progress":[[0,0],[0.5,1],[1,0]]}},
  {"targets":[[{"id":"settings"}]],"apply":"flex flex-col w-full h-full","set":[["accent-color","#2563eb"]]},
  {"targets":[[{"id":"alerts"}],[{"id":"daily"}],[{"id":"sync"}]],"apply":"w-[240px] h-[44px]","set":[["gap","10px"]]},
  {"targets":[[{"id":"alerts"},{"via":"parent","attrs":[["part","indicator"]]}],[{"id":"daily"},{"via":"parent","attrs":[["part","dot"]]}],[{"id":"sync"},{"via":"parent","attrs":[["part","thumb"]]}]],"set":[["transition","motion-progress 160ms linear"]]},
  {"targets":[[{"id":"level"}]],"apply":"w-[240px] h-[60px]"},
  {"targets":[[{"id":"level"},{"via":"parent","attrs":[["part","thumb"]]}]],"set":[["transition","transform 120ms ease-out"]]},
  {"targets":[[{"id":"level","attrs":[["data-dragging",""]]},{"via":"parent","attrs":[["part","value"]]}]],"set":[["display","block"]]},
  {"targets":[[{"id":"transfer"}]],"apply":"w-[240px] h-[24px]"},
  {"targets":[[{"id":"transfer","state":["indeterminate"]},{"via":"parent","attrs":[["part","fill"]]}]],"set":[["animation","transfer-sweep 1s linear infinite"]]},
  {"targets":[[{"id":"apply"}]],"apply":"w-[160px] h-[44px]","set":[["transition","transform 120ms ease-out"]]},
  {"targets":[[{"id":"apply","state":["active"]}]],"set":[["transform","scale(0.96)"]]},
  {"targets":[[{"id":"apply"},{"via":"parent","attrs":[["part","ripple-layer"]]}]],"set":[["color","#ffffff80"],["transition","motion-progress 300ms ease-out"]]}
]
```

直接使用 C++ 时，修改状态后先调用 `box.update()` 提交目标样式，再用
`box.update_time(delta_ms)` 和 `box.update()` 推进并呈现下一帧。
系统要求减少动态效果时，选中状态直接到达目标，涟漪跳过，未确定进度的填充段静止在中间。

## 移动控件、弹窗与加载动画

这批改动需要重新编译应用与插件。`Widget` 增加了可选的 `preferred_auto_height`，
布局在测量子树之前读取它。普通叶子继续使用 `measure_intrinsic_size`。
注册时，`input-otp` 和 `spinner` 属于 Basic，`carousel` 和 `sortable-list` 属于 Collections，
`bottom-sheet` 和 `modal` 属于 Feedback。轮播示例还使用 Content 组的 `image`。

| 已删除的键 | 新写法 |
| --- | --- |
| `--carousel-indicators`、`--carousel-indicator-position` | `indicators` 用 `height: 0px` 隐藏整条指示器，`top` 用逻辑像素指定上边缘。省略时中心在图高的 90%。`gap` 控制点间距，`dot` 和 `current` 分别设置尺寸、圆角和背景 |
| `--sheet-height` | 删除宿主的高度绑定，保留底部定位和 `width: 100%`。自动高度取当前吸附或拖动位置，显式 CSS 高度优先。`handle` 支持宽高、圆角与背景 |
| `--otp-gap`、`--otp-bg`、`--otp-border` | 宿主 `gap` 和 `cell` 的 `background-color`、`border-color`。光标、点击和绘制共用槽位间距 |
| `--otp-accent`、`--otp-selection` | `focus` 的 `border-color` 和 `selection` 的 `background-color`。`caret` 可单独设置 `width` 和 `background-color` |
| `--sort-row-bg`、`--sort-active-bg`、`--sort-accent` | `row` 和 `active` 的背景、`ordinal` 的 `color`。`active` 边框与 `grip` 颜色可以独立指定 |
| `--modal-width`、`--modal-height`、`--modal-bg`、`--modal-text` | `panel` 的 `width`、`height`、`background-color` 和 `color`。尺寸用逻辑像素，最大为宿主尺寸。`backdrop` 控制遮罩，`close` 和 `divider` 支持 `color` 和 `border-width` |
| `--spinner-color`、`--spinner-track`、`--spinner-stroke` | 宿主的 `color` 和 `track` 的 `color`、`border-width`。宿主宽高决定整体大小 |
| `--spinner-speed` | 在 `data-state="spinning"` 的规则中设置 `animation`，关键帧驱动 `motion-progress`。`variant` 可选 `ring`、`dots` 或 `bars` |

```xml
<ui name="MobileControls">
  <main id="screen">
    <carousel id="photos">
      <image src="lake.jpg"/>
      <image src="hill.jpg"/>
    </carousel>
    <bottom-sheet id="sheet" snap-points="25%,50%,90%">
      <input-otp id="code" length="4" value="12"/>
      <sortable-list id="stops">Lake
Hill</sortable-list>
      <spinner id="busy" variant="bars"/>
    </bottom-sheet>
    <modal id="confirm" title="Route">Save route?</modal>
  </main>
</ui>
```

```json
[
  {"keyframes":"route-loading","tracks":{"motion-progress":[[0,0],[1,1]]}},
  {"targets":[[{"id":"screen"}]],"apply":"relative w-full h-full"},
  {"targets":[[{"id":"photos"}]],"apply":"absolute left-0 top-0 w-full h-[50%]"},
  {"targets":[[{"id":"photos"},{"via":"parent","attrs":[["part","current"]]}]],"set":[["width","18px"],["background-color","#ffffff"]]},
  {"targets":[[{"id":"sheet"}]],"apply":"absolute left-0 bottom-0 w-full overflow-hidden bg-[#ffffff]"},
  {"targets":[[{"id":"sheet"},{"via":"parent","attrs":[["part","handle"]]}]],"set":[["width","42px"],["background-color","#94a3b8"]]},
  {"targets":[[{"id":"code"}]],"apply":"absolute left-[24px] top-[48px] w-[192px] h-[48px]","set":[["gap","8px"]]},
  {"targets":[[{"id":"code"},{"via":"parent","attrs":[["part","focus"]]}]],"set":[["border-color","#2563eb"]]},
  {"targets":[[{"id":"stops"}]],"apply":"absolute left-[24px] top-[116px] w-[288px] h-[104px]"},
  {"targets":[[{"id":"stops"},{"via":"parent","attrs":[["part","active"]]}]],"set":[["background-color","#dbeafe"]]},
  {"targets":[[{"id":"busy"}]],"apply":"absolute right-[24px] top-[60px] w-[24px] h-[24px]","set":[["color","#2563eb"]]},
  {"targets":[[{"id":"busy","attrs":[["data-state","spinning"]]}]],"set":[["animation","route-loading 800ms linear infinite"]]},
  {"targets":[[{"id":"confirm"}]],"apply":"absolute left-0 top-0 w-full h-full"},
  {"targets":[[{"id":"confirm"},{"via":"parent","attrs":[["part","panel"]]}]],"set":[["width","288px"],["height","160px"],["transition","motion-progress 160ms ease-out"]]}
]
```

示例图片路径由应用提供。面板的 `data-index` 表示松手后选定的目标，
`data-nearest-index` 表示当前高度最接近的吸附点。需要连续进度时让关联元素使用
`data-motion-source="sheet"`。弹窗默认过渡为 180ms，关闭时立即退出命中测试，
退场仍可继续绘制。`transition: none` 或系统减少动态效果设置可以跳过过渡。
Spinner 默认每秒一圈。把动画规则限定在运行状态，`stop()` 后即可释放时钟。
Toad 负责提交、验证等业务事件，动画节奏由样式控制。

## 文本编辑、图片与文字排版样式

本批移除 31 个文本编辑、图片与文字排版的内部桥接变量，全部改为 `ComputedStyle` 上的类型化字段。
`ComputedStyle` 内存布局已变更，应用、插件和自定义控件需要用同一版头文件重新编译。
自定义控件做文本绘制缓存时可配合 `ComputedStyle::text_style_signature()`。

| 已删除的内部变量 | 标准样式与 `ComputedStyle` 字段 |
| --- | --- |
| `--caret-color` | 标准属性 `caret-color`（可继承，`auto` 清除），字段 `caret_color`。也可直接设置 `caret` 部件的 `background-color` |
| `--placeholder-color` | `part: "placeholder"` 伪元素或 `placeholder` 子部件的 `color`，字段 `placeholder_color` |
| `--selection-bg`、`--selection-color` | `part: "selection"` 伪元素或 `selection-layer` 子部件的 `background-color` 和 `color`，字段 `selection_background_color`、`selection_color` |
| `--object-fit`、`--object-position` | 标准属性 `object-fit`（支持 `contain`、`cover`、`fill`、`none`、`scale-down`）与 `object-position`，字段 `object_fit`、`object_position` |
| `--line-height`、`--vertical-align`、`--text-align-last`、`--font-variant-numeric` | 对应标准 CSS 属性，字段 `line_height`、`vertical_align`、`text_align_last`、`tabular_nums` |
| `--text-decoration`、`--text-decoration-color`、`--text-decoration-style`、`--text-decoration-thickness`、`--text-underline-offset` | 对应标准 CSS 属性，字段 `text_decoration`（含 `lines`、`color`、`style`、`thickness`、`underline_offset`） |
| `--white-space`、`--text-wrap`、`--text-wrap-mode`、`--overflow-wrap`、`--word-break`、`--text-overflow`、`--max-lines`、`--line-clamp` | 对应标准 CSS 属性及 `-webkit-line-clamp`，字段 `white_space`、`text_wrap_mode`、`overflow_wrap`、`word_break`、`text_overflow`、`line_clamp` |
| `--direction`、`--unicode-bidi`、`--text-align`、`--text-transform`、`--letter-spacing`、`--word-spacing`、`--text-indent`、`--tab-size` | 移除向 `variables` 的冗余副本，直接读取 `ComputedStyle` 上已有的同名字段 |

`placeholder` 与 `selection` 伪元素声明改为在层叠阶段求值，现在可以直接引用 `var(...)` 与 `currentColor`。
直接对 `placeholder`、`selection-layer`、`caret` 部件声明的样式仍优先于宿主伪元素和 `caret-color`。

```json
[
  {"targets":[[{"id":"editor"}]],"set":[["caret-color","#2563eb"],["line-height","1.6"]]},
  {"targets":[[{"id":"editor","part":"placeholder"}]],"set":[["color","var(--muted-foreground)"]]},
  {"targets":[[{"id":"editor","part":"selection"}]],"set":[["background-color","var(--primary)"],["color","var(--primary-foreground)"]]},
  {"targets":[[{"id":"cover"}]],"set":[["object-fit","cover"],["object-position","center 38%"]]},
  {"targets":[[{"id":"summary"}]],"set":[["white-space","nowrap"],["text-overflow","ellipsis"],["text-decoration","underline dashed #2563eb 2px"]]}
]
```

## 视觉裁剪、宿主策略与滚动样式

本批移除 21 个视觉效果、宿主交互、滚动揭示与滚动条内部映射变量，统一改为 `ComputedStyle` 上的显式字段。
`ComputedStyle` 内存布局已变更，应用、插件和自定义控件需要重新编译。

| 已删除的内部变量 | 标准样式与 `ComputedStyle` 字段 |
| --- | --- |
| `--clip-path` | 标准属性 `clip-path`（非继承），字段 `clip_path` |
| `--filter-blur`、`--backdrop-blur` | 标准属性 `filter: blur(...)` 与 `backdrop-filter` / `-webkit-backdrop-filter`（非继承），字段 `filter_blur`、`backdrop_blur` |
| `--background-clip` | 标准属性 `background-clip` 与 `background` 简写，字段 `background_clip`、`background.clip` |
| `--cursor`、`--user-select`、`--color-scheme` | 标准属性 `cursor`、`user-select` / `-webkit-user-select`、`color-scheme` / `-webkit-color-scheme`（可继承），字段 `cursor`、`user_select`、`color_scheme` |
| `--appearance`、`--touch-action` | 标准属性 `appearance` / `-webkit-appearance`、`touch-action`（非继承），字段 `appearance`、`touch_action` |
| `--scroll-padding-top` / `-right` / `-bottom` / `-left` | 标准属性 `scroll-padding` 及物理/逻辑长写，字段 `scroll_padding[4]`（顺序：上、右、下、左） |
| `--scroll-margin-top` / `-right` / `-bottom` / `-left` | 标准属性 `scroll-margin` 及物理/逻辑长写，字段 `scroll_margin[4]`（顺序：上、右、下、左） |
| `--scrollbar-width`、`--listview-scrollbar-width`、`--scrollbar-thumb`、`--scrollbar-bg` | 标准属性 `scrollbar-width`（`auto`/`thin`/`none` 或长度）与 `scrollbar-color`（`<thumb> <track>` 或 `auto`，可继承），字段 `scrollbar_width`、`scrollbar_thumb_color`、`scrollbar_track_color` |

[host_bridge.h](../include/gUIkits/host_bridge.h) 与默认主题已改用标准 `color-scheme` 和上述字段，
不再依赖 `--color-scheme` 等桥接变量。

## 布局、网格、容器查询与指针事件样式

本批移除 `ComputedStyle::variables` 中剩余的全部 29 个非自定义（非 `--*`）标准 CSS 属性投影，
统一收敛到 `ComputedStyle` / `LayoutStyle` 的类型化字段，并移除 `StyleEngine` 中的非继承属性投影特判表。
`ComputedStyle` 内存布局已变更，应用、插件和自定义控件需要重新编译。

| 已移除的 `variables` 键 | `ComputedStyle` / `LayoutStyle` 类型化字段 |
| --- | --- |
| `aspect-ratio`、`min-width`、`max-width`、`min-height`、`max-height`、`row-gap`、`column-gap` | `layout.has_aspect_ratio` / `layout.aspect_ratio`、`layout.min_width` / `max_width` / `min_height` / `max_height`、`layout.row_gap` / `column_gap`（含逻辑属性 `min/max-inline-size`、`min/max-block-size`） |
| `flex-grow`、`flex-shrink`、`flex-basis`、`flex-wrap` | `layout.has_flex_grow` / `flex_grow`、`layout.has_flex_shrink` / `flex_shrink`、`layout.has_flex_basis` / `flex_basis_auto` / `flex_basis`、`layout.has_flex_wrap` / `flex_wrap` |
| `justify-content`、`align-items`、`align-content`、`justify-items`、`align-self`、`justify-self` | `justify_content`、`align_items`、`layout.align_content`、`layout.justify_items`、`layout.has_align_self` / `align_self`、`layout.has_justify_self` / `justify_self`（同步支持 `place-content` / `place-items` / `place-self`） |
| `grid-template-columns`、`grid-template-rows`、`grid-template-areas`、`grid-auto-flow`、`grid-auto-columns`、`grid-auto-rows`、`grid-column`、`grid-row`、`grid-area` | `layout.grid_template_columns` / `grid_template_rows` / `grid_template_areas`、`layout.grid_auto_flow`（`GridAutoFlow` 枚举）、`layout.grid_auto_columns` / `grid_auto_rows`、`layout.grid_column` / `grid_row` / `grid_area` |
| `container-type`、`container-name` | `container_type`（`ContainerType` 枚举）、`container_names`（非继承） |
| `pointer-events` | `pointer_events`（`PointerEvents::Auto` / `PointerEvents::None`，可继承） |

外部代码如需检查上述布局或交互属性，请直接读取 `ComputedStyle` / `LayoutStyle` 字段，
不要再通过 `get_variable("flex-grow")`、`get_variable("pointer-events")` 等方式查询 `variables`。

## 伪元素、旧颜色别名与复合控件宿主桥接

本批移除剩余的内部桥接变量：`--before-*` / `--after-*` 伪元素变量、`--bg` / `--text-color` 旧颜色别名以及 `--host-control-*` 复合控件宿主投影。
至此 `StyleEngine` 不再向 `ComputedStyle::variables` 写入任何内部投影变量，`variables` 仅保留样式表与元素声明的自定义变量（`--*`）。
`ComputedStyle` 内存布局已变更，应用、插件和自定义控件需要重新编译。

| 已移除的内部变量 | 标准写法与 `ComputedStyle` 字段 |
| --- | --- |
| `--before-*`、`--after-*`（`content`、`display`、`color`、`background(-color)`、`border(-color/-width/-radius)`、`opacity`、`width`、`height`、`top/right/bottom/left`、`inset`、`font-size`） | 改用标准伪元素目标 `"part": "before"` / `"part": "after"`（或 `::before` / `::after`）声明标准 CSS 属性；字段 `before_pseudo` / `after_pseudo`（`std::optional<PseudoElementStyle>`，非继承）。颜色属性现支持直接求值 `var(...)` 与 `currentColor`，`content: "none"` 可禁用伪元素 |
| `--bg`、`--text-color` | 改用标准 `background-color` 与 `color`（仍可通过 `var(--your-token)` 引用自定义颜色变量），字段 `background_color`、`text_color` |
| `--host-control-background`、`--host-control-border-color`、`--host-control-border-width`、`--host-control-border-radius` | 无需在样式中引用这些内部变量；在 `checkbox` / `radio` / `switch` 宿主上声明的标准 `background-color`、`border-*` 会由 `StyleEngine` 直接桥接到默认子部件（`box` / `circle` / `track`），且显式子部件样式与 `:checked` 下的 `accent-color` 仍保持原有优先级 |

## 原生 Tailwind 编译器与类型化样式层（彻底移除 `*.styles.json`）

框架已补齐原生 Tailwind 工具类编译器，并彻底删除仓库内全部 `*.styles.json` 文件、`style_preset.h.in` 模板与 JSON 样式加载接口。应用样式可由 XML utility class 或具体 `.css` 文件提供；`DesktopApplicationBuilder::css_entry()` 将 `.css` 交给有界 `compile_css_style_layer()` 前端编译为 `StyleLayerSpec`，不会把 CSS 文本或 parser tree 带入布局与渲染阶段。
`StyleEngine`、`Box`、`DesktopApplicationBuilder`、`DesktopApplicationSources` 与 `CompiledUiProgram` 继续只接收类型化 style layer，应用、插件和自定义控件需要重新编译。

### 1. 原生 Tailwind 工具类编译器（默认启用）

`builtin_utility_catalog()` 默认开启原生编译器（`UtilityCatalog::native_only()` 亦可供无白名单场景使用），直接将标准 Tailwind 工具类编译为 `CompiledUtilityRule` 并注入 `StyleEngine`（无 CSS 文本生成）：

- 支持任意值 `[...]`（`w-[240px]`、`bg-[#1e293b]`、`bg-[var(--brand)]`、`grid-cols-[1fr_2fr]`）与 `(--var)` 简写、负值（`-mt-2`、`-translate-x-4`）、`!important`（前/后置 `!`）、完整 22 色系 × 11 色阶调色板与 `/opacity` 透明度修饰符。
- 支持状态变体（`hover:`、`focus:`、`focus-visible:`、`active:`、`disabled:`、`checked:`、`data-[...]:`、`aria-*:`、`group-*:`）、响应式与容器查询（`sm:`..`2xl:`、`max-*:`、`min-h-[...]:`、`max-h-[...]:`、`@sm:`、`@[300px]/card:`）、暗色/无障碍/方向（`dark:`、`motion-reduce:`、`rtl:`、`ltr:`）、伪元素（`before:`、`after:`、`placeholder:`、`selection:`）以及 gUIkits 控件子部件（`part-[track]:`、`checked:part-[track]:bg-emerald-500`）。

### 2. 类型化 C++ 样式层（`<gUIkits/style_program.h>`）与 XML 声明式 `<theme>` / `<keyframes>`

DaisyUI、shadcn、Mobile UI 使用 [Presets 模块](../modules/presets/)。
分别包含 `<gUIkits/presets/daisyui.h>`、`<gUIkits/presets/shadcn.h>` 或 `<gUIkits/presets/mobile_ui.h>`。
使用这些预设的应用需要添加 `gUIkits_presets` 依赖并重新编译、链接。只使用默认主题的应用无需改动。

全部 18 个历史 `*.styles.json` 与 JSON 解析入口已删除，统一改用类型化 C++ `StyleLayerSpec` 或 XML `<theme>` / `<keyframes>`：

| 已删除的旧文件 / 接口 | 当前替代方案 |
| --- | --- |
| `StyleEngine::load_native_styles`、`Box::load_native_styles` | 改用 `StyleEngine::load_style_layer(spec, id)`、`Box::load_style_layer(spec, id)` |
| `DesktopApplicationBuilder::native_styles`、`DesktopApplicationSources::native_styles` | 改用 `DesktopApplicationBuilder::style_layer(spec)`、`DesktopApplicationSources::style_layers`（重载 `reload(...)` 参数不再包含 `native_styles` 字符串字段） |
| `assets/default_theme.styles.json`、`default_theme_styles()` | 内置编译期类型化预设 `src/style/default_theme.cpp`（`Box` 自动加载，零 JSON 解析） |
| `assets/mobile_ui/{themes,components}.styles.json`、`mobile_ui_styles()` | 包含 `<gUIkits/presets/mobile_ui.h>`，调用 `mobile_ui_style_layer()` |
| `assets/shadcn/{themes,components}.styles.json`、`shadcn_styles()` | 包含 `<gUIkits/presets/shadcn.h>`，调用 `shadcn_style_layer()` |
| `assets/daisyui/themes.styles.json`、`assets/daisy_components.styles.json`、`daisyui_styles()` | 包含 `<gUIkits/presets/daisyui.h>`，调用 `daisyui_style_layer()` |
| `src/style_preset.h.in` 及各示例目录的旧 JSON / C++ 样式文件 | 应用改为 XML + 具体 `.css`，通过 `compile_css_style_layer()` 编译；框架内建且无需外部覆写的 preset 可继续使用类型化 C++ `StyleLayerSpec` |
| 外部 JSON 定义主题变量与关键帧 | XML `<ui>` 根下可直接声明 `<theme>`（`<var name="--..." value="..."/>` / `<set property="..." value="..."/>`）与 `<keyframes name="..."><track property="..."><stop offset="..." value="..."/></track></keyframes>`，`UiDocumentInstantiator` 挂载根文档时自动安装 |

```cpp
#include <gUIkits/application/application.h>
#include <gUIkits/presets/mobile_ui.h>
#include <gUIkits/style_program.h>

gUIkits::StyleLayerSpec app_styles() {
  using namespace gUIkits::style;
  gUIkits::StyleLayerSpec layer;
  layer.keyframe("fade-in", {{"opacity", {{0.0f, 0.0}, {1.0f, 1.0}}}});
  layer.rule({id("card")})
      .apply("rounded-xl p-4")
      .set({{"background-color", "var(--mobile-surface)"},
            {"animation", "fade-in 180ms ease-out both"}});
  return layer;
}
```

## Android 返回手势

[BackGesture.Handler](../modules/mobile/android/java/org/guikits/mobile/BackGesture.java) 已删除
`onBack(int, float)`、阶段常量以及起始事件的默认转发。原来传入 lambda 的宿主要实现全部四个回调。

| 回调 | 宿主处理 |
| --- | --- |
| `onBackStarted(float progress, boolean fromRight)` | 按起始边缘和初始进度开始预览。`fromRight` 为真表示右侧 |
| `onBackProgressed(float progress)` | 用系统进度更新已开始的预览 |
| `onBackCancelled()` | 恢复原画面，保留导航栈和阅读位置 |
| `onBackInvoked()` | 确认一次。按键返回可跳过预览直接确认，无需再次判断距离 |

仅在前台有可关闭内容时启用。离开前台或销毁绘图表面前，宿主应取消现有预览并调用 `setEnabled(false)`。
Android 13 只发送确认回调，更早版本继续使用系统的 `onBackPressed()`。
完整接入见 [PatternsActivity](../examples/mobile_patterns/src/main/java/org/guikits/patterns/PatternsActivity.java)。

## 设备接口

设备接口单独迁移。[旧移动媒体别名](../modules/media/README.md)中的
`mobile::AudioRecorder`、`mobile::AudioPlayer` 和 `mobile::VideoCapture` 分别改用
`media::AudioInput`、`media::AudioOutput` 和 `media::Camera`。平台权限、编解码及设备实现继续按需选择。
这里的删除范围是 gUIkits 的应用入口，不修改外部 Toad Host ABI、操作系统接口或媒体库自身的协议。

## 动画代码怎么迁

| 旧代码负责的工作 | 迁入位置 | 迁移检查 |
| --- | --- | --- |
| 每帧更新透明度、位移、延迟和错峰 | 样式中的 transition、命名关键帧和分步播放组 | 保持开始、打断、最终画面和减少动态效果的结果 |
| 定时隐藏面板、退出后跳转 | Toad 更新状态，XML 绑定播放标识，完成事件收尾 | 取消不提交，完成只提交一次。关闭时焦点和点击不能落到下面一层 |
| 以手指距离直接修改多个子视图 | 手势代码发布一个归一化进度，样式分别映射各条轨道 | 拖动反向和回弹接管不跳变。松手后才需要连续回弹帧 |
| 硬编码的弹簧频率与阻尼 | 样式设置 `--spring-frequency`、`--spring-damping`，组件在变更目标时读取 | 首次迁移保留原视觉参数。例如排序当前使用 32 和 1，直接采用全局默认值会改变手感 |
| 数字字形、排序落点、地图投影、惯性边界 | 组件或应用的原生算法 | 保持测量、精度、命中和键盘行为。脚本只处理语义事件 |
| 倒计时、上传字节数、播放位置 | 业务数据源或媒体服务 | 暂停动画、后台恢复或减少动态效果均不改变业务结果 |

宿主每个显示帧推进一次 UI 时钟。滚动和手势可以在同一帧内更新多次，呈现读取最新采样。
普通拖动用 `SwipeProgress::release` 判断距离和速度，已知系统结果时用 `settle`。应用只在需要时
请求下一帧。完整例子见[旅行手册](MOTION_DESIGN.md#侧滑返回与可取消的交互转场)。

## 各应用独立验收

以下测试名称来自当前清单，供应用维护者定位用例。迁移后保留相同行为覆盖。

| 应用 | 首先检查 | 验收 |
| --- | --- | --- |
| [Pocket UI](../examples/mobile_patterns/module.json) | `gallery.h`、`details.h`、`android_host.cpp`、自定义标签注册与嵌入资源 | `test_mobile_patterns`，检查首帧、手册左右返回、取消恢复、焦点和空闲停帧 |
| [Telemoji](../examples/telemoji/module.json) | `app.cpp` 的时钟与弹簧、`view.h` 的面板与惯性、`chat.h` 的导航、Android 返回回调 | `test_guikits_telemoji_smoke`，检查聊天进退、选择优先级、键盘与手势中断 |
| [Pocket Notes](../examples/android_notes/module.json) | `notes_screen.h` 的帧时钟、惯性及 Markdown 组件依赖 | `test_pocket_notes_markdown`，检查长文滚动、编辑、恢复与边界停止 |
| [daisy](../examples/daisy_gallery/module.json) 和 [shadcn](../examples/shadcn_gallery/module.json) | 工具类目录、预设、组件组和资源生成 | `test_guikits_daisy_gallery`、`test_shadcn_gallery`，检查主题、交互状态和键盘操作 |

## 框架交付验收

- 检查构建配置阶段的依赖。[Toad](../../tools/slates/Dependencies.json) 和 [gCanvas](../../tools/slates/GCanvas.json) 已改为按目标导入。在桌面工具链上不提供这些 SDK，检查 Core 与纯 C++ 应用能独立配置。
- 用安装后的 SDK 在仓库外构建只有核心的程序。普通元素、文本、布局和动效可以运行，未注册的控件标签给出诊断。链接依赖中没有具体组件、Toad、窗口和设备实现。
- 用同一核心分别构建带组件的纯 C++ 程序和带 Toad 的程序。两者共享同一份属性定义、事件语义和动效采样。
- 检查安装清单与导出符号。旧头、旧目标、旧样式开关和旧管理器入口均不存在。用只包含新 SDK 的环境确认旧示例片段无法通过旧入口编译。
- 分开运行核心、组件、脚本适配和各宿主测试。覆盖键盘激活、绑定回写、卸载时的引用检查、回调失效、动画取消、末帧呈现和停止请求帧。应用升级不作为核心测试的前置步骤。

在 Windows 仓库根目录可以分别运行以下检查。前两项只需要基础工具链、通用依赖与测试库。

```powershell
slate test --preset windows-llvm-mingw --target test_core_only --target test_cpp_application
slate test --preset windows-llvm-mingw --target test_widget_registry --target test_binding_runtime
slate test --preset windows-llvm-mingw --target test_toad_application --target test_gcanvas_window_host
```
