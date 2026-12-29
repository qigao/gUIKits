#include <gUIkits/components/registry.h>
#include <gUIkits/core/box.h>
#include <gUIkits/box_mutation_host.h>
#include <gUIkits/controller_toad.h>
#include <gUIkits/ui_xml.h>
#include <gUIkits/core/widget_registry.h>
#include <gUIkits/components/image_widget.h>
#include <gUIkits/render_command.h>

#include <tinytest.hpp>

#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <variant>

namespace {

std::shared_ptr<const gUIkits::CompiledUiProgram> controller_program() {
  const auto compiled =
      gUIkits::compile_ui_xml(R"(<ui name="Main" xmlns:on="urn:guikits:event">
  <button id="save" on:click="save_document"/>
</ui>)");
  check(static_cast<bool>(compiled));
  return compiled.program;
}

gUIkits::ToadModuleCreateResult
create_module(std::string_view source, gUIkits::ToadExecutionMode mode,
              gUIkits::ToadInterruptCallback interrupt = nullptr,
              void *interrupt_user_data = nullptr) {
  gUIkits::ToadControllerOptions options;
  options.execution_mode = mode;
  options.interrupt = interrupt;
  options.interrupt_user_data = interrupt_user_data;
  return gUIkits::create_toad_controller_module(source, "guikits-controller-test", options);
}

gUIkits::ScriptEventSnapshot click_event() {
  gUIkits::ScriptEventSnapshot event;
  event.event = gUIkits::UiEventKind::Click;
  event.target = {"save", 7};
  event.x = 12.5;
  event.y = 24.0;
  event.timestamp_ms = 42.0;
  return event;
}

void run_lifecycle(gUIkits::ToadExecutionMode mode) {
  static constexpr std::string_view source =
      "state=0;"
      "function on_mount(){state=1;return null;};"
      "function on_frame(delta){if(state!=1){throw \"frame state\";};"
      "if(delta!=0.25){throw \"frame delta\";};state=2;return null;};"
      "function save_document(event){if(state!=2){throw \"event state\";};"
      "if(event.x!=12.5){throw \"event x\";};"
      "if(event.target.generation!=7){throw \"event generation\";};"
      "if(event.current_target.generation!=7){throw \"current target generation\";};"
      "if(!event.current_target_valid){throw \"current target validity\";};"
      "state=3;return null;};"
      "function on_unmount(){if(state!=3){throw \"unmount state\";};"
      "state=4;return null;};"
      "export(\"on_mount\");export(\"on_frame\");"
      "export(\"save_document\");export(\"on_unmount\");";
  auto created = create_module(source, mode);
  check(static_cast<bool>(created));
  if (!created) {
    return;
  }

  gUIkits::ScriptController controller;
  check(controller.load(std::move(created.module), controller_program()));
  check(controller.mount());
  check(controller.frame(0.25));
  check(controller.dispatch(click_event()));
  check(controller.unmount());
  check(controller.state() == gUIkits::ControllerState::Empty);
}

void run_service_completion_values(gUIkits::ToadExecutionMode mode) {
  static constexpr std::string_view source =
      "function save_document(event){return null;};"
      "function on_service_completion(value){"
      "if(value.request_id==73){"
      "if(value.status!=\"succeeded\"){throw \"success status\";};"
      "if(value.payload!=\"stored\"){throw \"success payload\";};"
      "if(value.error_code!=\"\"){throw \"success error code\";};"
      "if(value.error_message!=\"\"){throw \"success error message\";};"
      "return map {mutations:list(map {type:\"set_text\","
      "target:map {id:\"save\",generation:7},text:value.payload})};"
      "};"
      "if(value.request_id!=74){throw \"failure request\";};"
      "if(value.status!=\"failed\"){throw \"failure status\";};"
      "if(value.payload!=\"\"){throw \"failure payload\";};"
      "if(value.error_code!=\"write-failed\"){throw \"failure code\";};"
      "if(value.error_message!=\"disk full\"){throw \"failure message\";};"
      "return null;};"
      "export(\"save_document\");export(\"on_service_completion\");";
  auto created = create_module(source, mode);
  check(static_cast<bool>(created));
  if (!created) {
    return;
  }
  const auto resolved = created.module->resolve_export(
      "on_service_completion", gUIkits::ScriptCallbackKind::ServiceCompletion);
  check(static_cast<bool>(resolved));
  check(resolved.handle.has_value());
  if (!resolved || !resolved.handle.has_value()) {
    return;
  }

  const gUIkits::ApplicationServiceCompletion success{
      73, gUIkits::ApplicationCompletionStatus::Succeeded, "stored", {}, {}};
  gUIkits::ScriptCallContext success_context;
  success_context.callback = gUIkits::ScriptCallbackKind::ServiceCompletion;
  success_context.service_completion = &success;
  const auto succeeded = created.module->call(*resolved.handle, success_context);
  check(static_cast<bool>(succeeded));
  check_equal(succeeded.mutations.size(), std::size_t{1});
  if (succeeded.mutations.size() == 1) {
    const auto &mutation =
        std::get<gUIkits::SetTextMutation>(succeeded.mutations.mutations().front());
    check_equal(mutation.target.id, std::string("save"));
    check_equal(mutation.target.generation, std::uint64_t{7});
    check_equal(mutation.text, std::string("stored"));
  }

  const gUIkits::ApplicationServiceCompletion failure{
      74, gUIkits::ApplicationCompletionStatus::Failed, {}, "write-failed", "disk full"};
  gUIkits::ScriptCallContext failure_context;
  failure_context.callback = gUIkits::ScriptCallbackKind::ServiceCompletion;
  failure_context.service_completion = &failure;
  const auto failed = created.module->call(*resolved.handle, failure_context);
  check(static_cast<bool>(failed));
  check(failed.mutations.empty());
  check(failed.commands.empty());
}

void run_tint_mutations(gUIkits::ToadExecutionMode mode) {
  // Exercise the real adapter callback and Box transaction on an ImageWidget.
  // The event is dispatched directly through the compiled save route.
  gUIkits::Box box(nullptr);
  auto* image = box.create_widget<gUIkits::ImageWidget>("img", "save", "fixture.png");
  box.set_root(image);
  box.update();
  auto created = create_module(R"toad(
    function save_document(event) {
      return map {mutations:list(
        map {type:"set_style_number",target:event.target,property:"image-tint-strength",value:event.x},
        map {type:"set_style_color",target:event.target,property:"image-tint-color",r:event.y,g:0.5,b:1,a:0.75}
      )};
    };
    export("save_document");
  )toad", mode);
  check(static_cast<bool>(created));
  if (!created) return;
  gUIkits::BoxMutationHost host(box);
  gUIkits::UiMutationEngine engine(host);
  gUIkits::ScriptController controller(engine);
  auto event = click_event();
  event.target = box.handle_for(*image);
  event.x = 0.5;
  event.y = 0.25;
  check(controller.load(std::move(created.module), controller_program()));
  check(controller.mount());
  check(controller.dispatch(event));
  box.update();
  check_within(image->computed_style().image_tint_strength, 0.5f, 0.0001f);
  check_within(image->computed_style().image_tint_color.r, 0.25f, 0.0001f);
  check_within(image->computed_style().image_tint_color.a, 0.75f, 0.0001f);

  // Actual ImageWidget CPU command emission under the supplied profile.
  // This does not qualify a native backend or real window input.
  gUIkits::graphics::RendererCapabilities caps;
  caps.image_tint = true;
  image->set_layout_bounds(0, 0, 16, 16);
  gUIkits::RenderCommandList commands(caps);
  image->widget->emit_render_commands(*image, commands);
  check_equal(commands.commands().size(), std::size_t{1});
  const auto& draw = std::get<gUIkits::DrawImageCommand>(commands.commands().front());
  check_true(draw.tint.has_value());
  check_within(draw.tint->r, 0.625f, 0.0001f);
  check_within(draw.tint->a, 0.875f, 0.0001f);

  event.x = 0.9; // valid staged strength
  event.y = 1.5; // invalid color: reject both writes
  const auto rejected = controller.dispatch(event);
  check_false(static_cast<bool>(rejected));
  check(rejected.error.code == gUIkits::ControllerErrorCode::MutationFailed);
  check(rejected.error.mutation_error.code == gUIkits::MutationErrorCode::InvalidValue);
  check_equal(rejected.error.mutation_error.mutation_index, std::size_t{1});
  check(controller.state() == gUIkits::ControllerState::Faulted);
  box.update();
  check_within(image->computed_style().image_tint_strength, 0.5f, 0.0001f);
  check_within(image->computed_style().image_tint_color.r, 0.25f, 0.0001f);
}

void run_group_mutations(gUIkits::ToadExecutionMode mode) {
  gUIkits::Box box(nullptr);
  auto* group_element = box.create("div", "save");
  box.set_root(group_element);
  box.update();
  auto created = create_module(R"toad(
    function save_document(event) {
      return map {mutations:list(
        map {type:"set_style_number",target:event.target,property:"group-opacity",value:event.x}
      )};
    };
    export("save_document");
  )toad", mode);
  check(static_cast<bool>(created));
  if (!created) return;
  gUIkits::BoxMutationHost host(box);
  gUIkits::UiMutationEngine engine(host);
  gUIkits::ScriptController controller(engine);
  auto event = click_event();
  event.target = box.handle_for(*group_element);
  event.x = 0.625;
  check(controller.load(std::move(created.module), controller_program()));
  check(controller.mount());
  check(controller.dispatch(event));
  box.update();
  check_within(group_element->computed_style().group_opacity, 0.625f, 0.0001f);
  check_within(group_element->computed_style().opacity, 1.0f, 0.0001f);
  event.x = 1.5;
  const auto rejected = controller.dispatch(event);
  check_false(static_cast<bool>(rejected));
  check(rejected.error.code == gUIkits::ControllerErrorCode::MutationFailed);
  check(rejected.error.mutation_error.code == gUIkits::MutationErrorCode::InvalidValue);
  box.update();
  check_within(group_element->computed_style().group_opacity, 0.625f, 0.0001f);
}

void run_gaussian_mutations(gUIkits::ToadExecutionMode mode) {
  gUIkits::Box box(nullptr);
  auto* group = box.create("div", "save");
  box.set_root(group);
  box.update();
  auto created = create_module(R"toad(
    function save_document(event) {
      return map {mutations:list(
        map {type:"set_style_number",target:event.target,property:"group-gaussian5",value:event.x}
      )};
    };
    export("save_document");
  )toad", mode);
  check(static_cast<bool>(created));
  if (!created) return;
  gUIkits::BoxMutationHost host(box);
  gUIkits::UiMutationEngine engine(host);
  gUIkits::ScriptController controller(engine);
  auto event = click_event();
  event.target = box.handle_for(*group);
  event.x = 1.0;
  check(controller.load(std::move(created.module), controller_program()));
  check(controller.mount());
  check(controller.dispatch(event));
  box.update();
  check_equal(group->computed_style().group_gaussian5, 1.0f);

  // Exercise both valid states before a rejected mutation faults the controller.
  event.x = 0.0;
  check(controller.dispatch(event));
  box.update();
  check_equal(group->computed_style().group_gaussian5, 0.0f);
  event.x = 1.0;
  check(controller.dispatch(event));
  box.update();
  check_equal(group->computed_style().group_gaussian5, 1.0f);

  event.x = 0.5;
  const auto denied = controller.dispatch(event);
  check_false(static_cast<bool>(denied));
  check(denied.error.code == gUIkits::ControllerErrorCode::MutationFailed);
  check(denied.error.mutation_error.code == gUIkits::MutationErrorCode::InvalidValue);
  check(controller.state() == gUIkits::ControllerState::Faulted);
  box.update();
  check_equal(group->computed_style().group_gaussian5, 1.0f);

  // Even a valid write must fail after a mutation fault until explicit reload.
  event.x = 0.0;
  const auto faulted = controller.dispatch(event);
  check_false(static_cast<bool>(faulted));
  check(faulted.error.code == gUIkits::ControllerErrorCode::ControllerFaulted);
  check(controller.state() == gUIkits::ControllerState::Faulted);
  box.update();
  check_equal(group->computed_style().group_gaussian5, 1.0f);
}

void run_group_blur_mutations(gUIkits::ToadExecutionMode mode) {
  gUIkits::Box box(nullptr);
  auto* group = box.create("div", "save");
  box.set_root(group);
  box.update();
  auto created = create_module(R"toad(
    function save_document(event) {
      return map {mutations:list(
        map {type:"set_style_number",target:event.target,property:"group-blur",value:event.x}
      )};
    };
    export("save_document");
  )toad", mode);
  check(static_cast<bool>(created));
  if (!created) return;
  gUIkits::BoxMutationHost host(box);
  gUIkits::UiMutationEngine engine(host);
  gUIkits::ScriptController controller(engine);
  auto event = click_event();
  event.target = box.handle_for(*group);
  event.x = 2.5;
  check(controller.load(std::move(created.module), controller_program()));
  check(controller.mount());
  check(controller.dispatch(event));
  box.update();
  check_equal(group->computed_style().group_blur, 2.5f);

  // Exercise both valid states before a rejected mutation faults the controller.
  event.x = 0.0;
  check(controller.dispatch(event));
  box.update();
  check_equal(group->computed_style().group_blur, 0.0f);
  event.x = 2.5;
  check(controller.dispatch(event));
  box.update();
  check_equal(group->computed_style().group_blur, 2.5f);

  event.x = 8.25;
  const auto denied = controller.dispatch(event);
  check_false(static_cast<bool>(denied));
  check(denied.error.code == gUIkits::ControllerErrorCode::MutationFailed);
  check(denied.error.mutation_error.code == gUIkits::MutationErrorCode::InvalidValue);
  check(controller.state() == gUIkits::ControllerState::Faulted);
  box.update();
  check_equal(group->computed_style().group_blur, 2.5f);

  // Even a valid write must fail after a mutation fault until explicit reload.
  event.x = 0.0;
  const auto faulted = controller.dispatch(event);
  check_false(static_cast<bool>(faulted));
  check(faulted.error.code == gUIkits::ControllerErrorCode::ControllerFaulted);
  check(controller.state() == gUIkits::ControllerState::Faulted);
  box.update();
  check_equal(group->computed_style().group_blur, 2.5f);
}

bool interrupt_immediately(void *user_data) {
  auto *checks = static_cast<std::uint32_t *>(user_data);
  ++*checks;
  return true;
}

} // namespace

spec("gUIkits Toad controller adapter") {
  it("admits typed group blur mutations with the interpreter") {
    run_group_blur_mutations(gUIkits::ToadExecutionMode::Interpreter);
  }
  it("admits typed group blur mutations with the JIT") {
    run_group_blur_mutations(gUIkits::ToadExecutionMode::Jit);
  }
  it("admits discrete Gaussian5 mutations with the interpreter") {
    run_gaussian_mutations(gUIkits::ToadExecutionMode::Interpreter);
  }
  it("admits discrete Gaussian5 mutations with the JIT") {
    run_gaussian_mutations(gUIkits::ToadExecutionMode::Jit);
  }

  it("admits group opacity mutations with the interpreter") {
    run_group_mutations(gUIkits::ToadExecutionMode::Interpreter);
  }

  it("admits group opacity mutations with the JIT") {
    run_group_mutations(gUIkits::ToadExecutionMode::Jit);
  }

  it("admits typed image tint transactions with the interpreter") {
    run_tint_mutations(gUIkits::ToadExecutionMode::Interpreter);
  }

  it("admits typed image tint transactions with the JIT") {
    run_tint_mutations(gUIkits::ToadExecutionMode::Jit);
  }


  it("runs the controller lifecycle with the interpreter") {
    run_lifecycle(gUIkits::ToadExecutionMode::Interpreter);
  }

  it("runs the controller lifecycle with the JIT") {
    run_lifecycle(gUIkits::ToadExecutionMode::Jit);
  }

  it("passes service completion records with the interpreter") {
    run_service_completion_values(gUIkits::ToadExecutionMode::Interpreter);
  }

  it("passes service completion records with the JIT") {
    run_service_completion_values(gUIkits::ToadExecutionMode::Jit);
  }

  it("rejects a service completion export with the wrong arity") {
    auto created = create_module(
        "function save_document(event){return null;};"
        "function on_service_completion(){return null;};"
        "export(\"save_document\");export(\"on_service_completion\");",
        gUIkits::ToadExecutionMode::Interpreter);
    check(static_cast<bool>(created));
    if (!created) {
      return;
    }
    gUIkits::ScriptController controller;
    const auto loaded = controller.load(std::move(created.module), controller_program());
    check_false(static_cast<bool>(loaded));
    check(loaded.error.code == gUIkits::ControllerErrorCode::ModuleResolutionFailed);
    check_equal(loaded.error.handler, std::string("on_service_completion"));
    check(loaded.error.module_error.code == gUIkits::ScriptModuleErrorCode::InvalidExport);
  }

  it("rejects a service request ID outside the Toad int64 range") {
    auto created = create_module(
        "function on_service_completion(value){return null;};"
        "export(\"on_service_completion\");",
        gUIkits::ToadExecutionMode::Interpreter);
    check(static_cast<bool>(created));
    if (!created) {
      return;
    }
    const auto resolved = created.module->resolve_export(
        "on_service_completion", gUIkits::ScriptCallbackKind::ServiceCompletion);
    check(static_cast<bool>(resolved));
    check(resolved.handle.has_value());
    if (!resolved || !resolved.handle.has_value()) {
      return;
    }
    const gUIkits::ApplicationServiceCompletion completion{
        static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)()) + 1,
        gUIkits::ApplicationCompletionStatus::Succeeded, {}, {}, {}};
    gUIkits::ScriptCallContext context;
    context.callback = gUIkits::ScriptCallbackKind::ServiceCompletion;
    context.service_completion = &completion;

    const auto called = created.module->call(*resolved.handle, context);
    check_false(static_cast<bool>(called));
    check(called.error.code == gUIkits::ScriptModuleErrorCode::ResourceLimitExceeded);
  }

  it("reports source compilation errors without exposing a partial module") {
    const auto created =
        create_module("function broken( {", gUIkits::ToadExecutionMode::Interpreter);
    check_false(static_cast<bool>(created));
    check_null(created.module.get());
    check(created.error.code == gUIkits::ScriptModuleErrorCode::CompileFailure);
    check_false(created.error.message.empty());
  }

  it("fails a callback whose export arity does not match") {
    auto created = create_module("function on_mount(value){return value;};"
                                 "function save_document(event){return event;};"
                                 "export(\"on_mount\");export(\"save_document\");",
                                 gUIkits::ToadExecutionMode::Interpreter);
    check(static_cast<bool>(created));
    if (!created) {
      return;
    }
    gUIkits::ScriptController controller;
    const auto loaded = controller.load(std::move(created.module), controller_program());
    check_false(static_cast<bool>(loaded));
    check(loaded.error.code == gUIkits::ControllerErrorCode::ModuleResolutionFailed);
    check(loaded.error.module_error.code == gUIkits::ScriptModuleErrorCode::InvalidExport);
    check(controller.state() == gUIkits::ControllerState::Empty);
  }

  it("maps a per-call loop quota breach into a resource failure") {
    gUIkits::ToadControllerOptions options;
    options.execution_mode = gUIkits::ToadExecutionMode::Interpreter;
    options.call_limits.max_loop_iterations = 2;
    auto created = gUIkits::create_toad_controller_module(
        "function on_frame(delta){i=0;while(i<3){i=i+1;};};"
        "function save_document(event){return event;};"
        "export(\"on_frame\");export(\"save_document\");",
        "guikits-quota-test", options);
    check(static_cast<bool>(created));
    if (!created) {
      return;
    }
    gUIkits::ScriptController controller;
    check(controller.load(std::move(created.module), controller_program()));
    check(controller.mount());
    const auto framed = controller.frame(0.016);
    check_false(static_cast<bool>(framed));
    check(framed.error.module_error.code == gUIkits::ScriptModuleErrorCode::ResourceLimitExceeded);
    check(controller.state() == gUIkits::ControllerState::Faulted);
  }

  it("interrupts an unbounded callback and faults the controller") {
    std::uint32_t checks = 0;
    auto created =
        create_module("function on_frame(delta){i=0;while(1){i=i+1;};};"
                      "function save_document(event){return event;};"
                      "export(\"on_frame\");export(\"save_document\");",
                      gUIkits::ToadExecutionMode::Jit, interrupt_immediately, &checks);
    check(static_cast<bool>(created));
    if (!created) {
      return;
    }
    gUIkits::ScriptController controller;
    check(controller.load(std::move(created.module), controller_program()));
    check(controller.mount());
    const auto framed = controller.frame(0.016);
    check_false(static_cast<bool>(framed));
    check(framed.error.code == gUIkits::ControllerErrorCode::ModuleCallFailed);
    check(framed.error.module_error.code == gUIkits::ScriptModuleErrorCode::Interrupted);
    check_greater_equal(checks, std::uint32_t{1});
    check(controller.state() == gUIkits::ControllerState::Faulted);
  }

  it("maps an uncaught script exception into a runtime failure") {
    auto created = create_module("function on_frame(delta){throw \"frame failed\";};"
                                 "function save_document(event){return event;};"
                                 "export(\"on_frame\");export(\"save_document\");",
                                 gUIkits::ToadExecutionMode::Interpreter);
    check(static_cast<bool>(created));
    if (!created) {
      return;
    }
    gUIkits::ScriptController controller;
    check(controller.load(std::move(created.module), controller_program()));
    check(controller.mount());
    const auto framed = controller.frame(0.016);
    check_false(static_cast<bool>(framed));
    check(framed.error.module_error.code == gUIkits::ScriptModuleErrorCode::RuntimeFailure);
    check_false(framed.error.module_error.message.empty());
    check(controller.state() == gUIkits::ControllerState::Faulted);
  }

  it("rejects cold and cached export resolution from a non-owner thread") {
    auto created = create_module("function save_document(event){return event;};"
                                 "export(\"save_document\");",
                                 gUIkits::ToadExecutionMode::Interpreter);
    check(static_cast<bool>(created));
    if (!created) {
      return;
    }
    const auto resolve_from_worker = [&] {
      gUIkits::ScriptResolveResult resolved;
      std::thread worker([&] {
        resolved =
            created.module->resolve_export("save_document", gUIkits::ScriptCallbackKind::Event);
      });
      worker.join();
      check_false(static_cast<bool>(resolved));
      check_false(resolved.handle.has_value());
      check(resolved.error.code == gUIkits::ScriptModuleErrorCode::RuntimeFailure);
    };

    resolve_from_worker();
    const auto cached =
        created.module->resolve_export("save_document", gUIkits::ScriptCallbackKind::Event);
    check(static_cast<bool>(cached));
    check(cached.handle.has_value());
    resolve_from_worker();
  }

  it("decodes one transactional effect envelope") {
    auto created = create_module(
        "function emit(event){return map {"
        "mutations:list("
        "map {type:\"set_text\",target:event.target,text:\"\"},"
        "map {type:\"set_attribute\",target:event.target,name:\"role\",value:\"button\"},"
        "map {type:\"remove_attribute\",target:event.target,name:\"old\"},"
        "map {type:\"set_classes\",target:event.target,classes:\"primary\"},"
        "map {type:\"set_utilities\",target:event.target,utilities:\"px-2\"},"
        "map {type:\"set_style_number\",target:event.target,property:\"opacity\",value:0.75},"
        "map {type:\"set_binding_number\",name:\"progress\",value:0.5},"
        "map {type:\"set_binding_bool\",name:\"ready\",value:true},"
        "map {type:\"set_binding_string\",name:\"title\",value:\"Saved\"}),"
        "commands:list(map {request_id:41,capability:\"storage\","
        "operation:\"write\",payload:\"{}\"})};};export(\"emit\");",
        gUIkits::ToadExecutionMode::Jit);
    check(static_cast<bool>(created));
    if (!created) {
      return;
    }
    const auto resolved = created.module->resolve_export("emit", gUIkits::ScriptCallbackKind::Event);
    check(static_cast<bool>(resolved));
    check(resolved.handle.has_value());
    if (!resolved || !resolved.handle.has_value()) {
      return;
    }
    const auto event = click_event();
    gUIkits::ScriptCallContext context;
    context.callback = gUIkits::ScriptCallbackKind::Event;
    context.event = &event;
    const auto called = created.module->call(*resolved.handle, context);
    check(static_cast<bool>(called));
    check_equal(called.mutations.size(), std::size_t{9});
    check_equal(called.commands.size(), std::size_t{1});
    if (called.mutations.size() == 9) {
      check(std::holds_alternative<gUIkits::SetTextMutation>(called.mutations.mutations()[0]));
      const auto &text = std::get<gUIkits::SetTextMutation>(called.mutations.mutations()[0]);
      check_equal(text.target.id, "save");
      check_equal(text.target.generation, std::uint64_t{7});
      check(text.text.empty());
      check(std::holds_alternative<gUIkits::SetStyleNumberMutation>(
          called.mutations.mutations()[5]));
      if (std::holds_alternative<gUIkits::SetStyleNumberMutation>(
              called.mutations.mutations()[5])) {
        const auto& style = std::get<gUIkits::SetStyleNumberMutation>(
            called.mutations.mutations()[5]);
        check_equal(style.property, "opacity");
        check_equal(style.value, 0.75);
      }
      check(std::holds_alternative<gUIkits::SetBindingInputStringMutation>(
          called.mutations.mutations()[8]));
    }
    if (called.commands.size() == 1) {
      const auto &command = called.commands.commands()[0];
      check_equal(command.request_id, std::uint64_t{41});
      check_equal(command.capability, "storage");
      check_equal(command.operation, "write");
      check_equal(command.payload, "{}");
    }
  }

  it("rejects malformed effect envelopes without partial output") {
    auto created = create_module("function emit(event){return map {mutations:list("
                                 "map {type:\"set_text\",target:event.target,text:\"valid\"},"
                                 "map {type:\"unknown\"})};};export(\"emit\");",
                                 gUIkits::ToadExecutionMode::Interpreter);
    check(static_cast<bool>(created));
    if (!created) {
      return;
    }
    const auto resolved = created.module->resolve_export("emit", gUIkits::ScriptCallbackKind::Event);
    check(static_cast<bool>(resolved));
    if (!resolved.handle.has_value()) {
      return;
    }
    const auto event = click_event();
    const auto called =
        created.module->call(*resolved.handle, {gUIkits::ScriptCallbackKind::Event, &event, 0.0});
    check_false(static_cast<bool>(called));
    check(called.error.code == gUIkits::ScriptModuleErrorCode::RuntimeFailure);
    check(called.mutations.empty());
    check(called.commands.empty());
  }

  it("rejects an oversized mutation batch without partial output") {
    std::string source = "function emit(event){return map {mutations:list(";
    for (std::size_t index = 0; index <= gUIkits::MutationLimits::kDefaultMaxMutations; ++index) {
      if (index != 0) {
        source += ',';
      }
      source += "map {type:\"set_text\",target:event.target,text:\"x\"}";
    }
    source += ")};};export(\"emit\");";

    auto created = create_module(source, gUIkits::ToadExecutionMode::Interpreter);
    check(static_cast<bool>(created));
    if (!created) {
      return;
    }
    const auto resolved = created.module->resolve_export("emit", gUIkits::ScriptCallbackKind::Event);
    check(static_cast<bool>(resolved));
    if (!resolved.handle.has_value()) {
      return;
    }
    const auto event = click_event();
    const auto called =
        created.module->call(*resolved.handle, {gUIkits::ScriptCallbackKind::Event, &event, 0.0});
    check_false(static_cast<bool>(called));
    check(called.error.code == gUIkits::ScriptModuleErrorCode::ResourceLimitExceeded);
    check(called.mutations.empty());
    check(called.commands.empty());
  }

  it("rejects callback records outside the effect schema") {
    auto created = create_module("function emit(event){return event;};export(\"emit\");",
                                 gUIkits::ToadExecutionMode::Interpreter);
    check(static_cast<bool>(created));
    if (!created) {
      return;
    }
    const auto resolved = created.module->resolve_export("emit", gUIkits::ScriptCallbackKind::Event);
    check(static_cast<bool>(resolved));
    if (!resolved.handle.has_value()) {
      return;
    }
    const auto event = click_event();
    const auto called =
        created.module->call(*resolved.handle, {gUIkits::ScriptCallbackKind::Event, &event, 0.0});
    check_false(static_cast<bool>(called));
    check(called.error.code == gUIkits::ScriptModuleErrorCode::RuntimeFailure);
    check(called.mutations.empty());
    check(called.commands.empty());
  }

  it("commits a real Toad mutation through the controller and Box") {
    gUIkits::Box box(nullptr);
    auto *save = box.create("button", "save");
    box.set_root(save);
    save->set_text("before");
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({id("save")}).set("opacity", "0.9");
      return layer;
    }()));
    box.update();

    auto created = create_module("function save_document(event){return map {mutations:list("
                                 "map {type:\"set_text\",target:event.target,"
                                 "text:\"committed by Toad\"},"
                                 "map {type:\"set_style_number\",target:event.target,"
                                 "property:\"opacity\",value:0.35})};};"
                                 "export(\"save_document\");",
                                 gUIkits::ToadExecutionMode::Interpreter);
    check(static_cast<bool>(created));
    if (!created) {
      return;
    }

    gUIkits::BoxMutationHost host(box);
    gUIkits::UiMutationEngine mutations(host);
    gUIkits::ScriptController controller(mutations);
    auto event = click_event();
    event.target = box.handle_for(*save);

    check(controller.load(std::move(created.module), controller_program()));
    check(controller.mount());
    check(controller.dispatch(event));
    check_equal(save->text(), std::string("committed by Toad"));
    box.update();
    check(std::fabs(save->computed_style().opacity - 0.35f) < 0.001f);
    check(controller.state() == gUIkits::ControllerState::Mounted);
    check(controller.unmount());
  }

  it("keeps a missing event export as a controller load error") {
    auto created = create_module("function on_mount(){return 1;};export(\"on_mount\");",
                                 gUIkits::ToadExecutionMode::Interpreter);
    check(static_cast<bool>(created));
    if (!created) {
      return;
    }
    gUIkits::ScriptController controller;
    const auto loaded = controller.load(std::move(created.module), controller_program());
    check_false(static_cast<bool>(loaded));
    check(loaded.error.code == gUIkits::ControllerErrorCode::MissingHandlerExport);
    check_equal(loaded.error.handler, "save_document");
    check(controller.state() == gUIkits::ControllerState::Empty);
  }

  it("delivers semantic change and submit event kinds with value field to Toad") {
    const auto compiled = gUIkits::compile_ui_xml(
        R"(<ui name="Main" xmlns:on="urn:guikits:event">
  <div id="root">
    <input id="query" on:change="on_change" on:submit="on_submit"/>
  </div>
</ui>)");
    check(static_cast<bool>(compiled));
    if (!compiled) return;

    auto created = create_module(
        "function on_change(event){"
        "if(event.kind!=\"change\"){throw \"wrong change kind\";};"
        "if(event.value!=\"alpha\"){throw \"wrong change value\";};"
        "return null;};"
        "function on_submit(event){"
        "if(event.kind!=\"submit\"){throw \"wrong submit kind\";};"
        "if(event.value!=\"alpha\"){throw \"wrong submit value\";};"
        "return null;};"
        "export(\"on_change\");export(\"on_submit\");",
        gUIkits::ToadExecutionMode::Interpreter);
    check(static_cast<bool>(created));
    if (!created) return;

    gUIkits::ScriptController controller;
    check(controller.load(std::move(created.module), compiled.program));
    check(controller.mount());

    gUIkits::ScriptEventSnapshot change_ev;
    change_ev.event = gUIkits::UiEventKind::Change;
    change_ev.target = {"query", 1};
    change_ev.current_target = change_ev.target;
    change_ev.text = "alpha";
    check(controller.dispatch(change_ev));

    gUIkits::ScriptEventSnapshot submit_ev;
    submit_ev.event = gUIkits::UiEventKind::Submit;
    submit_ev.target = {"query", 1};
    submit_ev.current_target = submit_ev.target;
    submit_ev.text = "alpha";
    check(controller.dispatch(submit_ev));
    check(controller.unmount());
  }

  it("decodes set_binding_list mutations from Toad and commits them onto Box") {
    const auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"ListToad\" xmlns:on=\"urn:guikits:event\" xmlns:bind=\"urn:guikits:bind\">"
        "<div id=\"root\">"
        "<button id=\"refresh\" on:click=\"on_refresh\">Refresh</button>"
        "<repeat id=\"tasks\" items=\"$tasks\" key=\"id\" as=\"task\">"
        "<button bind:text=\"$task.title\" bind:disabled=\"$task.done\"/>"
        "</repeat>"
        "</div></ui>",
        gUIkits::components::standard_registry(), gUIkits::UiDocumentLimits{});
    check(static_cast<bool>(compiled));
    if (!compiled) return;

    auto created = create_module(
        "function on_refresh(event){"
        "return map {"
        "mutations: list("
        "map {"
        "type: \"set_binding_list\","
        "name: \"tasks\","
        "items: list("
        "map { id: \"t1\", title: \"Ship Mode A\", done: true, priority: 1 },"
        "map { id: \"t2\", title: \"Write docs\", done: false, priority: 2 }"
        ")"
        "}"
        ")"
        "};};"
        "export(\"on_refresh\");",
        gUIkits::ToadExecutionMode::Interpreter);
    check(static_cast<bool>(created));
    if (!created) return;

    gUIkits::Box box(nullptr);
    box.bindings().inputs().set_list("tasks", {});
    const auto mounted = gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, gUIkits::components::standard_registry());
    check(static_cast<bool>(mounted));
    if (!mounted) return;
    box.update();
    check_equal(box.get_by_id("tasks")->child_count(), std::size_t{0});

    gUIkits::BoxMutationHost mutation_host(box);
    gUIkits::UiMutationEngine mutation_engine(mutation_host);
    gUIkits::ScriptController controller(mutation_engine);
    check(controller.load(std::move(created.module), compiled.program));
    check(controller.mount());

    gUIkits::ScriptEventSnapshot click_ev;
    click_ev.event = gUIkits::UiEventKind::Click;
    click_ev.target = box.handle_for(*box.get_by_id("refresh"));
    click_ev.current_target = click_ev.target;
    const auto dispatched = controller.dispatch(click_ev);
    check(static_cast<bool>(dispatched));
    if (!dispatched) return;

    box.update();
    auto *tasks_host = box.get_by_id("tasks");
    check_not_null(tasks_host);
    if (!tasks_host) return;
    check_equal(tasks_host->child_count(), std::size_t{2});
    check_equal(*tasks_host->child_at(0)->attribute("data-repeat-key"), "t1");
    check_equal(tasks_host->child_at(0)->text(), "Ship Mode A");
    check_true(tasks_host->child_at(0)->has_attribute("disabled"));
    check_equal(*tasks_host->child_at(1)->attribute("data-repeat-key"), "t2");
    check_equal(tasks_host->child_at(1)->text(), "Write docs");
    check_false(tasks_host->child_at(1)->has_attribute("disabled"));
    check(controller.unmount());
  }
}
