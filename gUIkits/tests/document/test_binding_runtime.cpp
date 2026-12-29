#include <gUIkits/binding_runtime.h>
#include <gUIkits/components/button_widget.h>
#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/components/dropdown_widget.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/registry.h>
#include <gUIkits/components/switch_widget.h>
#include <gUIkits/components/tabs_widget.h>
#include <gUIkits/components/textarea_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/json_value.h>
#include <gUIkits/style_program.h>
#include <gUIkits/style_property.h>
#include <gUIkits/ui_document.h>
#include <gUIkits/ui_xml.h>
#include <tinytest.hpp>

#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>

namespace {

gUIkits::JsonValue utility_fixture() {
  return gUIkits::JsonValue{{"tokens",
                         {{"flex",
                           {{"kind", "decl"},
                            {"decls", {{"display", "flex"}}}}},
                          {"hidden",
                           {{"kind", "decl"},
                            {"decls", {{"display", "none"}}}}}}}};
}

struct PreboundRehashResult {
  std::string initial_value;
  std::string updated_value;
  bool unrelated_inputs_skipped = false;
  std::uint64_t initial_evaluations = 0;
  std::uint64_t final_evaluations = 0;
};

#if defined(_MSC_VER)
__declspec(noinline)
#endif
PreboundRehashResult run_prebound_rehash_scenario() {
  auto box = std::make_unique<gUIkits::Box>(nullptr);
  auto* root = box->create("div", "root");
  box->set_root(root);
  auto& runtime = box->bindings();

  runtime.inputs().set_number("progress", 2.0);
  runtime.targets().bind_custom_property(*root, "--value", "progress * 3", "");
  if (!runtime.update()) {
    throw std::runtime_error("initial binding update was skipped");
  }

  PreboundRehashResult result;
  const auto* initial_value = root->custom_property("--value");
  if (!initial_value) {
    throw std::runtime_error("initial binding value was not applied");
  }
  result.initial_value = *initial_value;
  result.initial_evaluations = runtime.stats().evaluation_count;

  for (int i = 0; i < 512; ++i) {
    runtime.inputs().set_number("unrelated-" + std::to_string(i), i);
  }
  result.unrelated_inputs_skipped = !runtime.update() &&
      runtime.stats().evaluation_count == result.initial_evaluations;

  runtime.inputs().set_number("progress", 5.0);
  if (!runtime.update()) {
    throw std::runtime_error("changed binding input was skipped");
  }
  const auto* updated_value = root->custom_property("--value");
  if (!updated_value) {
    throw std::runtime_error("updated binding value was not applied");
  }
  result.updated_value = *updated_value;
  result.final_evaluations = runtime.stats().evaluation_count;
  return result;
}

}  // namespace

spec("Element exposes HTML-style class and custom property APIs") {
  it("tokenizes and replaces complete class attributes") {
    gUIkits::Element element;
    element.add_classes(
        " flex items-center  data-[state=open]:bg-accent rounded-md ");

    check(element.has_class(gUIkits::graphics::Symbol("flex")));
    check(element.has_class(gUIkits::graphics::Symbol("items-center")));
    check(element.has_class(gUIkits::graphics::Symbol("data-[state=open]:bg-accent")));
    check_equal(element.class_names().size(), 4);

    element.set_attribute("class", "grid gap-4 grid-cols-2");
    check_false(element.has_class(gUIkits::graphics::Symbol("flex")));
    check(element.has_class(gUIkits::graphics::Symbol("grid")));
    check(element.has_attribute("class"));
    check_equal(*element.attribute("class"), "gap-4 grid grid-cols-2");

    element.toggle_class("hidden", true);
    check(element.has_class(gUIkits::graphics::Symbol("hidden")));
    check(element.replace_class("hidden", "block"));
    check_false(element.has_class(gUIkits::graphics::Symbol("hidden")));
    check(element.has_class(gUIkits::graphics::Symbol("block")));

    element.remove_attribute("class");
    check(element.class_names().empty());
    check_false(element.has_attribute("class"));
  }

  it("keeps inline custom properties outside computed style state") {
    gUIkits::Element element;
    element.set_custom_property("--progress", "42%");
    check_equal(*element.custom_property("--progress"), "42%");
    element.remove_custom_property("--progress");
    check_null(element.custom_property("--progress"));

    check_throws_as(element.set_custom_property("progress", "42%"),
                    std::invalid_argument);
  }
}

spec("UiBindingRuntime projects typed C++ inputs through the expression AST") {
  it("updates classes attributes text and CSS variables") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* label = box.create("label", "status");
    root->append(label);
    box.set_root(root);
    box.set_viewport(320.0f, 120.0f);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("status")}).set("width", "var(--progress)");
      layer.rule({id("status").cls("active").attr("data-state", "open")}).set("height", "40px");
      return layer;
    }()));

    auto& runtime = box.bindings();
    runtime.inputs().set_number("progress", 0.25);
    runtime.inputs().set_bool("enabled", true);
    runtime.inputs().set_string("title", "Ready");

    const auto class_binding =
        runtime.targets().bind_class(*label, "active", "enabled && progress > 0");
    runtime.targets().bind_class(*label, "has-progress", "progress > 0");
    check(class_binding);
    runtime.targets().bind_attribute(*label, "data-state", "enabled", "open",
                                     "closed");
    runtime.targets().bind_text(*label, "title");
    runtime.targets().bind_custom_property(*label, "--progress",
                                           "progress * 200", "px");

    box.update();
    check(label->has_class(gUIkits::graphics::Symbol("active")));
    check(label->has_class(gUIkits::graphics::Symbol("has-progress")));
    check_equal(*label->attribute("data-state"), "open");
    check_equal(label->text(), "Ready");
    check_equal(*label->custom_property("--progress"), "50px");
    check_within(label->computed_style().width, 50.0f, 0.001f);
    check_within(label->computed_style().height, 40.0f, 0.001f);

    const auto first_stats = runtime.stats();
    check_equal(first_stats.binding_count, 5);
    box.update();
    const auto unchanged_stats = runtime.stats();
    check(unchanged_stats.update_count == first_stats.update_count + 1);
    check(unchanged_stats.evaluation_count == first_stats.evaluation_count);

    runtime.inputs().set_number("progress", 0.5);
    runtime.inputs().set_bool("enabled", false);
    runtime.inputs().set_string("title", "Paused");
    box.update();
    check_false(label->has_class(gUIkits::graphics::Symbol("active")));
    check(label->has_class(gUIkits::graphics::Symbol("has-progress")));
    check_equal(*label->attribute("data-state"), "closed");
    check_equal(label->text(), "Paused");
    check_equal(*label->custom_property("--progress"), "100px");
    check_within(label->computed_style().width, 100.0f, 0.001f);
    check(runtime.stats().evaluation_count > unchanged_stats.evaluation_count);
  }

  it("keeps prebound AST inputs valid when the data map rehashes") {
    const auto result = run_prebound_rehash_scenario();
    check_equal(result.initial_value, "6");
    check(result.unrelated_inputs_skipped);
    check_equal(result.updated_value, "15");
    check(result.final_evaluations == result.initial_evaluations + 1);
  }

  it("restores targets when a binding is removed") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    root->add_class("base");
    root->set_text("original");
    box.set_root(root);

    auto& runtime = box.bindings();
    runtime.inputs().set_bool("visible", true);
    runtime.inputs().set_string("text", "bound");
    const auto class_binding =
        runtime.targets().bind_class(*root, "visible", "visible");
    const auto text_binding = runtime.targets().bind_text(*root, "text");
    box.update();
    check(root->has_class(gUIkits::graphics::Symbol("visible")));
    check_equal(root->text(), "bound");

    check(runtime.targets().unbind(class_binding.id));
    check(runtime.targets().unbind(text_binding.id));
    check_false(root->has_class(gUIkits::graphics::Symbol("visible")));
    check(root->has_class(gUIkits::graphics::Symbol("base")));
    check_equal(root->text(), "original");
  }

  it("binds a complete Tailwind class string with exclusive ownership") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    root->set_classes("base rounded-md");
    box.set_root(root);
    box.enable_utility_jit(utility_fixture());

    auto& runtime = box.bindings();
    runtime.inputs().set_string("classes", "flex items-center gap-4");
    const auto classes_binding =
        runtime.targets().bind_classes(*root, "classes");
    box.update();
    check(root->has_class(gUIkits::graphics::Symbol("flex")));
    check(root->has_class(gUIkits::graphics::Symbol("gap-4")));
    check_false(root->has_class(gUIkits::graphics::Symbol("base")));
    check(root->computed_style().display == gUIkits::Display::Flex);

    runtime.inputs().set_string("classes", "hidden");
    box.update();
    check(root->computed_style().display == gUIkits::Display::None);

    check_throws_as(runtime.targets().bind_class(*root, "active", "1"),
                    std::invalid_argument);

    check(runtime.targets().unbind(classes_binding.id));
    check(root->has_class(gUIkits::graphics::Symbol("base")));
    check(root->has_class(gUIkits::graphics::Symbol("rounded-md")));
    check_false(root->has_class(gUIkits::graphics::Symbol("flex")));
  }

  it("binds explicit utilities without creating a second target owner") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    box.set_root(root);

    auto& runtime = box.bindings();
    runtime.inputs().set_bool("enabled", true);
    const auto utility_binding =
        runtime.targets().bind_utility(*root, "flex", "enabled");
    box.update();
    check(root->utility_names().count("flex") == 1);
    check(root->computed_style().display == gUIkits::Display::Flex);

    runtime.inputs().set_bool("enabled", false);
    box.update();
    check(root->utility_names().count("flex") == 0);
    check(root->computed_style().display == gUIkits::Display::Block);
    check_throws_as(runtime.targets().bind_classes(*root, "missing-input"),
                    std::invalid_argument);
    check_throws_as(runtime.targets().bind_utility(
                        *root, "not-a-utility", "enabled"),
                    std::invalid_argument);
    check_true(runtime.targets().unbind(utility_binding.id));
  }

  it("inherits bound custom properties through the CSS cascade") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* child = box.create("div", "child");
    root->append(child);
    root->set_custom_property("--bound-width", "12px");
    box.set_root(root);
    box.set_viewport(320.0f, 120.0f);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("child")}).set("width", "var(--bound-width, 7px)");
      return layer;
    }()));

    auto& runtime = box.bindings();
    runtime.inputs().set_number("width", 25.0);
    const auto binding = runtime.targets().bind_custom_property(
        *root, "--bound-width", "width", "px");
    box.update();
    check_within(child->computed_style().width, 25.0f, 0.001f);

    runtime.inputs().set_number("width", 50.0);
    box.update();
    check_within(child->computed_style().width, 50.0f, 0.001f);

    check(runtime.targets().unbind(binding.id));
    box.update();
    check_within(child->computed_style().width, 12.0f, 0.001f);

    root->remove_custom_property("--bound-width");
    box.update();
    check_within(child->computed_style().width, 7.0f, 0.001f);
  }

  it("binds editable widget values in both directions") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* input_element =
        box.create_widget<gUIkits::InputWidget>("input", "name");
    auto* textarea_element =
        box.create_widget<gUIkits::TextAreaWidget>("textarea", "notes");
    root->append(input_element);
    root->append(textarea_element);
    box.set_root(root);
    box.set_viewport(320.0f, 160.0f);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"display", "flex"},
          {"flex-direction", "column"},
      });
      layer.rule({
          {id("name")},
          {id("notes")}
      }).set({
          {"width", "300px"},
          {"height", "48px"},
      });
      return layer;
    }()));

    auto* input = static_cast<gUIkits::InputWidget*>(input_element->widget);
    auto* textarea =
        static_cast<gUIkits::TextAreaWidget*>(textarea_element->widget);
    input->set_text("input-original");
    textarea->set_text("textarea-original");

    int input_callback_count = 0;
    input->set_change_callback(
        [&](const std::string&) { ++input_callback_count; });

    auto& runtime = box.bindings();
    runtime.inputs().set_string("name", "Alice");
    runtime.inputs().set_string("notes", "First line");
    const auto name_binding =
        runtime.targets().bind_value(*input_element, "name");
    const auto notes_binding =
        runtime.targets().bind_value(*textarea_element, "notes");
    box.update();

    check_equal(input->text(), "Alice");
    check_equal(textarea->text(), "First line");
    check_equal(input_callback_count, 0);

    check(input->handle_event(gUIkits::Event::text_input("!"),
                              *input_element));
    check(textarea->handle_event(gUIkits::Event::text_input("!"),
                                 *textarea_element));
    check_equal(runtime.inputs().string("name"), input->text());
    check_equal(runtime.inputs().string("notes"), textarea->text());
    check_equal(input_callback_count, 1);

    runtime.inputs().set_string("name", "External");
    box.update();
    check_equal(input->text(), "External");
    check_equal(input_callback_count, 1);

    check(runtime.targets().unbind(name_binding.id));
    check(runtime.targets().unbind(notes_binding.id));
    check_equal(input->text(), "input-original");
    check_equal(textarea->text(), "textarea-original");

    check(input->handle_event(gUIkits::Event::text_input("?"),
                              *input_element));
    check_equal(runtime.inputs().string("name"), "External");
  }

  it("skips copied value callbacks after an earlier observer unbinds them") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* field = box.create_widget<gUIkits::InputWidget>("input", "field");
    auto* sibling =
        box.create_widget<gUIkits::TextAreaWidget>("textarea", "sibling");
    root->append(field);
    root->append(sibling);
    box.set_root(root);
    auto* input = static_cast<gUIkits::InputWidget*>(field->widget);
    auto* textarea = static_cast<gUIkits::TextAreaWidget*>(sibling->widget);
    auto& runtime = box.bindings();
    runtime.inputs().set_string("field", "original");
    runtime.inputs().set_string("sibling", "separate");

    gUIkits::UiBindingId field_id = 0;
    bool unbound_during_edit = false;
    bool active_during_edit = false;
    const auto witness = input->add_edit_observer([&](const std::string&) {
      unbound_during_edit = runtime.targets().unbind(field_id);
      const auto active = box.inspect_subtree_borrowers(field);
      active_during_edit = active && active.widget_edit_notification_active &&
                           active.widget_edit_observers == 1;
    });
    const auto bound = runtime.targets().bind_value(*field, "field");
    const auto sibling_binding = runtime.targets().bind_value(*sibling, "sibling");
    check(bound && sibling_binding);
    field_id = bound.id;
    const auto before = box.inspect_subtree_borrowers(field);
    check(static_cast<bool>(before));
    check_equal(before.widget_edit_observers, std::size_t{2});
    check_false(before.widget_edit_notification_active);

    check(input->handle_event(gUIkits::Event::text_input("!"), *field));
    check(unbound_during_edit);
    check(active_during_edit);
    check_equal(runtime.inputs().string("field"), "original");
    check(input->remove_edit_observer(witness));
    const auto after = box.inspect_subtree_borrowers(field);
    check(static_cast<bool>(after));
    check_equal(after.widget_edit_observers, std::size_t{0});
    check_false(after.widget_edit_notification_active);

    check(textarea->handle_event(gUIkits::Event::text_input("?"), *sibling));
    check_equal(runtime.inputs().string("sibling"), textarea->text());
    check(runtime.targets().unbind(sibling_binding.id));

    bool textarea_active = false;
    const auto throwing_observer = textarea->add_edit_observer(
        [&](const std::string&) {
          const auto snapshot = box.inspect_subtree_borrowers(sibling);
          textarea_active = snapshot && snapshot.widget_edit_notification_active;
          throw std::logic_error("observer stopped the notification");
        });
    check_throws_as(textarea->handle_event(gUIkits::Event::text_input("?"), *sibling),
                    std::logic_error);
    check(textarea_active);
    check_false(box.inspect_subtree_borrowers(sibling).widget_edit_notification_active);
    check(textarea->remove_edit_observer(throwing_observer));
  }

  it("reports opaque editable widgets and rejects a mismatched widget host") {
    struct CustomInputWidget : gUIkits::InputWidget {};

    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* field = box.create_widget<CustomInputWidget>("input", "extension");
    auto* sibling = box.create_widget<gUIkits::InputWidget>("input", "sibling");
    root->append(field);
    root->append(sibling);
    box.set_root(root);

    const auto extension = box.inspect_subtree_borrowers(field);
    check(static_cast<bool>(extension));
    check(extension.widget_edit_observers_unknown);
    check_false(box.inspect_subtree_borrowers(sibling).widget_edit_observers_unknown);

    auto* original = field->widget;
    field->widget = sibling->widget;
    const auto invalid = box.inspect_subtree_borrowers(field);
    field->widget = original;
    check(invalid.error == gUIkits::BoxSubtreeBorrowErrorCode::InconsistentTree);
  }

  it("removes the observer from a rejected duplicate value binding") {
    gUIkits::Box box(nullptr);
    auto* field = box.create_widget<gUIkits::InputWidget>("input", "field");
    box.set_root(field);
    auto* input = static_cast<gUIkits::InputWidget*>(field->widget);
    auto& runtime = box.bindings();
    runtime.inputs().set_string("active", "first");
    runtime.inputs().set_string("rejected", "original");
    check(runtime.targets().bind_value(*field, "active"));
    check_throws_as(runtime.targets().bind_value(*field, "rejected"),
                    std::invalid_argument);

    check(input->handle_event(gUIkits::Event::text_input("!"), *field));
    check_equal(runtime.inputs().string("active"), input->text());
    check_equal(runtime.inputs().string("rejected"), "original");
    check_equal(runtime.stats().binding_count, std::size_t{1});
  }

  it("rejects invalid input lifetimes values and binding definitions") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    box.set_root(root);
    auto& runtime = box.bindings();
    runtime.inputs().set_bool("enabled", true);

    check_throws_with(runtime.targets().bind_text(*root, "missing"),
                      "UI binding references a missing input: missing");
    check_throws_as(runtime.targets().bind_class(*root, "active", "enabled && ("),
                    std::invalid_argument);
    check_throws_as(
        runtime.targets().bind_custom_property(*root, "width", "enabled", "px"),
        std::invalid_argument);
    check_throws_as(runtime.inputs().set_number(
                        "invalid", std::numeric_limits<double>::infinity()),
                    std::invalid_argument);
    runtime.inputs().set_string("value", "text");
    check_throws_as(runtime.targets().bind_value(*root, "value"),
                    std::invalid_argument);
    check_throws_as(runtime.inputs().number("value"), std::invalid_argument);
    check_throws_as(runtime.inputs().string("missing-value"),
                    std::invalid_argument);

    const auto binding =
        runtime.targets().bind_class(*root, "active", "enabled");
    check_throws_as(runtime.targets().bind_class(*root, "active", "enabled"),
                    std::invalid_argument);
    check_throws_as(runtime.inputs().erase("enabled"), std::invalid_argument);
    check(runtime.targets().unbind(binding.id));
    check(runtime.inputs().erase("enabled"));
    check_false(runtime.inputs().contains("enabled"));
  }
}

spec("UiBindingRuntime projects numeric values through StylePropertyRegistry") {
  it("rejects bounded numbers before narrowing and retains the previous override") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("img", "preview");
    box.set_root(root);
    const auto* property = gUIkits::find_registered_style_property("image-tint-strength");
    check_not_null(property);
    check_true(root->set_registered_style_number(*property, 0.25));
    check_false(root->set_registered_style_number(*property, std::nextafter(1.0, 2.0)));
    check_false(root->set_registered_style_number(*property, std::nextafter(0.0, -1.0)));
    check_false(root->set_registered_style_number(*property, (std::numeric_limits<double>::max)()));
    check_within(*root->registered_style_number(property->id), 0.25f, 0.0001f);

    auto& runtime = box.bindings();
    runtime.inputs().set_number("strength", 0.5);
    const auto binding = runtime.targets().bind_style_number(*root, "image-tint-strength", "strength");
    check_true(runtime.update());
    check_within(*root->registered_style_number(property->id), 0.5f, 0.0001f);
    runtime.inputs().set_number("strength", std::nextafter(1.0, 2.0));
    check_throws_as(runtime.update(), std::runtime_error);
    check_within(*root->registered_style_number(property->id), 0.5f, 0.0001f);
    runtime.inputs().set_number("strength", 0.75);
    check_true(runtime.update());
    check_within(*root->registered_style_number(property->id), 0.75f, 0.0001f);
    check_true(runtime.targets().unbind(binding.id));
    check_within(*root->registered_style_number(property->id), 0.25f, 0.0001f);
  }


  it("applies and restores a descriptor-owned style override") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    box.set_root(root);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set("opacity", "0.8");
      return layer;
    }()));
    box.update();

    auto& runtime = box.bindings();
    runtime.inputs().set_number("progress", 0.4);
    const auto binding =
        runtime.targets().bind_style_number(*root, "opacity", "progress * 0.5");
    box.update();
    check(std::fabs(root->computed_style().opacity - 0.2f) < 0.001f);

    runtime.inputs().set_number("progress", 0.8);
    box.update();
    check(std::fabs(root->computed_style().opacity - 0.4f) < 0.001f);

    check(runtime.targets().unbind(binding.id));
    box.update();
    check(std::fabs(root->computed_style().opacity - 0.8f) < 0.001f);
  }

  it("rejects unknown and nonnumeric registered properties") {
    gUIkits::Box box(nullptr);
    auto* root = box.create("div", "root");
    box.set_root(root);
    auto& runtime = box.bindings();
    runtime.inputs().set_number("value", 1.0);

    check_throws_as(
        runtime.targets().bind_style_number(*root, "missing", "value"),
        std::invalid_argument);
    check_throws_as(
        runtime.targets().bind_style_number(*root, "visibility", "value"),
        std::invalid_argument);
  }
}

spec("Mode A XML two-way bindings, <if>, and <repeat> run over UiBindingRuntime") {
  it("synchronizes bind:value, bind:checked, bind:selected and <if> in both directions") {
    const auto registry = gUIkits::components::standard_registry();
    const auto compiled = gUIkits::compile_ui_xml(R"(
      <ui name="TwoWay" xmlns:bind="urn:guikits:bind">
        <div id="root">
          <input id="query" bind:value="$query"/>
          <checkbox id="enabled" label="Enabled" bind:checked="$enabled"/>
          <switch id="dnd" label="DND" bind:checked="$dnd"/>
          <dropdown id="mode" bind:selected="$mode">
            <option value="fast">Fast</option>
            <option value="accurate">Accurate</option>
          </dropdown>
          <tabs id="workspace" bind:selected="$tab">
            <tab id="code" title="Code"><label id="code-pane">Code</label></tab>
            <tab id="preview" title="Preview"><label id="preview-pane">Preview</label></tab>
          </tabs>
          <if id="empty-notice" cond="${count == 0}">
            <span id="notice-text">Nothing here</span>
          </if>
          <span id="counter-badge" bind:visible="${count > 0}">Has items</span>
        </div>
      </ui>
    )", registry, gUIkits::UiDocumentLimits{});
    check(static_cast<bool>(compiled));
    if (!compiled) return;

    gUIkits::Box box(nullptr);
    auto& inputs = box.bindings().inputs();
    inputs.set_string("query", "initial");
    inputs.set_bool("enabled", true);
    inputs.set_bool("dnd", false);
    inputs.set_string("mode", "fast");
    inputs.set_string("tab", "code");
    inputs.set_number("count", 0.0);

    const auto mounted =
        gUIkits::UiDocumentInstantiator::instantiate(box, *compiled.program, registry);
    check(static_cast<bool>(mounted));
    if (!mounted) return;
    box.set_viewport(600.0f, 400.0f);
    box.update();

    auto* query_w = dynamic_cast<gUIkits::InputWidget*>(box.get_by_id("query")->widget);
    auto* enabled_w = dynamic_cast<gUIkits::CheckboxWidget*>(box.get_by_id("enabled")->widget);
    auto* dnd_w = dynamic_cast<gUIkits::SwitchWidget*>(box.get_by_id("dnd")->widget);
    auto* mode_w = dynamic_cast<gUIkits::DropdownWidget*>(box.get_by_id("mode")->widget);
    auto* tabs_w = dynamic_cast<gUIkits::TabsWidget*>(box.get_by_id("workspace")->widget);
    check_not_null(query_w);
    check_not_null(enabled_w);
    check_not_null(dnd_w);
    check_not_null(mode_w);
    check_not_null(tabs_w);
    if (!query_w || !enabled_w || !dnd_w || !mode_w || !tabs_w) return;

    // Initial data -> widget projection
    check_equal(query_w->text(), "initial");
    check_true(enabled_w->is_checked());
    check_false(dnd_w->is_checked());
    check_equal(mode_w->selected_value(), "fast");
    check_equal(tabs_w->active_id(), "code");
    check_true(box.get_by_id("empty-notice")->is_visible());
    check_false(box.get_by_id("counter-badge")->is_visible());

    // DataContext -> widget updates
    inputs.set_string("query", "updated");
    inputs.set_bool("enabled", false);
    inputs.set_bool("dnd", true);
    inputs.set_string("mode", "accurate");
    inputs.set_string("tab", "preview");
    inputs.set_number("count", 3.0);
    box.update();
    check_equal(query_w->text(), "updated");
    check_false(enabled_w->is_checked());
    check_true(dnd_w->is_checked());
    check_equal(mode_w->selected_value(), "accurate");
    check_equal(tabs_w->active_id(), "preview");
    check_false(box.get_by_id("empty-notice")->is_visible());
    check_true(box.get_by_id("counter-badge")->is_visible());

    // Widget user interaction -> DataContext (two-way)
    box.set_focus(box.get_by_id("query"));
    auto end_key = gUIkits::Event::key_down(gUIkits::KeyCode::End);
    box.dispatch_event(end_key);
    auto text_ev = gUIkits::Event::text_input("!");
    box.dispatch_event(text_ev);
    check_equal(inputs.string("query"), "updated!");

    enabled_w->set_checked(true);
    check_true(inputs.boolean("enabled"));
    dnd_w->set_checked(false);
    check_false(inputs.boolean("dnd"));

    box.set_focus(box.get_by_id("mode"));
    auto open_dd = gUIkits::Event::key_down(gUIkits::KeyCode::Space);
    box.dispatch_event(open_dd);
    auto up_dd = gUIkits::Event::key_down(gUIkits::KeyCode::Up);
    box.dispatch_event(up_dd);
    auto pick_dd = gUIkits::Event::key_down(gUIkits::KeyCode::Enter);
    box.dispatch_event(pick_dd);
    check_equal(inputs.string("mode"), "fast");
  }

  it("reconciles <repeat> from UiListModel with keyed reuse, updates, retirement and clicks") {
    const auto registry = gUIkits::components::standard_registry();
    const auto compiled = gUIkits::compile_ui_xml(R"(
      <ui name="RepeatTest" xmlns:bind="urn:guikits:bind">
        <div id="root">
          <repeat id="contacts" class="records" items="$contacts" key="id" as="contact">
            <button class="record" focusable="true" bind:class_missed="$contact.missed" bind:attr_aria-label="$contact.name">
              <span class="name" bind:text="$contact.name"/>
              <span class="detail" bind:text="$contact.detail"/>
            </button>
          </repeat>
        </div>
      </ui>
    )", registry, gUIkits::UiDocumentLimits{});
    check(static_cast<bool>(compiled));
    if (!compiled) return;

    gUIkits::Box box(nullptr);
    gUIkits::UiListModel initial_list = {
        {"c1", {{"id", std::string("c1")}, {"name", std::string("Riley")}, {"detail", std::string("415-0132")}, {"missed", false}}},
        {"c2", {{"id", std::string("c2")}, {"name", std::string("Avery")}, {"detail", std::string("415-0178")}, {"missed", true}}},
    };
    box.bindings().inputs().set_list("contacts", initial_list);

    const auto mounted =
        gUIkits::UiDocumentInstantiator::instantiate(box, *compiled.program, registry);
    check(static_cast<bool>(mounted));
    if (!mounted) return;
    box.set_viewport(400.0f, 300.0f);
    box.update();

    auto* host = box.get_by_id("contacts");
    check_not_null(host);
    if (!host) return;
    check_equal(host->child_count(), std::size_t{2});
    auto* row0 = host->child_at(0);
    auto* row1 = host->child_at(1);
    check_equal(*row0->attribute("data-repeat-key"), "c1");
    check_equal(*row1->attribute("data-repeat-key"), "c2");
    check_false(row0->has_class("missed"));
    check_true(row1->has_class("missed"));
    check_equal(*row0->attribute("aria-label"), "Riley");

    // Reorder + update + remove -> existing row c2 is reused with same Element* identity!
    gUIkits::UiListModel updated_list = {
        {"c2", {{"id", std::string("c2")}, {"name", std::string("Avery Chen")}, {"detail", std::string("415-0178")}, {"missed", false}}},
        {"c3", {{"id", std::string("c3")}, {"name", std::string("Jordan")}, {"detail", std::string("415-0106")}, {"missed", false}}},
    };
    box.bindings().inputs().set_list("contacts", updated_list);
    box.update();
    check_equal(host->child_count(), std::size_t{2});
    check(host->child_at(0) == row1);
    check_false(row1->has_class("missed"));
    check_equal(*row1->attribute("aria-label"), "Avery Chen");

    // Click callback receives exact item key!
    std::string clicked_key;
    box.bindings().targets().set_repeat_item_click_callback(
        *host, [&](const std::string& key, gUIkits::Element&) { clicked_key = key; });
    check(static_cast<bool>(row1->click_callback()));
    row1->click_callback()();
    check_equal(clicked_key, "c2");
  }

  it("supports bind:disabled on widgets and inside <repeat> rows") {
    const auto registry = gUIkits::components::standard_registry();
    const auto compiled = gUIkits::compile_ui_xml(R"(
      <ui name="DisabledDemo" xmlns:bind="urn:guikits:bind">
        <div id="root">
          <button id="submit" bind:disabled="${busy || count == 0}">Submit</button>
          <input id="field" bind:disabled="$busy" placeholder="Type..."/>
          <repeat id="actions" items="$actions" key="id" as="act">
            <button bind:text="$act.label" bind:disabled="$act.locked"/>
          </repeat>
        </div>
      </ui>
    )", registry, gUIkits::UiDocumentLimits{});
    check(static_cast<bool>(compiled));
    if (!compiled) return;

    gUIkits::Box box(nullptr);
    box.bindings().inputs().set_bool("busy", false);
    box.bindings().inputs().set_number("count", 0.0);
    box.bindings().inputs().set_list("actions", {
        {"a1", {{"id", std::string("a1")}, {"label", std::string("Run")}, {"locked", false}}},
        {"a2", {{"id", std::string("a2")}, {"label", std::string("Deploy")}, {"locked", true}}},
    });

    const auto mounted =
        gUIkits::UiDocumentInstantiator::instantiate(box, *compiled.program, registry);
    check(static_cast<bool>(mounted));
    if (!mounted) return;
    box.update();

    auto* submit = box.get_by_id("submit");
    auto* field = box.get_by_id("field");
    auto* actions = box.get_by_id("actions");
    check_not_null(submit);
    check_not_null(field);
    check_not_null(actions);
    if (!submit || !field || !actions) return;

    auto* submit_btn = dynamic_cast<gUIkits::ButtonWidget*>(submit->widget);
    auto* field_input = dynamic_cast<gUIkits::InputWidget*>(field->widget);
    check_not_null(submit_btn);
    check_not_null(field_input);
    // count == 0 -> submit disabled, field enabled
    check_true(submit_btn->is_disabled());
    check_true(submit->has_attribute("disabled"));
    check_equal(*submit->attribute("aria-disabled"), "true");
    check_false(field_input->is_disabled());
    check_false(field->has_attribute("disabled"));

    // Repeat rows project per-item disabled state
    check_equal(actions->child_count(), std::size_t{2});
    auto* btn0 = dynamic_cast<gUIkits::ButtonWidget*>(actions->child_at(0)->widget);
    auto* btn1 = dynamic_cast<gUIkits::ButtonWidget*>(actions->child_at(1)->widget);
    check_not_null(btn0);
    check_not_null(btn1);
    check_false(btn0->is_disabled());
    check_true(btn1->is_disabled());

    // Flip count=3 and busy=false -> submit enabled
    box.bindings().inputs().set_number("count", 3.0);
    box.update();
    check_false(submit_btn->is_disabled());
    check_false(submit->has_attribute("disabled"));
    check_equal(*submit->attribute("aria-disabled"), "false");

    // Flip busy=true -> both submit and field disabled
    box.bindings().inputs().set_bool("busy", true);
    box.update();
    check_true(submit_btn->is_disabled());
    check_true(field_input->is_disabled());
  }

  it("virtualizes 15,000-row <repeat> streams with constant O(window) Box elements") {
    const auto registry = gUIkits::components::standard_registry();
    const auto compiled = gUIkits::compile_ui_xml(R"(
      <ui name="VirtualRepeat" xmlns:bind="urn:guikits:bind">
        <div id="root">
          <repeat id="logs" class="log-list" items="$logs" key="id" as="log"
                  virtual="true" item-height="32" overscan="3" gap="4">
            <div class="log-row" focusable="true">
              <span class="log-title" bind:text="$log.title"/>
            </div>
          </repeat>
        </div>
      </ui>
    )", registry, gUIkits::UiDocumentLimits{});
    check(static_cast<bool>(compiled));
    if (!compiled) return;

    gUIkits::Box box(nullptr);
    box.set_viewport(480.0f, 320.0f);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("root")}).set({
          {"width", "480px"},
          {"height", "320px"},
          {"display", "flex"},
          {"flex-direction", "column"},
      });
      layer.rule({id("logs")}).set({
          {"width", "480px"},
          {"height", "320px"},
          {"overflow-y", "auto"},
          {"display", "flex"},
          {"flex-direction", "column"},
      });
      layer.rule({cls("log-row")}).set({
          {"width", "100%"},
          {"height", "32px"},
          {"flex-shrink", "0"},
      });
      return layer;
    }()));

    gUIkits::UiListModel logs;
    logs.reserve(15000);
    for (std::size_t i = 0; i < 15000; ++i) {
      logs.push_back({"row-" + std::to_string(i),
                      {{"id", "row-" + std::to_string(i)},
                       {"title", "Event #" + std::to_string(i)}}});
    }
    box.bindings().inputs().set_list("logs", std::move(logs));

    const auto mounted =
        gUIkits::UiDocumentInstantiator::instantiate(box, *compiled.program, registry);
    check(static_cast<bool>(mounted));
    if (!mounted) return;
    box.update();

    auto* host = box.get_by_id("logs");
    check_not_null(host);
    if (!host) return;
    // [top_spacer, window_container, bottom_spacer]
    check_equal(host->child_count(), std::size_t{3});
    auto* top_spacer = host->child_at(0);
    auto* window = host->child_at(1);
    auto* bottom_spacer = host->child_at(2);
    check(window->child_count() >= 8 && window->child_count() <= 20);
    // Total height = 15000 * 32 + 14999 * 4 = 539,996px -> max_scroll_y ~ 539,676px
    check(host->max_scroll_y() > 530000.0f);
    check(bottom_spacer->height() > 530000.0f);
    check_equal(*window->child_at(0)->attribute("data-repeat-key"), "row-0");

    // Warm full leading+trailing overscan slot pool, then verify deep scroll allocates 0 elements!
    check(host->set_scroll_offset(0.0f, 180000.0f));
    box.update();
    const std::size_t owned_after_warm = box.owned_element_count();
    check(owned_after_warm < 80); // 15,000 rows in < 80 total Box elements!

    check(host->set_scroll_offset(0.0f, 360000.0f)); // row ~10,000
    box.update();
    check_equal(box.owned_element_count(), owned_after_warm);
    check(top_spacer->height() > 350000.0f);
    const std::string* first_key = window->child_at(0)->attribute("data-repeat-key");
    check_not_null(first_key);
    if (first_key) {
      check_equal(*first_key, "row-9997"); // floor(360000/36)=10000 minus overscan 3
    }

    // Clicking a recycled virtual row still delivers its real item key!
    std::string clicked_key;
    box.bindings().targets().set_repeat_item_click_callback(
        *host, [&](const std::string& key, gUIkits::Element&) { clicked_key = key; });
    window->child_at(0)->click_callback()();
    check_equal(clicked_key, "row-9997");
  }
}
