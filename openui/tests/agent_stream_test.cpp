#include <openui/agent_stream.h>
#include <openui/agent_preview.h>
#include <json_parser.h>
#include <gUIkits/components/accordion_widget.h>
#include <gUIkits/components/button_widget.h>
#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/select_widget.h>
#include <gUIkits/components/badge_widget.h>
#include <gUIkits/components/card_widget.h>
#include <gUIkits/components/label_widget.h>
#include <gUIkits/components/markdown_viewport.h>
#include <gUIkits/components/progressbar_widget.h>
#include <gUIkits/components/table_widget.h>
#include <gUIkits/components/tabs_widget.h>
#include <gUIkits/event.h>
#include <gUIkits/components/tree_widget.h>
#include <gUIkits/components/virtualized_list_widget.h>
#include <gUIkits/core/presentation.h>

#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
using namespace openui;
void require(bool ok, const std::string& message) {
  if (!ok) throw std::runtime_error(message);
}

void feed(AgentStreamSession& session, std::string_view chunk) {
  require(session.append(session.source().size(), chunk) == AgentAppend::Accepted, "append");
  require(session.flush(), "parse");
}

std::string fence(const std::string& json) {
  return "~~~guikits\n" + json + "\n~~~\n";
}

void check_example(const AgentSnapshot& model) {
  require(model.blocks.size() == 10, "expected ten UI fences, got " + std::to_string(model.blocks.size()));
  for (const auto& block : model.blocks)
    require(block.state == AgentBlockState::Committed,
            "fixture block " + std::to_string(block.block) + ": " + block.error);
  require(model.controls.size() == 7, "expected seven controls");
  require(model.find("region") && model.find("region")->text == "新加坡 🇸🇬", "flag");
  require(model.find("deploy") && model.find("deploy")->value == 100, "progress");
  require(model.find("status") && model.find("status")->color == "green", "badge");
  require(model.find("results") && model.find("results")->rows.size() == 3, "rows");
  const auto* list = model.find("checks");
  require(list && list->items.size() == 2 && list->items.back().text == "后台任务检查通过 👩🏽‍💻", "list");
  const auto* tree = model.find("services");
  require(tree && tree->items.size() == 2 && tree->items.front().children.size() == 1, "tree");
}

void example(const std::string& source) {
  AgentStreamSession bytes;
  for (size_t i = 0; i < source.size(); ++i) {
    require(bytes.append(i, std::string_view(source).substr(i, 1)) == AgentAppend::Accepted, "byte");
    bytes.flush(); // split UTF-8 may defer a publication
  }
  require(bytes.finish(), "byte finish");
  check_example(*bytes.snapshot());
  for (size_t split = 0; split <= source.size(); ++split) {
    AgentStreamSession stream;
    stream.append(0, std::string_view(source).substr(0, split));
    stream.flush();
    stream.append(split, std::string_view(source).substr(split));
    require(stream.finish(), "split finish");
    check_example(*stream.snapshot());
  }
}
void preview() {
  AgentStreamSession s;
  feed(s, R"(~~~guikits
{"id":"t","type":"table","columns":["value"],"rows":[["a],\"b"])");
  require(!s.snapshot()->find("t"), "row still missing a delimiter");
  feed(s, ",[\"se");
  auto first = s.snapshot();
  require(first->blocks.size() == 1 && first->blocks[0].state == AgentBlockState::Preview,
          "preview before closing fence");
  require(first->find("t") && first->find("t")->rows.size() == 1 &&
          first->find("t")->rows[0][0] == "a],\"b", "string-aware preview");
  feed(s, "cond\"]]}\r\n~~~");
  require(s.snapshot()->blocks.back().state == AgentBlockState::Preview, "tentative terminator");
  feed(s, "\r\n");
  auto base = s.snapshot();
  require(base->blocks.back().state == AgentBlockState::Committed &&
          base->find("t")->rows.size() == 2, "CRLF commit");
  feed(s, "~~~guikits\n" R"({"op":"append","id":"t","rows":[["third"],)");
  require(s.snapshot()->find("t")->rows.size() == 3, "append preview");
  feed(s, "[\"a\",\"b\"]]}\n~~~\n");
  require(s.snapshot()->blocks.back().state == AgentBlockState::Error &&
          s.snapshot()->find("t")->rows.size() == 2, "rollback batch");
  require(first->find("t")->rows.size() == 1, "snapshot mutated");
  const auto op = fence(R"({"op":"append","id":"t","rows":[["same"]]})");
  const auto offset = s.source().size();
  feed(s, op);
  require(s.append(offset, op) == AgentAppend::Duplicate, "duplicate");
  require(s.append(offset, op + op) == AgentAppend::Accepted, "overlapping continuation");
  require(s.append(offset, "mismatch") == AgentAppend::Conflict, "conflict");
  require(s.append(s.source().size() + 1, op) == AgentAppend::Gap, "gap");
  require(s.flush() && s.snapshot()->find("t")->rows.size() == 4, "distinct identical appends");
  feed(s, "~~~guikits\n" R"({"op":"append","id":"t","rows":[["cancelled"]]})");
  require(s.snapshot()->find("t")->rows.size() == 5, "cancel preview");
  s.cancel();
  require(s.snapshot()->find("t")->rows.size() == 4 &&
          s.snapshot()->blocks.back().state == AgentBlockState::Cancelled, "cancel rollback");
  require(s.append(0, op) == AgentAppend::Closed, "cancelled handle");
}

void boundaries() {
  AgentStreamSession s;
  feed(s, "> ~~~guikits\n> {}\n> ~~~\n\n"
          "- ~~~guikits\n  {}\n  ~~~\n\n"
          "~~~~markdown\n~~~guikits\n{}\n~~~\n~~~~\n"
          "~~~guikits extra\n{}\n~~~\n"
          "~~~GUikits\n{}\n~~~\n");
  require(s.snapshot()->blocks.empty(), "only exact top-level info can activate");
  feed(s, "~~~~guikits\n" R"({"type":"progress","id":"p","value":1)");
  require(!s.snapshot()->find("p"), "partial number");
  feed(s, "00}\n~~~~");
  require(s.snapshot()->find("p") && s.snapshot()->find("p")->value == 100, "complete object");
  feed(s, "oops\n~~~~\n");
  require(!s.snapshot()->find("p") && s.snapshot()->blocks.back().state == AgentBlockState::Error,
          "extended closing line rolls back");
  feed(s, "~~~guikits\n" R"({"type":"label","id":"ok","text":"\ud83d\ude80"})");
  require(s.finish() && s.snapshot()->find("ok") && s.snapshot()->find("ok")->text == "🚀" &&
          s.snapshot()->blocks.back().state == AgentBlockState::Committed, "EOF and surrogate pair");
  require(s.append(0, "new") == AgentAppend::Closed, "closed handle");

  AgentStreamSession partial;
  feed(partial, "~~~guikits\n" R"({"type":"list","items":[{"key":"a","text":"x"},)");
  require(partial.snapshot()->controls.size() == 1, "list prefix");
  require(partial.finish() && partial.snapshot()->controls.empty() &&
          partial.snapshot()->blocks.back().state == AgentBlockState::Error, "truncated EOF");
}

void rejection() {
  AgentStreamSession s;
  feed(s, fence(R"({"type":"list","id":"list","items":[{"key":"a","text":"x"}]})"));
  for (std::string bad : {
      R"({"type":"button"})",
      R"({"type":"label","text":"yo","v":2})",
      R"({"type":"label","text":"yo","text":"again"})",
      R"({"type":"label","text":"yo","\u0074ext":"again"})",
      R"({"type":"label","text":"\u0000"})",
      R"({"type":"label","text":"\ud800"})",
      R"({"type":"label","text":"ok","onclick":"run"})",
      R"({"type":"badge","text":"x","color":"purple"})",
      R"({"type":"progress","value":101})",
      R"({"type":"progress","value":true})",
      R"({"type":"progress","value":1} {})",
      R"({"type":"progress","value":1,})",
      R"({"type":"tree","items":[{"key":"a","text":"","children":[{"key":"a","text":""}]}]})",
      R"({"type":"card","children":[{"type":"label","id":"x","text":"x"},{"type":"card"}]})",
      R"({"type":"card","children":[{"type":"progress","id":"list","value":1}]})",
      R"({"id":"list","op":"append","items":[{"key":"b","text":"one"},{"key":"a","text":"two"}]})",
      R"({"id":"list","op":"append","items":[{"key":"b","text":"x","children":[]}]})",
      R"({"id":"list","op":"update","value":1})",
      R"({"id":"missing","op":"update","value":1})"}) {
    feed(s, fence(bad));
    require(s.snapshot()->blocks.back().state == AgentBlockState::Error, "accepted " + bad);
    require(s.snapshot()->controls.size() == 1 && s.snapshot()->find("list")->items.size() == 1,
            "failed command mutated model");
  }
  feed(s, fence(std::string(65537, ' ')));
  require(s.snapshot()->blocks.back().state == AgentBlockState::Error, "oversize fence");
  const auto n = s.source().size();
  require(s.append(n, std::string(1024 * 1024 - n, ' ')) == AgentAppend::CapacityExceeded &&
          s.source().size() == n, "atomic byte limit");
}

void desktop(const std::string& source) {
  using namespace gUIkits;
  Box box(nullptr);
  box.set_viewport(680, 1400);
  box.load_style_layer(agent_preview_styles());
  auto* host = box.create("div", "message");
  box.set_root(host);
  AgentPreview view(box, *host);
  auto frame = [&] {
    require(view.flush(), "desktop projection");
    box.update_time(16);
    box.update();
  };
  auto add = [&](std::string_view chunk) {
    auto& stream = view.stream();
    require(stream.append(stream.source().size(), chunk) == AgentAppend::Accepted, "desktop append");
    frame();
  };
  const auto split = source.find("[\"10:02\"");
  require(split != source.npos, "fixture row");
  add(std::string_view(source).substr(0, split));
  auto* progress = view.find("deploy");
  auto* table = view.find("results");
  require(progress && progress->widget_as<ProgressBarWidget>() &&
          progress->widget_as<ProgressBarWidget>()->value() == 10, "native progress");
  require(table && table->widget_as<TableWidget>() && table->attribute("data-row-count") &&
          *table->attribute("data-row-count") == "1", "first native row");
  require(table->height() > 0 && table->width() > 0 && progress->height() > 0 &&
          progress->width() > 0, "visible control layout");
  require(table->attribute("data-agent-state") && *table->attribute("data-agent-state") == "preview",
          "native preview state");
  table->widget_as<TableWidget>()->set_selected_row(0);
  add(std::string_view(source).substr(split));
  require(view.find("deploy") == progress && progress->widget_as<ProgressBarWidget>()->value() == 100,
          "reuse native progress");
  require(view.find("results") == table && table->widget_as<TableWidget>()->selected_row() == 0 &&
          *table->attribute("data-row-count") == "3", "table selection across append");
  require(view.find("status") && view.find("status")->widget_as<BadgeWidget>()->text() == "已完成" &&
          view.find("status")->class_names().count("agent-green"), "native badge");
  require(view.find("region") && view.find("region")->widget_as<LabelWidget>()->text() == "新加坡 🇸🇬",
          "native label");
  require(view.find("checks") &&
          view.find("checks")->widget_as<VirtualizedListWidget>()->get_item_count() == 2, "native list");
  auto* list = view.find("checks");
  RenderCommandList commands(box.renderer_capabilities());
  list->widget_as<VirtualizedListWidget>()->emit_render_commands(*list, commands);
  require(list->child_count() == 2 && list->child_at(1)->widget_as<LabelWidget>()->text() ==
          "后台任务检查通过 👩🏽‍💻", "visible bound list rows");
  auto* services = view.find("services");
  require(services && services->widget_as<TreeWidget>(), "native tree");
  auto* tree = services->widget_as<TreeWidget>();
  tree->expand("app");
  tree->set_selected("api");
  require(tree->selected_node() && tree->selected_node()->label == "API", "tree selection");
  require(!box.get_by_id("results") && !view.find(""), "protocol ID isolation");
  bool card = false, chart = false;
  host->for_each_child([&](Element* part) {
    if (part->widget_as<CardWidget>()) card = true;
    part->for_each_child([&](Element* child) {
      if (const auto* state = child->attribute("data-chart-state"))
        chart |= *state == "completed";
    });
  });
  require(card && chart, "card and gCharts in one document");
  add("\n~~~guikits\n" R"({"op":"append","id":"results","rows":[["x","y","z"],)");
  require(*table->attribute("data-row-count") == "4", "provisional native append");
  add("[\"bad\"]]}\n~~~\n");
  require(*table->attribute("data-row-count") == "3" && table->widget_as<TableWidget>()->selected_row() == 0,
          "native rollback");
  add(fence(R"({"op":"append","id":"services","items":[{"key":"end","text":"last"}]})"));
  require(tree->selected_node() && tree->selected_node()->id == "api" &&
          tree->selected_node()->parent->expanded, "preserve tree selection and expansion");
  require(view.stream().finish(), "desktop finish");
  frame();
}

void shared_windows() {
  using namespace gUIkits;
  Box box(nullptr);
  auto* host = box.create("div");
  box.set_root(host);
  auto* a = box.create_widget<MarkdownWidget>("div", "");
  auto* b = box.create_widget<MarkdownWidget>("div", "");
  host->append(a);
  host->append(b);
  auto& first = *a->widget_as<MarkdownWidget>();
  auto& second = *b->widget_as<MarkdownWidget>();
  const std::string source = "a first paragraph\n\na second paragraph";
  auto doc = MarkdownWidget::prepare(source);
  MarkdownViewport window;
  window.end = 1;
  require(first.apply_prepared(*a, doc, window), "first window");
  window.first = 1;
  window.end = 2;
  require(second.apply_prepared(*b, doc, window), "second window");
  doc.reset();
  require(first.markdown().data() == second.markdown().data() &&
          first.begin_prepare().source == source, "shared source");
  require(first.append_markdown("!") == MarkdownAppendStatus::Appended &&
          first.markdown() == source + "!" && second.markdown() == source, "independent edit");
  second.set_markdown("");
  box.update_time(0);
  require(second.markdown().empty() && b->child_count() == 0, "clear borrowed window");
}

void limits() {
  AgentStreamSession s;
  std::string source;
  for (int i = 0; i < 65; ++i)
    source += fence(R"({"type":"label","text":"ok"})");
  feed(s, source);
  require(s.snapshot()->controls.size() == 64 &&
          s.snapshot()->blocks.back().state == AgentBlockState::Error, "64 control limit");

  AgentStreamSession ops;
  source = fence(R"({"type":"label","id":"l","text":"initial"})");
  for (int i = 0; i < 128; ++i)
    source += fence(R"({"op":"update","id":"l","text":")" + std::to_string(i) + R"("})");
  feed(ops, source);
  require(ops.snapshot()->find("l")->text == "126" &&
          ops.snapshot()->blocks.back().state == AgentBlockState::Error, "128 fence limit");

  AgentStreamSession rows;
  source = R"({"type":"table","id":"t","columns":["a"],"rows":[["x"])";
  for (int i = 1; i < 512; ++i) source += R"(,["x"])";
  feed(rows, fence(source + "]}") + fence(R"({"op":"append","id":"t","rows":[["x"]]})"));
  require(rows.snapshot()->find("t") && rows.snapshot()->find("t")->rows.size() == 512 &&
          rows.snapshot()->blocks.back().state == AgentBlockState::Error, "cumulative row limit");
}

void retired_window() {
  gUIkits::Box box(nullptr);
  auto* host = box.create("div");
  box.set_root(host);
  AgentPreview view(box, *host);
  feed(view.stream(), "~~~guikits\n");
  require(view.flush() && host->child_count() == 1, "placeholder");
  std::weak_ptr<const gUIkits::MarkdownWidget::PreparedDocument> previous =
      view.stream().snapshot()->document;
  feed(view.stream(), R"({"type":"label","id":"hello","text":"hello"})");
  require(view.flush() && previous.expired() && view.find("hello"), "release retired preview");
  view.stream().cancel();
  require(view.flush() && !view.find("hello"), "release cancelled control");
}

void mixed_chart() {
  gUIkits::Box box(nullptr);
  auto* host = box.create("div");
  box.set_root(host);
  AgentPreview view(box, *host);
  auto push = [&](std::string_view bytes, const char* state, const char* update) {
    feed(view.stream(), bytes);
    require(view.flush() && host->child_count() == 2, "chart and one control");
    auto* range = host->child_at(1);
    require(range->child_count() == 1, "single chart");
    auto* chart = range->child_at(0);
    auto* current = chart->attribute("data-chart-state");
    auto* operation = chart->attribute("data-chart-update");
    require(current && *current == state && operation && *operation == update, "stream chart state");
  };
  push(fence(R"({"type":"progress","id":"p","value":1})") +
       "~~~gcharts\n" R"({"series":[{"type":"bar","data":[12,3)", "ready", "created");
  push("4,5", "updating", "appended");
  push("6]}]}\n~~~\n" + fence(R"({"op":"update","id":"p","value":100})"), "completed", "appended");
  require(view.find("p")->widget_as<gUIkits::ProgressBarWidget>()->value() == 100, "progress after chart");
}

AgentTranscriptWindow::Snapshot message(const std::string& source) {
  AgentStreamSession stream;
  require(stream.append(0, source) == AgentAppend::Accepted && stream.finish(), "prepare message");
  return stream.snapshot();
}

struct ImagePaint {
  std::vector<std::string> paths;
  std::vector<std::string> svgs;
};

ImagePaint paint_images(gUIkits::Box& box, gUIkits::Element& host) {
  using namespace gUIkits;
  RenderCommandList commands(box.renderer_capabilities());
  host.for_each_child([&](Element* part) {
    if (auto* range = part->widget_as<MarkdownWidget>()) range->emit_render_commands(*part, commands);
  });
  ImagePaint result;
  for (const auto& cmd : commands.commands()) {
    if (const auto* image = std::get_if<DrawImageCommand>(&cmd)) result.paths.push_back(image->src);
    if (const auto* svg = std::get_if<DrawSvgDataCommand>(&cmd)) result.svgs.push_back(svg->data);
  }
  return result;
}

void approved_images() {
  using namespace gUIkits;
  Box box(nullptr);
  box.set_viewport(680, 1500);
  box.load_style_layer(agent_preview_styles());
  auto* host = box.create("div");
  box.set_root(host);
  AgentPreview view(box, *host);
  auto layout = [&] {
    for (int i = 0; i < 2; ++i) {
      box.update_time(16);
      box.update();
    }
  };
  auto& stream = view.stream();
  const auto split = fence(R"({"type":"label","id":"part","text":"Details"})");
  feed(stream, "![Logo 🇸🇬](logo.png)\n\n" + split +
               "![Logo](logo.png)\n\n![Vector](icon.svg)\n\n![Remote](https://example.org/logo.png)\n\n"
               "~~~gcharts\n"
               R"({"xAxis":{"type":"category","data":["A"]},"yAxis":{"type":"value"},"series":[{"type":"scatter","data":[{"value":[0,34],"image":"logo.png"}]}]})"
               "\n~~~\n");
  require(view.flush() && host->child_count() == 3, "image ranges");
  layout();
  auto* first = host->child_at(0);
  auto* badge = first->child_at(0)->child_at(0);
  auto* last = host->child_at(2);
  auto* chart = last->child_at(3);
  require(badge->class_names().count("md-img-badge") && chart->class_names().count("md-chart-error") &&
          paint_images(box, *host).paths.empty(), "default refusal for Markdown and marker");
  const std::string svg = R"(<svg width="30" height="20"><circle cx="10" cy="10" r="6"/></svg>)";
  const Image raster{"local/logo.png", {}, 512, 256};
  ImageMap assets{{"logo.png", raster}, {"icon.svg", {{}, svg, 30, 20}}};
  require(view.set_images(assets), "approve after publication");
  layout();
  require(badge->class_names().count("md-img-loaded") && badge->attribute("aria-label") &&
          *badge->attribute("aria-label") == "Logo 🇸🇬" && !badge->child_at(0)->is_effectively_visible(),
          "image label accessible without overpainting");
  require(badge->width() == 512 && badge->height() == 256,
          "natural image dimensions " + std::to_string(badge->width()) + " x " + std::to_string(badge->height()));
  auto paint = paint_images(box, *host);
  require(paint.paths.size() == 3 && paint.svgs == std::vector<std::string>{svg} &&
          chart->class_names().count("md-chart-block"), "shared assets for both ranges and chart");
  for (const auto& path : paint.paths) require(path == raster.path, "only trusted path emitted");
  require(last->child_at(2)->child_at(0)->class_names().count("md-img-badge"), "unlisted URL denied");
  box.set_viewport(300, 1500);
  layout();
  require(badge->width() <= 300 && badge->width() == 2 * badge->height() &&
          !first->widget_as<MarkdownWidget>()->needs_frame_update(*first), "responsive image settles");
  feed(stream, "\nExtra text\n");
  require(view.flush(), "reproject images across edits");
  layout();
  require(paint_images(box, *host).paths.size() == 3, "assets persist across chunks");
  require(!view.set_images({{"logo.png", {"bad", {}, 0, 12}}}) &&
          !view.set_images({{"logo.png", {"bad", svg, 10, 12}}}) &&
          !view.set_images({{"", raster}}), "reject malformed bindings");
  ImageMap full{{"logo.png", raster}};
  for (int i = 1; i < 64; ++i) full.emplace("icon" + std::to_string(i), raster);
  require(view.set_images(full), "64 approved keys");
  full.emplace("extra", raster);
  require(!view.set_images(full), "message-wide image limit");
  layout();
  paint = paint_images(box, *host);
  require(paint.paths.size() == 3 && paint.svgs.empty(), "invalid replacement preserves prior table");
  require(view.set_images({{"logo.png", {"replacement.png", {}, 64, 32}}}), "replace mapping");
  layout();
  paint = paint_images(box, *host);
  require(paint.paths == std::vector<std::string>(3, "replacement.png"), "no retired raster or marker");
  require(view.set_images({}), "revoke");
  layout();
  require(paint_images(box, *host).paths.empty() && badge->child_at(0)->is_effectively_visible() &&
          !badge->attribute("aria-label") && chart->class_names().count("md-chart-error"),
          "revoke restores text and rejects marker");
  require(view.set_images(assets), "restore before cancellation");
  stream.cancel();
  require(view.flush() && !view.set_images(assets), "cancel removes images");
  layout();
  require(paint_images(box, *host).paths.empty(), "cancelled message has no images");
}

void preview_image_lifetime() {
  using namespace gUIkits;
  Box box(nullptr);
  box.set_viewport(500, 300);
  box.load_style_layer(agent_preview_styles());
  auto* host = box.create("div");
  box.set_root(host);
  std::weak_ptr<const MarkdownWidget::PreparedDocument> document;
  Element* retained = nullptr;
  {
    AgentPreview preview(box, *host);
    require(preview.set_images({{"key", {"asset.png", {}, 20, 20}}}), "approve before first chunk");
    feed(preview.stream(), "![Icon](key)\n");
    require(preview.flush(), "mount preapproved asset");
    box.update();
    document = preview.stream().snapshot()->document;
    retained = host->child_at(0);
    require(paint_images(box, *host).paths == std::vector<std::string>{"asset.png"}, "preapproved paint");
  }
  require(document.expired() && !host->child_count() && retained && !retained->child_count(),
          "destroyed preview releases retained Markdown projection");
  RenderCommandList commands(box.renderer_capabilities());
  retained->widget_as<MarkdownWidget>()->emit_render_commands(*retained, commands);
  require(commands.commands().empty(), "retained range has no image slots");
}

void transcript_images() {
  using namespace gUIkits;
  Box box(nullptr);
  box.set_viewport(600, 400);
  box.load_style_layer(agent_preview_styles());
  auto* viewport = box.create("div");
  box.set_root(viewport);
  AgentTranscriptWindow window(box, *viewport, 2);
  auto a = message("![A](logo)");
  auto b = message("![B](logo)");
  auto layout = [&] {
    box.update_time(16);
    box.update();
    window.after_layout();
  };
  ImageMap first{{"logo", {"a.png", {}, 64, 32}}};
  ImageMap second{{"logo", {"b.png", {}, 64, 32}}};
  require(!window.set_images(a->generation(), first) && window.show({a, b}) &&
          window.set_images(a->generation(), first) && window.set_images(b->generation(), second),
          "only mounted messages accept assets");
  layout();
  auto paths = [&](const auto& model) {
    return paint_images(box, *window.message(model->generation())).paths;
  };
  require(paths(a) == std::vector<std::string>{"a.png"} && paths(b) == std::vector<std::string>{"b.png"},
          "message-local image keys");
  require(window.show({b}) && !window.set_images(a->generation(), first) &&
          window.show({b, a}), "recycle image slot");
  layout();
  require(paths(a).empty() && paths(b) == std::vector<std::string>{"b.png"},
          "remount forgets old image approval while overlap retains it");
}

void transcript() {
  using namespace gUIkits;
  Box box(nullptr);
  box.set_viewport(640, 240);
  box.load_style_layer(agent_preview_styles());
  auto* viewport = box.create("div", "conversation");
  box.set_root(viewport);
  AgentTranscriptWindow window(box, *viewport, 2);
  auto frame = [&] {
    box.update_time(16);
    box.update();
    window.after_layout();
  };
  const auto table = fence(R"({"type":"table","id":"t","columns":["header"],"rows":[["r"]]})");
  auto first = message(table);
  auto last = message(table);
  AgentStreamSession stream;
  feed(stream, table);
  auto old = stream.snapshot();
  auto id = stream.generation();
  require(window.show({first, old}), "initial window");
  frame();
  require(window.visible_count() == 2 && viewport->child_count() == 2, "bounded visible slots");
  auto* selected = window.find(id, "t");
  auto* removed = window.find(first->generation(), "t");
  require(selected && removed && selected != removed, "same IDs isolated by generation");
  auto* native = selected->widget_as<TableWidget>();
  native->set_selected_row(0);
  require(!window.show({old, old}) && !window.show({nullptr}) &&
          !window.show({first, old, last}), "reject duplicate, null and oversized windows");
  require(window.message(id) == viewport->child_at(1), "rejection preserves hosts");
  feed(stream, fence(R"({"op":"append","id":"t","rows":[["more"]]})"));
  require(window.show({first, stream.snapshot()}), "stream into visible message");
  frame();
  require(!window.show({first, old}), "reject stale published revision");
  require(window.find(id, "t") == selected && *selected->attribute("data-row-count") == "2",
          "newer revision preserved");
  box.set_focus(removed);
  box.set_mouse_capture(removed);
  require(window.show({stream.snapshot(), last}), "move to next window");
  frame();
  require(!box.capturing_element() && !box.focused_element(), "release interactions on eviction");
  require(!window.message(first->generation()) && !window.find(first->generation(), "t"),
          "evicted ID inaccessible");
  require(window.find(id, "t") == selected && native->selected_row() == 0 &&
          window.message(id) == viewport->child_at(0), "overlap keeps native selection and order");
  auto replacement = message(fence(R"({"type":"table","id":"t","columns":["a","b"],"rows":[]})"));
  require(window.show({replacement, stream.snapshot()}), "reuse physical slot");
  frame();
  auto* fresh = window.find(replacement->generation(), "t");
  require(fresh == removed && *fresh->attribute("data-column-count") == "2" &&
          *fresh->attribute("data-row-count") == "0" && fresh->widget_as<TableWidget>()->selected_row() == -1,
          "recycled table has only new schema");
  require(window.show({}) && window.visible_count() == 0 && !viewport->child_count(), "clear window");
  require(window.show({last, first}), "replay retained snapshots");
  frame();
  require(*window.find(first->generation(), "t")->attribute("data-row-count") == "1",
          "replay starts with original data");
}

void recycle_history() {
  using namespace gUIkits;
  Box box(nullptr);
  auto* viewport = box.create("div");
  box.set_root(viewport);
  box.set_viewport(700, 900);
  box.load_style_layer(agent_preview_styles());
  AgentTranscriptWindow window(box, *viewport, 1);
  std::weak_ptr<const AgentSnapshot> prior;
  std::weak_ptr<const AgentControl> prior_list;
  std::weak_ptr<const MarkdownWidget::PreparedDocument> prior_doc;
  size_t peak = 0;
  for (int i = 0; i < 240; ++i) {
    const std::string value = "row" + std::to_string(i);
    const auto source = value + "\n\n" + fence(i % 3 == 0
        ? R"({"type":"card","title":"one","children":[{"type":"label","id":"x","text":"first"},{"type":"progress","label":"test","value":3}]})"
        : i % 3 == 1
        ? R"({"type":"card","children":[{"type":"badge","id":"x","text":"second","color":"red"}]})"
        : R"({"type":"progress","id":"x","value":75})")
        + fence(R"({"type":"tree","id":"tree","items":[{"key":"r","text":"root","children":[{"key":"k","text":"leaf"}]}]})")
        + fence(R"({"type":"list","id":"list","items":[{"key":"r","text":")" + value + R"("}]})");
    auto current = message(source);
    auto id = current->generation();
    require(window.show({current}), "repeated swap");
    require(prior.expired() && prior_list.expired() && prior_doc.expired(),
            "old snapshot, row binder and document released");
    box.update_time(16);
    box.update();
    window.after_layout();
    auto* x = window.find(id, "x");
    require(x && (i % 3 == 0 ? x->widget_as<LabelWidget>() != nullptr :
                  i % 3 == 1 ? x->widget_as<BadgeWidget>() != nullptr :
                               x->widget_as<ProgressBarWidget>() != nullptr), "kind-safe reuse");
    auto* tree = window.find(id, "tree")->widget_as<TreeWidget>();
    require(!tree->selected_node(), "tree selection reset");
    tree->set_selected("r");
    require(tree->selected_node() && !tree->selected_node()->expanded, "tree expansion reset");
    tree->expand("r");
    auto* list = window.find(id, "list");
    RenderCommandList commands(box.renderer_capabilities());
    list->widget_as<VirtualizedListWidget>()->emit_render_commands(*list, commands);
    require(list->child_count() == 1 && list->child_at(0)->widget_as<LabelWidget>()->text() == value,
            "row bound to current message");
    prior = current;
    prior_list = current->controls.back();
    prior_doc = current->document;
    if (i < 18) peak = std::max(peak, box.owned_element_count());
    else require(box.owned_element_count() <= peak, "Box element count kept growing");
  }
  require(window.show({}) && prior.expired() && prior_list.expired() && prior_doc.expired(),
          "release last retained data");
}

void transcript_scroll() {
  using namespace gUIkits;
  Box box(nullptr);
  box.set_viewport(640, 260);
  box.load_style_layer(agent_preview_styles());
  auto* viewport = box.create("div");
  box.set_root(viewport);
  AgentTranscriptWindow window(box, *viewport, 3);
  const auto content = fence(R"({"type":"table","columns":["title"],"rows":[["r"]]})");
  const auto a = message(content), b = message(content), c = message(content), d = message(content);
  auto show = [&](std::vector<AgentTranscriptWindow::Snapshot> messages) {
    require(window.show(messages), "scroll window");
    box.update_time(16);
    box.update();
    window.after_layout();
  };
  show({a, b, c});
  auto* middle = window.message(b->generation());
  require(viewport->max_scroll_y() > middle->y() + 12 && middle->y() > 0,
          "scrollable transcript max " + std::to_string(viewport->max_scroll_y()) +
          " height " + std::to_string(viewport->height()) + " middle " + std::to_string(middle->y()) +
          " message height " + std::to_string(middle->height()) +
          " table height " + std::to_string(middle->child_at(0)->height()));
  viewport->set_scroll_offset(0, middle->y() + 12);
  show({b, c, d});
  require(std::abs(viewport->scroll_y() - middle->y() - 12) < 1, "retain middle message offset");
  show({a, b, c});
  require(std::abs(viewport->scroll_y() - middle->y() - 12) < 1, "anchor after prepend");
  viewport->set_scroll_offset(0, viewport->max_scroll_y());
  auto tall = message(content + content);
  show({b, c, tall});
  require(viewport->scroll_y() == viewport->max_scroll_y(), "follow pinned tail");
  show({a, d});
  require(viewport->scroll_y() == 0, "disjoint window starts at top");
  viewport->set_scroll_offset(0, viewport->max_scroll_y());
  require(window.show({b, c}) && window.show({b, c, d}), "batch history before one layout");
  show({b, c, d});
  require(viewport->scroll_y() == 0, "staged rows have no previous reading position");
  auto* retained = window.message(c->generation());
  require(viewport->set_scroll_offset(0, retained->y() - 24), "read across two messages");
  require(window.show({b, c, a}), "stage first history change");
  show({tall, c, a});
  require(std::abs(retained->absolute_y() - 24) < 1,
          "next overlapping message keeps its place when the first is evicted in the same frame");
  show({b, c, d});
  require(std::abs(retained->absolute_y() - 24) < 1, "restore the original slice at the same position");
  box.set_viewport(640, 1600);
  show({b, c, d});
  require(!viewport->can_scroll_y(), "temporarily fit all three messages");
  require(window.show({b, c, a}), "stage a history change during the temporary fit");
  show({tall, c, a});
  box.set_viewport(640, 260);
  show({tall, c, a});
  require(std::abs(retained->absolute_y() - 24) < 1,
          "keep the next message when a temporary resize and batched eviction hide the reading point");
  viewport->set_scroll_offset(0,viewport->max_scroll_y());
  require(window.show({b, c, a}), "stage a pinned history update");
  viewport->set_scroll_offset(0,18);
  show({b, c, a});
  require(viewport->scroll_y() == 18, "a newer scroll overrides a pending transcript update");
}

void transcript_markdown_position() {
  using namespace gUIkits;
  Box box(nullptr);
  box.set_viewport(360, 150);
  box.load_style_layer(agent_preview_styles());
  auto* viewport = box.create("div");
  box.set_root(viewport);
  AgentTranscriptWindow window(box, *viewport, 2);
  const auto heading = fence(R"({"type":"label","text":"Release"})");
  const auto report = message(heading + "![Map](map)\n\n## 站点详情 🇸🇬\n\n"
      "~~~text\n1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n~~~\n");
  auto layout = [&] {
    box.update_time(16);
    box.update();
    window.after_layout();
  };
  auto heading_y = [&] {
    auto* host = window.message(report->generation());
    require(host && host->child_count() == 2 && host->child_at(1)->child_count() == 3,
            "Markdown range follows a native block");
    return host->child_at(1)->child_at(1)->absolute_y() - viewport->absolute_y();
  };
  require(window.show({report}), "show report");
  layout();
  require(viewport->set_scroll_offset(0, heading_y() + 6) &&
          viewport->scroll_y() + 2 < viewport->max_scroll_y(), "read the heading below an unloaded image");
  const float initial = viewport->scroll_y();
  require(window.set_images(report->generation(), {{"map", {"map.png", {}, 280, 180}}}), "load image");
  layout();
  require(viewport->scroll_y() > initial + 100 && std::abs(heading_y() + 6) < 1,
          "keep the same Markdown block under the reader after an image loads");
  const auto earlier = message("This is the previous release report. The operations team reviewed the "
      "results from all the stations and published the summary before the next deployment.\n\n");
  require(window.set_images(report->generation(), {}) && window.show({earlier, report}),
          "revoke the image and prepend a message before layout");
  layout();
  require(std::abs(heading_y() + 6) < 1, "restore the original block across batched changes");
  const float narrow = viewport->scroll_y();
  box.set_viewport(820, 150);
  layout();
  require(viewport->scroll_y() < narrow - 10 && std::abs(heading_y() + 6) < 1,
          "a Markdown heading stays in place as earlier prose rewraps without a new snapshot");
}

void rejected_window() {
  gUIkits::Box box(nullptr);
  auto* host = box.create("div");
  box.set_root(host);
  AgentTranscriptWindow window(box, *host, 1);
  const auto good = message(fence(R"({"type":"label","id":"good","text":"visible"})"));
  require(window.show({good}), "baseline for staging failure");
  auto* label = window.find(good->generation(), "good");
  std::weak_ptr<const gUIkits::MarkdownWidget::PreparedDocument> rejected;
  {
    // A modest source can expand past the per-range projected element cap.
    std::string lines;
    for (int i = 0; i < 8200; ++i) lines += "x\n";
    auto bad = message("Intro\n\n" + fence(R"({"type":"progress","value":5})") +
                       "~~~text\n" + lines + "~~~\n");
    rejected = bad->document;
    require(!window.show({bad}), "reject projection overflow");
  }
  require(rejected.expired(), "discard staged ranges on failure");
  require(label && window.find(good->generation(), "good") == label &&
          host->child_count() == 1 && host->child_at(0) == window.message(good->generation()),
          "staging failure leaves previous window mounted");
  require(window.show({message("recovery")}), "reuse slot after failed projection");
}

void layouts(const std::string& source) {
  using namespace gUIkits;
  Box box(nullptr);
  box.set_viewport(680, 860);
  box.load_style_layer(agent_preview_styles());
  auto* host = box.create("div");
  box.set_root(host);
  AgentTranscriptWindow window(box, *host, 1);
  AgentStreamSession s;
  const auto generation = s.generation();
  auto frame = [&](AgentTranscriptWindow::Snapshot snapshot) {
    require(window.show({snapshot}), "layout window");
    box.update_time(16);
    box.update();
    window.after_layout();
  };
  auto lookup = [&](const char* id) {
    auto* elem = window.find(generation, id);
    require(elem, std::string("missing layout element ") + id);
    return elem;
  };
  const auto split = source.find("\"key\": \"details\"");
  const auto op = source.find("{\"op\"");
  require(split < op && op < source.size(), "layout example");
  feed(s, std::string_view(source).substr(0, split));
  require(!s.snapshot()->blocks.empty() && s.snapshot()->blocks.front().state == AgentBlockState::Preview,
          "completed first tab appears before second");
  frame(s.snapshot());
  auto* strip = lookup("release");
  auto* tabs = strip->widget_as<TabsWidget>();
  require(tabs && tabs->tabs().size() == 1 && tabs->active_id() == "summary", "first page");
  auto* metric = lookup("deploy");
  require(metric->widget_as<ProgressBarWidget>()->value() == 25, "preview nested progress");
  auto* left = lookup("service");
  auto* right = lookup("status");
  require(left->width() > 0 && right->width() > 0 && right->x() >= left->x() + left->width() - 1 &&
          right->x() + right->width() <= lookup("heading")->width() + 1, "row fits parent");
  auto* grid = lookup("metrics");
  auto* a = lookup("build");
  auto* b = lookup("publish");
  auto* c = lookup("region");
  require(grid->width() > 0 && a->width() > 0 && b->x() >= a->x() + a->width() - 1 &&
          std::abs(a->width() - b->width()) < 1 && std::abs(a->y() - b->y()) < 1 &&
          c->y() > a->y() && std::abs(c->x() - a->x()) < 1, "two-column grid geometry");
  feed(s, std::string_view(source).substr(split, op - split));
  frame(s.snapshot());
  require(lookup("release") == strip && tabs->tabs().size() == 2 && lookup("deploy") == metric,
          "reuse streamed panels");
  auto* details = lookup("details");
  require(!details->is_effectively_visible() && details->child_count() == 4, "inactive page hidden");
  Event key{};
  key.type = EventType::KeyDown;
  key.key = KeyCode::Right;
  require(tabs->handle_event(key, *strip), "keyboard tab switch");
  box.update();
  require(tabs->active_id() == "details" && details->is_effectively_visible() &&
          !grid->is_effectively_visible(), "page switch");
  auto* first = details->child_at(0)->widget_as<AccordionWidget>();
  auto* panel = tabs->get_tab_page("details");
  require(panel && panel->y() >= strip->height() && panel->y() < strip->height() + 20,
          "inactive tab consumes no layout height");
  auto* header = details->child_at(2);
  auto* second = header->widget_as<AccordionWidget>();
  require(first && second && first->is_expanded("checks") && !second->is_expanded("notes") &&
          !lookup("note")->is_effectively_visible(), "accordion starts with first section open");
  key.key = KeyCode::Space;
  const auto collapsed = details->height();
  require(second->handle_event(key, *header), "keyboard expansion");
  box.update();
  require(lookup("note")->is_effectively_visible() && first->is_expanded("checks") &&
          second->is_expanded("notes"), "independent sections");
  require(details->height() > collapsed, "expansion increases section height");
  auto* table = lookup("results");
  table->widget_as<TableWidget>()->set_selected_row(0);
  feed(s, std::string_view(source).substr(op));
  require(s.finish(), "finish layout example");
  frame(s.snapshot());
  require(tabs->active_id() == "details" && second->is_expanded("notes") &&
          table == lookup("results") && *table->attribute("data-row-count") == "2" &&
          table->widget_as<TableWidget>()->selected_row() == 0, "local state during nested append");
  require(lookup("deploy") == metric && metric->widget_as<ProgressBarWidget>()->value() == 100 &&
          lookup("status")->class_names().count("agent-green"), "hidden page updates");
  require(lookup("note")->widget_as<LabelWidget>()->text() == "所有节点已更新", "nested label update");
  const auto complete = s.snapshot();
  size_t peak = 0;
  for (int i = 0; i < 20; ++i) {
    frame(message(fence(R"({"type":"grid","columns":1,"children":[{"type":"label","text":"other"}]})")));
    frame(complete);
    require(lookup("release")->widget_as<TabsWidget>()->active_id() == "summary",
            "evicted tabs reset");
    require(!lookup("details")->child_at(2)->widget_as<AccordionWidget>()->is_expanded("notes"),
            "evicted sections reset");
    if (i < 3) peak = std::max(peak, box.owned_element_count());
    else require(box.owned_element_count() <= peak, "nested controls and pages are pooled");
  }
}

void layout_rejections() {
  std::vector<std::string> bad{
    R"({"type":"grid","columns":0,"children":[]})",
    R"({"type":"grid","columns":2.5,"children":[]})",
    R"({"type":"grid","columns":5,"children":[]})",
    R"({"type":"row","columns":2,"children":[]})",
    R"({"type":"tabs","children":[]})",
    R"({"type":"tabs","children":[{"key":"x","title":"a","content":{"type":"label","text":"a"}},{"key":"x","title":"b","content":{"type":"label","text":"b"}}]})",
    R"({"type":"accordion","children":[{"key":"p","title":"a","content":{"type":"button"}}]})",
    R"({"type":"column","id":"x","children":[{"type":"row","id":"x","children":[]}]})",
    R"({"type":"card","children":[{"type":"card","children":[]}]})"
  };
  std::string deep = R"({"type":"label","text":"a"})";
  for (int i = 0; i < 6; ++i) deep = R"({"type":"column","children":[)" + deep + "]}";
  bad.push_back(deep);
  for (const auto& command : bad) {
    auto rejected = message(fence(command));
    require(rejected->blocks.size() == 1 && rejected->blocks[0].state == AgentBlockState::Error &&
            rejected->controls.empty(), "rejected layout retained controls: " + command);
  }
}

void interactive_forms(const std::string& source) {
  using namespace gUIkits;
  auto display = message(source);
  require(display->controls.empty() && display->blocks.size() == 2 &&
          display->blocks[0].state == AgentBlockState::Error, "v1 must not mount interactive controls");
  Box box(nullptr);
  box.set_viewport(680, 950);
  box.load_style_layer(agent_preview_styles());
  auto* host = box.create("div");
  box.set_root(host);
  AgentPreview preview(box, *host, AgentProtocol::InteractiveV2);
  auto& stream = preview.stream();
  const auto gen = stream.generation();
  auto frame = [&] {
    require(preview.flush(), "publish form");
    box.update_time(16);
    box.update();
  };
  auto send = [&](Event event) { box.dispatch_event(event); };
  const auto end = source.find("```", source.find("\"memo\""));
  require(end != source.npos, "form fixture");
  feed(stream, std::string_view(source).substr(0, end));
  frame();
  AgentPermission grant{gen, "filter", "review_filter", {"query", "service", "failed"}};
  require(!preview.find("filter") && !preview.authorize(grant), "no partial form admission");
  feed(stream, std::string_view(source).substr(end));
  frame();
  auto* submit = preview.find("filter");
  auto* refresh = preview.find("refresh");
  require(submit && refresh && submit->widget_as<ButtonWidget>()->is_disabled() &&
          refresh->widget_as<ButtonWidget>()->is_disabled(), "actions initially disabled");
  require(preview.find("query") && preview.find("service") && preview.find("failed") &&
          preview.find("memo"), "mounted all fields");
  auto* input = preview.find("query")->widget_as<InputWidget>();
  auto* select = preview.find("service")->widget_as<SelectWidget>();
  auto* check = preview.find("failed")->widget_as<CheckboxWidget>();
  require(input && select && check && check->is_checked() && select->selected_value() == "api",
          "native controls initialized");
  require(!preview.authorize({gen + 1, "refresh", "test", {}}) &&
          !preview.authorize({gen, "refresh", "test", {"query"}}) &&
          !preview.authorize({gen, "filter", "test", {"query","query"}}) &&
          !preview.authorize({gen, "filter", "test", {"refresh"}}) &&
          !preview.authorize({gen, "filter", "test", {}}) &&
          !preview.authorize({gen, "query", "test", {}}), "scope and field validation");
  require(preview.authorize(grant) && preview.authorize({gen, "refresh", "refresh_list", {}}),
          "bind host actions");
  frame();
  require(!submit->widget_as<ButtonWidget>()->is_disabled() && refresh->height() > 0 &&
          submit->height() > 0 && preview.find("query")->width() > 0, "active layout");
  submit->click_callback()();
  box.set_focus(preview.find("query"));
  send(Event::text_input("错误 🇸🇬"));
  select->set_selected_index(1);
  check->set_checked(false);
  preview.find("memo")->widget_as<InputWidget>()->set_text("local only");
  require(input->text() == "错误 🇸🇬" && !preview.take_event(), "edits and direct callbacks stay local");
  feed(stream, fence(R"({"id":"query","op":"update","text":"replace"})") +
               fence(R"({"type":"progress","id":"done","value":100})"));
  frame();
  require(stream.snapshot()->blocks.at(2).state == AgentBlockState::Error &&
          preview.find("query")->widget_as<InputWidget>() == input && input->text() == "错误 🇸🇬" &&
          select->selected_value() == "worker" && !check->is_checked() && !preview.take_event(),
          "updates preserve edits without dispatch");
  box.set_focus(submit);
  send(Event::key_down(KeyCode::Enter, 0, true));
  require(!preview.take_event(), "keyboard repeat ignored");
  send(Event::key_down(KeyCode::Enter));
  auto event = preview.take_event();
  require(event && event->kind == AgentEvent::Kind::Submit && event->generation == gen &&
          event->revision == stream.snapshot()->revision() && event->control_id == "filter" &&
          event->action == "review_filter" && event->fields.size() == 3, "explicit submit");
  require(event->fields[0].id == "query" && std::get<std::string>(event->fields[0].value) == "错误 🇸🇬" &&
          std::get<std::string>(event->fields[1].value) == "worker" &&
          !std::get<bool>(event->fields[2].value), "typed allowlisted values");
  send(Event::key_down(KeyCode::Enter));
  require(!preview.take_event(), "rate limit");
  box.update_time(300);
  const auto x = refresh->absolute_x() + refresh->width() / 2;
  const auto y = refresh->absolute_y() + refresh->height() / 2;
  send(Event::mouse_down(x, y, MouseButton::Right));
  send(Event::mouse_up(x, y, MouseButton::Right));
  require(!preview.take_event(), "secondary button ignored");
  send(Event::mouse_down(x, y));
  send(Event::mouse_up(x, y));
  auto click = preview.take_event();
  require(click && click->kind == AgentEvent::Kind::Click && click->action == "refresh_list" &&
          click->sequence > event->sequence && click->fields.empty(), "pointer click without fields");
  box.update_time(300);
  box.set_focus(submit);
  input->set_text(std::string(1025, 'x'));
  send(Event::key_down(KeyCode::Enter));
  require(!preview.take_event(), "oversize input rejects whole submission");
  input->set_text("private");
  input->set_password(true);
  send(Event::key_down(KeyCode::Enter));
  require(!preview.take_event(), "password controls cannot contribute fields");
  input->set_password(false);
  input->set_text("at activation");
  send(Event::key_down(KeyCode::Space));
  require(!preview.take_event(), "space waits for key release");
  send(Event::key_up(KeyCode::Space));
  input->set_text("after activation");
  box.update_time(300);
  send(Event::key_down(KeyCode::Enter));
  auto pending = preview.take_event();
  require(pending && std::get<std::string>(pending->fields[0].value) == "at activation" &&
          !preview.take_event(), "one immutable request pending per message");
  send(Event::key_down(KeyCode::Enter));
  const auto* review = preview.pending_event();
  require(review && review->control_id == "filter", "peek without consuming");
  const auto revoked = review->sequence;
  preview.revoke("filter");
  require(!preview.confirm_event(revoked) && !preview.take_event() &&
          submit->widget_as<ButtonWidget>()->is_disabled(), "revoke pending event");
  require(!preview.authorize({gen, "filter", std::string("a\0b", 3), {"query"}}) &&
          !preview.authorize({gen, "filter", "\xff", {"query"}}) &&
          preview.authorize(grant), "reject truncated and malformed action names");
  box.update_time(300);
  const std::string query = "🇸🇬 👩🏽‍💻 \"quoted\" \\path";
  input->set_text(query);
  box.set_focus(submit);
  send(Event::key_down(KeyCode::Enter));
  review = preview.pending_event();
  require(review && review->sequence != revoked, "fresh review");
  const auto sequence = review->sequence;
  const auto revision = review->revision;
  input->set_text("later edit");
  feed(stream, "\nAdditional streamed text.\n");
  frame();
  require(!preview.confirm_event(revoked) && !preview.reject_event(revoked) &&
          preview.pending_event() && preview.pending_event()->sequence == sequence, "stale decision ignored");
  auto wire = preview.confirm_event(sequence);
  require(wire && !preview.confirm_event(sequence) && !preview.pending_event() &&
          !preview.take_event(), "single consumption");
  std::unique_ptr<json_value_t, decltype(&json_free)> json(json_parse(wire->data(), wire->size()), json_free);
  auto equals = [](const json_value_t* obj, const char* key, const std::string& expected) {
    const char* actual = obj ? json_get_string(obj, key) : nullptr;
    return actual && expected == actual;
  };
  require(json && json_object_size(json.get()) == 8 && json_get_int(json.get(), "v", 0) == 2 &&
          equals(json.get(), "generation", std::to_string(gen)) &&
          equals(json.get(), "sequence", std::to_string(sequence)) &&
          equals(json.get(), "revision", std::to_string(revision)) &&
          equals(json.get(), "kind", "submit") && equals(json.get(), "control_id", "filter") &&
          equals(json.get(), "action", "review_filter"), "wire metadata at activation");
  auto* values = json_object_get(json.get(), "fields");
  require(values && json_object_size(values) == 3 && equals(values, "query", query) &&
          equals(values, "service", "worker") && !json_get_bool(values, "failed", true) &&
          !json_object_get(values, "memo"), "typed allowlisted wire fields");
  box.update_time(300);
  box.set_focus(refresh);
  send(Event::key_down(KeyCode::Enter));
  require(preview.pending_event(), "review button");
  wire = preview.confirm_event(preview.pending_event()->sequence);
  require(wire.has_value(), "confirm button");
  json.reset(json_parse(wire->data(), wire->size()));
  require(equals(json.get(), "kind", "click") && json_object_get(json.get(), "fields") &&
          json_object_size(json_object_get(json.get(), "fields")) == 0, "click wire has no fields");
  box.update_time(300);
  send(Event::key_down(KeyCode::Enter));
  require(preview.pending_event(), "pending before cancel");
  const auto cancelled = preview.pending_event()->sequence;
  stream.cancel();
  require(!preview.pending_event() && !preview.confirm_event(cancelled) && !preview.take_event(),
          "cancel blocks confirmation before layout");
  frame();
  require(!preview.authorize(grant) && refresh->widget_as<ButtonWidget>()->is_disabled(),
          "cancellation revokes actions");
}

void interactive_window() {
  using namespace gUIkits;
  Box box(nullptr);
  box.set_viewport(640, 640);
  auto* host = box.create("div");
  box.set_root(host);
  AgentTranscriptWindow window(box, *host, 1);
  AgentStreamSession session(AgentProtocol::InteractiveV2);
  feed(session, fence(R"({"v":2,"id":"f","type":"form","submit":"Review","children":[{"type":"input","id":"q","label":"Query"}]})"));
  require(session.finish(), "finalize interactive stream");
  auto gen = session.generation();
  require(window.show({session.snapshot()}), "show form");
  box.update();
  auto* button = window.find(gen, "f");
  require(button && window.authorize({gen,"f","search",{"q"}}), "window grant");
  auto stale = button->click_callback();
  auto* field = window.find(gen, "q")->widget_as<InputWidget>();
  field->set_text("previous edit");
  field->select_all();
  box.set_focus(button);
  auto key = Event::key_down(KeyCode::Enter);
  box.dispatch_event(key);
  auto other = message("unrelated");
  require(window.pending_event(gen), "window pending");
  const auto evicted = window.pending_event(gen)->sequence;
  require(window.show({other}) && !window.confirm_event(gen, evicted) &&
          !window.take_event(gen), "eviction discards event");
  require(window.show({session.snapshot()}), "restore form");
  box.update();
  stale();
  require(window.find(gen, "f") == button && button->widget_as<ButtonWidget>()->is_disabled() &&
          !button->click_callback() && !window.take_event(gen) && field->text().empty() &&
          !field->has_selection(), "replay requires fresh consent and clears edits");
  require(window.authorize({gen,"f","new_search",{"q"}}), "fresh grant after remount");
  stale();
  require(!window.take_event(gen), "stale callback cannot use replacement authorization");
  box.set_focus(button);
  key = Event::key_down(KeyCode::Enter);
  box.dispatch_event(key);
  auto request = window.take_event(gen);
  require(request && request->action == "new_search" && request->generation == gen &&
          std::get<std::string>(request->fields.at(0).value).empty(), "fresh window submission");
  box.update_time(300);
  key = Event::key_down(KeyCode::Enter);
  box.dispatch_event(key);
  require(window.pending_event(gen), "new window review");
  const auto rejected = window.pending_event(gen)->sequence;
  require(!window.pending_event(gen + 1) && !window.confirm_event(gen + 1, rejected) &&
          !window.reject_event(gen + 1, rejected) && !window.confirm_event(gen, evicted) &&
          window.reject_event(gen, rejected) && !window.reject_event(gen, rejected) &&
          !window.confirm_event(gen, rejected), "window scoped rejection");
  box.update_time(300);
  key = Event::key_down(KeyCode::Enter);
  box.dispatch_event(key);
  require(window.pending_event(gen) && window.confirm_event(gen, window.pending_event(gen)->sequence) &&
          !window.pending_event(gen), "window confirmation");
  window.revoke(gen, "f");
  require(button->widget_as<ButtonWidget>()->is_disabled(), "window revoke");
}

void interactive_rejections() {
  for (const auto* invalid : {
    R"({"type":"button","id":"b","text":"No version"})",
    R"({"v":2,"type":"button","id":"b","text":"Go","action":"run"})",
    R"({"v":2,"type":"button","id":"b","text":"Go","url":"file"})",
    R"({"v":2,"type":"input","id":"q","label":"Key","password":true})",
    R"({"v":2,"type":"checkbox","id":"ok","label":"Check","checked":"false"})",
    R"({"v":2,"type":"select","id":"s","label":"Pick","value":"missing","options":[{"key":"one","text":"One"}]})",
    R"({"v":2,"type":"select","id":"s","label":"Pick","options":[{"key":"a","text":"A"},{"key":"a","text":"B"}]})",
    R"({"v":2,"type":"form","id":"f","submit":"Send","children":[{"type":"button","id":"go","text":"Go"}]})",
    R"({"v":2,"type":"form","id":"f","submit":"Send","children":[{"type":"input","id":"f","label":"D"}]})",
    R"({"v":2,"type":"form","id":"f","submit":"Send","children":[{"type":"input","id":"a","label":"A"},{"type":"input","id":"a","label":"B"}]})"
  }) {
    AgentStreamSession stream(AgentProtocol::InteractiveV2);
    feed(stream, fence(invalid));
    require(stream.snapshot()->controls.empty() && stream.snapshot()->blocks.at(0).state == AgentBlockState::Error,
            std::string("accepted invalid form: ") + invalid);
  }
}

} // namespace

int main(int argc, char** argv) try {
  require(argc == 4, "missing example paths");
  std::ifstream input(argv[1], std::ios::binary);
  require(input.good(), std::string("cannot open ") + argv[1]);
  const std::string source(std::istreambuf_iterator<char>(input), {});
  example(source);
  std::ifstream layout_input(argv[2], std::ios::binary);
  require(layout_input.good(), std::string("cannot open ") + argv[2]);
  layouts(std::string(std::istreambuf_iterator<char>(layout_input), {}));
  layout_rejections();
  std::ifstream form_input(argv[3], std::ios::binary);
  require(form_input.good(), std::string("cannot open ") + argv[3]);
  interactive_forms(std::string(std::istreambuf_iterator<char>(form_input), {}));
  interactive_window();
  interactive_rejections();
  desktop(source);
  shared_windows();
  limits();
  retired_window();
  mixed_chart();
  approved_images();
  preview_image_lifetime();
  transcript_images();
  transcript();
  transcript_scroll();
  transcript_markdown_position();
  rejected_window();
  recycle_history();
  preview();
  boundaries();
  rejection();
  return 0;
} catch (const std::exception& e) {
  std::cerr << e.what() << '\n';
  return 1;
}
