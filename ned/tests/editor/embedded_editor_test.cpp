#include "ned_embed.h"
#include "harness/temp_directory.h"

#include <chrono>
#include <fstream>
#include <iterator>
#include <memory>
#include <thread>
#include <utility>

#include <tinytest.hpp>

namespace {

std::unique_ptr<flexUI::DesktopApplication> build_host() {
  auto registry = flexUI::WidgetRegistry::builtins();
  check_false(static_cast<bool>(ned::register_editor_widget(registry)));
  flexUI::DesktopApplicationBuilder builder(nullptr);
  builder.widget_registry(std::move(registry)).xml_entry(R"(
    <ui name="Host">
      <main id="host">
        <button id="host-action">Host action</button>
        <ned-editor id="first" aria-label="First document" focusable="true"/>
        <ned-editor id="second" aria-label="Second document" focusable="true"/>
      </main>
    </ui>)");
  auto built = builder.build();
  check(static_cast<bool>(built));
  return std::move(built.application);
}

void type(flexUI::DesktopApplication& app, const char* text) {
  auto event = flexUI::Event::text_input(text);
  check(static_cast<bool>(app.dispatch_event(event)));
  check(event.handled);
}

} // namespace

spec("NED embedded editor") {
  it("hosts independent editor widgets alongside the application's own controls") {
    auto app = build_host();
    auto& box = app->box();
    auto* first = box.get_by_id("first");
    auto* second = box.get_by_id("second");
    check_not_null(first);
    check_not_null(second);
    auto* editor = first->widget_as<ned::EditorWidget>();
    auto* other = second->widget_as<ned::EditorWidget>();
    check_not_null(editor);
    check_not_null(other);
    check_not_null(box.get_by_id("host-action"));
    check_null(box.get_by_id("workbench"));
    check_not_null(first->attribute("role"));
    check_equal(*first->attribute("role"), "textbox");
    check_not_null(first->attribute("aria-label"));
    check_equal(*first->attribute("aria-label"), "First document");

    editor->set_text("first");
    other->set_text("second");
    box.set_focus(first);
    type(*app, "edited ");
    check_equal(editor->text(), "edited first");
    check_equal(other->text(), "second");

    auto tab = flexUI::Event::key_down(flexUI::KeyCode::Tab);
    check(static_cast<bool>(app->dispatch_event(tab)));
    check(tab.handled);
    check(box.focused_element() == second);
    check_equal(editor->text(), "edited first");
  }

  it("opens and saves a file through a host-owned editor") {
    const test::TempDirectory directory("ned-embed-");
    const auto file = directory.path() / "note.txt";
    std::ofstream(file, std::ios::binary) << "document";

    auto app = build_host();
    auto* element = app->box().get_by_id("first");
    check_not_null(element);
    auto* editor = element->widget_as<ned::EditorWidget>();
    check_not_null(editor);
    check(editor->open_file(file));
    check_equal(editor->text(), "document");
    check_false(editor->open_file(directory.path() / "missing.txt"));
    check_equal(editor->text(), "document");
    app->box().set_focus(element);
    type(*app, "saved ");
    check(editor->save_file());

    std::ifstream input(file, std::ios::binary);
    const std::string saved{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    check_equal(saved, "saved document");
  }

  it("detects ToadScript files and accepts a language ID for embedded text") {
    const test::TempDirectory directory("ned-embed-");
    const auto file = directory.path() / "sample.toad";
    std::ofstream(file, std::ios::binary) << "let value = 42";

    auto app = build_host();
    auto* element = app->box().get_by_id("first");
    check_not_null(element);
    auto* editor = element->widget_as<ned::EditorWidget>();
    check_not_null(editor);
    check(editor->open_file(file));
    check_equal(editor->document()->state.languageId, "toad");
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (editor->document()->highlight.spansForLine(0).empty() &&
           std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      editor->update(0, *element);
    }
    auto spans = editor->document()->highlight.spansForLine(0);
    check_not_empty(spans);
    check(spans.front().slot == ThemeSlot::Keyword);
    check(spans.back().slot == ThemeSlot::Number);

    editor->set_text("return map{size: 1}", "toadscript");
    spans = editor->document()->highlight.spansForLine(0);
    check_not_empty(spans);
    check(spans.front().slot == ThemeSlot::Keyword);
  }
}
