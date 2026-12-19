#include <gUIkits.h>
#include <gUIkits/native_canvas_widget.h>
#include <gUIkits/widgets/accordion_widget.h>
#include <gUIkits/widgets/dropdown_widget.h>
#include <gUIkits/widgets/table_widget.h>

#include <tinytest.hpp>

#include <memory>
#include <stdexcept>

namespace {

class ThrowingBindWidget final : public gUIkits::Widget {
public:
  void emit_render_commands(const gUIkits::Element &, gUIkits::RenderCommandList &) override {}
  const char *type_name() const override { return "ThrowingBindWidget"; }

private:
  void sync_host_semantics() override { throw std::runtime_error("intentional bind failure"); }
};

} // namespace

spec("gUIkits WidgetRegistry creates typed XML widget trees") {
  it("honors HTML password, focus order, and option semantics in XML") {
    const auto registry = gUIkits::WidgetRegistry::builtins();
    const auto compiled = gUIkits::compile_ui_xml(R"(
      <ui name="HTML"><main>
        <label id="caption">Credentials</label>
        <input id="password" type="PASSWORD" value="0123"/>
        <input id="legacy" password="true" tabindex="-1"/>
        <button id="priority" tabindex="2">Priority</button>
        <button id="disabled" disabled="disabled">Disabled</button>
        <div hidden=""><button id="invisible" tabindex="1">Invisible</button></div>
        <select id="tier">
          <option value="free">Free</option>
          <option value="staff" disabled="">Staff</option>
          <option value="pro" selected="selected">Pro</option>
        </select>
      </main></ui>
    )", registry, {});
    check(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    const auto mounted = gUIkits::UiDocumentInstantiator::instantiate(box, *compiled.program, registry);
    check(static_cast<bool>(mounted));
    if (!mounted) return;
    auto *password = box.get_by_id("password");
    auto *legacy = box.get_by_id("legacy");
    auto *priority = box.get_by_id("priority");
    auto *tier = box.get_by_id("tier");
    auto *select = tier->widget_as<gUIkits::SelectWidget>();
    check(password->widget_as<gUIkits::InputWidget>()->is_password());
    check_equal(password->widget_as<gUIkits::InputWidget>()->text(), "0123");
    check(legacy->widget_as<gUIkits::InputWidget>()->is_password());
    check_false(box.get_by_id("caption")->focusable);
    check_equal(priority->tab_index, 2);
    check_equal(legacy->tab_index, -1);
    check_equal(select->selected_value(), "pro");
    check_equal(select->options()[2], "Pro");

    auto tab = gUIkits::Event::key_down(gUIkits::KeyCode::Tab);
    box.dispatch_event(tab);
    check(tab.handled && box.focused_element() == priority);
    tab = gUIkits::Event::key_down(gUIkits::KeyCode::Tab);
    box.dispatch_event(tab);
    check(tab.handled && box.focused_element() == password);
    tab = gUIkits::Event::key_down(gUIkits::KeyCode::Tab);
    box.dispatch_event(tab);
    check(tab.handled && box.focused_element() == tier);

    std::string changed;
    select->set_change_callback([&](int, const std::string &value) { changed = value; });
    auto up = gUIkits::Event::key_down(gUIkits::KeyCode::Up);
    box.dispatch_event(up);
    check(up.handled && select->selected_index() == 0);
    check_equal(changed, "free");
  }

  it("rejects invalid duplicate and empty factory registrations") {
    gUIkits::WidgetRegistry registry;
    check(registry.register_element("div").code == gUIkits::WidgetRegistryErrorCode::None);
    check(registry.register_element("div").code == gUIkits::WidgetRegistryErrorCode::DuplicateTag);
    check(registry.register_element("").code == gUIkits::WidgetRegistryErrorCode::InvalidTag);
    check(registry.register_widget("button", {}).code ==
          gUIkits::WidgetRegistryErrorCode::InvalidFactory);
  }

  it("constructs concrete built-in widget types from XML tags") {
    const auto compiled = gUIkits::compile_ui_xml(R"(
      <ui name="Controls">
        <div id="root">
          <button id="save" text="Save" disabled="true" />
          <input id="name" placeholder="Name" value="Ada" readonly="true" />
          <checkbox id="enabled" label="Enabled" checked="true" />
          <progress id="work" value="25" indeterminate="false" />
          <select id="choice" options="One, Two, Three" selected_index="1" />
        </div>
      </ui>
    )");
    check(static_cast<bool>(compiled));

    auto registry = gUIkits::WidgetRegistry::builtins();
    gUIkits::Box box(nullptr);
    const auto instantiated =
        gUIkits::UiDocumentInstantiator::instantiate(box, *compiled.program, registry);
    check(static_cast<bool>(instantiated));

    auto *button = dynamic_cast<gUIkits::ButtonWidget *>(box.get_by_id("save")->widget);
    check_not_null(button);
    check_equal(button->text(), "Save");
    check_true(button->is_disabled());
    check_not_null(button->label_element());
    check_true(button->label_element()->is_widget_owned());

    auto *input = dynamic_cast<gUIkits::InputWidget *>(box.get_by_id("name")->widget);
    check_not_null(input);
    check_equal(input->text(), "Ada");
    check_equal(input->placeholder(), "Name");
    check_true(input->is_readonly());

    auto *checkbox = dynamic_cast<gUIkits::CheckboxWidget *>(box.get_by_id("enabled")->widget);
    check_not_null(checkbox);
    check_true(checkbox->is_checked());
    check_equal(checkbox->label(), "Enabled");

    auto *progress = dynamic_cast<gUIkits::ProgressBarWidget *>(box.get_by_id("work")->widget);
    check_not_null(progress);
    check_within(progress->value(), 25.0F, 0.001F);

    auto *select = dynamic_cast<gUIkits::SelectWidget *>(box.get_by_id("choice")->widget);
    check_not_null(select);
    check_equal(select->options().size(), 3);
    check_equal(select->selected_value(), "Two");
  }

  it("rejects unknown tags without changing the target Box") {
    const auto compiled =
        gUIkits::compile_ui_xml("<ui name=\"Unknown\"><custom id=\"subject\"/></ui>");
    check(static_cast<bool>(compiled));

    auto registry = gUIkits::WidgetRegistry::builtins();
    gUIkits::Box box(nullptr);
    const auto result =
        gUIkits::UiDocumentInstantiator::instantiate(box, *compiled.program, registry);
    check_false(static_cast<bool>(result));
    check(result.error.code == gUIkits::UiDocumentErrorCode::UnknownElementTag);
    check_null(box.root());
    check_null(box.get_by_id("subject"));
  }

  it("converts factory failures into structured errors") {
    gUIkits::WidgetRegistry registry;
    check(registry
              .register_widget(
                  "broken",
                  [](const gUIkits::UiNodeDefinition &) -> std::unique_ptr<gUIkits::Widget> {
                    throw std::runtime_error("factory rejected input");
                  })
              .code == gUIkits::WidgetRegistryErrorCode::None);

    gUIkits::UiDocumentDefinition definition;
    definition.name = "Broken";
    definition.root.tag = "broken";
    definition.root.id = "subject";
    const auto compiled = gUIkits::compile_ui_definition(definition);
    check(static_cast<bool>(compiled));

    gUIkits::Box box(nullptr);
    const auto result =
        gUIkits::UiDocumentInstantiator::instantiate(box, *compiled.program, registry);
    check_false(static_cast<bool>(result));
    check(result.error.code == gUIkits::UiDocumentErrorCode::WidgetFactoryFailed);
    check_null(box.root());
    check_null(box.get_by_id("subject"));
  }

  it("rolls back elements widgets and bindings when widget binding fails") {
    gUIkits::WidgetRegistry failing_registry;
    check(failing_registry
              .register_widget("throwing",
                               [](const gUIkits::UiNodeDefinition &) {
                                 return std::make_unique<ThrowingBindWidget>();
                               })
              .code == gUIkits::WidgetRegistryErrorCode::None);

    gUIkits::UiDocumentDefinition failing_definition;
    failing_definition.name = "Failing";
    failing_definition.root.tag = "throwing";
    failing_definition.root.id = "failed-root";
    const auto failing_program = gUIkits::compile_ui_definition(std::move(failing_definition));
    check(static_cast<bool>(failing_program));

    gUIkits::Box box(nullptr);
    const auto failed = gUIkits::UiDocumentInstantiator::instantiate(box, *failing_program.program,
                                                                    failing_registry);
    check_false(static_cast<bool>(failed));
    check(failed.error.code == gUIkits::UiDocumentErrorCode::BuildFailed);
    check_null(box.root());
    check_null(box.get_by_id("failed-root"));

    auto builtins = gUIkits::WidgetRegistry::builtins();
    const auto valid_program =
        gUIkits::compile_ui_xml("<ui name=\"Recovered\"><button id=\"ok\" text=\"OK\"/></ui>");
    check(static_cast<bool>(valid_program));
    const auto recovered =
        gUIkits::UiDocumentInstantiator::instantiate(box, *valid_program.program, builtins);
    check(static_cast<bool>(recovered));
    check_not_null(dynamic_cast<gUIkits::ButtonWidget *>(box.get_by_id("ok")->widget));
  }

  it("keeps the no-registry overload compatible with generic elements") {
    const auto compiled =
        gUIkits::compile_ui_xml("<ui name=\"Legacy\"><button id=\"plain\" text=\"Plain\"/></ui>");
    check(static_cast<bool>(compiled));

    gUIkits::Box box(nullptr);
    const auto result = gUIkits::UiDocumentInstantiator::instantiate(box, *compiled.program);
    check(static_cast<bool>(result));
    check_null(box.get_by_id("plain")->widget);
    check_equal(box.get_by_id("plain")->text(), "Plain");
  }
}


spec("gUIkits registry preflight rejects invalid content before construction") {
  it("classifies built-in leaves text widgets composites and structural containers") {
    const auto registry = gUIkits::WidgetRegistry::builtins();
    for (const auto *tag : {"input", "image", "slider", "progress", "spinner", "divider"}) {
      const auto *schema = registry.descriptor(tag);
      check_not_null(schema);
      if (schema) {
        check(schema->kind == gUIkits::UiNodeKind::Widget);
        check(schema->content == gUIkits::UiContentModel::Empty);
      }
    }
    for (const auto *tag : {"select", "dropdown"}) {
      const auto *schema = registry.descriptor(tag);
      check_not_null(schema);
      if (schema) {
        check(schema->kind == gUIkits::UiNodeKind::Widget);
        check(schema->content == gUIkits::UiContentModel::Children);
        check_true(schema->consumes_children_as_model);
        check_true(schema->allows_child_tag("option"));
        check_false(schema->allows_child_tag("button"));
      }
    }
    for (const auto *tag : {"label", "textarea", "badge", "checkbox", "radio", "switch", "markdown"}) {
      const auto *schema = registry.descriptor(tag);
      check_not_null(schema);
      if (schema) check(schema->content == gUIkits::UiContentModel::Text);
    }
    check(registry.descriptor("button")->content == gUIkits::UiContentModel::TextAndChildren);
    check(registry.descriptor("div")->kind == gUIkits::UiNodeKind::Container);
    check(registry.descriptor("div")->content == gUIkits::UiContentModel::TextAndChildren);
    check_null(registry.descriptor("unregistered"));
  }

  it("rejects an unknown later sibling before calling an earlier factory") {
    int calls = 0;
    gUIkits::WidgetRegistry registry;
    check_false(static_cast<bool>(registry.register_element("root")));
    check_false(static_cast<bool>(registry.register_widget("probe", [&](const gUIkits::UiNodeDefinition &) {
      ++calls;
      return std::make_unique<gUIkits::ButtonWidget>();
    }, gUIkits::UiContentModel::Empty)));
    auto parsed = gUIkits::compile_ui_xml("<ui name=\"Order\"><root id=\"root\"><probe id=\"first\"/><missing id=\"last\"/></root></ui>");
    check(static_cast<bool>(parsed));
    if (!parsed) return;
    gUIkits::Box box(nullptr);
    for (const bool compiled : {false, true}) {
      const auto result = compiled
          ? gUIkits::UiDocumentInstantiator::instantiate(box, *parsed.program, registry)
          : gUIkits::UiDocumentInstantiator::instantiate(box, parsed.program->definition(), registry);
      check_false(static_cast<bool>(result));
      check(result.error.code == gUIkits::UiDocumentErrorCode::UnknownElementTag);
      check_equal(calls, 0);
      check_null(box.root());
      check_null(box.get_by_id("first"));
      check_null(box.get_by_id("last"));
    }
  }

  it("rejects leaf children and text before allocating a typed tree") {
    const auto registry = gUIkits::WidgetRegistry::builtins();
    for (const auto *xml : {
        "<ui name=\"Leaf\"><input id=\"root\"><label id=\"child\"/></input></ui>",
        "<ui name=\"Leaf\"><image id=\"root\" text=\"\"/></ui>",
        "<ui name=\"Leaf\"><label id=\"root\"><button id=\"child\"/></label></ui>"}) {
      const auto parsed = gUIkits::compile_ui_xml(xml);
      check(static_cast<bool>(parsed));
      if (!parsed) continue;
      gUIkits::Box box(nullptr);
      const auto result = gUIkits::UiDocumentInstantiator::instantiate(box, *parsed.program, registry);
      check_false(static_cast<bool>(result));
      check_null(box.root());
      check_null(box.get_by_id("root"));
    }
  }

  it("reports exact node positions and bounded traversal errors") {
    const auto registry = gUIkits::WidgetRegistry::builtins();
    const auto parsed = gUIkits::compile_ui_xml("<ui name=\"Position\">\n  <div id=\"root\">\n    <unknown id=\"bad\"/>\n  </div>\n</ui>");
    check(static_cast<bool>(parsed));
    if (!parsed) return;
    auto error = registry.validate(*parsed.program);
    check(error.code == gUIkits::UiDocumentErrorCode::UnknownElementTag);
    check_equal(error.line, 3);
    check_equal(error.column, 6);
    gUIkits::UiDocumentLimits limits;
    limits.max_nodes = 1;
    error = registry.validate(*parsed.program, limits);
    check(error.code == gUIkits::UiDocumentErrorCode::NodeLimitExceeded);
    limits.max_nodes = 2;
    limits.max_depth = 1;
    error = registry.validate(*parsed.program, limits);
    check(error.code == gUIkits::UiDocumentErrorCode::DepthLimitExceeded);
  }

  it("checks direct factory content and preserves duplicate descriptors") {
    int calls = 0;
    gUIkits::WidgetRegistry registry;
    const auto factory = [&](const gUIkits::UiNodeDefinition &) {
      ++calls;
      return std::make_unique<gUIkits::ButtonWidget>();
    };
    check_false(static_cast<bool>(registry.register_widget("leaf", factory, gUIkits::UiContentModel::Empty)));
    check(registry.register_widget("leaf", factory, gUIkits::UiContentModel::Text).code == gUIkits::WidgetRegistryErrorCode::DuplicateTag);
    check(registry.descriptor("leaf")->content == gUIkits::UiContentModel::Empty);
    gUIkits::UiNodeDefinition invalid;
    invalid.tag = "leaf";
    invalid.id = "subject";
    invalid.properties["text"] = std::string("invalid");
    const auto result = registry.create(invalid);
    check(result.error.code == gUIkits::WidgetRegistryErrorCode::InvalidContent);
    check_equal(calls, 0);
    check(registry.register_element("bad", static_cast<gUIkits::UiContentModel>(99)).code == gUIkits::WidgetRegistryErrorCode::InvalidDescriptor);
    check_false(registry.contains("bad"));
  }
}


spec("gUIkits custom registration defaults remain compatible") {
  it("allows text and children unless a custom tag explicitly restricts them") {
    gUIkits::WidgetRegistry registry;
    check_false(static_cast<bool>(registry.register_element("custom")));
    gUIkits::UiDocumentDefinition definition;
    definition.root.tag = "custom";
    definition.root.properties["text"] = std::string("Caption");
    definition.root.children.emplace_back();
    definition.root.children.back().tag = "custom";
    check_false(static_cast<bool>(registry.validate(definition)));
    check_false(static_cast<bool>(registry.register_element("children", gUIkits::UiContentModel::Children)));
    definition.root.tag = "children";
    check(registry.validate(definition).code == gUIkits::UiDocumentErrorCode::InvalidProperty);
  }
}


spec("gUIkits anonymous nodes stay outside the named index") {
  it("constructs multiple anonymous widgets and preserves named handles in both typed overloads") {
    const auto compiled = gUIkits::compile_ui_xml(
      "<ui name=\"Anonymous\"><main><button text=\"First\"/><button text=\"Second\"/><label id=\"title\" text=\"Named\"/></main></ui>");
    check(static_cast<bool>(compiled));
    if (!compiled) return;
    const auto registry = gUIkits::WidgetRegistry::builtins();
    for (const bool use_program : {false, true}) {
      gUIkits::Box box(nullptr);
      const auto result = use_program
        ? gUIkits::UiDocumentInstantiator::instantiate(box, *compiled.program, registry)
        : gUIkits::UiDocumentInstantiator::instantiate(box, compiled.program->definition(), registry);
      check(static_cast<bool>(result));
      if (!result) continue;
      check_equal(box.root()->child_count(), 3);
      for (std::size_t index = 0; index < 2; ++index) {
        auto *child = box.root()->child_at(index);
        check_true(child->id().empty());
        check_false(static_cast<bool>(box.handle_for(*child)));
        auto *button = dynamic_cast<gUIkits::ButtonWidget *>(child->widget);
        check_not_null(button);
        if (button) check_equal(button->text(), index == 0 ? "First" : "Second");
      }
      check_equal(result.tree.elements_by_id.size(), 1);
      check_null(box.get_by_id(""));
      check_true(box.root()->id().empty());
      check_false(static_cast<bool>(box.handle_for(*box.root())));
      auto *title = box.get_by_id("title");
      check_not_null(title);
      check_not_null(dynamic_cast<gUIkits::LabelWidget *>(title->widget));
      const auto handle = box.handle_for(*title);
      check(static_cast<bool>(handle));
      check_equal(box.resolve_handle(handle), title);
      check_equal(title->text(), "Named");
    }
  }
}


spec("gUIkits linked native canvas widget uses the one XML and Box event path") {
  it("registers a native canvas and captures drag events through EventDispatcher") {
    struct Counters {
      int paints = 0;
      int moves = 0;
      int releases = 0;
    };
    auto counters = std::make_shared<Counters>();
    auto registry = gUIkits::WidgetRegistry::builtins();
    const auto registered = registry.register_widget(
        "native-canvas",
        [counters](const gUIkits::UiNodeDefinition &) -> std::unique_ptr<gUIkits::Widget> {
          gUIkits::NativeCanvasWidget::Callbacks callbacks;
          callbacks.paint = [counters](const gUIkits::Element &elem,
                                       gUIkits::RenderCommandList &commands) {
            ++counters->paints;
            commands.draw_rect(0.0F, 0.0F, elem.width(), elem.height(), 0.0F,
                               gUIkits::Paint::solid(gUIkits::Color{0.3F, 0.5F, 0.7F, 1.0F}),
                               gUIkits::Paint::none(), 0.0F);
          };
          callbacks.input = [counters](gUIkits::NativeCanvasWidget &widget,
                                       const gUIkits::Event &event,
                                       gUIkits::Element &elem) {
            if (event.type == gUIkits::EventType::MouseDown) {
              widget.request_pointer_capture();
              return true;
            }
            if (event.type == gUIkits::EventType::MouseMove) {
              ++counters->moves;
              elem.mark_paint_dirty();
              return true;
            }
            if (event.type == gUIkits::EventType::MouseUp) {
              ++counters->releases;
              widget.release_pointer_capture();
              return true;
            }
            return false;
          };
          callbacks.measure = [](const gUIkits::Element &, float, float,
                                 float &w, float &h) {
            w = 120.0F;
            h = 80.0F;
            return true;
          };
          return std::make_unique<gUIkits::NativeCanvasWidget>(std::move(callbacks));
        },
        gUIkits::UiContentModel::Empty);
    check_false(static_cast<bool>(registered));
    check(registry.descriptor("native-canvas")->kind == gUIkits::UiNodeKind::Widget);

    const auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"NativeCanvas\"><div id=\"root\"><native-canvas id=\"canvas\"/></div></ui>");
    check(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    const auto mounted =
        gUIkits::UiDocumentInstantiator::instantiate(box, *compiled.program, registry);
    check(static_cast<bool>(mounted));
    if (!mounted) return;
    auto *root = box.get_by_id("root");
    auto *canvas = box.get_by_id("canvas");
    check_not_null(root);
    check_not_null(canvas);
    if (!root || !canvas) return;
    root->set_layout_bounds(0.0F, 0.0F, 300.0F, 150.0F);
    canvas->set_layout_bounds(0.0F, 0.0F, 100.0F, 100.0F);

    auto *native = dynamic_cast<gUIkits::NativeCanvasWidget *>(canvas->widget);
    check_not_null(native);
    if (!native) return;
    check_false(native->needs_frame_update(*canvas));
    float intrinsic_w = 0.0F, intrinsic_h = 0.0F;
    check_true(native->measure_intrinsic_size(*canvas, 300.0F, 150.0F,
                                               intrinsic_w, intrinsic_h));
    check_equal(intrinsic_w, 120.0F);
    check_equal(intrinsic_h, 80.0F);

    auto down = gUIkits::Event::mouse_down(20.0F, 20.0F);
    box.dispatch_event(down);
    check_true(down.handled);
    check(box.capturing_element() == canvas);

    auto move = gUIkits::Event::mouse_move(180.0F, 20.0F);
    box.dispatch_event(move);
    check_true(move.handled);
    check(move.target == canvas);
    check_equal(counters->moves, 1);

    auto up = gUIkits::Event::mouse_up(180.0F, 20.0F);
    box.dispatch_event(up);
    check_true(up.handled);
    check_null(box.capturing_element());
    check_equal(counters->releases, 1);

    gUIkits::RenderCommandList commands(gUIkits::graphics::RendererCapabilities{});
    native->emit_render_commands(*canvas, commands);
    check_equal(counters->paints, 1);

    // FocusOut must clear both the widget request AND the host's capture
    // pointer before any new event. Otherwise the old widget still receives
    // the next mouse move after a document/tool switch.
    auto second_down = gUIkits::Event::mouse_down(20.0F, 20.0F);
    box.dispatch_event(second_down);
    check(box.capturing_element() == canvas);
    box.set_focus(nullptr);
    check_false(native->wants_mouse_capture());
    check_null(box.capturing_element());
  }

  it("rejects a missing native paint callback before publishing the tree") {
    auto registry = gUIkits::WidgetRegistry::builtins();
    const auto registered = registry.register_widget(
        "invalid-native", [](const gUIkits::UiNodeDefinition &) {
          return std::make_unique<gUIkits::NativeCanvasWidget>(
              gUIkits::NativeCanvasWidget::Callbacks{});
        },
        gUIkits::UiContentModel::Empty);
    check_false(static_cast<bool>(registered));
    const auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"BadCanvas\"><invalid-native id=\"native\"/></ui>");
    check(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    const auto result =
        gUIkits::UiDocumentInstantiator::instantiate(box, *compiled.program, registry);
    check_false(static_cast<bool>(result));
    check(result.error.code == gUIkits::UiDocumentErrorCode::WidgetFactoryFailed);
    check_null(box.root());
  }
}

spec("gUIkits typed native Props use the one Registry and XML compiler") {
  it("preserves numeric-looking string Props and validates before Widget creation") {
    int calls = 0;
    gUIkits::WidgetRegistry registry;
    gUIkits::UiNodeDescriptor schema{gUIkits::UiNodeKind::Widget, gUIkits::UiContentModel::Empty};
    schema.properties = {
        {"title", gUIkits::UiPropertyKind::String, true},
        {"enabled", gUIkits::UiPropertyKind::Boolean, true},
        {"count", gUIkits::UiPropertyKind::Integer, false},
        {"ratio", gUIkits::UiPropertyKind::Number, false},
    };
    schema.reject_unknown_properties = true;
    check_false(static_cast<bool>(registry.register_widget(
        "typed", [&](const gUIkits::UiNodeDefinition &) {
          ++calls;
          return std::make_unique<gUIkits::ButtonWidget>();
        }, schema)));

    const auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"Typed\"><typed id=\"subject\" title=\"007\" enabled=\"true\" count=\"3\" ratio=\"0.5\"/></ui>",
        registry, gUIkits::UiDocumentLimits{});
    check(static_cast<bool>(compiled));
    if (!compiled) return;
    const auto &props = compiled.program->definition().root.properties;
    check_equal(std::get<std::string>(props.at("title")), "007");
    check(std::get<bool>(props.at("enabled")));
    check_equal(std::get<float>(props.at("count")), 3.0F);
    check_equal(std::get<float>(props.at("ratio")), 0.5F);
    check_equal(calls, 0);

    gUIkits::Box box(nullptr);
    const auto created = gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry);
    check(static_cast<bool>(created));
    check_equal(calls, 1);
    check_not_null(box.get_by_id("subject"));
  }

  it("rejects missing, mistyped and unknown Props without factory side effects") {
    int calls = 0;
    gUIkits::WidgetRegistry registry;
    gUIkits::UiNodeDescriptor schema{gUIkits::UiNodeKind::Widget, gUIkits::UiContentModel::Empty};
    schema.properties = {
        {"title", gUIkits::UiPropertyKind::String, true},
        {"enabled", gUIkits::UiPropertyKind::Boolean, true},
        {"count", gUIkits::UiPropertyKind::Integer, false},
        {"ratio", gUIkits::UiPropertyKind::Number, false},
    };
    schema.reject_unknown_properties = true;
    check_false(static_cast<bool>(registry.register_widget(
        "typed", [&](const gUIkits::UiNodeDefinition &) {
          ++calls;
          return std::make_unique<gUIkits::ButtonWidget>();
        }, schema)));

    for (const auto *xml : {
         "<ui name=\"Props\"><typed id=\"x\" enabled=\"true\"/></ui>",
         "<ui name=\"Props\"><typed id=\"x\" title=\"T\" enabled=\"TRUE\"/></ui>",
         "<ui name=\"Props\"><typed id=\"x\" title=\"T\" enabled=\"true\" count=\"2.5\"/></ui>",
         "<ui name=\"Props\"><typed id=\"x\" title=\"T\" enabled=\"true\" count=\"16777217\"/></ui>",
         "<ui name=\"Props\"><typed id=\"x\" title=\"T\" enabled=\"true\" ratio=\"nan\"/></ui>",
         "<ui name=\"Props\"><typed id=\"x\" title=\"T\" enabled=\"true\" surprise=\"ok\"/></ui>",
         "<ui name=\"Props\"><missing id=\"x\" title=\"T\"/></ui>",
    }) {
      const auto compiled = gUIkits::compile_ui_xml(xml, registry, gUIkits::UiDocumentLimits{});
      check_false(static_cast<bool>(compiled));
      check_null(compiled.program.get());
      check(compiled.error.code == gUIkits::UiDocumentErrorCode::InvalidProperty ||
            compiled.error.code == gUIkits::UiDocumentErrorCode::UnknownElementTag);
      check_equal(calls, 0);
    }

    gUIkits::UiNodeDefinition invalid;
    invalid.tag = "typed";
    invalid.id = "subject";
    invalid.properties["title"] = std::string("T");
    invalid.properties["enabled"] = 3.0F;
    check(registry.create(invalid).error.code == gUIkits::WidgetRegistryErrorCode::InvalidContent);
    check_equal(calls, 0);
  }

  it("rejects invalid typed schema metadata and preserves legacy open tags") {
    gUIkits::WidgetRegistry registry;
    gUIkits::UiNodeDescriptor invalid{gUIkits::UiNodeKind::Widget, gUIkits::UiContentModel::Empty};
    invalid.properties = {
        {"duplicate", gUIkits::UiPropertyKind::String, false},
        {"duplicate", gUIkits::UiPropertyKind::Boolean, false},
    };
    check(registry.register_widget("bad", [](const gUIkits::UiNodeDefinition &) {
      return std::make_unique<gUIkits::ButtonWidget>();
    }, invalid).code == gUIkits::WidgetRegistryErrorCode::InvalidDescriptor);
    check_false(registry.contains("bad"));

    invalid.properties = {{"id", gUIkits::UiPropertyKind::String, true}};
    check(registry.register_widget("bad", [](const gUIkits::UiNodeDefinition &) {
      return std::make_unique<gUIkits::ButtonWidget>();
    }, invalid).code == gUIkits::WidgetRegistryErrorCode::InvalidDescriptor);
    check_false(registry.contains("bad"));

    check_false(static_cast<bool>(registry.register_element("legacy")));
    const auto original = gUIkits::compile_ui_xml(
        "<ui name=\"Legacy\"><legacy id=\"root\" arbitrary=\"42\"/></ui>");
    check(static_cast<bool>(original));
    check_false(static_cast<bool>(registry.validate(*original.program)));
    const auto typed = gUIkits::compile_ui_xml(
        "<ui name=\"Legacy\"><legacy id=\"root\" arbitrary=\"42\"/></ui>", registry,
        gUIkits::UiDocumentLimits{});
    check(static_cast<bool>(typed));
  }
}

spec("gUIkits composite XML children hydrate native widget models") {
  it("hydrates dropdown, select, tabs, accordion and table from declarative XML children") {
    const auto registry = gUIkits::WidgetRegistry::builtins();
    const auto compiled = gUIkits::compile_ui_xml(R"(
      <ui name="Composite">
        <div id="root">
          <dropdown id="align" placeholder="Arrange">
            <option value="left">Align left</option>
            <option value="right" selected="true">Align right</option>
            <option value="none" disabled="true">Disabled</option>
          </dropdown>
          <select id="tier">
            <option>Basic</option>
            <option selected="true">Pro</option>
          </select>
          <tabs id="settings">
            <tab id="tab-general" title="General">
              <label id="general-label">General body</label>
            </tab>
            <tab id="tab-audio" title="Audio" active="true">
              <label id="audio-label">Audio body</label>
            </tab>
          </tabs>
          <accordion id="faq" allow_multiple="true">
            <accordion-item id="sec-1" title="First" expanded="true" content_height="80"/>
            <accordion-item id="sec-2" title="Second"/>
          </accordion>
          <table id="grid">
            <column field="name" title="Name" width="160"/>
            <column field="status" width="90"/>
          </table>
        </div>
      </ui>
    )", registry, gUIkits::UiDocumentLimits{});
    check(static_cast<bool>(compiled));
    if (!compiled) return;

    gUIkits::Box box(nullptr);
    const auto instantiated =
        gUIkits::UiDocumentInstantiator::instantiate(box, *compiled.program, registry);
    check(static_cast<bool>(instantiated));
    if (!instantiated) return;

    auto *align_elem = box.get_by_id("align");
    check_not_null(align_elem);
    check_equal(align_elem->child_count(), 0);
    auto *dropdown = dynamic_cast<gUIkits::DropdownWidget *>(align_elem->widget);
    check_not_null(dropdown);
    if (dropdown) {
      check_equal(dropdown->options().size(), 3);
      check_equal(dropdown->options()[0].label, "Align left");
      check_equal(dropdown->options()[0].value, "left");
      check_equal(dropdown->options()[2].disabled, true);
      check_equal(dropdown->selected_value(), "right");
      check_equal(dropdown->selected_index(), 1);
    }

    auto *tier_elem = box.get_by_id("tier");
    check_not_null(tier_elem);
    check_equal(tier_elem->child_count(), 0);
    auto *select = dynamic_cast<gUIkits::SelectWidget *>(tier_elem->widget);
    check_not_null(select);
    if (select) {
      check_equal(select->options().size(), 2);
      check_equal(select->selected_value(), "Pro");
    }

    auto *tabs_elem = box.get_by_id("settings");
    check_not_null(tabs_elem);
    check_equal(tabs_elem->child_count(), 2);
    auto *tabs = dynamic_cast<gUIkits::TabsWidget *>(tabs_elem->widget);
    check_not_null(tabs);
    if (tabs) {
      check_equal(tabs->tabs().size(), 2);
      check_equal(tabs->active_index(), 1);
      check_equal(tabs->active_id(), "tab-audio");
      check_false(box.get_by_id("tab-general")->is_visible());
      check_true(box.get_by_id("tab-audio")->is_visible());
      check_not_null(box.get_by_id("audio-label"));
    }

    auto *faq_elem = box.get_by_id("faq");
    check_not_null(faq_elem);
    check_equal(faq_elem->child_count(), 0);
    auto *accordion = dynamic_cast<gUIkits::AccordionWidget *>(faq_elem->widget);
    check_not_null(accordion);
    if (accordion) {
      check_true(accordion->allow_multiple());
      check_true(accordion->is_expanded("sec-1"));
      check_false(accordion->is_expanded("sec-2"));
    }

    auto *grid_elem = box.get_by_id("grid");
    check_not_null(grid_elem);
    check_equal(grid_elem->child_count(), 0);
    check_not_null(dynamic_cast<gUIkits::TableWidget *>(grid_elem->widget));
  }

  it("rejects disallowed child tags and bindings on model children with exact source span") {
    const auto registry = gUIkits::WidgetRegistry::builtins();
    const auto bad_child = gUIkits::compile_ui_xml(
        "<ui name=\"BadChild\">\n  <dropdown id=\"d\">\n    <button id=\"b\">Nope</button>\n  </dropdown>\n</ui>",
        registry, gUIkits::UiDocumentLimits{});
    check_false(static_cast<bool>(bad_child));
    check(bad_child.error.code == gUIkits::UiDocumentErrorCode::InvalidNode);
    check_equal(bad_child.error.line, 3);

    const auto bad_binding = gUIkits::compile_ui_xml(
        "<ui name=\"BadBinding\" xmlns:on=\"urn:guikits:event\">\n"
        "  <dropdown id=\"d\">\n"
        "    <option id=\"o\" value=\"a\" on:click=\"clicked\">A</option>\n"
        "  </dropdown>\n"
        "</ui>",
        registry, gUIkits::UiDocumentLimits{});
    check_false(static_cast<bool>(bad_binding));
    check(bad_binding.error.code == gUIkits::UiDocumentErrorCode::InvalidProperty);
  }
}
