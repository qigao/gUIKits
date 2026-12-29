# gUIkits Shadcn Conformance

此目录中的 conformance fixtures 用于验证 `gUIkits` 是否能承载 `shadcn` 常见组件所依赖的高频 CSS / state 语义。

应用链接 `gUIkits_presets`，包含 `<gUIkits/presets/shadcn.h>` 后即可使用 `gUIkits::shadcn_style_layer()` 加载原生组件样式与亮色、暗色主题。[shadcn/ui 示例](../examples/shadcn_gallery/README.md)

## Ready scope

当前目标是 **default utility runtime ready**：普通 `Box(renderer)` 无需额外初始化即可使用内嵌 Tailwind-like utility catalog 与 light/dark/system theme；显式 utility 缺失会在运行时 fail fast。

运行时只编译白名单中的 token。Tailwind 配置和插件系统不在支持范围内。

当前闭环包含：

- `tools/shadcn/fetch_registry.ps1`
  从官方 `https://ui.shadcn.com/r/{name}.json` 抓 registry item，并提取 class token 摘要。
- `tools/shadcn/check_registry_coverage.ps1`
  离线检查已缓存 registry summary 是否都能被 `utility_whitelist.json` 覆盖。
- `gUIkits/assets/utility_whitelist.json`
  维护 gUIkits 支持的 Tailwind 工具类目录。
- `gUIkits/tests/shadcn/manifests/*_manifest.json`
  分层维护 conformance fixtures：
  - `compute_style_manifest.json`
  - `host_bridge_manifest.json`
  - `behavior_time_manifest.json`
  - `render_semantic_manifest.json`
- `gUIkits/tests/components/test_shadcn_conformance.cpp`
  用 TinyTest 驱动真实 `Box + Widget + 原生样式` 更新链，校验 create / compute / state bridge。

当前 fixture 覆盖：

- `compute-style`
  - `button` 的 `focus-visible + ring/outline`
  - `input/textarea` 的 `placeholder-shown + selection + caret-color`
- `host-bridge`
  - `select / checkbox / switch / tabs / modal / dropdown`
  - `accordion / toggle-group / radio`
  - `table / tree`
- `behavior-time`
  - `tooltip` 的 delayed-open / side bridge
  - `toast` 的 live region / open state
- `render-semantic`
  - `button` 的 ring / outline draw rect
  - `dropdown` 的 open overlay draw rect + text
  - `tooltip` 的 visible overlay background + text

抓取官方 registry 示例：

```powershell
powershell -ExecutionPolicy Bypass -File tools/shadcn/fetch_registry.ps1 -Name button,input,select,accordion,toast
```

检查已缓存 registry 的 Tailwind-like utility 覆盖：

```powershell
pwsh -NoProfile -ExecutionPolicy Bypass -File tools/shadcn/check_registry_coverage.ps1
```

## Registry 与控件测试

离线 registry 测试核对缓存中的 class token 能否编译为原生样式层。控件的状态、交互和渲染由原生 widget 测试分别验证。

## Tailwind 工具类

当前 utility 支持是显式白名单，不是完整 Tailwind 编译器。`gUIkits/assets/utility_whitelist.json` 中的 `tokens` 是主事实源：每个 key 是一个 class token，value 描述原生样式声明和匹配条件。常见形态包括：

- `kind: "decl"`：直接声明，如 `bg-primary`、`w-[1200px]`、`[&_svg]:size-4`。
- `kind: "conditional"`：带状态或属性条件，如 `focus-visible:ring-1`、`data-[state=open]:animate-in`。
- `kind: "pseudo"`：映射到伪元素，如 `placeholder:text-muted-foreground`、`file:text-sm`。
- `kind: "macro"`：展开为多个已知 token，用于复用组合语义。

用 `gUIkits::tailwind::find_missing_tokens(whitelist, tokens)` 检查输入。
`Box` 默认内嵌目录，应用使用 `add_utility()` 或 `add_utilities()`，自定义目录使用 `enable_utility_jit()`。
测试清单用 `nativeStyles` 数组保存样式程序。工具类目录中的 `target` 定义结构化路径，`minWidth` 和 `dark` 等字段限定生效环境。
详见[应用迁移](APP_MIGRATION.md#原生样式迁移)。

## Registry coverage

`tools/shadcn/fetch_registry.ps1` 用于抓取官方 registry item，并在 `gUIkits/tests/shadcn/registry-cache` 写入 `*.registry.json` 与 `*.summary.json`。summary 中的 `extracted_class_tokens` 是 coverage 脚本和 `test_tailwind_whitelist` 使用的输入。

按组件刷新 registry cache：

```powershell
pwsh -NoProfile -ExecutionPolicy Bypass -File tools/shadcn/fetch_registry.ps1 -Name button,input,select,accordion,toast
```

检查指定组件的 utility 覆盖：

```powershell
pwsh -NoProfile -ExecutionPolicy Bypass -File tools/shadcn/check_registry_coverage.ps1 -Name button,input,select
```

检查全部已缓存 summary：

```powershell
pwsh -NoProfile -ExecutionPolicy Bypass -File tools/shadcn/check_registry_coverage.ps1
```

`check_registry_coverage.ps1` 是离线检查：它读取本地 registry cache 和 `utility_whitelist.json`，过滤明显的源码标识符 token 后，报告缺失的 utility token。脚本失败时应优先判断 token 是否属于 gUIkits 当前迁移范围；若属于，则补 whitelist 和相邻 fixture；若不属于，应在迁移计划中记录缺口，不要把未知 token 静默忽略。

## 运行时验证

`test_tailwind_whitelist` 将各组件的 token 列表交给 `UtilityJit::replace_tokens`，
再用 `StyleEngine::set_utilities` 编译实际样式层。`test_shadcn_conformance` 加载清单中的
`nativeStyles`，验证布局、状态和渲染。普通语义 class 可以直接作为样式目标，显式声明未知工具类会失败。

## 已知限制

- 当前支持目标是 shadcn 高频组件和 demo 迁移所需的 Tailwind-like 子集，不承诺兼容完整 Tailwind 语法、插件系统或主题解析。
- `utility_whitelist.json` 是手工维护的显式白名单；缺失 token 会由 `missing_utility_tokens` 或 registry coverage 暴露。
- 原生声明 仍受 gUIkits style engine 能力约束。选择器、伪类、属性条件、媒体查询、伪元素、`ring` / `ring-offset` 等支持范围以 `gUIkits/docs/CSS_SUPPORT_MATRIX.md` 和相邻测试为准。
- registry coverage 只证明 token 已有白名单展开，不等同于完整视觉一致性；仍需 conformance fixture、渲染语义测试或人工/截图验证补充。

## 本地验证

```powershell
slate test --preset native
slate run --preset native --target widget_demo
```
