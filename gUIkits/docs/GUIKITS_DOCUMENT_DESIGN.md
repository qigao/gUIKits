# gUIkits XML 文档设计

gUIkits 通过 `compile_ui_xml` 将 HTML 风格的 XML 元素、属性、事件和绑定编译成不可变的 `CompiledUiProgram`。桌面应用通过 `DesktopApplicationBuilder::xml_entry` 加载同一格式。

```xml
<ui name="MainWindow" xmlns:on="urn:guikits:event">
  <main id="root" class="flex min-h-screen flex-col" role="application">
    <header id="toolbar" class="app-toolbar">Editor</header>
    <button id="save" class="rounded-md px-4 py-2" on:click="save_document">
      Save
    </button>
  </main>
</ui>
```

每个文档有一个根元素。显式 ID 在文档中唯一，事件和绑定的目标需要 ID。`UiDocumentLimits` 限制源文件、树深度、节点和资源的大小，并通过 `UiDocumentError` 返回诊断。

## 加载与所有权

```cpp
#include <gUIkits/core/box.h>
#include <gUIkits/ui_document.h>
#include <gUIkits/ui_xml.h>

int main() {
  const auto compiled = gUIkits::compile_ui_xml(
      R"(<ui name="Main"><main id="root"/></ui>)");
  if (!compiled) return 1;

  gUIkits::Box box(nullptr);
  const auto installed =
      gUIkits::UiDocumentInstantiator::instantiate(box, *compiled.program);
  return installed ? 0 : 2;
}
```

`parse_ui_xml` 返回只读 `UiDocumentDefinition`。原生组件可构造定义并通过 `compile_ui_definition` 使用同一验证和语义编译流程。

`UiDocumentInstantiator` 在提交前验证目标 Box、节点 ID、布局与样式数据，并在 Box 外构建分离的 Element 树。提交成功后，Box 拥有 Element 及其 ID 索引。宿主通过 `WidgetRegistry` 注册控件和工厂。

`on:` 事件和 `bind:` 绑定在编译阶段解析。Toad 控制器通过 `{id, generation}` 句柄访问 Box 所有的 Element。参见 [Toad 控制器设计](TOAD_CONTROLLER_DESIGN.md)。
