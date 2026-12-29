#include <gUIkits/components/registry.h>
#include <gUIkits/gcanvas_application_input.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/components/textarea_widget.h>

#include <tinytest.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <thread>
#include <variant>

namespace {

gUIkits::DesktopApplicationBuildResult build_input_application() {
  gUIkits::DesktopApplicationBuilder builder(nullptr);
  builder.widget_registry(gUIkits::components::standard_registry());
  builder
      .xml_entry("<ui name=\"Input\"><div id=\"root\"><button id=\"button\" "
                 "text=\"Run\"/><input id=\"editor\"/></div></ui>")
      .style_layer(([] {
        using namespace gUIkits;
        using namespace gUIkits::style;
        StyleLayerSpec layer;
        layer.rule({id("button")}).set({
            {"width", "120px"},
            {"height", "40px"},
        });
        layer.rule({id("editor")}).set({
            {"width", "160px"},
            {"height", "32px"},
        });
        return layer;
      }()));
  return builder.build();
}

void prepare_layout(gUIkits::DesktopApplication &application) {
  application.box().set_viewport(320.0F, 200.0F);
  application.box().update();
}

} // namespace

spec("gCanvas application router dispatches validated native input") {
  it("keeps logical pointer coordinates aligned with hit testing after resize") {
    auto built = build_input_application();
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }
    prepare_layout(*built.application);

    int clicks = 0;
    auto *button = built.application->box().get_by_id("button");
    check_not_null(button);
    if (button == nullptr) {
      return;
    }
    button->on_click([&] { ++clicks; });
    gUIkits::GCanvasApplicationInputRouter router(*built.application);
    const gcanvas::mouse_move_event position{12.0, 24.0};

    const auto initial_move = router.mouse_move(position);
    const auto initial_press = router.mouse_button(
        {gcanvas::MOUSE_BUTTON_LEFT, gcanvas::ACTION_PRESS,
         static_cast<gcanvas::mouse_mod>(0), position.x, position.y});
    const auto initial_release = router.mouse_button(
        {gcanvas::MOUSE_BUTTON_LEFT, gcanvas::ACTION_RELEASE,
         static_cast<gcanvas::mouse_mod>(0), position.x, position.y});

    const auto resized = router.resize({480, 300});
    built.application->box().update();
    const auto resized_move = router.mouse_move(position);
    const auto resized_press = router.mouse_button(
        {gcanvas::MOUSE_BUTTON_LEFT, gcanvas::ACTION_PRESS,
         static_cast<gcanvas::mouse_mod>(0), position.x, position.y});
    const auto resized_release = router.mouse_button(
        {gcanvas::MOUSE_BUTTON_LEFT, gcanvas::ACTION_RELEASE,
         static_cast<gcanvas::mouse_mod>(0), position.x, position.y});

    check(static_cast<bool>(initial_move));
    check(static_cast<bool>(initial_press));
    check(static_cast<bool>(initial_release));
    check(static_cast<bool>(resized));
    check_equal(built.application->box().viewport_width(), 480.0F);
    check_equal(built.application->box().viewport_height(), 300.0F);
    check(static_cast<bool>(resized_move));
    check(static_cast<bool>(resized_press));
    check(static_cast<bool>(resized_release));
    check_equal(clicks, 2);
  }

  it("routes pointer button wheel and repeated key events through the application") {
    auto built = build_input_application();
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }
    prepare_layout(*built.application);

    bool clicked = false;
    built.application->box().get_by_id("button")->on_click([&] { clicked = true; });
    gUIkits::GCanvasApplicationInputRouter router(*built.application);

    const auto moved = router.mouse_move({12.0, 24.0});
    const auto pressed = router.mouse_button(
        {gcanvas::MOUSE_BUTTON_LEFT, gcanvas::ACTION_PRESS, gcanvas::MOUSE_MOD_SHIFT, 12.0, 24.0});
    const auto released = router.mouse_button({gcanvas::MOUSE_BUTTON_LEFT, gcanvas::ACTION_RELEASE,
                                               gcanvas::MOUSE_MOD_SHIFT, 12.0, 24.0});
    const auto wheel = router.scroll({0.0, -1.0});
    const auto repeated =
        router.key({gcanvas::KEY_A, 0, gcanvas::ACTION_REPEAT, gcanvas::KEY_MOD_CONTROL, "a"});

    check(static_cast<bool>(moved));
    check_true(moved.processed);
    check(static_cast<bool>(pressed));
    check_true(pressed.processed);
    check(static_cast<bool>(released));
    check_true(released.processed);
    check_true(clicked);
    check(static_cast<bool>(wheel));
    check_true(wheel.processed);
    check(static_cast<bool>(repeated));
    check_true(repeated.processed);
  }

  it("routes real activation and keypad newline without treating digit zero as Space") {
    gUIkits::DesktopApplicationBuilder builder(nullptr);
    builder.widget_registry(gUIkits::components::standard_registry());
    builder.xml_entry(R"xml(<ui name="Keyboard"><div id="root">
      <checkbox id="toggle" label="Keyboard" checked="false"/>
      <textarea id="document"></textarea>
    </div></ui>)xml");
    auto built = builder.build();
    check(static_cast<bool>(built));
    if (!built) return;
    auto &box = built.application->box();
    prepare_layout(*built.application);
    auto *toggle = box.get_by_id("toggle");
    auto *document = box.get_by_id("document");
    auto *checkbox = static_cast<gUIkits::CheckboxWidget *>(toggle->widget);
    auto *textarea = static_cast<gUIkits::TextAreaWidget *>(document->widget);
    gUIkits::GCanvasApplicationInputRouter router(*built.application);
    const auto send_key = [&](gcanvas::keyboard_key key, gcanvas::input_action action) {
      return router.key({key, 30, action,
                         static_cast<gcanvas::keyboard_mod>(0), {}});
    };

    box.set_focus(toggle);
    check_false(checkbox->is_checked());
    check(static_cast<bool>(send_key(gcanvas::KEY_0, gcanvas::ACTION_PRESS)));
    check_false(checkbox->is_checked());
    check(static_cast<bool>(send_key(gcanvas::KEY_SPACE, gcanvas::ACTION_PRESS)));
    check_true(checkbox->is_checked());
    check(static_cast<bool>(send_key(gcanvas::KEY_SPACE, gcanvas::ACTION_REPEAT)));
    check_true(checkbox->is_checked());
    check(static_cast<bool>(send_key(gcanvas::KEY_KP_ENTER, gcanvas::ACTION_PRESS)));
    check_false(checkbox->is_checked());

    box.set_focus(document);
    textarea->set_text("");
    check(static_cast<bool>(send_key(gcanvas::KEY_KP_ENTER, gcanvas::ACTION_PRESS)));
    check_equal(textarea->text(), std::string("\n"));
  }

  it("preserves normalization errors without dispatching") {
    auto built = build_input_application();
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }
    gUIkits::GCanvasApplicationInputRouter router(*built.application);

    const auto invalid = router.mouse_button(
        {gcanvas::MOUSE_BUTTON_4, gcanvas::ACTION_PRESS, gcanvas::MOUSE_MOD_SHIFT, 1.0, 2.0});

    check_false(static_cast<bool>(invalid));
    check_false(invalid.processed);
    check_equal(static_cast<int>(invalid.error.code),
                static_cast<int>(gUIkits::GCanvasApplicationInputErrorCode::NormalizationFailed));
    check_equal(static_cast<int>(invalid.error.input_error.code),
                static_cast<int>(gUIkits::GCanvasInputErrorCode::UnsupportedMouseButton));
    check_equal(static_cast<int>(invalid.error.application_error.code),
                static_cast<int>(gUIkits::DesktopApplicationErrorCode::None));
  }
}

spec("gCanvas application router gates text and owner-thread state") {
  it("distinguishes ignored text from text dispatched to the focused editor") {
    auto built = build_input_application();
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }
    prepare_layout(*built.application);

    auto *editor = built.application->box().get_by_id("editor");
    check_not_null(editor);
    if (editor == nullptr) {
      return;
    }
    auto *input = dynamic_cast<gUIkits::InputWidget *>(editor->widget);
    check_not_null(input);
    if (input == nullptr) {
      return;
    }

    gUIkits::GCanvasApplicationInputRouter router(*built.application);
    const auto ignored = router.text({gcanvas::text_input_kind::Commit, 0, "x"});
    built.application->box().set_focus(editor);
    const auto accepted = router.text({gcanvas::text_input_kind::Commit, 0, "x"});

    check(static_cast<bool>(ignored));
    check_false(ignored.processed);
    check(static_cast<bool>(accepted));
    check_true(accepted.processed);
    check_equal(input->text(), std::string("x"));
  }

  it("completes nested native key scopes and retires their original focus owner") {
    auto built = build_input_application();
    check(static_cast<bool>(built));
    if (!built) return;
    prepare_layout(*built.application);
    auto &box = built.application->box();
    auto *editor = box.get_by_id("editor");
    auto *input = static_cast<gUIkits::InputWidget *>(editor->widget);
    box.set_focus(editor);
    gUIkits::GCanvasApplicationInputRouter router(*built.application);
    using Kind = gcanvas::text_input_kind;
    const auto press = [&](std::uint64_t id) {
      return router.key({gcanvas::KEY_A, 30, gcanvas::ACTION_PRESS,
                         static_cast<gcanvas::keyboard_mod>(0), "a", "A", id});
    };
    const auto commit = [&](std::uint64_t id, std::string_view text) {
      return router.text({Kind::Commit, 0, text, std::nullopt, {}, id});
    };
    check(press(1).processed);
    check(press(2).processed);
    check_false(static_cast<bool>(router.key_input_complete({1, false})));
    check(commit(2, "a").processed);
    check(router.key_input_complete({2, false}).processed);
    check(router.key_input_complete({1, false}).processed); // no text
    check_equal(input->text(), std::string("a"));
    check_false(static_cast<bool>(commit(2, "stale")));
    check_false(static_cast<bool>(router.key_input_complete({2, false})));
    check_false(static_cast<bool>(press(2)));

    check(press(3).processed);
    box.set_focus(box.get_by_id("button"));
    box.set_focus(editor);
    const auto retired_text = commit(3, "wrong owner");
    check(static_cast<bool>(retired_text));
    check_false(retired_text.processed);
    const auto retired_end = router.key_input_complete({3, false});
    check(static_cast<bool>(retired_end));
    check_false(retired_end.processed);
    check_equal(input->text(), std::string("a"));

    check(press(4).processed);
    check(router.focus({false}));
    box.set_focus(editor);
    check_false(commit(4, "wrong focus").processed);
    check_false(router.key_input_complete({4, true}).processed);
    check_equal(input->text(), std::string("a"));
    check(press(5).processed);
    check(commit(5, "b").processed);
    check(router.key_input_complete({5, false}).processed);
    check_equal(input->text(), std::string("ab"));
  }

  it("commits composed text once and discards late events after focus changes") {
    gUIkits::DesktopApplicationBuilder builder(nullptr);
    builder.widget_registry(gUIkits::components::standard_registry());
    builder.xml_entry(R"xml(<ui name="Composition"><div id="root">
      <button id="button" text="Run"/>
      <input id="editor"/>
      <textarea id="document"></textarea>
    </div></ui>)xml")
        .style_layer(([] {
          using namespace gUIkits;
          using namespace gUIkits::style;
          StyleLayerSpec layer;
          layer.rule({id("editor")}).set({
              {"width", "160px"},
              {"height", "32px"},
          });
          layer.rule({id("document")}).set({
              {"width", "160px"},
              {"height", "64px"},
          });
          return layer;
        }()));
    auto built = builder.build();
    check(static_cast<bool>(built));
    if (!built) return;
    prepare_layout(*built.application);
    auto &box = built.application->box();
    auto *editor = box.get_by_id("editor");
    auto *input = static_cast<gUIkits::InputWidget *>(editor->widget);
    gUIkits::GCanvasApplicationInputRouter router(*built.application);
    using Kind = gcanvas::text_input_kind;
    box.set_focus(editor);
    check(router.text({Kind::CompositionStart, 1, {}}).processed);
    const auto target = router.composition_target();
    check_equal(target.composition_id, std::uint64_t{1});
    float caret_x = 0.0F, caret_y = 0.0F, caret_w = 0.0F, caret_h = 0.0F;
    input->get_caret_rect(*editor, caret_x, caret_y, caret_w, caret_h);
    check_within(target.caret_x, editor->absolute_x() + caret_x, 0.001);
    check_within(target.caret_y, editor->absolute_y() + caret_y + caret_h, 0.001);
    const auto paints_caret = [](gUIkits::Element &element, float x, float y,
                                 float w, float h) {
      gUIkits::RenderCommandList commands(gUIkits::graphics::RendererCapabilities{});
      element.widget->emit_render_commands(element, commands);
      return std::any_of(commands.commands().begin(), commands.commands().end(),
                         [&](const gUIkits::RenderCommand &command) {
        const auto *draw = std::get_if<gUIkits::DrawRectCommand>(&command);
        return draw && std::abs(draw->x - x) < 0.001f &&
               std::abs(draw->y - y) < 0.001f && std::abs(draw->width - w) < 0.001f &&
               std::abs(draw->height - h) < 0.001f;
      });
    };
    const auto paints = [](gUIkits::Element &element, const std::string &text) {
      gUIkits::RenderCommandList commands(gUIkits::graphics::RendererCapabilities{});
      element.widget->emit_render_commands(element, commands);
      return std::any_of(commands.commands().begin(), commands.commands().end(),
                         [&](const gUIkits::RenderCommand &command) {
        const auto *draw = std::get_if<gUIkits::DrawTextCommand>(&command);
        return draw && draw->text == text;
      });
    };
    check(router.text({Kind::CompositionUpdate, 1, "zhong", 2}).processed);
    const auto moved = router.composition_target();
    check(moved.caret_x > target.caret_x);
    check_within(moved.caret_y, target.caret_y, 0.001);
    input->get_caret_rect(*editor, caret_x, caret_y, caret_w, caret_h);
    check(paints_caret(*editor, caret_x, caret_y, caret_w, caret_h));
    check_within(moved.caret_x, editor->absolute_x() + caret_x, 0.001);
    using Attr = gcanvas::composition_attribute;
    const auto paints_target = [](gUIkits::Element &element) {
      gUIkits::RenderCommandList commands(gUIkits::graphics::RendererCapabilities{});
      element.widget->emit_render_commands(element, commands);
      return std::any_of(commands.commands().begin(), commands.commands().end(),
                         [](const gUIkits::RenderCommand &command) {
        const auto *draw = std::get_if<gUIkits::DrawRectCommand>(&command);
        return draw && draw->height == 3.0f && draw->width > 0.0f;
      });
    };
    check(router.text({Kind::CompositionUpdate, 1, "zhong", 0,
        {{0, 2, Attr::Input}, {2, 5, Attr::TargetConverted}}}).processed);
    check(paints_target(*editor));
    check_within(router.composition_target().caret_x, target.caret_x, 0.001);
    check_equal(input->text(), std::string{});
    check(paints(*editor, "zhong"));
    check(router.text({Kind::Commit, 1, "中文🙂"}).processed);
    check_false(paints(*editor, "zhong"));
    check_false(paints_target(*editor));
    check_equal(router.composition_target().composition_id, std::uint64_t{1});
    check(router.text({Kind::CompositionUpdate, 1, "next"}).processed);
    check(paints(*editor, "next"));
    check_equal(input->text(), std::string("中文🙂"));
    check(router.text({Kind::CompositionEnd, 1, {}}).processed);
    check_false(paints(*editor, "next"));
    check_equal(router.composition_target().composition_id, std::uint64_t{0});
    check_equal(input->text(), std::string("中文🙂"));

    check(router.text({Kind::CompositionStart, 2, {}}).processed);
    check(router.text({Kind::CompositionUpdate, 2, "late"}).processed);
    box.set_focus(box.get_by_id("button"));
    check_equal(router.composition_target().composition_id, std::uint64_t{0});
    box.set_focus(editor);
    check_equal(router.composition_target().composition_id, std::uint64_t{0});
    const auto late = router.text({Kind::Commit, 2, "wrong owner"});
    check(static_cast<bool>(late));
    check_false(late.processed);
    check_false(router.text({Kind::CompositionEnd, 2, {}}).processed);
    check_equal(input->text(), std::string("中文🙂"));

    check(router.text({Kind::CompositionStart, 3, {}}).processed);
    check(router.text({Kind::CompositionUpdate, 3, "cancel"}).processed);
    check(router.text({Kind::CompositionEnd, 3, {}}).processed);
    check_equal(input->text(), std::string("中文🙂"));

    auto *document = box.get_by_id("document");
    auto *textarea = static_cast<gUIkits::TextAreaWidget *>(document->widget);
    box.set_focus(document);
    check(router.text({Kind::CompositionStart, 4, {}}).processed);
    const auto textarea_origin = router.composition_target();
    check(router.text({Kind::CompositionUpdate, 4, "wen", 2}).processed);
    const auto textarea_moved = router.composition_target();
    check(textarea_moved.caret_x > textarea_origin.caret_x);
    textarea->get_caret_rect(*document, caret_x, caret_y, caret_w, caret_h);
    check(paints_caret(*document, caret_x, caret_y, caret_w, caret_h));
    check_within(textarea_moved.caret_x, document->absolute_x() + caret_x, 0.001);
    check(router.text({Kind::CompositionUpdate, 4, "wen", 0,
        {{0, 1, Attr::Emphasized}, {1, 3, Attr::Selected}}}).processed);
    check(paints_target(*document));
    check_within(router.composition_target().caret_x, textarea_origin.caret_x, 0.001);
    check(paints(*document, "wen"));
    check(router.text({Kind::Commit, 4, "文"}).processed);
    check_equal(textarea->text(), std::string("文"));
    check_false(paints(*document, "wen"));
    check_false(paints_target(*document));
    check_equal(router.composition_target().composition_id, std::uint64_t{4});
    check(router.text({Kind::CompositionUpdate, 4, "fresh"}).processed);
    check(paints(*document, "fresh"));
    check(router.text({Kind::CompositionEnd, 4, {}}).processed);
    check_false(paints(*document, "fresh"));
    check_equal(textarea->text(), std::string("文"));
  }

  it("rejects a foreign thread before changing cached pointer state") {
    auto built = build_input_application();
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }
    gUIkits::GCanvasApplicationInputRouter router(*built.application);
    gUIkits::GCanvasApplicationInputResult wrong_thread;

    std::thread worker([&] { wrong_thread = router.mouse_move({4.0, 8.0}); });
    worker.join();
    const auto wheel = router.scroll({0.0, 1.0});

    check_false(static_cast<bool>(wrong_thread));
    check_false(wrong_thread.processed);
    check_equal(static_cast<int>(wrong_thread.error.code),
                static_cast<int>(gUIkits::GCanvasApplicationInputErrorCode::ApplicationFailed));
    check_equal(static_cast<int>(wrong_thread.error.application_error.code),
                static_cast<int>(gUIkits::DesktopApplicationErrorCode::WrongThread));
    check_false(static_cast<bool>(wheel));
    check_equal(static_cast<int>(wheel.error.input_error.code),
                static_cast<int>(gUIkits::GCanvasInputErrorCode::MissingPointerPosition));
  }
}

spec("gCanvas application router applies validated logical viewport metrics") {
  it("invalidates the Box only after a valid positive resize") {
    auto built = build_input_application();
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }
    gUIkits::GCanvasApplicationInputRouter router(*built.application);

    const auto invalid = router.resize({0, 720});
    const auto valid = router.resize({1280, 720});

    check_false(static_cast<bool>(invalid));
    check_equal(static_cast<int>(invalid.error.input_error.code),
                static_cast<int>(gUIkits::GCanvasInputErrorCode::InvalidViewportSize));
    check(static_cast<bool>(valid));
    check_true(valid.processed);
    check_equal(built.application->box().viewport_width(), 1280.0F);
    check_equal(built.application->box().viewport_height(), 720.0F);
    check_true(built.application->box().is_dirty());
  }
}

spec("gCanvas application router clears interaction state on focus loss") {
  it("keeps focus gain inert and clears focus and capture on loss") {
    auto built = build_input_application();
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }
    auto *editor = built.application->box().get_by_id("editor");
    check_not_null(editor);
    if (editor == nullptr) {
      return;
    }
    built.application->box().set_focus(editor);
    built.application->box().set_mouse_capture(editor);
    gUIkits::GCanvasApplicationInputRouter router(*built.application);

    const auto gained = router.focus({true});
    check(static_cast<bool>(gained));
    check_false(gained.processed);
    check_equal(built.application->box().focused_element(), editor);
    check_equal(built.application->box().capturing_element(), editor);

    const auto lost = router.focus({false});
    check(static_cast<bool>(lost));
    check_true(lost.processed);
    check_null(built.application->box().focused_element());
    check_null(built.application->box().capturing_element());
  }

  it("rejects focus loss from a foreign thread without changing interaction state") {
    auto built = build_input_application();
    check(static_cast<bool>(built));
    if (!built) {
      return;
    }
    auto *editor = built.application->box().get_by_id("editor");
    built.application->box().set_focus(editor);
    built.application->box().set_mouse_capture(editor);
    gUIkits::GCanvasApplicationInputRouter router(*built.application);
    gUIkits::GCanvasApplicationInputResult result;

    std::thread worker([&] { result = router.focus({false}); });
    worker.join();

    check_false(static_cast<bool>(result));
    check(result.error.application_error.code == gUIkits::DesktopApplicationErrorCode::WrongThread);
    check_equal(built.application->box().focused_element(), editor);
    check_equal(built.application->box().capturing_element(), editor);
  }
}
