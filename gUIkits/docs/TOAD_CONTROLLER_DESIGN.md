# gUIkits Toad 行为控制器设计

- 更新：2026-11-28。
- 实现归属：`gUIkits/modules/controller/`。
- 当前 SDK 迁移与验收：[#411](https://github.com/qigao/gUIKits/issues/411)。
- Slang 与类型化效果集成：[#414](https://github.com/qigao/gUIKits/issues/414)。

## 1. 状态与职责

gUIkits 使用现有 `ScriptController`、`IScriptModule` 和 `DesktopApplicationBuilder`
接入 ToadScript。当前 adapter 使用 Toad Host ABI v1；旧的“缺少持久 module、export
解析或重复调用 API”的早期设计判断已不适用。实际平台验收以 #411 记录的 source HEAD、
SDK 组合与执行结果为准，不能把历史旧 SDK 的测试结果当作当前版本的证明。

| 所有者 | 职责 |
| --- | --- |
| `Box` / Element tree | UI 结构、布局、样式、事件与可见状态 |
| `ScriptController` | mount、event、frame、completion、unmount 和 fault/reload 状态 |
| Toad adapter | 编译 module、创建隔离 instance、export 解析、值转换、限额与错误转换 |
| `UiMutationEngine` | 校验并提交一整个 UI mutation batch |
| 服务 dispatcher / completion queue | 请求准入、异步服务执行及 owner-thread completion 交付 |
| Timeline / NumericExpression | 原生属性插值、动画采样与 immutable AST 表达式执行 |
| gCanvas / ShaderSystem | GPU 资源、shader 资产、绘制、同步与退休 |

Toad 运行 CPU 应用行为。脚本获得有界事件快照和 `{id, generation}` UI handle，
不获得 `Element*`、`Renderer*`、GPU handle 或引擎内部值。UI tree 仍是唯一 UI 状态源。

[动画设计与应用边界](MOTION_DESIGN.md#播放组与退场) 描述了绑定到 `data-motion-run`
的播放组。组根的 `on:animation_end` 和 `on:animation_cancel` 从 `event.value`
读取播放标识。应用用 Toad 编排状态变化，原生运行时负责逐帧采样。

## 2. 当前公开入口

可选构建开关为 `GUIKITS_ENABLE_TOAD`，默认关闭。启用后：

```cmake
find_package(Toad CONFIG REQUIRED)
target_link_libraries(application PRIVATE gUIkits::ControllerToad)
```

Stun 的 `gUIkits::ControllerToad` 链接导出的 `Toad::Script`，生产 adapter 包含
`<toad/script.h>` 并检查 `TOAD_SCRIPT_HOST_ABI_VERSION == 1`。
Toad 的其他 native callback ABI 与此 module Host ABI 是不同接口，不能混用版本号。
公共 gUIkits 头不暴露 Toad C API 类型：

- `gUIkits/controller_toad.h`：`ToadControllerOptions`、`ToadExecutionMode`、
  `create_toad_controller_module()`。
- `gUIkits/application_toad.h`：`make_toad_desktop_module_factory()`。
- `gUIkits/controller.h`：与具体语言无关的 module/controller 契约。

应用可选择 `Interpreter` 或 `Jit`。这是 Toad SDK 自己的脚本执行策略，不复用 UI binding
的 expression AST；adapter 不会在执行失败后自动切换模式。

脚本资产使用 `.toad` 后缀；现有 desktop editor 部署 `editor.toad`，XML script 引用、
测试路径和截图套件使用同一文件。上游保留的脚本函数名称和 `tbs_` native-plugin
文件前缀不是已退休的宿主 SDK 名称，不能机械改名。gUIkits adapter 本身拒绝 native
Toad plugin 加载。

## 3. 模块与调用生命周期

`create_toad_controller_module()` 在创建线程完成 context、result、module 和 instance
初始化。源码与 module name 在调用返回前完成拷贝；创建失败释放已拥有的对象，返回
`ScriptModuleError`，不会发布半初始化模块。

每个模块持有自己的 Toad instance、结果容器、export metadata/cache 和固定资源策略。
所有解析、调用与销毁都归创建线程。`resolve_export()` 在查询缓存之前检查 owner thread；
已缓存的 export 也不能被其他线程读取。`call()` 同样先检查 owner 和 handle，再构造参数。
销毁顺序为 instance、module、result、context；不允许仍在使用底层对象时提前释放它。

export 首次解析后保存 handle 与 arity metadata。gUIkits 根据 callback kind 验证参数数目，
missing export、错误 arity 或未知 handle 明确失败。结果容器在下一次 native 操作前重置，
adapter 必须在此之前将需要的字符串、mutation 与 command 数据复制到宿主所有对象。

键盘事件 record 直接传递已有 `key`、`modifiers`、`native_scancode`（合成事件为 -1）与
`repeat`（布尔值；首次按下和释放为 false）。小键盘与左右修饰键保持独立身份，
CapsLock/NumLock 保留在 modifier 位中。键盘事件的 `key_name` 为原生当前布局提供的 UTF-8 可打印键名，
无名称时为空字符串，不等于 Shift 后字符或提交文本。`shifted_key_name` 为原生 Shift-only 布局转换，
macOS 使用真实 NSEvent 同步作用域，X11 查询回调时当前 XKB 布局组；无可靠转换时为空字符串。
`base_layout_key` 为标准 PC-101 物理键参考 Unicode 编码（字母为小写），
不可映射、国际扩展键、小键盘及功能键为 0；与当前布局、Shift 映射、提交文本无关。
按键不合成 TextInput；IME 构字、提交文本仍为独立事件。
`key_input_id` 为 Window 内原生按下/重复与实际普通提交文本的关联 ID。
目前仅 Cocoa 的同一原生解释作用域可提供，释放、IME 会话和未关联事件为 0；
原生 keyDown: 成功返回后通过 `key_input_complete` 通知事务结束，即使未提交文本也通知。
`composition_observed` 仅表示该作用域观察到构字活动，不推断按键是否被 IME 消费。
gUIkits 路由以原始 generation 和 focus revision 验证所有关联事件；焦点丢失则退役，
不向新控件派发旧事务的文本或结束通知。终端组包及 Kitty 编码仍归 ClearTTY。
构字更新的 `composition_caret` 为构字 UTF-8 文本中的字节偏移；-1 表示原生输入没有提供位置。
`composition_clauses` 是有序 record 列表，每项包含半开 UTF-8 字节范围 `begin` / `end`
和 `attribute`（`unknown`、`input`、`converted`、`target_converted`、`target_input`、
`input_error`、`fixed_converted`、`selected`、`emphasized`）。后两种仅表示原生选区或强调样式，
不推断转换状态。无原生子句数据或非构字事件时为真正的空列表。
沿用既有未被控件消费的事件通知契约，不增加旁路观察接口。
不新增旧名称别名或另一套脚本输入接口。真实 XML 应用的 press/repeat/release 回归分别由
Toad Interpreter/JIT 执行，纳入现有 Runtime conformance 的 Linux XML 作业。

事件、帧与服务 completion 使用各自声明的 record；request ID、generation 等整数必须
能表示为 Toad 的 `int64`。越界、无效字符串、非有限数值或不匹配字段类型均直接返回错误。

## 4. 状态变更与服务

callback 返回 `null` 或包含 `mutations` / `commands` 的 effect record。
adapter 校验所有字段、操作名、值和 batch 限额后才返回完整结果。未知字段、错误类型和
超额结果使整个 callback 失败，不能返回已解码的前半批效果。

`ScriptController` 将 mutation batch 交给现有 `UiMutationEngine`，继续遵守 UI handle
作用域、generation、组件生命周期和事务提交规则。typed style 更新仍经过同一
`StylePropertyRegistry`；脚本不能绕过属性类型、取值或 dirty-impact 规则。

服务请求交给现有应用 dispatcher。异步工作者只向 completion queue 发布宿主所有数据，
不调用 Toad instance；completion 在 UI owner thread 返回 controller。unmount、reload、
旧 generation 和迟到 completion 继续由现有应用/controller 规则处理。

controller fault 后不继续执行其后续 callback；恢复使用显式 reload。候选应用发布前的
编译、required export、mount 或属性验证失败，不替换当前活动应用。

## 5. 资源限制与能力

`ToadControllerOptions` 分为 compile、instance 和 call limits。未显式设置的零值采用
SDK 自身的有界默认值，不能解释成无限资源。interrupt callback 的用户数据由调用者
借出，必须活到模块销毁；callback 在模块 owner thread 的 native 调用中同步执行。

adapter 保留现有 native-plugin authorizer 拒绝策略。Toad 的
`TOAD_SCRIPT_MODULE_EXPLICIT_CALLS` 是另一项可选语言能力策略，会改变 imports、动态调用
和 ambient I/O 的可用性；本次 SDK 迁移不隐式启用它。

错误在 adapter 边界转换为明确的 `ScriptModuleErrorCode` 与 SDK 诊断。不能用空成功值、
丢弃效果、切换 interpreter/JIT 或重建另一套运行时掩盖失败。

## 6. SDK、构建与部署

本轮选择的正式发布组合为：

| 包 | 版本 | 公开 target / root |
| --- | --- | --- |
| [SaltsBase](https://github.com/qigao/salts-base/releases/tag/v0.1.17) | 0.1.17 | `salts` 等；`SALTS_BASE_ROOT` |
| [CMeta](https://github.com/qigao/cmeta/releases/tag/v0.1.15) | 0.1.15 | `cmeta_cmeta` / `cmeta_plugin`；`CMETA_ROOT` |
| [SaltsUtils](https://github.com/qigao/salts-utils/releases/tag/v0.1.16) | 0.1.16 | `data_bind` 等；`SALTS_UTILS_ROOT` |
| [ToadScript](https://github.com/qigao/ToadScript/releases/tag/v0.1.6) | 0.1.6 | `toad_script`；`TOAD_ROOT` |

Toad v0.1.6 的发布提交为 `40b1247ba23b22d7d9a6483075a1b31ba33dfc8a`。
`slate exec restore-sdks` 校验发布包及其依赖版本，为 `toad_script` 写入 Slate 导入配置。
`slate run` 随应用部署 Toad 以及对应的 `salts`、`salts_parser_regex` 和 `data_bind` 运行库。
SDK roots 指向安装前缀。

现有生产源同步消费当前 SaltsBase 的 Core、线程、Unicode、文件和 Markdown 接口，
反射来自独立 CMeta。正常应用不需要引入 CNet/CHttp 来满足 Toad Script 的依赖。

Windows 使用 LLVM-MinGW；Linux/macOS 使用 clang。沿现有依赖缓存和真实应用工作流
下载/构建，不增加 installer/consumer、header/compiler 探测或验收发布器。关闭 Toad
feature 后，原生 UI/controller 路径不查找或链接 Toad SDK。

## 7. 验证范围

使用已有目标验证本次迁移：

- `test_toad_controller`：Interpreter/JIT 生命周期、completion 值、export/arity、
  类型和数值边界、限额、interrupt、完整 effect batch、真实 Box/typed style mutation，
  以及冷缓存和已缓存 export 的跨线程拒绝。
- `test_toad_application`：真实 XML、application builder 与 Toad factory。
- `test_desktop_editor_controller`：真实 `editor.toad`、请求身份及服务 completion。
- `test_script_controller`、应用 completion/dispatcher 和 plugin tests：现有状态归属、
  reload、旧 generation、停止与回收回归。
- `test_guikits_chart_toad` 验证 XML、Toad 和图表的集成。X11 窗口输入和截图套件覆盖桌面编辑器。

每个结果记录实际 source HEAD、SDK 版本、执行模式和平台。仅编译 adapter 不能证明
脚本运行或 GUI 通过；软件 OpenGL 与硬件 GPU 分开记录。#411 记录当前证据和未完成项。

## 8. 与 Slang 路线的关系

Slang 接入由 #79/#80/#81 管理；Native Tailwind 与类型化效果参数由 #17/#97/#100 管理。
Toad 通过受控 host binding 更新参数，不在普通 callback 中编译 shader，不持有 GPU
资源，也不替代原生动画采样。第一条颜色矩阵应用链路及后续离屏合成由 #414 组织验收。

本次迁移保留当前布局、样式、动画和 renderer 行为。Native Tailwind、ShaderSystem、
retained-mode 与多 Surface 的独立工作不因 SDK 命名更新而被标记完成。
