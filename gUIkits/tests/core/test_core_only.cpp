#include <gUIkits/core/box.h>
#include <gUIkits/core/widget_registry.h>
#include <gUIkits/ui_xml.h>
#include <tinytest.hpp>
#include <type_traits>
#include <utility>

namespace {

static_assert(std::is_same_v<decltype(std::declval<gUIkits::Element&>().computed_style()),
                             const gUIkits::ComputedStyle&>);
static_assert(std::is_same_v<decltype(std::declval<const gUIkits::Element&>().computed_style()),
                             const gUIkits::ComputedStyle&>);

// Deliberately not a type from the component library.
class Flag final : public gUIkits::Widget, public gUIkits::CheckedValueWidget {
public:
  const char* type_name() const override { return "Flag"; }
  void emit_render_commands(const gUIkits::Element&, gUIkits::RenderCommandList&) override {}
  bool is_checked() const override { return checked_; }
  void set_checked(bool value) override { checked_ = value; }
  void activate() {
    checked_ = !checked_;
    emit_host_change(checked_ ? "true" : "false");
  }
private:
  bool checked_ = false;
};

} // namespace

spec("Headless Core") {
  it("keeps full IDs distinct across lookup, matching and style changes") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("main");
    auto* first = box.create("div", "costarring");
    auto* second = box.create("div", "liquid");
    root->append(first);
    root->append(second);
    box.set_root(root);
    box.set_viewport(320, 200);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("costarring")}).set("width", "80px");
      layer.rule({id("liquid")}).set("width", "40px");
      layer.rule({id("renamed")}).set("width", "60px");
      return layer;
    }()));
    box.update();
    check(first->tag_name() == gUIkits::Symbol("div"));
    check(first->element_id() == second->element_id());
    check(first->element_id_text() != second->element_id_text());
    check(box.get_by_id("liquid") == second);
    check(box.query_selector("#liquid") == second);
    check(first->computed_style().width == 80.0f);
    check(second->computed_style().width == 40.0f);
    first->set_element_id("renamed");
    box.update();
    check(box.get_by_id("costarring") == nullptr);
    check(box.get_by_id("renamed") == first);
    check(first->computed_style().width == 60.0f);
    first->set_element_id("");
    check(first->element_id() == gUIkits::Symbol{});
    check(first->element_id_text().empty());
    check(box.get_by_id("renamed") == nullptr);
  }

  it("mounts plain XML and projects a custom widget without standard components") {
    using namespace gUIkits;
    auto registry = WidgetRegistry::elements();
    check(registry.contains("main") && registry.contains("repeat"));
    check(!registry.contains("button"));
    check(!compile_ui_xml(R"(<ui name="Missing"><button/></ui>)", registry, {}));
    check(!registry.register_widget("flag", [](const UiNodeDefinition&) {
      return std::make_unique<Flag>();
    }, UiContentModel::Empty));
    const auto compiled = compile_ui_xml(
        R"(<ui name="Plain"><main><span id="caption">Ready</span><flag id="flag"/></main></ui>)",
        registry, {});
    check(static_cast<bool>(compiled));
    if (!compiled) return;
    Box box(nullptr);
    const auto mounted = UiDocumentInstantiator::instantiate(box, *compiled.program, registry);
    check(static_cast<bool>(mounted));
    if (!mounted) return;
    auto* flag = box.get_by_id("flag");
    auto* caption = box.get_by_id("caption");
    check(flag && caption);
    if (!flag || !caption) return;
    auto& runtime = box.bindings();
    runtime.inputs().set_bool("ready", true);
    runtime.inputs().set_string("title", "Done");
    runtime.targets().bind_checked(*flag, "ready");
    runtime.targets().bind_text(*caption, "title");
    box.update();
    auto* value = flag->widget_as<Flag>();
    check(value && value->is_checked());
    if (!value) return;
    check(caption->text() == "Done");
    runtime.inputs().set_bool("ready", false);
    box.update();
    check(!value->is_checked());
    value->activate();
    check(runtime.inputs().boolean("ready"));
  }
}
