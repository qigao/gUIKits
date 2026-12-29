# OpenUI Lang 原生接入

根目录的 `openui` 共享库实现了 [OpenUI Lang 1.0](https://www.openui.com/docs/openui-lang/specification) 的原生子集。解析、状态更新和绘制都在 C++ 运行。只有可选的对照测试使用 Node.js。宿主分别选择输入协议和组件库，两者一起决定可用的语法。

## 标准流式接入

`openui` 负责流式会话、组件参数和交互状态。gUIkits 创建控件并处理布局、输入与绘制。图表和地理数据交给 gCharts，普通 Markdown 段落由 `markdown` 渲染。三者都能独立于 OpenUI 使用。

旧版 Agent 兼容头已移除。升级时请将 SDK 安装到新目录，改用 `openui::Stream` 和 `openui::` 下的协议类型，重新编译应用。只使用 `markdown::StreamingWidget` 的应用继续链接 `markdown`。

桌面应用链接 C++17 共享库 `openui`，包含 [`<openui/openui.h>`](../../include/openui/openui.h) 即可接收一条 Agent 回复。运行 `guikits_agent_stream --markdown` 可查看[站点巡检示例](streaming.md)。在接收过程中切换到 **复查流程** 查看 Mermaid 分支，进度和带国旗的表格会继续更新。切回 **延迟对比** 可查看已到达的全部读数。

```cpp
#include <openui/openui.h>

int main() {
  openui::Stream response;
  const auto prompt = response.system_prompt();
  const auto schema = response.schema();
  if (prompt.empty() || schema.empty()) return 1;

  // 模拟收到两个分片。实际应用可合并同一帧内的分片再刷新。
  if (response.append("## 发布进度\n\n~~~openui\nroot = Stack([meter])\n")
      != openui::AgentAppend::Accepted || !response.flush()) return 1;
  if (response.append("meter = Progress(75,\"已完成 3 / 4\")\n~~~\n")
      != openui::AgentAppend::Accepted || !response.finish()) return 1;
  const auto page = response.snapshot();
  const auto* meter = page->find("meter");
  return meter && meter->value == 75 ? 0 : 1;
}
```

| 构造参数 | 输入 | 可用组件 |
| --- | --- | --- |
| 默认 `StreamFormat::Markdown` | 整篇 Markdown，含顶层 `openui`、`openui-lang`、`gcharts`、`guikits` 和图示围栏 | ReactUI 展示组件、`Chart`、`Mermaid`、`Graphviz`、`Infographic`、`Progress`、`Badge` |
| `StreamFormat::OpenUI` | 裸 OpenUI Lang 程序 | 82 个 ReactUI 签名、上面的 6 个原生展示组件及 `Checkbox` |
| `StreamFormat::OpenUIMessage` | 含 `]]>openui:content` 的封装消息 | 与裸程序相同 |

纯数据调用方可以在工作线程使用 `openui::Stream`，只把不可变快照传给 UI 线程。需要直接显示时，先在 Box 上加载一次 `openui::agent_preview_styles()`，再在 UI 线程构造 `openui::Stream response(box, host)`。为每条回复保留一个空的 `host`，让 Box 和元素的生命周期覆盖流对象。第三个参数可指定输入格式。

带偏移的 `append(offset, bytes)` 可识别重复分片、缺口和冲突。Markdown 模式下，`flush()` 发布完整字符，末尾未收齐的 UTF-8 字节留到下次刷新。偏移量包含这些字节。若输入含无效编码或在字符中间结束，`finish()` 返回 `false`，保留上次成功发布的快照。

`finish()` 成功后会同时更新挂载的视图，仍需检查块错误及诊断。`cancel()` 撤回未提交的控件。交互程序完成后继续按帧调用 `flush()` 同步字段编辑。

单条回复默认由宿主管理滚动。要让聊天窗口跟随新内容，给消息元素或外层容器设置受限高度和纵向滚动，再用 `response.set_scroll_viewport(viewport)` 绑定。使用默认样式时可在容器上添加 `agent-viewport` 类。每帧先用 `box.update_view(false)` 完成布局，再调用 `response.after_layout()` 恢复阅读位置，最后用 `box.update()` 绘制。由宿主自动绘制时，只需在绘制前执行前两步。暂停或结束后，滚动和调整窗口大小的帧也要调用，无需重新提交内容。初始空视口会跟到末尾，向上翻阅后会保留视口顶部的 Markdown 块或具名控件，回到底部后恢复跟随。长段落重新换行时，原来第一行开头的文字会留在首行，左侧可能多出几个字。放大窗口使整条回复暂时可见时，系统会记住原位置，缩小后还原。多次刷新、图片加载和补丁可以共用一次布局。绑定期间请保留容器，调用 `response.set_scroll_viewport(nullptr)` 即可解除绑定。[完整用法](../../README.md#follow-a-single-response)也适用于 `AgentPreview`。

若顶部有悬浮工具栏，可以用 [`ScrollOptions`](../../README.md#configure-scrolling) 指定阅读位置。下面的设置在距顶部 16 个逻辑像素处记录和恢复内容，距离底部不超过 32 个逻辑像素时自动跟随。修改偏移后，当前阅读位置在下一次布局时移动一次。

```cpp
openui::ScrollOptions options;
options.anchor_offset = 16.0f;
options.tail_threshold = 32.0f;
options.follow_tail = true;
if (!response.set_scroll_options(options)) return false;
```

关闭自动跟随时，把 `follow_tail` 置为 `false` 再提交设置。多消息窗口直接调用 `window.set_scroll_options(options)`。传入 `{}` 恢复默认设置。

通过 `response.session()` 注册额外的原生组件。Markdown 只接受展示组件。两种交互格式还可注册自定义函数和动作。先检查注册结果，再读取 `system_prompt()` 和 `schema()`。通过 `response.preview()` 访问挂载视图，纯数据模式下返回空指针。详见 [SDK 安装](../../README.md#install-and-test-the-sdk) 和 [独立调用方](../../tests/consumer/)。

## 选择组件库

| `OpenUILibrary` | 适用场景 | 示例 |
| --- | --- | --- |
| `Native`（底层会话默认） | 已经使用 gUIkits 参数顺序，或直接传入 gCharts 选项 | [延迟报告](dashboard.openui)、[区域延迟地图](openui_gallery.md#区域延迟地图) |
| `ReactUI` | 使用 `@openuidev/react-ui@0.20.8` 中 `openuiLibrary` 的位置参数，映射到原生控件 | [可搜索的交互报表](analytics.openui)和 [14 个示例](openui_gallery.md) |

在注册扩展、接收分片和恢复存档之前调用 `stream.set_openui_library(openui::OpenUILibrary::ReactUI)`。一次会话选择一个基础库。`Card("Server", [label])` 属于 Native，`Card([label])` 属于 ReactUI。宿主可以给 ReactUI 增加原生组件，每个公开名字始终对应一套参数顺序。程序内容和消息属性都不能更改注册表。

底层 `AgentStreamSession` 可在注册前调用 `stream.use_standard_openui_library()` 选用与 `openui::Stream` 相同的配置。向模型发送 `stream.openui_system_prompt()`，增量编辑裸程序时传 `true`。将 `JSON.parse(schema)` 和根组件名 `"Stack"` 传给参考解析器，其中 `schema` 为 `stream.openui_library_schema()` 的返回值。这些接口会包含已注册的宿主扩展。全局 `openui::openui_schema(library)` 和 `openui::openui_prompt(library)` 描述未扩展的裸程序。

### 在 ReactUI 程序中使用原生组件

图库[第 16 页](openui_gallery.md#分区发布进度)用 ReactUI 的 `Stack`、`Button`、`BarChart` 和 `Table` 搭配 gUIkits 控件和 gCharts 地图。它使用标准预设。需要自行选择扩展时，可以在接收第一段内容前逐个注册。

```cpp
openui::AgentStreamSession stream(openui::AgentProtocol::OpenUI);
if (!stream.set_openui_library(openui::OpenUILibrary::ReactUI)) return false;
for (auto name : {"Chart", "Progress", "Badge", "Checkbox"}) {
  if (!stream.register_openui_native_component(name)) return false;
}
const auto prompt = stream.openui_system_prompt();
const auto schema = stream.openui_library_schema();
```

下面的程序也可以直接保存为 `rollout.openui`，用 `guikits_agent_stream --gallery rollout.openui` 查看。地图使用 gCharts 的区域中心，表格使用 ReactUI 列声明。两者和进度条都读取同一份模拟数据。

```text
root = Stack([title,meter,map,table])
title = TextContent("分区发布进度","large-heavy")
meter = Progress(@Avg(rows.value),"平均进度")
map = Chart({geo:{map:"china"},series:[{type:"scatter",coordinateSystem:"geo",data:rows}]})
table = Table([Col("区域",rows.name),Col("进度",@Each(rows,"r",r.value + "%"))])
rows = [
  {name:"四川",value:64},
  {name:"北京",value:100}
]
```

`register_openui_native_component(component, alias)` 的第一个参数取自下方的 [Native 组件库](#native-组件库)，第二个参数是可选的公开别名。每个会话最多注册 32 个名称。未知组件、保留名、与现有组件或宿主函数、动作重名，以及开始接收后再注册，都会返回 `false`。

- 同时使用两种表格时，额外调用 `stream.register_openui_native_component("Table", "DataTable")`。`Table([Col("站点",["A"])])` 仍按 ReactUI 解释，`DataTable(["站点"],[["A"]])` 使用原生行数据。请在生成提示和 Schema 之前完成所有注册。
- 注册的原生字段要求直接绑定 `$` 变量。用语句名作为事件字段名。`flag = FormControl("仅未完成",Checkbox("筛选",$pending))` 在表单内使用 `flag` 作为字段名，标签采用 `FormControl` 的文字。外部事件只包含宿主显式选中的同表单字段。
- `OpenUIMarkdown` 允许注册只读展示组件和 `Chart`。输入字段和按钮仅在 `OpenUI`、`OpenUIMessage` 中开放。所有图表合计最多 24 张。保存的消息只携带程序和状态，恢复前需重新选择基础库并注册程序用到的组件。

### 流式显示流程图、依赖图和信息图

使用 `openui::Stream` 或底层 Native 库可以直接调用以下组件。单独选择 ReactUI 基础库时，先用 `register_openui_native_component` 注册所需组件。三个组件都调用 gCharts 的图示渲染器，支持的语法取决于 gCharts。

```openui
root = Stack([flow,links,checks])
flow = Mermaid("flowchart LR\nA[构建] --> B[测试]\nB --> C[发布]")
links = Graphviz("digraph G {\nAPI -> Cache;\nAPI -> Database;\n}")
checks = Infographic("infographic list-grid-badge-card\ndata\n  items\n    - label 通过\n      value 192")
```

直接在组件参数中写源码字符串，用 `\n` 表示换行。建议每条连线或每个数据项独占一行。上例收到 `A[构建] --> B[测试]\n` 后调用 `flush()`，就能看到第一条边。图示字符串还没闭合时，`AgentControl::diagram_draft` 为 `true`，`text` 只包含已收齐的行。使用变量或表达式传入源码时，等待完整表达式求值。

gCharts 暂时无法绘制新行时，保留上一次成功的预览。DOT 预览可以临时补一个外层右花括号，原始输入和快照中的源码保持不变。调用闭合后重新校验完整源码，最后一行无需额外换行。图库[第 17 页](openui_gallery.md#发布流程与依赖)可在第一条连线出现时暂停，然后继续接收后续连线。

在 `agent_preview_styles()` 下，三个图示组件和对应的 Markdown 围栏都按 gCharts 的绘图比例适配宽度，默认高度为 96 至 360 px。调整窗口大小时复用已绘制的图形。`Graphviz("digraph G { API -> Queue -> Worker [color=blue] }")` 会生成两条蓝色连线。无向图可写 `graph G { A -- B -- C }`。链式语句末尾的属性对每条边生效。

`Mermaid` 使用源码首行选择图种。[gCharts 图库](../../../gUIkits/examples/chart_gallery/catalog.cpp)中可直接复用的示例包括 `flowchart`、`mindmap`、`block-beta`、`C4Context`、`classDiagram`、`erDiagram`、`gantt`、`journey`、`kanban`、`quadrantChart`、`sankey-beta`、`sequenceDiagram`、`stateDiagram-v2`、`timeline` 和 `xychart-beta`。同一图种的语法覆盖范围以 gCharts 实现为准。

在 Markdown 正文中也可直接使用 `mermaid`、`dot`（`graphviz` 或 `dotgraph`）、`infographic`（`info`）围栏。使用实际换行分隔源码。围栏中按已收齐的行预览，围栏闭合或消息结束时校验完整源码。单张图示源码最多 64 KiB，和普通图表共享每条回复 24 张的额度。

纯数据快照在 `AgentKind::Diagram` 节点的 `text` 中保留源码，`diagram_language` 为 `mermaid`、`dot` 或 `infographic`。挂载视图后才由 gCharts 解析绘制。绘制失败时，该组件的 `data-chart-state` 为 `error`，`title` 给出原因，其他组件仍可使用。修正源码后，成功绘制会清除错误。

## 选择输入方式

| 模式 | 输入 | 能力 |
| --- | --- | --- |
| `DisplayV1`（默认） | Markdown 与 `guikits` v1 | 保留现有行为，`openui` 显示为代码 |
| `InteractiveV2` | Markdown 与 `guikits` v1/v2 | 原有表单与宿主授权 |
| `OpenUI` | 原始 OpenUI Lang 文本 | 所选组件库、状态和宿主请求 |
| `OpenUIMessage` | 消息协议封装的原始程序，也接受旧版纯程序 | 流式提取正文，忽略上下文，结束后显示程序默认状态 |
| `OpenUIMarkdown` | Markdown、`guikits` v1、`openui` 或 `openui-lang` | 展示型组件。ReactUI 可用图表组件，两种库均可用独立 `gcharts` 围栏 |

原始程序由逐行赋值组成，不需要外层 Markdown 围栏。下面的程序使用默认组件库。

```text
root = Card("Server", [label, cpu])
cpu = Progress(load, "CPU")
label = Label("Singapore 🇸🇬")
load = 75
```

桌面示例流式显示图表、表格和进度。流结束后，勾选 **At or above average** 可按平均延迟筛选并降序排列。勾选 **Refresh every 2 seconds** 会定时滚动最近六分钟的本地样本，取消勾选即可回到原始数据。切换 **Table** 可隐藏或恢复表格。点击 **Find peak** 后，宿主冻结当前选择，确认后在本地计算峰值，再恢复刷新。另见[完整样例](dashboard.openui)。

先按[桌面 SDK 说明](../../../README.md#desktop-sdk)准备 gView 0.0.18，然后从仓库根目录运行。

```powershell
$env:GCANVAS_SDK_ROOT = (Resolve-Path 'build/dependencies/gcanvas-sdk-0.0.18/windows-x64').Path
slate build --preset windows-llvm-mingw --target guikits_agent_stream
$app = '.\out\windows-llvm-mingw\windows-x64\llvm-mingw-x64\bin\guikits_agent_stream.exe'
& $app --gallery
& $app --gallery openui/docs/agent_streaming_ui/analytics.openui
& $app --react-ui
& $app --openui
```

`--gallery` 会依次接收所选示例的字节分片。用顶部选择框切换程序，**Replay** 会清空本页的编辑并重播。内置的[待办事项](openui_gallery.md#查询和修改待办)用内存数据演示读写。

图库也可以打开文件。`.openui` 文件和 Markdown 顶层的 `openui` 或 `openui-lang` 围栏使用标准预设，包含 ReactUI 和七个原生扩展。`.native.openui` 文件和 `openui-native` 围栏使用 Native。每一页单独创建会话。这些标记只用于图库选库。外部文件可执行本地状态操作和消息预览，预览器不会连接网络或投递消息。`--react-ui` 运行带刷新、筛选、操作确认和存档的交互报表。每种模式可额外传 `--smoke` 执行隐藏窗口检查。

## 宿主代码

```cpp
#include <openui/agent_preview.h>

// Box 和空容器由宿主持有，样式层只加载一次。
box.load_style_layer(openui::agent_preview_styles());
openui::AgentPreview view(box, container, openui::AgentProtocol::OpenUI);
auto& stream = view.stream();
// 使用默认的 Native 组件库时省略下一行。
if (!stream.set_openui_library(openui::OpenUILibrary::ReactUI)) return false;

auto receive = [&](size_t offset, std::string_view chunk, bool eof) {
  auto result = stream.append(offset, chunk);
  if (result != openui::AgentAppend::Accepted &&
      result != openui::AgentAppend::Duplicate) return false;
  if (eof && !stream.finish()) return false;
  return view.flush();
};
```

调用方在 UI 线程合并分片，按字节偏移调用 `receive`，随后执行常规 `Box` 帧更新。语句在括号闭合后的换行处提交。圆括号、方括号和花括号内部允许换行，字符串内用 `\n` 表示换行。最后一条语句由 `finish()` 提交。后台任务可使用 `AgentStreamSession` 创建不可变快照，交给 `AgentTranscriptWindow::show`。

**流式预览**　在原始程序和消息正文中，两种库都能按记录更新尚未闭合的具名数组。`flush()` 可以在语句提交前生成 `Preview` 快照。Native 支持直接赋值的 `Chart` 内联数据预览和逐行图示预览，其他 Native 构造器等待完整语句。ReactUI 还支持组件参数的局部预览和未闭合的 Markdown 围栏。

- 使用原生 `Chart` 或它的公开别名时，可以逐条发送 `series.data` 或 `dataset.source` 里的字面量。`series` 和 `dataset` 都可以是单个对象或对象数组。先给出 `series` 的 `type`，再发送 `data`。使用 `dataset` 时先定义 `series`。例如 `plot = Chart({series:{type:"bar",data:[12,3` 只显示 12，收到 `4]` 后显示 12 和 34。多个控件共用数据时，建议使用独立的具名数组。

- 先写 `root`，再写具名组件和数据。`Stack`、`Card` 和 `Buttons` 可以先显示完整子项。`CardHeader`、`InlineHeader`、`Label`、`TextContent`、`Tag`、`MarkDownRenderer` 和 `CodeBlock` 的文字可以逐段显示。分片可以切在 UTF-8 字符或转义中间。
- `Select`、`RadioGroup`、`CheckBoxGroup`、`SwitchGroup`、`Chips` 和 `OptionCards` 能逐项显示。内联列表收到完整的选项构造器后即可预览。也可把选项提取成单独的字面量数组，按记录边界更新。`FormControl` 可包裹预览字段。接收期间字段只读，默认选项、校验规则和绑定以完整程序为准。[第 6 个示例](openui_gallery.md#开关多选与数值区间)演示选项逐个到达。
- 列表、步骤、卡片集合、标签、图集和 `EntityList` 可以先显示已完成的项。`Tabs`、`Accordion`、`Carousel` 和打开的 `Modal` 可以先显示已经收到的子组件。
- 给 `Tabs` 和 `Accordion` 使用稳定的变量名，每个 `TabItem` 或 `AccordionItem` 的第一个参数在同组内必须唯一。前方补入其他控件、修改面板标题或调整面板顺序时，视图按这个键保留选择和展开状态。移除当前标签后默认选中第一项。取消接收保留已闭合代码块的导航状态，重播从默认状态开始。Markdown 里的本地切换不会向 Agent 发送事件。
- `Tabs([a,b])` 可以先收到 `b = TabItem(...)`，先展示第二页。`a` 到达后插到前面，当前页不变。`Accordion` 同样支持分开声明。尚未解析的引用导致整组或某页为空时，快照中对应容器的 `unresolved_children` 为真，视图显示 gUIkits 加载指示器。显式的空数组、已收尾和已取消的消息不显示指示器。
- 可用 `Tabs(@Each(rows,"r",TabItem(r.id,r.name,[Label(r.note)])))` 或 `Accordion(@Each(rows,"r",AccordionItem(r.id,r.name,[Label(r.note)])))` 逐行生成面板。每组最多 8 项，模板里的图表和图示计入整条消息的图表上限。使用稳定的字符串 ID，避免用排序位置作键。[第 18 页](openui_gallery.md#逐站生成趋势图)演示了按延迟排序时保留选中的站点和曲线。
- 标签栏宽度不足时，gUIkits 会先缩小间距，再按标题宽度分页。点击左右箭头可选中相邻页最近的可用标签。用方向键可逐项切换，Home 和 End 直接定位到首末可用项。新增数据、排序或调整窗口大小后，选中项仍在可见范围内。
- 让多个组件引用同一组数据，再流式发送 `samples = [{time:"10:00",ms:42}, …]`。遇到外层逗号或右方括号时，完整的字面量记录一起更新图表、指标和表格。记录内部的逗号、未写完的数字和嵌套对象不会单独形成一行。[第 2 个示例](openui_gallery.md#一组数据驱动多张图)可以暂停、继续和重放。
- 9 种图表和 `Table` 也可直接在参数中写数组。`LineChart(["甲","乙"], [Series("请求",[12,3` 收到 `12,` 就能画出首点，后面的 `3` 要等分隔符。`Col`、`ScatterSeries` 和饼图的数值数组按同一规则处理。折线图保留已知的横轴，饼图只显示已收到的扇区，雷达图的缺项用 `null` 占位。收尾时要求图表标签与数据等长。
- 超过 1 KiB 的组件语句分批刷新，批次随内容增长，最多 512 字节。长字符串和组件闭合时会刷新最后一批。`TextContent`、`MarkDownRenderer` 和 `CodeBlock` 可持续预览，程序和生成的控件树各限 64 KiB。普通 `Label`、`Tag` 及表单输入仍有各自的长度限制。
- 重定义、`$` 状态和宿主函数等待完整语句。预览不产生可执行的计划、查询或写入。`finish()` 按实际输入严格解析，报告仍然缺失的引用。取消原始或封装程序会恢复最后一次完整提交，并禁用动作。

**Unicode 表情**可以直接写入字符串。桌面示例自动加载配套的 [Studio Emoji 字体和序列表](../../../gUIkits/examples/fonts/emoji_font.h)。自行集成时向 `box.register_emoji_font(font_path, tsv_bytes)` 传入字体路径和 TSV 文件内容。映射只用于测量和绘制。原文、复制内容、表单值和事件都保留原始 UTF-8。[第 9 个示例](openui_gallery.md)包含 🇸🇬、👍🏽、👩🏽‍💻。

入口为 `root`。可以前向引用，已解析的兄弟组件先显示，缺失定义到达后按声明顺序补齐。重复定义采用最后一条有效语句。缺失 `root` 时尝试使用首个直接调用 `Stack` 的定义，并报告 `no-root`。`snapshot()->diagnostics` 提供可读信息，`openui_diagnostics` 另含 `code`、`component`、`path`、`statement_id`、`message` 和 `warning`。部分非法组件会被跳过并保留其余内容。无法挂载的根节点通过 `blocks.front().error` 报告。存在诊断时应检查当前程序，动作授权和请求会受限。

混排使用顶层 `openui` 或 `openui-lang` 围栏，每个围栏独立解析。入口 `root` 不占用消息 ID，具名子组件 ID 在消息内必须唯一。其他 Markdown 仍由 Salts 解析。

````markdown
## Latency
```openui
root = Row([status, score])
score = Progress(80)
status = Badge("Ready", "green")
```
````

## ReactUI 组件和表单

`ReactUI` 支持 [OpenUI 组件用法](https://www.openui.com/docs/openui-lang/patterns)中的声明式布局。以下原始程序在输入结束后允许用户选择周期，图表会随之更新。

```text
root = Stack([period,plot])
period = FormControl("周期", Select("days",[SelectItem("7","7 天"),SelectItem("30","30 天")],null,null,$days))
plot = BarChart(["API","Worker"],[Series("请求数",$days == "7" ? [12,18] : [48,72])])
$days = "7"
```

| 类型 | 原生行为 |
| --- | --- |
| `Stack`、`Card`、`Tabs`、`Accordion`、`Carousel`、`Modal` | 横纵布局、卡片、分页和折叠。轮播采用分页，弹窗采用消息内的卡片，不接管系统焦点 |
| `TextContent`、`MarkDownRenderer`、`CodeBlock`、`Image` | 纯文本或只读 Markdown。代码块不递归激活图表或控件。图片只查找宿主通过 `set_images` 提供的键，未命中显示替代文字 |
| `Table([Col(...)])` | 纯数据列使用原生表格，最多 512 行，较短列补空。带操作的列使用下述按钮行 |
| `LineChart`、`AreaChart`、`BarChart`、`HorizontalBarChart`、`ScatterChart`、`RadarChart`、`PieChart`、`RadialChart`、`SingleStackedBarChart` | 由 gCharts 绘制。分类与数据长度相等，`Series` 可用 `null` 表示缺测。支持高度参数的图表接受 96 到 640 像素 |
| `Input`、`TextArea`、`Select`、`RadioGroup` | 字符串值，可绑定 `$变量`。支持必填、UTF-16 长度、数值范围、数字、邮箱和 HTTP(S) 地址的基本检查 |
| `CheckBoxGroup`、`SwitchGroup`、`Slider` | 前两者使用以选项名为键的布尔对象。滑杆使用含 1 或 2 个数字的数组，区间用两个原生滑杆表示 |
| `Chips`、`OptionCards` | 标签和卡片会根据宽度换行。单选存储字符串，再点一次可清空。多选数组保留点击顺序。禁用项不能点击，已选的禁用单选项可由其他可选项替换。选择数支持 `required`、`minLength` 和 `maxLength` |
| `DatePicker` | 单日使用 `YYYY-MM-DD`，区间使用 `{from,to}`。左右键按天调整，上下键按周调整，Delete 清空。支持必填检查 |
| `EditableTable` | 独立表单，最多 6 列、24 行、64 个单元格。数据采用 `[{id,values}]`，列类型为 `text`、`url`、`number`、`date-single` 或 `select` |

**单选组**　`RadioGroup` 将 1 到 32 个 `RadioItem(标签,说明,值)` 显示为原生单选按钮。Tab 进入选中项，未选时进入第一项。方向键循环选择，Home 和 End 选中首尾，空格和回车选择当前项。宿主从 `AgentKind::FieldGroup` 的 `openui_info->group` 读取说明、选项和值，也可继续读取 `initial_value` 和 `items`，或调用 `edit_openui_fields` 传入字符串。

**字段标识**　具名字段优先使用语句名。内联字段使用 `name`，在表单内使用 `表单名-字段名`。例如 `Form("ticket",Buttons([submit]),[FormControl("姓名",Input("user"))])` 中的输入框 ID 是 `ticket-user`。同一表单内的字段名必须唯一。内联按钮会分配编号，建议给需要授权的按钮单独命名。可编辑表格 `stock = EditableTable("inventory",columns,records)` 的按钮是 `stock-reset` 和 `stock-save`。

**按行操作**　[工单示例](openui_gallery.md#排序后按行编辑)使用 `Col("操作", @Each(rows,"r", Button("编辑", @Set($id, r.id))), "action")`。每行生成一个可独立授权的原生按钮。表格 `tickets` 的第 3 列第 2 行按钮为 `tickets-c3-b2`，序号从 1 开始。按钮 ID 表示位置，宿主须对照当前快照授权，每次更新后重新审核。一次点击保留当时的循环变量，即使后续步骤触发排序、隐藏按钮或等待宿主回执，仍可引用同一行。`$变量` 则按动作执行顺序读取。只有程序声明的按钮可以交互，查询返回的 JSON 不会变成控件。

操作表格以列容器、表头、行、标签和按钮组成，最多 15 个数据行并共享每个程序 64 个控件的上限。模板支持内联 `Button` 或 `IconButton`，另可用 `@Each` 生成一列带颜色的 `Tag`。按钮列和标签列的长度须与行数一致。暂不在 `@Each` 内生成输入字段。纯数据报表可以直接读 `AgentControl::rows`，其中 `Tag` 显示为文字。操作表格则要遍历 `children`，第一行为表头。

**提交范围**　无动作参数的按钮默认提出 `@ToAssistant(按钮文字)`。等待用户点击且宿主审核后，再用 `stream.openui_event_json(*paused, {"ticket-user"})` 生成选定字段的负载。表单名从按钮推断，字段值位于 `formState.ticket.user.value`，旁边的 `componentType` 为 `Input`。不可投影其他表单的字段。表单有错误时保留输入，阻止提交，本地 `@Set` 和 `@Reset` 仍可用。卡片列表中生成的动作按钮使用 `块名-item1` 等 ID，并在 `openui_info->item_context` 中保留条目标识。详见下文的动作审核流程。

**存档**　未绑定 `$变量` 的本地编辑也随消息保存。恢复前再次选择 `ReactUI`，宿主可在存档旁记录库名。恢复时核对字段名、组件类型、选项和表格行标识。程序移除字段或改变组件类型时，旧字段的临时值随之丢弃。

**对应范围**　82 个签名包含 `Series`、`Col`、`SelectItem` 等嵌套数据构造器。原生控件的布局、图标、趋势、背景、交互和深层 Schema 约束与 React 组件存在差异。当前不接受密码输入和任意正则校验。宿主不能依靠 UI 检查代替对动作参数的审核。

## Native 组件库

| 调用 | 说明 |
| --- | --- |
| `Stack(children)`、`Column(children)`、`Row(children)` | 纵向或横向布局，子组件数组最多 16 项 |
| `Grid(columns, children)`、`Card(title, children)` | 1 至 4 列，卡片标题可以传 `null` |
| `Label(text)`、`TextContent(text)` | 纯文本 |
| `Progress(value, label?)`、`Badge(text, color?)` | 0 至 100，颜色沿用 v1 |
| `Table(columns, rows)` | 字符串表头和二维字符串数组 |
| `List(items)`、`Tree(items)` | `{key, text}` 数组，树节点可带 `children` |
| `Chart(option)` | 原始模式，gCharts 的 ECharts 选项对象，禁用图片路径 |
| `Mermaid(source)`、`Graphviz(source)`、`Infographic(source)` | 只读图示，分别接收 Mermaid、Graphviz DOT 和 Infographic 源码字符串 |
| `Input(label, $value, placeholder?)` | 原始模式，绑定字符串，最多 1024 个 Unicode 码点 |
| `Select(label, $value, options)` | 原始模式，1 至 32 个 `{key, text}` 选项，绑定选项的字符串键 |
| `Checkbox(label, $checked)` | 原始模式，绑定布尔值 |
| `Button(text, action)` | 原始模式，要求唯一的语句名和宿主授权 |

### 按区域名称绘制地图

把同一张二维表交给 gCharts 的 `dataset.source` 和 `Table`。先发送组件定义，再逐行发送区域名与读数。以下程序可保存为 `regions.native.openui`，运行 `guikits_agent_stream --gallery regions.native.openui`。

```text
root = Stack([map,table])
map = Chart({geo:{map:"world",center:"Singapore",roam:true},dataset:{source:rows},series:[{type:"scatter",coordinateSystem:"geo"}]})
table = Table(["区域","延迟"],@Each(rows,"r",[r[0],r[1] + " ms"]))
rows = [
  ["Singapore",46],
  ["Japan",132]
]
```

gCharts 直接从当前地图取得投影后的区域中心。`world` 使用已注册的英文区域名，`china` 支持省级简称和全称。未匹配的区域没有标记，表格仍显示原始记录。精确点位可传 `[经度,纬度,数值]`。详见 [gCharts 地图坐标](../../../charts/README.md#regional-maps)。

接收完成后，原始和封装程序里的图表支持本地悬停和点击。`roam:true` 启用滚轮缩放和拖动平移。筛选数据保留视角，切换 `geo` 配置采用新视角。图表选择不会触发 OpenUI 按钮或工具请求。未完成、已取消、正在审核动作及混合 Markdown 中的图表只读。[第 15 页](openui_gallery.md#区域延迟地图)演示筛选、切换视角和预览消息。

## 双向绑定

```text
$q = ""
$service = "api"
$show = true
root = Stack([query, service, show, summary, clear])
query = Input("Query", $q, "Search")
service = Select("Service", $service, [{key:"api",text:"API"},{key:"worker",text:"Worker"}])
show = Checkbox("Show summary", $show)
summary = $show ? Label($service + " " + $q) : null
clear = Button("Reset", @Reset($q, $service, $show))
```

每个字段需要唯一的语句名。绑定参数直接引用已声明的 `$变量`。流结束且没有诊断后才能编辑。输入事件分发完毕后，在每帧 `Box::update` 前调用 `view.flush()`。本帧多项改动一起发布，依赖表达式重新求值。多个字段对同一变量写入不同值、值类型错误或生成的控件无效时，调用返回 `false`，原快照保持不变。可让用户修正后重试。

`AgentTranscriptWindow` 与会话在同一线程时，调用 `window.sync_openui_fields(stream)` 同步已挂载的消息。会话在后台线程时，在 UI 线程调用 `window.openui_edits(*basis)`，将编辑列表与原快照一并送到会话线程，调用 `stream.edit_openui_fields(*basis, edits)`。回到 UI 线程后，通过 `window.show(...)` 挂载新快照。

输入值会进入本地快照，可能出现在派生文本、请求参数和消息中。请勿收集密码或密钥。宿主应审核每次对外发送的数据。

## 在客户端筛选和计算

下面的程序从一份数据生成统计标签、图表和表格。流中可以继续发送新的 `samples = [...]` 语句。流结束后，勾选复选框会让三个组件一起更新，无需再次请求模型。

```text
root = Stack([toggle, stats, plot, rows])
$high = false
toggle = Checkbox("At or above average", $high)
samples = [{time:"10:00",ms:48},{time:"10:01",ms:124},{time:"10:02",ms:156}]
mean = @Avg(samples.ms)
shown = $high ? @Sort(@Filter(samples, "ms", ">=", mean), "ms", "desc") : samples
stats = Label("Samples " + @Count(shown) + " / Average " + @Round(mean, 1) + " ms")
plot = Chart({xAxis:{type:"category",data:shown.time},yAxis:{type:"value"},series:[{type:"bar",data:shown.ms}]})
rows = Table(["Time","Latency"], @Each(shown, "r", [r.time, r.ms + " ms"]))
```

| [内置函数](https://www.openui.com/docs/openui-lang/functions) | 本地行为 |
| --- | --- |
| `@Count`、`@First`、`@Last` | 取数组长度、首项或末项。空数组的首末项为 `null` |
| `@Sum`、`@Avg`、`@Min`、`@Max` | 计算数值列。空数组返回 0，支持十进制数字字符串 |
| `@Filter(array, field, op, value)` | 支持 `==`、`!=`、`>`、`<`、`>=`、`<=`、`contains`。字段支持 `"region.name"` 这样的对象路径，空字符串表示元素本身 |
| `@Sort(array, field, direction?)` | 默认 `"asc"`，可选 `"desc"`。数值和非空数字字符串按数值稳定排序。文本按英文 ASCII 拼写排序，同拼写时升序小写在前。非 ASCII 字符按 UTF-8 字节排序。混合列将数值作为一组，结果可能与参考运行时的本地化排序不同 |
| `@Round(value, decimals?)`、`@Abs`、`@Floor`、`@Ceil` | 对单个值或嵌套数组逐项计算。`@Round` 默认保留 0 位小数 |
| `@Each(array, "r", template)` | 模板内用 `r` 访问当前项。可生成数据数组，也可用 `Row(@Each(shown, "r", Badge(r.time)))` 生成展示组件，子组件仍限 16 个 |

### 选择单条记录

第 14 个[节点巡检示例](openui_gallery.md#节点巡检)使用 `site = sites[$index]` 切换站点。`latest = site.ms[site.ms.length - 1]` 读取当前站点最后一次延迟。一个按钮更新索引后，状态标签、图表、表格和发给助手的上下文会一起改变。

| 写法 | 结果 |
| --- | --- |
| `rows.length`、`rows[0]`、`rows[$i].name` | 数组长度、首行、指定行的名称。数组从 0 开始，越界、负数和小数下标返回 `null` |
| `row["unit price"]`、`row[$field]` | 用字符串或表达式读取 JSON 字段，字段缺失时返回 `null` |
| `rows.name`、`matrix.0` | 对每一行提取名称、矩阵第一列。`matrix[0]` 读取第一行 |
| `"A🚀中".length`、`"A🚀中"[3]` | 按参考运行时的 UTF-16 码元计数，分别得到 4 和 `"中"`。只取到代理对的一半时返回 `null`。原生编辑框仍按字素移动光标 |

数值运算和大小比较接受布尔值和数字字符串，无法转换的值按 0 处理。除数或取模的分母为 0 时结果为 0。`==` 与 `!=` 会转换不同类型的基本值，因此 `"01" == 1` 成立，`"01" == "1"` 不成立。用稳定 ID 比较记录。字符串拼接时 `null` 变成空串，数组以逗号连接，对象显示为 `[object Object]`。向模型传结构化数据时可直接用 `@ToAssistant("分析此站", {region:site.id,p95:latest})`。

## 宿主自定义函数

在 `OpenUI` 或 `OpenUIMessage` 会话接收首个分片之前注册[自定义函数](https://www.openui.com/docs/openui-lang/functions)。使用同一会话导出的提示和 Schema，确保模型、参考解析器和原生求值器按相同顺序读取参数。

```cpp
using openui::OpenUIType;
openui::AgentStreamSession stream(openui::AgentProtocol::OpenUI);
bool registered = stream.register_openui_function({
  "FormatLatency", "Format an integer latency with a unit",
  {{"value", OpenUIType::Number}, {"unit", OpenUIType::String, "ms"}},
  OpenUIType::String,
  [](const gUIkits::JsonValue::Object& args) {
    return args.at("value").dump() + " " + args.at("unit").get<std::string>();
  }
});
auto prompt = stream.openui_system_prompt();
auto edit_prompt = stream.openui_system_prompt(true);
auto schema = stream.openui_library_schema();
```

`@FormatLatency(48)` 和 `@FormatLatency(48, null)` 都得到 `"48 ms"`。入参按声明位置传递给名称对应的字段。`{"unit", OpenUIType::String, {}, true}` 表示可省略且无默认值，省略时回调收到的对象里没有该字段。`OpenUIType` 支持数字、字符串、布尔、数组、对象和任意 JSON 值。数组与对象只检查外层类型，内部结构由回调验证。

- 回调在会话所属线程同步运行。它可能在流式预览、查询更新或局部编辑时多次执行。只注册可信、耗时有界、无副作用的纯函数。回调期间禁止重入修改同一会话。存档只保存程序和状态，恢复前需要重新注册。
- 运行时引用仍为 `null` 时，缺少必填参数的调用暂时返回 `null`。错误类型、缺少必填字面量、额外参数、回调异常或返回类型不符会产生诊断。错误的可选参数使用默认值，多余参数会被忽略。含诊断的预览不发布请求，运行时更新失败时沿用原快照。
- 每个会话最多注册 32 个函数，每个函数最多 16 个参数，默认值和字符串枚举项合计最多 2 KiB。单次求值最多调用 1024 次，单个返回值最多 64 KiB。重复名、内置名和组件名会被拒绝。`register_openui_function` 返回 `false` 时需检查注册结果。

## 把选择交给宿主或 Agent

根据 [OpenUI 动作定义](https://www.openui.com/docs/openui-lang/actions)，宿主可以为按钮声明额外的动作。先在接收首个分片前注册签名，再用同一会话生成提示与 Schema。下面的 `Review` 按声明顺序接收参数，`format` 只接受两个字符串，省略或传 `null` 时取默认值。注册动作只声明事件格式。

```cpp
using openui::OpenUIType;
bool registered = stream.register_openui_action({
  "Review", "Review samples",
  {{"tag", OpenUIType::String},
   {"format", OpenUIType::String, "plain", false, {"plain", "markdown"}},
   {"extra", OpenUIType::Boolean, {}, true}}
});
```

```text
root = Stack([query, review, ask])
$q = "API"
query = Input("Service", $q)
review = Button("Review", @Review($q))
ask = Button("Explain", onAsk)
onAsk = Action([@ToAssistant("Explain this service", {service:$q})])
```

1. 核对已结束的快照和按钮计划，按下节流程授权。收到真实点击后，再核对消息标识、修订号和按钮 ID。调用 `stream.begin_openui_action(*basis, "review")`，重新挂载快照。`pending_effect` 中的 `event_type` 是 `"Review"`，`params` 是包含 `tag` 和 `format` 的对象。
2. 在宿主面板中审核 `stream.openui_event_json(*paused, {"query"}, "filters")` 返回的 [OpenUI 事件](https://www.openui.com/docs/openui-lang/interactivity)。`paused` 是本次暂停后的 `stream.snapshot()`。例子使用初始值时会得到下方数据。省略表单名时，字段直接位于 `formState` 下。省略字段列表时，`formState` 为空对象。
3. 拒绝时调用 `stream.resume_openui_action(*paused, false)`。确认后，先调用 `stream.start_openui_event(*paused)`。只有返回 `true` 时才能派发一次审核过的内容。保存新的 `auto running = stream.snapshot()`，完成时调用 `stream.resume_openui_action(*running, success)`。传 `false` 会终止剩余步骤。后续求值失败时，运行中的事件仍然无法再次启动。宿主可传 `false` 结束本轮，避免重复发送。

```json
{
  "type": "Review",
  "params": {"tag": "API", "format": "plain"},
  "humanFriendlyMessage": "",
  "formName": "filters",
  "formState": {"filters": {"query": {"value": "API", "componentType": "Input"}}}
}
```

- `@ToAssistant(message, context?)` 对应 `continue_conversation`。`pending_effect->message` 保留原始消息文本。非 `null` 上下文位于 `params.context`，包括 `0`、`false`、空字符串、数组和对象。只有这个步骤可以调用 `stream.openui_user_message(*paused, {"query"}, "filters")` 生成带标记的聊天用户消息。该接口不会发送消息。
- 默认只把宿主明确选择的控件写入 `formState`。字段列表使用当前快照里的控件 ID，最多 16 个，不能重复或使用 `$变量`。要把程序状态也交给宿主，可在发起动作时调用 `stream.begin_openui_action(*basis, "ask", {"$index"})`。第三个参数最多选 16 个已声明的变量，每次事件在执行到该步时记录当前值，保存在 `pending_effect->state_variables`。`openui_event_json` 和 `openui_user_message` 把这些变量放在 `formState` 顶层，保留 `$` 前缀。省略第三个参数时不带变量。选择只对本次点击有效。
- 字段和变量列表只约束 `formState`，模型仍能在参数或消息里引用其他值。宿主需要检查完整事件，尤其是数组和对象的内容。过期快照、无效字段或超过 64 KiB 的事件返回空值。
- `@OpenUrl(url)` 默认关闭。宿主在首个分片前调用 `stream.enable_openui_url_events()` 后可收到 `open_url` 事件。`params.url` 仅为待审核的字符串，宿主决定是否允许该地址和协议。渲染器不会打开链接。
- 每个会话最多注册 32 个动作，名称与自定义函数共用一个命名空间。动作沿用函数的参数数量和默认值限制。原生端拒绝多余参数，参数类型或枚举不匹配时不会派发事件。保存后重新打开程序时，必须重新注册所需动作和函数。Markdown 围栏保持只读。

## 状态与宿主请求

```text
$count = 2
root = Stack([title, gauge, add, save])
title = Label("Samples " + $count)
metrics = Query("metrics", {limit: $count}, {cpu: 0})
gauge = Progress(metrics.cpu)
add = Button("Add", @Set($count, $count + 1))
change = Mutation("save", {count: $count})
save = Button("Save", Action([@Set($count, $count + 1), @Run(change), @ToAssistant(change.status), @Reset($count)]))
```

1. 正常结束后，核验当前快照、组件、动作及目标。`requests` 只列出可达的查询或写入提议，包括名称、工具和 JSON 参数。宿主决定是否执行、何时确认及如何传输。未返回时查询显示第三个参数指定的初值。
2. 调用 `view.authorize({stream.generation(), "add", "review_add", {}})` 开启指定按钮。收到 `view.take_event()` 后，核对事件的生成标识和修订号与用户确认的快照一致。显示并审核 `basis->find(event.control_id)->actions`。请勿把模型给出的工具名直接当作可执行命令。
3. 纯本地序列用 `stream.apply_openui_action(*basis, event.control_id)`。它会在运行前拒绝含有外部步骤的序列。也可通过 `stream.set_openui_state(*basis, "$count", "3")` 写入 JSON 值。
4. 独立查询通过 `stream.resolve_openui(*basis, "metrics", R"({"cpu":42})")` 提交宿主批准的 JSON 结果。工具名或参数变化后重用初值。每次更新后重新 `view.flush()`，根据新快照重新授权。过期回执会被拒绝。

### 定时查询

[Query 的第四个参数](https://www.openui.com/docs/openui-lang/queries-mutations)以秒为单位，可用正小数。省略、`null` 或 `0` 表示参数不变时只读取一次。宿主选择是否启用调度。下例先显示 0，收到数据后更新进度条。

```text
root = Stack([gauge])
metrics = Query("metrics", {limit: 2}, {cpu: 0}, 5)
gauge = Progress(metrics.cpu)
```

```cpp
// stream 是 view.stream()。事件派发完成后，先同步本地输入。
view.flush();
for (const auto& call : stream.poll_openui_queries()) {
  const auto& req = call.request;
  if (req.name == "metrics" && req.tool == "metrics" &&
      req.arguments == R"({"limit":2})" && req.refresh_seconds == 5) {
    view.complete_openui_query(call, R"({"cpu":42})");
  } else {
    view.complete_openui_query(call, std::nullopt);
  }
}
auto wake = stream.next_openui_refresh();
```

1. 调度只返回已完成、有效、当前可达的 `Query`。宿主逐次审核工具、参数和频率，自行决定限流和超时。`Mutation` 只能通过显式动作发起。`next_openui_refresh()` 返回单调时钟的最早截止时间，`time_point::min()` 表示立即就绪，空值表示当前没有可安排的唤醒。字段改变或回执返回后重新检查时间。
2. 工作者可复制 `OpenUIQueryCall`。回执在会话所属线程提交。界面线程使用 `view.complete_openui_query(call, json)` 或 `window.complete_openui_query(stream, call, json)`，先同步尚未发布的输入，再校验请求并更新当前消息。独立的后台会话可直接调用 `stream.complete_openui_query(call, json)`，把新快照交给界面线程。
3. 独立查询可以乱序完成，依赖其他查询的参数等待上游实际返回。每个查询最多有一个在途请求。刷新间隔从派发时起算，错过多次只派发一次。相同结果保留快照和修订号。手动刷新或重试可调用 `stream.request_openui_refresh(*stream.snapshot(), "metrics")`。在途时重复调用会合并为一次后续读取。
4. 传入 `std::nullopt` 表示本次没有结果，JSON 文本 `"null"` 表示成功返回空值。拒绝或无效结果保留上次有效数据，定时查询在下个周期重试。`complete_openui_query` 对过期、重复、跨会话或无效回执返回 `false`。停止轮询时用 `cancel_openui_queries()` 作废未完成的请求，之后再次轮询可重新开始。宿主负责中止实际 I/O。
5. 动作暂停时调度暂停，未完成的查询回执失效。流式修改期间可延后轮询，避免结果改变补丁基准。参见[本地示例](../../examples/agent_stream/demo.cpp)中的 `Demo::refresh_samples`。

### 含外部步骤的序列

可先运行 `--gallery`，选择第 13 项 **Task list**。[示例宿主](../../examples/agent_stream/gallery.cpp)在接收完整程序后，才为 `demo_tasks` 查询返回初始数据。点击添加后，宿主确认请求名和参数，在内存副本上校验改动。重名会停止后续动作并保留原输入。成功后程序通过 `@Run(tasks)` 刷新列表，最后执行 `@Reset($title)`。修改和移除使用同一流程，成功后关闭编辑卡片。实际接入服务时还需要宿主审核权限、处理失败和防止重复提交。

`Action([...])` 支持嵌套，展开后最多 16 步。`@Reset($a,$b)` 占两步。多个按钮可以引用同一条具名动作，如 `save = Button("Save", onSave)`。也可用 `$mode ? onSave : onReset` 选择动作。点击确定本轮步骤，随后按执行顺序求值，后一步能读取前一步的结果。`actions` 的首步预览可以是 `@Set` 的值、`@ToAssistant` 的消息或自定义动作与链接提议的参数。宿主应在每次暂停时审核实际参数。

以 `save` 为例，在宿主授权该按钮并确认事件后执行以下流程。

1. 调用 `stream.begin_openui_action(*basis, "save")`。计数先增加一次，遇到 `@Run` 后暂停。取 `auto paused = stream.snapshot()`，检查 `paused->pending_effect->request` 中的工具名和实际 JSON 参数。初始计数为 2 时，这次写入的参数是 `{"count":3}`。
2. 对 `Mutation`，宿主批准后调用 `stream.start_openui_mutation(*paused)`。只有成功时才派发一次写入，并保留此时的 `auto running = stream.snapshot()`。初值 `change.status` 为 `"idle"`，批准后变为 `"loading"`，`running->pending_effect->running` 为真。等待批准时可以用 `stream.resume_openui_action(*paused, false)` 拒绝请求。
3. 写入成功后调用 `stream.complete_openui_mutation(*running, true, R"({"id":7})")`。`change.status` 变为 `"success"`，`change.data.id` 为 7。写入失败时调用 `stream.complete_openui_mutation(*running, false, "暂时无法保存")`。`change.status` 为 `"error"`，`change.error` 为宿主提供的可显示文本，剩余步骤停止。工具名改变后状态重置，同一工具提交成功后重置表单仍保留结果。
4. 示例成功后，取新的快照，审核 `pending_effect->message` 中的 `success`。如需转发给助手，按上文的 `start_openui_event` 流程派发。消息发送成功后，用运行中的快照调用 `resume_openui_action`。计数恢复初值。`pending_effect` 为空表示序列已结束。

每次成功推进后都要刷新视图并读取新快照。暂停时禁止编辑和再次启动动作。`@Run(query)` 或宿主自行构造结果对象的写入可直接用 `stream.resume_openui_action(*paused, true, json)` 原样提交结果。已经通过 `start_openui_mutation` 启动的写入必须使用对应的完成接口。无效回执或后续求值失败时返回 `false`，保留暂停快照。可修正回执，或调用 `stream.resume_openui_action(*stream.snapshot(), false)` 终止后续步骤，避免重复执行外部操作。终止动作不会撤销宿主已完成的写入。

## 增量编辑已有报表

根据 [OpenUI 增量编辑规则](https://www.openui.com/docs/openui-lang/incremental-editing)，首次生成后，宿主可将 `stream.openui_content()` 作为当前完整程序，配合 `openui::openui_edit_prompt()` 请求下一轮修改。`stream.source()` 始终保留原始接收字节，可能含有消息上下文。构建模型历史时请使用 `openui_content()`。

以本文的筛选示例为例，用户要求增加延迟范围时，Agent 只需返回两条赋值。

```text
root = Stack([toggle, stats, range, plot, rows])
range = Label("Latency range   " + @Min(shown.ms) + "–" + @Max(shown.ms) + " ms")
```

同名语句在原位置替换，新语句追加。`name = null` 删除定义。合并后从 `root` 和所有 `$变量` 出发保留可达语句，包括变量默认值、条件分支和动作参数引用的定义。重新定义变量的默认值会保留用户已写入的值，`@Reset` 使用新默认值。显式删除变量会清除对应的值。

```cpp
// 每个编辑请求持有自己开始时的快照，分片偏移从零开始。
openui::OpenUIPatch edit(stream.snapshot());
auto receive_edit = [&](size_t offset, std::string_view chunk, bool eof) {
  const auto r = edit.append(offset, chunk);
  if (r != openui::AgentAppend::Accepted && r != openui::AgentAppend::Duplicate)
    return false;
  return !eof || view.finish_openui_patch(edit);
};
```

- `OpenUIPatch` 接受原始赋值，也接受说明文字中的顶层 `openui-lang` 或 `openui` 围栏。接收期间沿用现有界面，`edit.cancel()` 可丢弃本次修改。
- `view.finish_openui_patch(edit)` 先同步用户输入，再校验起始快照。遇到过期快照、暂停中的动作、无效语句或无法渲染的结果时拒绝提交。宿主可用最新程序重新请求修改。已完成的 `edit` 不能复用。
- 对 `AgentTranscriptWindow`，先调用 `window.sync_openui_fields(stream)`，再调用 `edit.finish(stream)`，成功后通过 `window.show(...)` 更新窗口。后台会话在所属线程合并。已有完整补丁时，也可直接调用 `stream.apply_openui_patch(*basis, patch)`。
- 成功后沿用同一消息标识，只发布一次新修订。请求名、读写类型、工具名和参数都匹配时可沿用已有结果。按钮需要重新授权。`save_openui_message` 保存合并后的程序。
- 仅需合并文本时，可调用 `openui::merge_openui_statements(previous, patch)`。该接口检查语法和容量，渲染校验由会话负责。补丁和合并后的程序各限 64 KiB、256 条非空语句。

桌面示例中的 **Add latency range** 用两段模拟响应演示增量编辑。可以先勾选高延迟筛选，再添加范围并保存。移除范围后点击 **Restore**，已保存的范围和筛选状态会一并恢复。

## 保存、回放与恢复

原生接口支持 [OpenUI 消息协议](https://www.openui.com/docs/openui-lang/message-protocol)。`build_openui_message` 生成带标记的消息。`parse_openui_message` 返回 `content`、`context`、`attributes` 和 `end`。其中 `context` 是可选的原始字符串，保留 JSON 空白或普通文本。属性按顺序编码，重复键读取最后一个值。

**接收流式封装。** 使用 `AgentProtocol::OpenUIMessage` 时，`append` 的偏移量按整条消息的字节数计算。每次 `flush` 只提交新完成的正文行。ReactUI 还会尝试预览当前正文行。遇到新的 `]]>openui:content` 时替换先前的正文。`context` 和未知段落不会进入渲染树。`end` 是协议字段，宿主仍需调用 `finish()` 确认传输结束。无结束标记的消息也能显示。若只需要检查当前前缀，调用 `parse_openui_message(prefix, true)`，最后一次传 `false`。

**保存当前状态。** 输入事件处理后先执行 `view.flush()`。`save_openui_message` 只接受当前、已完成、无错误且没有暂停动作的快照。返回值由宿主自行保管。程序和用户修改过的 `$变量` 一起保存，变量放在 `context.formState` 内，键保留 `$` 前缀。

**聊天记录。** 需要 [react-ui 的聊天格式](https://www.openui.com/docs/openui-lang/message-protocol)时，使用 `stream.save_openui_message(*basis, {}, openui::OpenUIStateFormat::Chat)` 把助手消息的上下文保存为 `[formState]`。两种格式都可以显式恢复。`openui_user_message` 为用户消息保留点击说明，再按需附上所选表单和动作上下文。只有动作上下文时，第二项使用空对象。用户消息只供记录和构建下一轮输入。发送给模型前需移除协议标记，表单和上下文由宿主挑选并转换为可读文本。无法无损封装的消息返回空值。

```cpp
auto basis = stream.snapshot();
auto stored = stream.save_openui_message(*basis, {{"library", "gUIkits"}});
if (stored) {
  auto message = openui::parse_openui_message(*stored);
  // 构建模型历史时只使用 message.content。
  openui::AgentStreamSession reopened(openui::AgentProtocol::OpenUI);
  if (reopened.restore_openui_message(*stored)) {
    window.show({reopened.snapshot()});
    // 需要继续交互时，宿主应保留 reopened 会话。
  }
}
```

**显式恢复。** 仅对可信存档，在全新的 `OpenUI` 会话调用 `restore_openui_message`。要求存在 `end` 标记，上下文可省略，提供时需含 `formState` 对象。恢复会验证变量声明和渲染结果，成功后一次发布，失败则会话仍为空。新会话不继承按钮授权、待处理动作或外部请求结果。查询重新使用程序中的初值。需要保留自定义属性时，保存时传入先前解析到的 `attributes`。

消息上限为 192 KiB，正文和恢复用的上下文分别最多 64 KiB。保存值有可能包含用户输入，请遵循宿主的存储与访问策略。示例的 **Save report** 和 **Restore** 只保留本次运行中最新的一份报告。关闭窗口即丢弃。

## 当前边界

- 每个程序 64 KiB，最多 256 条非空语句、64 个控件、6 层布局、24 张图表、32 个请求。只接受以 ASCII 字母开头的标识符，其余字符可以是字母、数字或下划线，最长 64 字符。
- 支持双引号字符串、数组、对象、成员访问、下标、列提取、数值运算与比较、字符串拼接和条件表达式。原生端只处理有限 JSON 数值，缺失值统一映射到 `null`。错误恢复、对象引用比较、非有限值、排序及中间帧行为与参考运行时有差异。
- 自定义函数支持基本 JSON 类型，尚未覆盖完整 Zod 约束。查询定时器由宿主事件循环驱动，网络请求、写入与消息发送均由宿主负责。Markdown 内的交互表单仍走 `InteractiveV2`。封装正文为 Markdown 时，先提取 `content`，再交给 `OpenUIMarkdown`。

## 验证

可选对照脚本使用 Node.js 内置的模拟计时器。以下步骤在 Node.js 24 上验证。

```powershell
slate test --preset windows-llvm-mingw --targets openui_test openui_library_test test_guikits_agent_stream
$ref = Join-Path $env:TEMP 'nanogui-openui-ref-143'
npm install --prefix $ref --ignore-scripts --no-audit --no-fund @openuidev/lang-core@1.4.3 zod@4
$test = '.\out\windows-llvm-mingw\windows-x64\llvm-mingw-x64\bin\openui_test.exe'
node openui/tests/compare_openui.mjs $test $ref
$ui = Join-Path $env:TEMP 'nanogui-openui-library-0208'
npm install --prefix $ui --ignore-scripts --no-audit --no-fund @openuidev/react-ui@0.20.8 @openuidev/react-components@0.0.9 @openuidev/react-lang@1.4.3 @openuidev/lang-core@1.4.3 zod@4
$libraryTest = '.\out\windows-llvm-mingw\windows-x64\llvm-mingw-x64\bin\openui_library_test.exe'
node openui/tests/compare_openui_library.mjs $libraryTest $ui
```

ReactUI 脚本核对 82 个组件的名称、参数顺序、顶层类型、默认值、必填项和枚举值，排除受限的 `password`。脚本解析 15 个示例，对比 20 次组件预览、41 次图表和表格内联数据预览、62 次选项和集合预览、6 次逐行数据更新、10 种筛选与排序状态及 7 个程序的诊断与可见文字。分页对照包含按不同顺序到达的具名面板、未结束的文本和 `@Each` 逐行生成的标题及内容。

同一脚本还把标准流的展示和交互 Schema 交给参考运行时。它核对 [Markdown 示例](streaming.md) 的 4 帧记录和卡片参数位置、第 17 页三个图示组件的源码参数，以及第 16 页扩展中的 3 个错误程序、16 帧内联 gCharts 配置、3 次发布进度预览、5 个完成后的交互状态和 5 次助手事件。地图和柱状图的数据、进度条读数、筛选状态与明细行都参与比较。

交互对照覆盖 11 次标签和卡片选择、6 组节点数据与助手事件、6 次工单编辑，以及待办示例中的 9 次查询或写入和 7 次用户操作。标签和卡片测试把原生鼠标事件的结果与固定版本 React UI 的 `selectionFieldUtils.js` 对比。单选清空后，原生表单用空字符串表示未选。

`compare_openui.mjs` 为第 15 页的 Native 地图示例向参考运行时注册相同的组件签名。脚本对比 3 次流式预览和 5 个完整交互状态中的图表配置及表格内容，并核对 5 次 `@ToAssistant` 事件中的筛选条件和区域读数。地图投影、标签避让、指针命中、缩放和平移由 gCharts 和 gUIkits 的原生测试验证。

对照测试验证八组程序的组件顺序、语句 ID、部分显示值、字段绑定和动作目标，还比较内置函数求值、自定义函数与动作 Schema、官方运行时的 `onAction` 事件、聊天用户消息、写入状态、依赖查询顺序与定时刷新、完整消息、流式前缀和增量合并结果。原生测试另外覆盖逐字节输入、重定义、控件重排、原生输入、授权、分段执行、存档恢复、乱序回执与错误回退。这些测试不代表完整的 OpenUI 1.0 一致性认证。
