#include <flexUI/binding_runtime.h>
#include <flexUI/box.h>
#include <flexUI/element.h>
#include <flexUI/event.h>
#include <flexUI/widgets/input_widget.h>
#include <flexUI/widgets/textarea_widget.h>

#include <nlohmann/json.hpp>
#include <tinytest.hpp>

#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>

namespace {

nlohmann::json utility_fixture() {
  return nlohmann::json{{"tokens",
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
  auto box = std::make_unique<flexUI::Box>(nullptr);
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
    flexUI::Element element;
    element.add_classes(
        " flex items-center  data-[state=open]:bg-accent rounded-md ");

    check(element.has_class(flex::Symbol("flex")));
    check(element.has_class(flex::Symbol("items-center")));
    check(element.has_class(flex::Symbol("data-[state=open]:bg-accent")));
    check_equal(element.class_names().size(), 4);

    element.set_attribute("class", "grid gap-4 grid-cols-2");
    check_false(element.has_class(flex::Symbol("flex")));
    check(element.has_class(flex::Symbol("grid")));
    check(element.has_attribute("class"));
    check_equal(*element.attribute("class"), "gap-4 grid grid-cols-2");

    element.toggle_class("hidden", true);
    check(element.has_class(flex::Symbol("hidden")));
    check(element.replace_class("hidden", "block"));
    check_false(element.has_class(flex::Symbol("hidden")));
    check(element.has_class(flex::Symbol("block")));

    element.remove_attribute("class");
    check(element.class_names().empty());
    check_false(element.has_attribute("class"));
  }

  it("keeps inline custom properties outside computed style state") {
    flexUI::Element element;
    element.set_custom_property("--progress", "42%");
    check_equal(*element.custom_property("--progress"), "42%");
    element.remove_custom_property("--progress");
    check_null(element.custom_property("--progress"));

    check_throws_as(element.set_custom_property("progress", "42%"),
                    std::invalid_argument);
  }
}

spec("UiBindingRuntime projects typed C++ inputs through MIR") {
  it("updates classes attributes text and CSS variables") {
    flexUI::Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* label = box.create("label", "status");
    root->append(label);
    box.set_root(root);
    box.set_viewport(320.0f, 120.0f);
    box.load_css(R"(
      #status { width: var(--progress); }
      #status.active[data-state=open] { height: 40px; }
    )");

    auto& runtime = box.bindings();
    runtime.inputs().set_number("progress", 0.25);
    runtime.inputs().set_bool("enabled", true);
    runtime.inputs().set_string("title", "Ready");

    const auto class_binding =
        runtime.targets().bind_class(*label, "active", "enabled && progress > 0");
    runtime.targets().bind_class(*label, "has-progress", "progress > 0");
    check(class_binding);
    check(class_binding.uses_jit);
    runtime.targets().bind_attribute(*label, "data-state", "enabled", "open",
                                     "closed");
    runtime.targets().bind_text(*label, "title");
    runtime.targets().bind_custom_property(*label, "--progress",
                                           "progress * 200", "px");

    box.update();
    check(label->has_class(flex::Symbol("active")));
    check(label->has_class(flex::Symbol("has-progress")));
    check_equal(*label->attribute("data-state"), "open");
    check_equal(label->text(), "Ready");
    check_equal(*label->custom_property("--progress"), "50px");
    check_within(label->computed_style->width, 50.0f, 0.001f);
    check_within(label->computed_style->height, 40.0f, 0.001f);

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
    check_false(label->has_class(flex::Symbol("active")));
    check(label->has_class(flex::Symbol("has-progress")));
    check_equal(*label->attribute("data-state"), "closed");
    check_equal(label->text(), "Paused");
    check_equal(*label->custom_property("--progress"), "100px");
    check_within(label->computed_style->width, 100.0f, 0.001f);
    check(runtime.stats().evaluation_count > unchanged_stats.evaluation_count);
  }

  it("keeps prebound MIR inputs valid when the data map rehashes") {
    const auto result = run_prebound_rehash_scenario();
    check_equal(result.initial_value, "6");
    check(result.unrelated_inputs_skipped);
    check_equal(result.updated_value, "15");
    check(result.final_evaluations == result.initial_evaluations + 1);
  }

  it("restores targets when a binding is removed") {
    flexUI::Box box(nullptr);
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
    check(root->has_class(flex::Symbol("visible")));
    check_equal(root->text(), "bound");

    check(runtime.targets().unbind(class_binding.id));
    check(runtime.targets().unbind(text_binding.id));
    check_false(root->has_class(flex::Symbol("visible")));
    check(root->has_class(flex::Symbol("base")));
    check_equal(root->text(), "original");
  }

  it("binds a complete Tailwind class string with exclusive ownership") {
    flexUI::Box box(nullptr);
    auto* root = box.create("div", "root");
    root->set_classes("base rounded-md");
    box.set_root(root);
    box.enable_utility_jit(utility_fixture());

    auto& runtime = box.bindings();
    runtime.inputs().set_string("classes", "flex items-center gap-4");
    const auto classes_binding =
        runtime.targets().bind_classes(*root, "classes");
    box.update();
    check(root->has_class(flex::Symbol("flex")));
    check(root->has_class(flex::Symbol("gap-4")));
    check_false(root->has_class(flex::Symbol("base")));
    check(root->computed_style->display == flexUI::Display::Flex);

    runtime.inputs().set_string("classes", "hidden");
    box.update();
    check(root->computed_style->display == flexUI::Display::None);

    check_throws_as(runtime.targets().bind_class(*root, "active", "1"),
                    std::invalid_argument);

    check(runtime.targets().unbind(classes_binding.id));
    check(root->has_class(flex::Symbol("base")));
    check(root->has_class(flex::Symbol("rounded-md")));
    check_false(root->has_class(flex::Symbol("flex")));
  }

  it("binds explicit utilities without creating a second target owner") {
    flexUI::Box box(nullptr);
    auto* root = box.create("div", "root");
    box.set_root(root);

    auto& runtime = box.bindings();
    runtime.inputs().set_bool("enabled", true);
    const auto utility_binding =
        runtime.targets().bind_utility(*root, "flex", "enabled");
    box.update();
    check(root->utility_names().count("flex") == 1);
    check(root->computed_style->display == flexUI::Display::Flex);

    runtime.inputs().set_bool("enabled", false);
    box.update();
    check(root->utility_names().count("flex") == 0);
    check(root->computed_style->display == flexUI::Display::Block);
    check_throws_as(runtime.targets().bind_classes(*root, "missing-input"),
                    std::invalid_argument);
    check_throws_as(runtime.targets().bind_utility(
                        *root, "not-a-utility", "enabled"),
                    std::invalid_argument);
    check_true(runtime.targets().unbind(utility_binding.id));
  }

  it("inherits bound custom properties through the CSS cascade") {
    flexUI::Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* child = box.create("div", "child");
    root->append(child);
    root->set_custom_property("--bound-width", "12px");
    box.set_root(root);
    box.set_viewport(320.0f, 120.0f);
    box.load_css("#child { width: var(--bound-width, 7px); }");

    auto& runtime = box.bindings();
    runtime.inputs().set_number("width", 25.0);
    const auto binding = runtime.targets().bind_custom_property(
        *root, "--bound-width", "width", "px");
    box.update();
    check_within(child->computed_style->width, 25.0f, 0.001f);

    runtime.inputs().set_number("width", 50.0);
    box.update();
    check_within(child->computed_style->width, 50.0f, 0.001f);

    check(runtime.targets().unbind(binding.id));
    box.update();
    check_within(child->computed_style->width, 12.0f, 0.001f);

    root->remove_custom_property("--bound-width");
    box.update();
    check_within(child->computed_style->width, 7.0f, 0.001f);
  }

  it("binds editable widget values in both directions") {
    flexUI::Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* input_element =
        box.create_widget<flexUI::InputWidget>("input", "name");
    auto* textarea_element =
        box.create_widget<flexUI::TextAreaWidget>("textarea", "notes");
    root->append(input_element);
    root->append(textarea_element);
    box.set_root(root);
    box.set_viewport(320.0f, 160.0f);
    box.load_css(R"(
      #root { display: flex; flex-direction: column; }
      #name, #notes { width: 300px; height: 48px; }
    )");

    auto* input = static_cast<flexUI::InputWidget*>(input_element->widget);
    auto* textarea =
        static_cast<flexUI::TextAreaWidget*>(textarea_element->widget);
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

    check(input->handle_event(flexUI::Event::text_input("!"),
                              *input_element));
    check(textarea->handle_event(flexUI::Event::text_input("!"),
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

    check(input->handle_event(flexUI::Event::text_input("?"),
                              *input_element));
    check_equal(runtime.inputs().string("name"), "External");
  }

  it("skips copied value callbacks after an earlier observer unbinds them") {
    flexUI::Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* field = box.create_widget<flexUI::InputWidget>("input", "field");
    auto* sibling =
        box.create_widget<flexUI::TextAreaWidget>("textarea", "sibling");
    root->append(field);
    root->append(sibling);
    box.set_root(root);
    auto* input = static_cast<flexUI::InputWidget*>(field->widget);
    auto* textarea = static_cast<flexUI::TextAreaWidget*>(sibling->widget);
    auto& runtime = box.bindings();
    runtime.inputs().set_string("field", "original");
    runtime.inputs().set_string("sibling", "separate");

    flexUI::UiBindingId field_id = 0;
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

    check(input->handle_event(flexUI::Event::text_input("!"), *field));
    check(unbound_during_edit);
    check(active_during_edit);
    check_equal(runtime.inputs().string("field"), "original");
    check(input->remove_edit_observer(witness));
    const auto after = box.inspect_subtree_borrowers(field);
    check(static_cast<bool>(after));
    check_equal(after.widget_edit_observers, std::size_t{0});
    check_false(after.widget_edit_notification_active);

    check(textarea->handle_event(flexUI::Event::text_input("?"), *sibling));
    check_equal(runtime.inputs().string("sibling"), textarea->text());
    check(runtime.targets().unbind(sibling_binding.id));

    bool textarea_active = false;
    const auto throwing_observer = textarea->add_edit_observer(
        [&](const std::string&) {
          const auto snapshot = box.inspect_subtree_borrowers(sibling);
          textarea_active = snapshot && snapshot.widget_edit_notification_active;
          throw std::logic_error("observer stopped the notification");
        });
    check_throws_as(textarea->handle_event(flexUI::Event::text_input("?"), *sibling),
                    std::logic_error);
    check(textarea_active);
    check_false(box.inspect_subtree_borrowers(sibling).widget_edit_notification_active);
    check(textarea->remove_edit_observer(throwing_observer));
  }

  it("reports opaque editable widgets and rejects a mismatched widget host") {
    struct CustomInputWidget : flexUI::InputWidget {};

    flexUI::Box box(nullptr);
    auto* root = box.create("div", "root");
    auto* field = box.create_widget<CustomInputWidget>("input", "extension");
    auto* sibling = box.create_widget<flexUI::InputWidget>("input", "sibling");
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
    check(invalid.error == flexUI::BoxSubtreeBorrowErrorCode::InconsistentTree);
  }

  it("removes the observer from a rejected duplicate value binding") {
    flexUI::Box box(nullptr);
    auto* field = box.create_widget<flexUI::InputWidget>("input", "field");
    box.set_root(field);
    auto* input = static_cast<flexUI::InputWidget*>(field->widget);
    auto& runtime = box.bindings();
    runtime.inputs().set_string("active", "first");
    runtime.inputs().set_string("rejected", "original");
    check(runtime.targets().bind_value(*field, "active"));
    check_throws_as(runtime.targets().bind_value(*field, "rejected"),
                    std::invalid_argument);

    check(input->handle_event(flexUI::Event::text_input("!"), *field));
    check_equal(runtime.inputs().string("active"), input->text());
    check_equal(runtime.inputs().string("rejected"), "original");
    check_equal(runtime.stats().binding_count, std::size_t{1});
  }

  it("rejects invalid input lifetimes values and binding definitions") {
    flexUI::Box box(nullptr);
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
    flexUI::Box box(nullptr);
    auto* root = box.create("img", "preview");
    box.set_root(root);
    const auto* property = flexUI::find_registered_style_property("image-tint-strength");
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
    flexUI::Box box(nullptr);
    auto* root = box.create("div", "root");
    box.set_root(root);
    box.load_css("#root { opacity: 0.8; }");
    box.update();

    auto& runtime = box.bindings();
    runtime.inputs().set_number("progress", 0.4);
    const auto binding =
        runtime.targets().bind_style_number(*root, "opacity", "progress * 0.5");
    box.update();
    check(std::fabs(root->computed_style->opacity - 0.2f) < 0.001f);

    runtime.inputs().set_number("progress", 0.8);
    box.update();
    check(std::fabs(root->computed_style->opacity - 0.4f) < 0.001f);

    check(runtime.targets().unbind(binding.id));
    box.update();
    check(std::fabs(root->computed_style->opacity - 0.8f) < 0.001f);
  }

  it("rejects unknown and nonnumeric registered properties") {
    flexUI::Box box(nullptr);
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
