#include <gUIkits/application.h>
#include <gUIkits/application_toad.h>

#include <tinytest.hpp>

#include <cstdio>
#include <string>
#include <string_view>

namespace {

void click_button(gUIkits::DesktopApplication &application) {
  auto down = gUIkits::Event::mouse_down(10.0F, 10.0F);
  auto up = gUIkits::Event::mouse_up(10.0F, 10.0F);
  check(application.dispatch_event(down));
  check(application.dispatch_event(up));
  application.box().update();
}

void run_application_lifecycle(gUIkits::ToadExecutionMode mode) {
  constexpr std::string_view xml = R"xml(
    <ui name="ToadDesktop" xmlns:on="urn:guikits:event" xmlns:bind="urn:guikits:binding">
      <button id="save" text="Save" on:click="save_document"
              bind:class_saved="${save_count &gt; 0}"/>
    </ui>
  )xml";
  constexpr std::string_view replacement_xml = R"xml(
    <ui name="ToadReloaded" xmlns:on="urn:guikits:event" xmlns:bind="urn:guikits:binding">
      <button id="replacement" text="Save again" on:click="save_document"
              bind:class_saved="${save_count &gt; 0}"/>
    </ui>
  )xml";
  constexpr std::string_view script_body = R"toad(
    saves=0;
    function on_mount(){
      return map {mutations:list(
        map {type:"set_binding_number",name:"save_count",value:0})};
    };
    function save_document(event){
      saves=saves+1;
      return map {mutations:list(
        map {type:"set_text",target:event.target,text:saved_text},
        map {type:"set_style_number",target:event.target,property:"opacity",value:0.35},
        map {type:"set_binding_number",name:"save_count",value:saves})};
    };
    function on_unmount(){
      if(saves<1){throw "unmount before save";};
      return null;
    };
    export("on_mount");export("save_document");export("on_unmount");
  )toad";
  const std::string script = "saved_text=\"Saved\";" + std::string(script_body);
  const std::string replacement_script =
      "saved_text=\"Saved after reload\";" + std::string(script_body);
  const std::string replacement_css =
      "#replacement { width: 180px; height: 40px; opacity: 0.8; }";

  gUIkits::ToadControllerOptions options;
  options.execution_mode = mode;
  gUIkits::DesktopApplicationBuilder builder(nullptr);
  builder.xml_entry(std::string(xml))
      .stylesheet("#save { width: 120px; height: 40px; opacity: 0.9; }")
      .binding_input_number("save_count", -1.0)
      .script(script, gUIkits::make_toad_desktop_module_factory(options));

  auto built = builder.build();
  check(static_cast<bool>(built));
  if (!built) {
    return;
  }

  auto &application = *built.application;
  auto *save = application.box().get_by_id("save");
  check_not_null(save);
  check_not_null(application.controller());
  if (save == nullptr || application.controller() == nullptr) {
    return;
  }
  application.box().set_viewport(320.0F, 200.0F);
  application.box().update();
  check(application.state() == gUIkits::DesktopApplicationState::Ready);
  check(application.controller()->state() == gUIkits::ControllerState::Mounted);
  check_equal(application.box().bindings().inputs().number("save_count"), 0.0);
  check_false(save->has_class("saved"));
  check_within(save->style_.width, 120.0F, 0.001F);
  check_within(save->computed_style->opacity, 0.9F, 0.001F);

  click_button(application);
  check_equal(save->text(), "Saved");
  check_within(save->computed_style->opacity, 0.35F, 0.001F);
  check_equal(application.box().bindings().inputs().number("save_count"), 1.0);
  check(save->has_class("saved"));

  auto *active_box = &application.box();
  auto *active_controller = application.controller();
  const auto active_generation = application.generation();
  const auto rejected = application.reload({
      std::string(replacement_xml), replacement_css,
      "function on_mount(){throw \"candidate mount rejected\";};"
      "function save_document(event){return null;};"
      "export(\"on_mount\");export(\"save_document\");",
      "rejected-toad-reload"});
  check_false(static_cast<bool>(rejected));
  check(rejected.error.code == gUIkits::DesktopApplicationErrorCode::ControllerMountFailed);
  check(rejected.error.controller_error.stage == gUIkits::ControllerStage::Mount);
  check(rejected.error.controller_error.module_error.code ==
        gUIkits::ScriptModuleErrorCode::RuntimeFailure);
  check_equal(&application.box(), active_box);
  check_equal(application.controller(), active_controller);
  check_equal(application.generation(), active_generation);
  check_equal(application.box().get_by_id("save"), save);
  check_null(application.box().get_by_id("replacement"));
  check_equal(application.sources().script, script);
  check_equal(application.program().name(), "ToadDesktop");
  check(application.controller()->state() == gUIkits::ControllerState::Mounted);
  check_equal(save->text(), "Saved");
  check_within(save->computed_style->opacity, 0.35F, 0.001F);
  check_equal(application.box().bindings().inputs().number("save_count"), 1.0);

  // A second native click proves that rejected reload retained the live
  // script's state and event route, not just the last visible UI values.
  click_button(application);
  check_equal(application.box().bindings().inputs().number("save_count"), 2.0);

  const auto reloaded = application.reload({std::string(replacement_xml), replacement_css,
                                            replacement_script, "replacement-toad-module"});
  check(static_cast<bool>(reloaded));
  if (!reloaded) {
    return;
  }
  check_not_equal(&application.box(), active_box);
  check_not_equal(application.controller(), active_controller);
  check_equal(application.generation(), active_generation + 1);
  check_equal(application.sources().script, replacement_script);
  check_equal(application.sources().script_module_name, "replacement-toad-module");
  check_equal(application.program().name(), "ToadReloaded");
  check_null(application.box().get_by_id("save"));
  auto *replacement = application.box().get_by_id("replacement");
  check_not_null(replacement);
  if (replacement == nullptr) {
    return;
  }
  application.box().set_viewport(320.0F, 200.0F);
  application.box().update();
  check(application.controller()->state() == gUIkits::ControllerState::Mounted);
  check_equal(replacement->text(), "Save again");
  check_within(replacement->style_.width, 180.0F, 0.001F);
  check_within(replacement->computed_style->opacity, 0.8F, 0.001F);
  check_equal(application.box().bindings().inputs().number("save_count"), 0.0);
  check_false(replacement->has_class("saved"));

  click_button(application);
  check_equal(replacement->text(), "Saved after reload");
  check_within(replacement->computed_style->opacity, 0.35F, 0.001F);
  check_equal(application.box().bindings().inputs().number("save_count"), 1.0);
  check(replacement->has_class("saved"));

  check(application.request_close());
  check(application.state() == gUIkits::DesktopApplicationState::CloseRequested);
  auto closed_event = gUIkits::Event::mouse_down(10.0F, 10.0F);
  const auto closed_dispatch = application.dispatch_event(closed_event);
  check_false(static_cast<bool>(closed_dispatch));
  check(closed_dispatch.error.code == gUIkits::DesktopApplicationErrorCode::InvalidState);
  check(application.shutdown());
  check(application.state() == gUIkits::DesktopApplicationState::Shutdown);
  check(application.controller()->state() == gUIkits::ControllerState::Empty);
  check_equal(application.box().get_by_id("replacement"), replacement);
  check_equal(replacement->text(), "Saved after reload");
  check_equal(application.box().bindings().inputs().number("save_count"), 1.0);
  check(application.shutdown());
}

void run_keyboard_event_record(gUIkits::ToadExecutionMode mode) {
  // Exercise the real routed application event, Toad record and UI mutation.
  // The existing gCanvas input tests cover native -> gUIkits normalization.
  gUIkits::ToadControllerOptions options;
  options.execution_mode = mode;
  gUIkits::DesktopApplicationBuilder builder(nullptr);
  builder.xml_entry(R"xml(
      <ui name="Keyboard" xmlns:on="urn:guikits:event">
        <div id="root">
          <button id="key" text="Initial" on:key_down="on_key" on:key_up="on_key"
                  on:composition_update="on_comp" on:text_input="on_text" on:key_input_complete="on_complete"/>
          <input id="editor" on:composition_update="unexpected_consumed"/>
        </div>
      </ui>
    )xml")
      .script(R"toad(
        state=0;
        saw_layout=false;
        saw_commit=false;
        saw_complete=false;
        function on_key(event) {
          if(event.key==65){
            if(state!=0 || saw_layout){throw "unexpected layout key";};
            if(event.key_name!="ф"){throw "native layout key name";};
            if(event.shifted_key_name!="Ф"){throw "native shifted layout name";};
            if(event.base_layout_key!=97){throw "PC-101 reference identity";};
            if(event.key_input_id!=123){throw "native key input ID";};
            if(event.text!=""){throw "layout name synthesized text";};
            saw_layout=true;return null;
          };
          if(!saw_layout || !saw_commit || !saw_complete){throw "layout key transaction incomplete";};
          if(event.key_input_id!=0){throw "unassociated keypad ID";};
          if(event.key!=335){throw "keypad identity";};
          if(event.key_name!=""){throw "nonprintable key name";};
          if(event.shifted_key_name!=""){throw "nonprintable shifted key name";};
          if(event.base_layout_key!=0){throw "keypad base identity";};
          if(event.native_scancode!=96){throw "native scan code";};
          if(event.modifiers!=48){throw "lock modifiers";};
          if(event.text!=""){throw "key synthesized text";};
          if(event.composition_caret!=-1){throw "key carries preedit caret";};
          var key_clauses=event.composition_clauses;
          if(!is_list(key_clauses)){throw "key clause type";};
          if(key_clauses.length()!=0){throw "key carries preedit clauses";};
          if(state==5){
            state=6;
            return map {mutations:list(
              map {type:"set_text",target:event.target,text:"Keyboard and IME delivered"})};
          };
          if(state==0){
            if(event.kind!="key_down"){throw "initial press kind";};
            if(event.repeat){throw "initial press repeat";};
            state=1;return null;
          };
          if(state==1){
            if(event.kind!="key_down"){throw "repeat kind";};
            if(!event.repeat){throw "repeat flag";};
            state=2;return null;
          };
          if(state!=2){throw "unexpected key delivery";};
          if(event.kind!="key_up"){throw "release kind";};
          if(event.repeat){throw "release repeat";};
          state=3;
          return map {mutations:list(
            map {type:"set_text",target:event.target,text:"Keyboard delivered"})};
        };
        function on_text(event) {
          if(!saw_layout || saw_commit || state!=0){throw "unexpected associated commit";};
          if(event.kind!="text_input"){throw "associated event kind";};
          if(event.key_input_id!=123){throw "associated commit ID";};
          if(event.text!="ф🙂"){throw "associated commit text";};
          if(event.key_name!=""){throw "text has physical key name";};
          saw_commit=true;return null;
        };
        function on_complete(event) {
          if(!saw_commit || saw_complete || state!=0){throw "invalid key transaction order";};
          if(event.kind!="key_input_complete" || event.key_input_id!=123){throw "completion identity";};
          if(event.text!="" || event.composition_observed){throw "completion invented text or composition";};
          saw_complete=true;return null;
        };
        function on_comp(event) {
          if(event.kind!="composition_update"){throw "composition kind";};
          if(event.key_input_id!=0){throw "composition has key association";};
          if(event.composition_text!="中文🙂a"){throw "preedit text";};
          var clauses=event.composition_clauses;
          if(!is_list(clauses)){throw "composition clause type";};
          if(state==3){
            if(event.composition_caret!=6){throw "preedit caret";};
            if(clauses.length()!=4){throw "clause count";};
            var first=clauses[0];
            var second=clauses[1];
            if(first.begin!=0){throw "first begin";};
            if(first.end!=3){throw "first end";};
            if(first.attribute!="converted"){throw "first attribute";};
            if(second.begin!=3){throw "second begin";};
            if(second.end!=6){throw "second end";};
            if(second.attribute!="target_input"){throw "second attribute";};
            var third=clauses[2];
            var fourth=clauses[3];
            if(third.begin!=6){throw "selected begin";};
            if(third.end!=10){throw "selected end";};
            if(third.attribute!="selected"){throw "selected attribute";};
            if(fourth.begin!=10){throw "emphasized begin";};
            if(fourth.end!=11){throw "emphasized end";};
            if(fourth.attribute!="emphasized"){throw "emphasized attribute";};
            state=4;return null;
          };
          if(state!=4){throw "unexpected composition delivery";};
          if(event.composition_caret!=-1){throw "unknown preedit caret";};
          if(clauses.length()!=0){throw "absent clauses not empty";};
          state=5;return null;
        };
        function unexpected_consumed(event) {
          throw "consumed widget event entered script";
        };
        export("on_key");
        export("on_comp");
        export("on_text");
        export("on_complete");
        export("unexpected_consumed");
      )toad", gUIkits::make_toad_desktop_module_factory(options));
  auto built = builder.build();
  check(static_cast<bool>(built));
  if (!built) return;
  auto &application = *built.application;
  auto &box = application.box();
  auto *key = box.get_by_id("key");
  box.set_viewport(320.0F, 200.0F);
  box.update();
  box.set_focus(key);
  const int mods = static_cast<int>(gUIkits::KeyMod::CapsLock) |
                   static_cast<int>(gUIkits::KeyMod::NumLock);
  auto layout = gUIkits::Event::key_down(gUIkits::KeyCode::A, mods, false, 30, "ф", "Ф", 97, 123);
  check(application.dispatch_event(layout));
  auto associated = gUIkits::Event::text_input("ф🙂", 123);
  check(application.dispatch_event(associated));
  auto complete = gUIkits::Event::key_input_complete(123, false);
  check(application.dispatch_event(complete));
  auto press = gUIkits::Event::key_down(gUIkits::KeyCode::KeypadEnter, mods, false, 96);
  auto repeat = gUIkits::Event::key_down(gUIkits::KeyCode::KeypadEnter, mods, true, 96);
  auto release = gUIkits::Event::key_up(gUIkits::KeyCode::KeypadEnter, mods, 96);
  check(application.dispatch_event(press));
  check_equal(key->text(), "Initial");
  check(application.dispatch_event(repeat));
  check_equal(key->text(), "Initial");
  check(application.dispatch_event(release));
  check_equal(key->text(), "Keyboard delivered");
  // The editor consumes composition events. Existing XML bindings must not
  // receive consumed events; its actual caret/rendering is tested in the router.
  box.set_focus(box.get_by_id("editor"));
  auto start = gUIkits::Event::composition_start();
  auto consumed = gUIkits::Event::composition_update("zhong", 2);
  auto end = gUIkits::Event::composition_end();
  check(application.dispatch_event(start));
  check(application.dispatch_event(consumed));
  check_true(consumed.handled);
  check(application.dispatch_event(end));

  // A focused button declines composition updates, exercising the real
  // unconsumed script event record without changing bubbling semantics.
  box.set_focus(key);
  using Attr = gUIkits::CompositionAttribute;
  auto known = gUIkits::Event::composition_update("中文🙂a", 6,
      {{0, 3, Attr::Converted}, {3, 6, Attr::TargetInput},
       {6, 10, Attr::Selected}, {10, 11, Attr::Emphasized}});
  auto unknown = gUIkits::Event::composition_update("中文🙂a");
  const auto known_result = application.dispatch_event(known);
  if (!known_result)
    std::fprintf(stderr, "IME clause dispatch: %s; module: %s\n",
                 known_result.error.message.c_str(),
                 known_result.error.controller_error.module_error.message.c_str());
  check(known_result);
  const auto unknown_result = application.dispatch_event(unknown);
  if (!unknown_result)
    std::fprintf(stderr, "Empty IME clause dispatch: %s; module: %s\n",
                 unknown_result.error.message.c_str(),
                 unknown_result.error.controller_error.module_error.message.c_str());
  check(unknown_result);
  auto proof = gUIkits::Event::key_up(gUIkits::KeyCode::KeypadEnter, mods, 96);
  check(application.dispatch_event(proof));
  check_equal(key->text(), "Keyboard and IME delivered");
  check(application.controller()->state() == gUIkits::ControllerState::Mounted);
  check(application.request_close());
  check(application.shutdown());
}

void run_unmount_failure(gUIkits::ToadExecutionMode mode) {
  gUIkits::ToadControllerOptions options;
  options.execution_mode = mode;
  gUIkits::DesktopApplicationBuilder builder(nullptr);
  builder.xml_entry("<ui name=\"ToadUnmount\"><div id=\"root\"/></ui>")
      .script("function on_unmount(){throw \"Toad unmount rejected\";};"
              "export(\"on_unmount\");",
              gUIkits::make_toad_desktop_module_factory(options));
  auto built = builder.build();
  check(static_cast<bool>(built));
  if (!built) {
    return;
  }

  auto &application = *built.application;
  check(application.request_close());
  const auto shutdown = application.shutdown();
  check_false(static_cast<bool>(shutdown));
  check(shutdown.error.code == gUIkits::DesktopApplicationErrorCode::ControllerUnmountFailed);
  check(shutdown.error.controller_error.stage == gUIkits::ControllerStage::Unmount);
  check_equal(shutdown.error.controller_error.handler, "on_unmount");
  check(shutdown.error.controller_error.module_error.code ==
        gUIkits::ScriptModuleErrorCode::RuntimeFailure);
  check(application.state() == gUIkits::DesktopApplicationState::Shutdown);
  check(application.controller()->state() == gUIkits::ControllerState::Empty);
  check_not_null(application.box().get_by_id("root"));
  check(application.shutdown());
}

} // namespace

spec("gUIkits Toad desktop application composition") {
  it("applies typed effects and preserves application lifecycle with the interpreter") {
    run_application_lifecycle(gUIkits::ToadExecutionMode::Interpreter);
  }

  it("applies typed effects and preserves application lifecycle with the JIT") {
    run_application_lifecycle(gUIkits::ToadExecutionMode::Jit);
  }

  it("delivers press repeat and release records to the interpreter") {
    run_keyboard_event_record(gUIkits::ToadExecutionMode::Interpreter);
  }

  it("delivers press repeat and release records to the JIT") {
    run_keyboard_event_record(gUIkits::ToadExecutionMode::Jit);
  }

  it("reports a real interpreter unmount failure after completing shutdown") {
    run_unmount_failure(gUIkits::ToadExecutionMode::Interpreter);
  }

  it("reports a real JIT unmount failure after completing shutdown") {
    run_unmount_failure(gUIkits::ToadExecutionMode::Jit);
  }
}
