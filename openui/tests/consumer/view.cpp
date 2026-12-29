#include <openui/openui.h>
#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/components/progressbar_widget.h>
#include <gUIkits/components/table_widget.h>
#include <gUIkits/components/tabs_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/render_command.h>
#include <gUIkits/text_layout.h>
#include <cmath>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>

namespace {
using namespace openui;
using Value = gUIkits::JsonValue;

void check(bool ok, const char* reason) {
  if (!ok) throw std::runtime_error(reason);
}

void references(const Value& value, const Value& defs) {
  if (value.is_object()) {
    for (const auto& [key, item] : value.as_object()) {
      if (key == "$ref") {
        const auto path = item.get<std::string>();
        check(path.substr(0,8) == "#/$defs/" && defs.contains(path.substr(8)), "unresolved schema reference");
      } else references(item,defs);
    }
  } else if (value.is_array()) {
    for (const auto& item : value.as_array()) references(item,defs);
  }
}

void descriptions() {
  for (auto format : {StreamFormat::Markdown,StreamFormat::OpenUI,StreamFormat::OpenUIMessage}) {
    Stream response(format);
    const auto schema = Value::parse(response.schema());
    const auto& defs = schema.at("$defs");
    const auto& names = schema.at("properties");
    references(schema,defs);
    const auto prompt = response.system_prompt();
    check(prompt.find("Tabs(@Each(rows,") != prompt.npos, "advertise streaming panel templates");
    for (const auto& [name, unused] : names.as_object())
      check(prompt.find("\n" + name + "(") != prompt.npos, "missing prompt signature");
    for (const auto* key : {"Stack","Chart","Mermaid","Graphviz","Infographic","Table","Progress","Badge","PieChart","Tag"})
      check(names.contains(key), "standard display component");
    const bool markdown = format == StreamFormat::Markdown;
    for (const auto* key : {"Checkbox","Input","Button","Form","SelectItem","Slider","EditableTable"})
      check(names.contains(key) != markdown, "raw-only component advertised in display schema");
    if (markdown) {
      check(!defs.contains("ActionExpression") &&
            defs.at("Col").at("properties").at("type").at("enum").size() == 2 &&
            defs.at("OverviewCardBlock").at("properties").at("action").at("type") == "null" &&
            defs.at("OverviewCardBlock").at("properties").contains("gap"), "preserve card argument positions");
    } else check(names.size() == 89, "82 standard signatures and seven native extensions");
  }
  AgentStreamSession native(AgentProtocol::OpenUIMarkdown);
  auto schema = Value::parse(native.openui_library_schema());
  references(schema,schema.at("$defs"));
  check(!schema.at("properties").contains("Chart") && !schema.at("properties").contains("Button") &&
        native.openui_system_prompt().find("Chart(") == std::string::npos, "native display contract");
}

void transcript_position(StreamFormat format) {
  gUIkits::Box box(nullptr);
  box.set_viewport(340, 160);
  box.load_style_layer(agent_preview_styles());
  auto* viewport = box.create("div");
  box.set_root(viewport);
  AgentTranscriptWindow window(box, *viewport, 1);
  Stream response(format);
  auto publish = [&](std::string_view bytes) {
    check(response.append(bytes) == AgentAppend::Accepted && response.flush() &&
          window.show({response.snapshot()}), "publish partial report");
  };
  auto layout = [&] {
    box.update_time(16);
    box.update();
    window.after_layout();
  };
  auto chart_top = [&] {
    auto* chart = window.find(response.snapshot()->generation(), "plot");
    check(chart && chart->is_effectively_visible(), "visible report chart");
    return chart->absolute_y() - viewport->absolute_y();
  };
  if (format == StreamFormat::Markdown) publish("## 发布进度\n\n~~~openui\n");
  publish("root = Stack([title,flow,plot,note,more])\ntitle = CardHeader(\"站点延迟\",\"最近 20 分钟\")\n"
          "plot = LineChart([\"A\",\"B\",\"C\"],[Series(\"ms\",[42,51,47])],\"linear\",null,\"ms\",280)\n");
  layout();
  check(chart_top() > 0 && viewport->set_scroll_offset(0,chart_top() + 24) &&
        viewport->max_scroll_y() > viewport->scroll_y() + 2, "read inside chart away from tail");
  const float before = viewport->scroll_y();
  publish("flow = Mermaid(\"flowchart LR\\nA[构建] --> B[发布]\")\n");
  publish("\n");
  layout();
  check(viewport->scroll_y() > before + 100 && std::abs(chart_top() + 24) < 1,
        "late diagram above the chart preserves its on-screen position");
  const float narrow = viewport->scroll_y();
  const auto draft = response.snapshot();
  box.set_viewport(820,160);
  layout();
  check(viewport->scroll_y() > narrow + 15 && std::abs(chart_top() + 24) < 1 && response.snapshot() == draft,
        "a paused transcript keeps the chart in place when the diagram grows");
  box.set_viewport(820,1200);
  layout();
  check(!viewport->can_scroll_y(), "temporary fit while streaming");
  publish("note = Badge(\"Ready\")\n");
  layout();
  check(!viewport->can_scroll_y(), "the larger report still fits");
  box.set_viewport(340,160);
  layout();
  check(std::abs(viewport->scroll_y() - narrow) < 1 && std::abs(chart_top() + 24) < 1,
        "preserve reading through a temporary fit and a new record");
  viewport->set_scroll_offset(0,viewport->max_scroll_y());
  const float tail = viewport->scroll_y();
  publish("more = Graphviz(\"digraph G { A -> B }\")\n");
  box.set_viewport(340,130);
  if (format == StreamFormat::Markdown) publish("~~~\n");
  check(response.finish() && window.show({response.snapshot()}), "commit the final report");
  layout();
  check(viewport->scroll_y() > tail + 100 && viewport->scroll_y() == viewport->max_scroll_y(),
        "a pinned reader follows through a simultaneous resize and finish");
  box.set_viewport(340,104);
  layout();
  check(viewport->scroll_y() == viewport->max_scroll_y(), "a pinned transcript follows a height-only resize");
}

void mounted_position(bool outer) {
  gUIkits::Box box(nullptr);
  box.set_viewport(340,160);
  box.load_style_layer(agent_preview_styles());
  auto* viewport = box.create("div");
  viewport->add_class("agent-viewport");
  box.set_root(viewport);
  auto* host = viewport;
  if (outer) {
    auto* intro = box.create("div");
    intro->add_class("agent-label");
    intro->set_text("Report");
    viewport->append(intro);
    host = box.create("div");
    viewport->append(host);
  }
  Stream response(box,*host);
  check(response.set_scroll_viewport(viewport), "bind a mounted stream to its viewport");
  auto layout = [&] {
    box.update_time(16);
    check(!box.update_view(false).rendered, "measure the mounted stream before painting");
    response.after_layout();
    const float y = viewport->scroll_y();
    box.update();
    check(viewport->scroll_y() == y, "paint uses the restored scroll position on the first frame");
  };
  auto publish = [&](std::string_view bytes) {
    check(response.append(bytes) == AgentAppend::Accepted && response.flush(), "publish mounted report");
  };
  auto plot_y = [&] {
    auto* chart = response.preview()->find("plot");
    check(chart && chart->is_effectively_visible(), "mounted chart");
    return chart->absolute_y() - viewport->absolute_y();
  };
  publish("![Map](map)\n\n~~~openui\nroot = Stack([flow,plot,more])\n"
          "plot = LineChart([\"A\",\"B\",\"C\"],[Series(\"ms\",[42,51,47])],\"linear\",null,\"ms\",280)\n");
  if (outer)
    check(response.preview()->set_scroll_options({16,32,true}), "configure an ancestor before the first layout");
  layout();
  check(viewport->max_scroll_y() > 100 && viewport->scroll_y() == viewport->max_scroll_y(),
        "the first overflowing frame starts at the tail");
  check(!outer || host->y() > 0, "outer viewport includes a heading above the message");
  check(viewport->set_scroll_offset(0,viewport->scroll_y() + plot_y() + 24), "scroll into mounted chart");
  const float before = viewport->scroll_y();
  publish("flow = Mermaid(\"flowchart LR\\nA[构建] --> B[发布]\")\n");
  check(response.set_scroll_viewport(viewport) && !response.set_scroll_viewport(box.create("div")) &&
        !response.set_scroll_viewport(response.preview()->find("plot")), "reject unrelated or child viewports");
  check(response.preview()->set_images({{"map", {"map.png", {}, 250, 175}}}), "approve the map before layout");
  layout();
  check(viewport->scroll_y() > before + 200 && std::abs(plot_y() + 24) < 1,
        "coalesced image and diagram updates preserve the visible chart");
  check(response.preview()->set_images({}), "remove the image without appending data");
  layout();
  check(viewport->scroll_y() < before + 200 && std::abs(plot_y() + 24) < 1,
        "a standalone image update also preserves the chart");
  viewport->set_scroll_offset(0,viewport->max_scroll_y());
  const float tail = viewport->scroll_y();
  publish("more = Graphviz(\"digraph G { A -> B -> C }\")\n");
  check(response.append("~~~\n") == AgentAppend::Accepted && response.finish(), "finish a mounted report");
  layout();
  check(viewport->scroll_y() > tail + 100 && viewport->scroll_y() == viewport->max_scroll_y(),
        "returning to the tail resumes following through finish");
  box.set_viewport(340,100);
  layout();
  check(viewport->scroll_y() == viewport->max_scroll_y(), "stay at the bottom after shortening the viewport");
  viewport->set_scroll_offset(0,viewport->scroll_y() + plot_y() + 24);
  layout();
  const float narrow = viewport->scroll_y();
  box.set_viewport(820,160);
  layout();
  check(viewport->scroll_y() > narrow + 15 && std::abs(plot_y() + 24) < 1,
        "a completed mounted response tracks width changes without another flush");
  box.set_viewport(820,1200);
  layout();
  check(!viewport->can_scroll_y(), "a tall viewport fits the complete report");
  check(response.preview()->set_images({{"map", {"map.png", {}, 250, 175}}}), "load a map while the report fits");
  layout();
  check(!viewport->can_scroll_y(), "the map fits too");
  box.set_viewport(340,160);
  layout();
  check(std::abs(plot_y() + 24) < 1, "restore the reading point after a temporary fit");
  viewport->set_scroll_offset(0,50);
  response.after_layout();
  check(viewport->scroll_y() == 50, "consume a pending position only once");
}

void wrapped_prose(std::string_view component, bool named = false) {
  using namespace gUIkits;
  Box box(nullptr);
  box.set_viewport(256,108);
  box.load_style_layer(agent_preview_styles());
  auto* host = box.create("div");
  host->add_class("agent-viewport");
  box.set_root(host);
  Stream response(box,*host);
  check(response.set_scroll_viewport(host), "bind prose viewport");
  const bool plain = component == "TextContent";
  std::string body = plain ? "" : "**Report** ";
  for (int i = 0; i < 60; ++i)
    body += "Office" + std::to_string(i) + " 区域 👩🏽‍💻🇸🇬   ";
  if (!component.empty()) {
    const auto prefix = named ? "~~~openui\nroot = Stack([report])\nreport = " : "~~~openui\nroot = ";
    body = prefix + std::string(component) + "(\"" + body + "\")\n~~~";
  }
  check(response.append(body + "\n\n") == AgentAppend::Accepted && response.flush(), "publish long prose");
  auto layout = [&](int width) {
    box.set_viewport(width,108);
    box.update_time(16);
    box.update_view(false);
    response.after_layout();
    box.update();
  };
  auto text = [&] {
    auto* root = named ? response.preview()->find("report") : host->child_at(0);
    check(root && (plain || (root->child_count() && root->child_at(0)->child_count() == 2)),
          "find text after the strong run");
    return plain ? root : root->child_at(0)->child_at(1);
  };
  auto lines = [&] {
    auto* leaf = text();
    return layout_text_block(&leaf->computed_style(),leaf->text(),0,0,leaf->width(),leaf->height(),{});
  };
  layout(256);
  const auto narrow = lines();
  size_t row = 10;
  while (row < narrow.lines.size() && narrow.lines[row].text.find("Office") != 0) ++row;
  check(row < narrow.lines.size()/2, "choose a numbered site in the middle of the paragraph");
  const auto& start = narrow.lines[row].text;
  const auto word = start.substr(0,start.find(' ')) + " ";
  const float y = text()->absolute_y() + host->scroll_y() + row*narrow.line_height + 5;
  check(host->set_scroll_offset(0,y), "read partway down a wrapped line");
  layout(256);
  layout(617);
  const auto wide = lines();
  size_t next = 0;
  while (next < wide.lines.size() && wide.lines[next].text.find(word) == std::string::npos) ++next;
  check(next < row && next < wide.lines.size() && wide.lines[next].text.find(word) > 0 &&
        std::abs(text()->absolute_y() + next*wide.line_height + 5) < 1,
        "the first word stays on the top line when the paragraph rewraps");
  check(response.append("Additional readings.\n") == AgentAppend::Accepted && response.finish(),
        "finish while reading a wider line");
  layout(617);
  layout(256);
  check(std::abs(host->scroll_y() - y) < 1, "the same word survives a publication and a round trip");
  layout(617);
  const float moved = host->scroll_y() + wide.line_height * 2;
  check(host->set_scroll_offset(0,moved), "choose a later line after reflow");
  layout(617);
  layout(256);
  layout(617);
  check(std::abs(host->scroll_y() - moved) < 1, "scrolling replaces the old reading position");
}

void transcript_emoji_lines() {
  using namespace gUIkits;
  Box box(nullptr);
  box.load_style_layer(agent_preview_styles());
  auto* host = box.create("div");
  box.set_root(host);
  AgentTranscriptWindow window(box,*host,1);
  Stream stream;
  auto layout = [&](int width) {
    box.set_viewport(width,96);
    box.update_time(16);
    box.update_view(false);
    window.after_layout();
    box.update();
  };
  auto leaf = [&] {
    auto* e = window.message(stream.snapshot()->generation());
    while (e && e->child_count()) e = e->child_at(0);
    check(e && !e->text().empty(), "mounted transcript text");
    return e;
  };
  auto rows = [&] {
    const auto* e = leaf();
    return layout_text_block(&e->computed_style(),e->text(),0,0,e->width(),e->height(),{});
  };
  std::string paragraph;
  for (int i = 0; i < 176; ++i) paragraph += "👩🏽‍💻🇸🇬👍🏾";
  check(stream.append(paragraph) == AgentAppend::Accepted && stream.flush() &&
        window.show({stream.snapshot()}), "publish one open emoji paragraph");
  layout(231);
  const auto narrow = rows();
  check(narrow.lines.size() > 20 && leaf()->text() == paragraph, "repeated Unicode clusters wrap");
  size_t prefix = 0;
  for (size_t i = 0; i < 7; ++i) prefix += narrow.lines[i].text.size();
  const auto start = leaf()->absolute_y() + host->scroll_y() + 7*narrow.line_height;
  check(host->set_scroll_offset(0,start), "read at an exact line boundary");
  layout(231);
  // Introducing emphasis turns the paragraph's own text into a child span.
  check(stream.append(" **Done**\n") == AgentAppend::Accepted && stream.finish() &&
        window.show({stream.snapshot()}), "complete the same paragraph with an inline run");
  layout(526);
  const auto wide = rows();
  size_t next = 0;
  while (next < wide.lines.size() && prefix >= wide.lines[next].text.size()) {
    prefix -= wide.lines[next].text.size();
    ++next;
  }
  check(next < 7 && next < wide.lines.size() &&
        std::abs(leaf()->absolute_y() + next*wide.line_height) < 1,
        "follow the original repeated cluster through a resize and an inline projection change");
  layout(231);
  check(std::abs(host->scroll_y() - start) < 1, "restore an exact emoji line boundary");
}

void patch_position() {
  gUIkits::Box box(nullptr);
  box.set_viewport(340,160);
  box.load_style_layer(agent_preview_styles());
  auto* host = box.create("div");
  host->add_class("agent-viewport");
  box.set_root(host);
  Stream response(box,*host,StreamFormat::OpenUI);
  auto& preview = *response.preview();
  check(preview.set_scroll_viewport(host) &&
        response.append("root = Stack([flow,plot])\nflow = Mermaid(\"flowchart LR\\nA --> B\")\n"
                        "plot = LineChart([\"A\",\"B\"],[Series(\"ms\",[42,47])],\"linear\",null,\"ms\",280)") ==
            AgentAppend::Accepted && response.finish(), "finish a scrollable interactive report");
  auto layout = [&] {
    box.update_time(16);
    box.update();
    preview.after_layout();
  };
  layout();
  auto* plot = preview.find("plot");
  check(plot && host->set_scroll_offset(0,host->scroll_y() + plot->absolute_y() + 10),
        "read a plot before a patch");
  const float before = host->scroll_y();
  OpenUIPatch edit(response.snapshot());
  check(edit.append(0,"flow = Graphviz(\"digraph G { A -> B -> C -> D -> E }\")") == AgentAppend::Accepted &&
        preview.finish_openui_patch(edit), "replace the diagram above the plot");
  layout();
  check(preview.find("plot") == plot && std::abs(plot->absolute_y() + 10) < 1 && host->scroll_y() > before + 100,
        "a revision of a finished program preserves the chart and the reading position");
}

void configured_scrolling(bool history) {
  gUIkits::Box box(nullptr);
  box.set_viewport(340,136);
  box.load_style_layer(agent_preview_styles());
  auto* viewport = box.create("div");
  box.set_root(viewport);
  Stream response = history ? Stream{} : Stream(box,*viewport);
  std::optional<AgentTranscriptWindow> window;
  if (history) window.emplace(box,*viewport,2);
  else viewport->add_class("agent-viewport");
  auto configure = [&](ScrollOptions options) {
    return window ? window->set_scroll_options(options) : response.set_scroll_options(options);
  };
  auto layout = [&] {
    box.update_time(16);
    box.update_view(false);
    if (window) window->after_layout();
    else response.after_layout();
    box.update();
  };
  auto publish = [&](std::string_view source) {
    check(response.append(source) == AgentAppend::Accepted && response.flush() &&
          (!window || window->show({response.snapshot()})), "publish a configured response");
  };
  check(configure({0,32,false}), "configure before binding or showing the first message");
  if (!window) check(response.set_scroll_viewport(viewport), "bind configured preview");
  publish("![Map](map)\n\n~~~openui\nroot = Stack([flow,plot])\n"
          "flow = Mermaid(\"flowchart LR\\nA[构建] --> B[发布]\")\n"
          "plot = LineChart([\"A\",\"B\"],[Series(\"ms\",[42,47])],\"linear\",null,\"ms\",280)\n~~~\n\n");
  layout();
  const auto id = response.snapshot()->generation();
  auto plot_y = [&] {
    auto* plot = window ? window->find(id,"plot") : response.preview()->find("plot");
    check(plot != nullptr, "configured chart mounted");
    return plot->absolute_y() - viewport->absolute_y();
  };
  check(viewport->scroll_y() == 0 && viewport->set_scroll_offset(0,plot_y() + 2),
        "disabled following starts at the top");
  layout();
  check(configure({16,32,false}), "change the reading inset");
  layout();
  check(std::abs(plot_y() - 14) < 1, "move the current reading point below the overlay once");
  const auto inf = std::numeric_limits<float>::infinity();
  const auto nan = std::numeric_limits<float>::quiet_NaN();
  check(!configure({-1,0,true}) && !configure({0,-1,true}) && !configure({inf,0,true}) &&
        !configure({0,nan,true}), "reject invalid distances without changing the current policy");
  const ImageMap map{{"map", {"map.png", {}, 250, 175}}};
  check(window ? window->set_images(id,map) : response.preview()->set_images(map),
        "load a map above the reading point");
  constexpr auto section = "~~~text\n1\n2\n3\n4\n5\n6\n7\n8\n~~~\n\n";
  publish(section);
  layout();
  box.set_viewport(820,136);
  layout();
  check(std::abs(plot_y() - 14) < 1, "sample under the overlay when the diagram reflows");
  box.set_viewport(820,1200);
  layout();
  check(!viewport->can_scroll_y() && configure({16,8,true}), "change policy while the report fits");
  layout();
  box.set_viewport(820,136);
  layout();
  check(std::abs(plot_y() - 14) < 1, "a policy change preserves the temporarily hidden reading point");
  for (int i = 0; i < 3; ++i) {
    check(configure({16,32,false}), "repeat the same policy");
    publish(section);
    layout();
    check(std::abs(plot_y() - 14) < 1, "an inset never accumulates across publications");
  }
  auto grow = [&](float distance, bool pinned) {
    viewport->set_scroll_offset(0,viewport->max_scroll_y() - distance);
    const float before = viewport->scroll_y();
    publish(section);
    layout();
    check(viewport->max_scroll_y() > before + 100 &&
          std::abs(viewport->scroll_y() - (pinned ? viewport->max_scroll_y() : before)) < 1,
          pinned ? "follow within the configured threshold" : "keep reading outside the follow policy");
  };
  grow(0,false);
  check(configure({16,32,true}), "enable following");
  layout();
  grow(33,false);
  grow(32,true);
  check(configure({16,0,true}), "follow only at the exact end");
  layout();
  grow(1,false);
  grow(0,true);
  const float before = viewport->scroll_y();
  publish(section);
  check(configure({16,0,false}), "disable a pending automatic jump");
  layout();
  check(viewport->scroll_y() == before, "a disabled pending jump leaves the viewport in place");
  check(configure({}), "reset scroll policy");
  layout();
  grow(3,false);
  grow(2,true);
  viewport->set_scroll_offset(0,400);
  check(configure({500,32,false}), "configure a toolbar taller than this viewport");
  layout();
  check(std::abs(viewport->scroll_y() - (400 - viewport->height() + 1)) < 1,
        "clamp the reading point inside the viewport");
  check(configure({16,32,false}) && viewport->set_scroll_offset(0,80),
        "scroll after requesting a policy change");
  layout();
  check(viewport->scroll_y() == 80, "user navigation overrides a scheduled inset change");
}

void host_scrolling() {
  gUIkits::Box box(nullptr);
  box.set_viewport(340,130);
  box.load_style_layer(agent_preview_styles());
  auto* host = box.create("div");
  host->add_class("agent-viewport");
  box.set_root(host);
  Stream response(box,*host);
  auto append = [&] {
    check(response.append("~~~text\n1\n2\n3\n4\n5\n6\n7\n8\n~~~\n\n") == AgentAppend::Accepted &&
          response.flush(), "append a tall section");
  };
  auto layout = [&] {
    box.update_time(16);
    box.update();
    response.after_layout();
  };
  append();
  layout();
  check(host->max_scroll_y() > 0 && host->scroll_y() == 0, "the application owns scrolling by default");
  host->set_scroll_offset(0,host->max_scroll_y());
  check(response.set_scroll_viewport(host), "enable following between publications");
  append();
  host->set_scroll_offset(0,17);
  layout();
  check(host->scroll_y() == 17, "a newer host scroll takes priority over a pending tail");
  host->set_scroll_offset(0,host->max_scroll_y());
  const float previous = host->scroll_y();
  append();
  check(response.set_scroll_viewport(nullptr), "release scroll control before layout");
  layout();
  check(host->scroll_y() == previous && host->max_scroll_y() > previous, "unbinding drops pending follow");
  host->set_scroll_offset(0,host->max_scroll_y());
  const float last = host->scroll_y();
  box.set_viewport(340,90);
  layout();
  check(host->scroll_y() == last && host->max_scroll_y() > last, "unbound streams never follow a resize");
}

void mounted() {
  gUIkits::Box box(nullptr);
  box.set_viewport(320,860);
  box.load_style_layer(agent_preview_styles());
  auto* host = box.create("div","message");
  box.set_root(host);
  auto layout = [&] {
    box.update_time(16);
    box.update();
  };
  {
    Stream response(box,*host);
    auto* view = response.preview();
    check(view && &view->stream() == &response.session(), "one mounted session");
    check(response.append("## 发布进度\n\n~~~openui\nroot = Stack([meter,table,chart])\n"
                          "meter = Progress(@Avg(rows.value),\"平均进度\")\n"
                          "table = Table([Col(\"区域\",rows.name),Col(\"进度\",rows.value,\"number\")])\n"
                          "chart = Chart({geo:{map:\"china\"},series:[{type:\"scatter\",coordinateSystem:\"geo\",data:rows}]})\n"
                          "rows = [{name:\"四川\",value:64},") == AgentAppend::Accepted && response.flush(),
          "mounted draft");
    layout();
    auto* table = view->find("table");
    auto* meter = view->find("meter");
    auto* chart = view->find("chart");
    check(table && table->widget_as<gUIkits::TableWidget>() && meter &&
          meter->widget_as<gUIkits::ProgressBarWidget>() &&
          meter->widget_as<gUIkits::ProgressBarWidget>()->value() == 64 && chart && chart->width() > 0,
          "native controls before finish");
    check(response.append("{name:\"北京\",value:100}]\n~~~\n\nDone 🇨🇳") == AgentAppend::Accepted &&
          response.finish(), "finish also publishes");
    layout();
    check(table == view->find("table") && meter == view->find("meter") && chart == view->find("chart") &&
          meter->widget_as<gUIkits::ProgressBarWidget>()->value() == 82 &&
          response.snapshot()->find("table")->rows.size() == 2, "retain native views across the final frame");
  }
  {
    Stream response(box,*host);
    check(response.append("~~~openui\nroot = Stack([x])\nx = Badge(\"Loading\")\n") == AgentAppend::Accepted &&
          response.flush() && response.preview()->find("x"), "mount the next generation");
    response.cancel();
    check(!response.preview()->find("x") && response.snapshot()->cancelled(), "cancel removes provisional view");
  }
  {
    Stream response(box,*host,StreamFormat::OpenUI);
    check(response.append("root = Stack([flag])\n$enabled = true\nflag = Checkbox(\"Enabled\",$enabled)") ==
          AgentAppend::Accepted && response.finish(), "mounted program");
    layout();
    auto* field = response.preview()->find("flag");
    check(field && field->widget_as<gUIkits::CheckboxWidget>(), "native interactive field");
  }
  {
    Stream response(box,*host,StreamFormat::OpenUI);
    auto feed = [&](const char* bytes) {
      check(response.append(bytes) == AgentAppend::Accepted && response.flush(), "stream diagram prefix");
      layout();
    };
    feed("root = Stack([g])\ng = Graphviz(\"digraph G {\\nA -> B;\\nB ->");
    auto* graph = response.preview()->find("g");
    auto state = [&](const char* name) {
      return graph && graph == response.preview()->find("g") && graph->attribute("data-chart-state") &&
             *graph->attribute("data-chart-state") == name;
    };
    check(state("ready"), "display one edge in an open graph");
    auto count = [&] {
      gUIkits::RenderCommandList paint(box.renderer_capabilities());
      graph->widget->emit_render_commands(*graph,paint);
      return paint.commands().size();
    };
    const auto first = count();
    feed("\\n");
    check(first > 6 && state("updating") && count() == first && !graph->attribute("title"),
          "retain the last valid drawing across a multiline edge");
    feed("C;\\n");
    check(state("updating") && count() > first, "extend the mounted drawing");
    feed("\")");
    check(state("error") && graph->attribute("title"), "final graph must supply its own brace");
    response.cancel();
    check(!response.preview()->find("g"), "cancel withdraws the uncommitted graph");
  }
  {
    Stream response(box,*host);
    auto* view = response.preview();
    auto feed = [&](std::string_view bytes) {
      check(response.append(bytes) == AgentAppend::Accepted && response.flush(), "stream Markdown panels");
      layout();
    };
    feed("## Build\n\n~~~openui\nroot = Stack([summary,views,sites])\n"
         "views = Tabs([TabItem(\"data\",\"Data\",[status]),TabItem(\"flow\",\"Flow\",[graph])])\n"
         "graph = Mermaid(\"flowchart LR\\nA --> B\\nB -->");
    auto* nav = view->find("views");
    auto* graph = view->find("graph");
    auto* tabs = nav ? nav->widget_as<gUIkits::TabsWidget>() : nullptr;
    check(tabs && graph && !response.snapshot()->openui() && response.snapshot()->find("graph")->diagram_draft,
          "display diagram draft in Markdown tabs");
    tabs->set_active_id("flow");
    auto selected = [&] {
      return nav == view->find("views") && graph == view->find("graph") &&
             tabs->active_id() == "flow" && graph->is_effectively_visible();
    };
    feed(" C\")\nstatus = Badge(\"OK\")\n");
    check(selected(), "keep selected diagram as the other page arrives");
    feed("summary = Progress(75,\"Build\")\n");
    check(view->find("summary") && selected(), "keep selected diagram after inserting an earlier sibling");
    feed("sites = Table([Col(\"Site\",[\"Tokyo\"])])\n~~~\n\nDetails\n\n"
         "~~~openui\nroot = Stack([draft])\ndraft = Badge(\"Wait\")\n");
    check(view->find("sites") && view->find("draft") && selected(), "navigate while streaming a second block");
    response.cancel();
    layout();
    check(!view->find("draft") && selected(), "cancelling keeps navigation in a committed block");
  }
  for (auto format : {StreamFormat::Markdown,StreamFormat::OpenUI,StreamFormat::OpenUIMessage}) {
    Stream response(box,*host,format);
    std::string prefix = format == StreamFormat::Markdown ? "~~~openui\n" :
                         format == StreamFormat::OpenUIMessage ? "]]>openui:content\n" : "";
    check(response.append(prefix + "root = Stack([nav])\nnav = Tabs([a,b])\n"
                                   "b = TabItem(\"b\",\"Preview\",[chart])\n") == AgentAppend::Accepted &&
          response.flush(), "pending chart in a named page");
    layout();
    auto* waiting = box.query_selector(".agent-waiting");
    check(waiting && waiting->is_effectively_visible() && response.preview()->find("nav") &&
          response.snapshot()->requests.empty(), "inert native placeholder");
    response.cancel();
    layout();
    check(response.snapshot()->cancelled() && !box.query_selector(".agent-waiting"),
          "cancel stops waiting for unresolved content");
  }
  {
    Stream response(box,*host);
    check(response.append("~~~openui\nroot = Stack([nav])\n"
                          "nav = Accordion([missing,AccordionItem(\"a\",\"Ready\",[ok])])\n"
                          "ok = Label(\"Available\")\n") == AgentAppend::Accepted &&
          response.flush() && response.preview()->find("ok"), "show resolved siblings before close");
    check(response.append("~~~\n") == AgentAppend::Accepted && response.finish(), "close partial panel list");
    layout();
    const auto page = response.snapshot();
    check(page->openui_diagnostics.size() == 1 && page->openui_diagnostics[0].code == "unresolved" &&
          page->find("nav") && page->find("nav")->panels.size() == 1 && response.preview()->find("ok") &&
          !box.query_selector(".agent-waiting"), "report a missing page on close and retain its sibling");
  }
  {
    Stream response(box,*host);
    const std::string source = "~~~openui\nroot = Stack([sites])\n"
        "sites = Tabs(@Each(rows,\"s\",TabItem(s.id,s.name,[Mermaid(s.flow)])))\nrows = [\n"
        "{id:\"a\",name:\"构建\",flow:\"flowchart LR\\nA --> B\"},\n"
        "{id:\"b\",name:\"发布\",flow:\"flowchart LR\\nX --> Y\"}]\n~~~\n";
    gUIkits::TabsWidget* tabs = nullptr;
    size_t pages = 0;
    for (char byte : source) {
      check(response.append(std::string_view(&byte,1)) == AgentAppend::Accepted && response.flush(),
            "stream generated Mermaid pages one byte at a time");
      const auto* group = response.snapshot()->find("sites");
      if (!group || group->panels.size() == pages) continue;
      layout();
      auto* widget = response.preview()->find("sites")->widget_as<gUIkits::TabsWidget>();
      ++pages;
      check(widget && (!tabs || tabs == widget) && group->panels.size() == pages &&
            widget->tabs().size() == pages && !box.query_selector(".agent-waiting"),
            "publish generated pages at record boundaries");
      tabs = widget;
    }
    check(pages == 2 && response.finish() && response.snapshot()->diagnostics.empty() &&
          response.snapshot()->requests.empty(), "complete Markdown row templates");
    tabs->set_active_id("b");
    layout();
    auto plots = box.query_selector_all(".agent-diagram");
    check(plots.size() == 2 && !plots[0]->is_effectively_visible() && plots[1]->is_effectively_visible() &&
          plots[1]->attribute("data-chart-state") && *plots[1]->attribute("data-chart-state") == "completed",
          "switch to the second gCharts scene");
  }
  float fence_height = 0;
  {
    Stream response(box,*host);
    check(response.append("~~~mermaid\nflowchart LR\nA[构建] --> B[发布]\n") == AgentAppend::Accepted &&
          response.flush(), "preview a Markdown diagram");
    layout();
    auto* draft = box.query_selector(".md-chart-block");
    check(draft && draft->height() >= 96 && draft->height() < 240, "fit a single-row fenced diagram");
    fence_height = draft->height();
    check(response.append("~~~\n\n~~~dot\ndigraph G {\nA -> B -> C\n") == AgentAppend::Accepted &&
          response.flush(), "preview a DOT chain before receiving the closing brace");
    layout();
    auto* chain = box.query_selector(".lang-dot");
    check(chain && chain->attribute("data-chart-state") && *chain->attribute("data-chart-state") == "ready",
          "the first two links render in a draft");
    check(response.append(" -> D -> E;\n}\n~~~\n") ==
          AgentAppend::Accepted && response.finish(), "finish a short and a tall diagram");
    layout();
    auto fences = box.query_selector_all(".md-chart-block");
    check(fences.size() == 2 && std::abs(fences[0]->height() - fence_height) < 1 &&
          fences[1]->height() > fence_height + 40 && fences[1]->height() <= 360,
          "retain the preview height and bound the tall DOT fence");
    box.set_viewport(820,860);
    layout();
    check(fences[0]->height() > fence_height && fences[0]->height() < 240 && fences[1]->height() <= 360,
          "resize previously closed fences within the drawing scale and height limits");
    box.set_viewport(320,860);
    layout();
  }
  {
    Stream response(box,*host,StreamFormat::OpenUI);
    check(response.append("root = Stack([flow,status])\nflow = Mermaid(\"flowchart LR\\nA[构建] --> B[发布]\")\n"
                          "status = Badge(\"ok\")") == AgentAppend::Accepted && response.finish(), "mount diagram");
    layout();
    auto* flow = response.preview()->find("flow");
    auto* status = response.preview()->find("status");
    auto has = [&](const char* name, const char* value) {
      return flow && flow->attribute(name) && *flow->attribute(name) == value;
    };
    check(status && has("data-chart-state","completed") && has("data-diagram-language","mermaid"),
          "render a Chinese flowchart");
    const float compact = flow->height();
    check(std::abs(compact - fence_height) < 1, "OpenUI and Markdown fit the same recorded flowchart");
    gUIkits::RenderCommandList drawing(box.renderer_capabilities());
    flow->widget->emit_render_commands(*flow,drawing);
    check(drawing.commands().size() > 6, "record diagram geometry");
    for (const auto& cmd : drawing.commands())
      if (const auto* alpha = std::get_if<gUIkits::SetGlobalAlphaCommand>(&cmd))
        check(alpha->alpha > .05f, "static diagram must not freeze at the first frame of a fade");
    auto patch = [&](const char* source) {
      check(response.session().apply_openui_patch(*response.snapshot(),source) && response.flush(),
            "publish a diagram edit");
      layout();
      check(flow == response.preview()->find("flow") && status == response.preview()->find("status"),
            "retain diagram and sibling views");
    };
    patch("flow = Mermaid(\"flowchart TD\\nA --> B\\nB --> C\\nC --> D\\nD --> E\")");
    check(flow->height() > compact + 40 && flow->height() <= 360 && status->y() >= flow->height(),
          "a tall diagram grows within the preview height limit and pushes the next control down");
    patch("flow = Mermaid(\"unknownDiagram\")");
    check(has("data-chart-state","error") && flow->attribute("title"), "report diagram error in place");
    check(flow->height() == 96, "a diagram error releases the previous drawing's height");
    patch("flow = Graphviz(\"digraph G { A -> B -> C; }\")");
    check(has("data-chart-state","completed") && has("data-diagram-language","dot") &&
          !flow->attribute("title"), "clear error after changing diagram language");
    patch("flow = Infographic(\"infographic chart-bar-plain-text\\ndata\\n  title Checks\\n  items\\n"
          "    - label Passed\\n      value 8\\n    - label Failed\\n      value 2\")");
    check(has("data-chart-state","completed") && has("data-diagram-language","infographic"),
          "render an infographic with a delegated gCharts plot");
    const float narrow = flow->height();
    box.set_viewport(820,860);
    layout();
    check(narrow >= 96 && flow->height() > narrow && flow->height() <= 360,
          "recorded infographics fit a changed viewport without another publication");
    gUIkits::RenderCommandList bars(box.renderer_capabilities());
    flow->widget->emit_render_commands(*flow,bars);
    int passed = 0, failed = 0;
    for (const auto& cmd : bars.commands()) {
      if (const auto* label = std::get_if<gUIkits::DrawTextCommand>(&cmd)) {
        if (label->text == "Passed") ++passed;
        if (label->text == "Failed") ++failed;
      }
    }
    check(passed == 1 && failed == 1, "display each category once without a second legend");
  }
}
} // namespace

int main() try {
  descriptions();
  transcript_position(StreamFormat::OpenUI);
  transcript_position(StreamFormat::Markdown);
  mounted_position(false);
  mounted_position(true);
  wrapped_prose("");
  wrapped_prose("MarkDownRenderer");
  wrapped_prose("TextContent");
  wrapped_prose("MarkDownRenderer",true);
  wrapped_prose("TextContent",true);
  transcript_emoji_lines();
  patch_position();
  configured_scrolling(false);
  configured_scrolling(true);
  host_scrolling();
  mounted();
  std::cout << "Mounted streaming Markdown and OpenUI passed\n";
} catch (const std::exception& e) {
  std::cerr << e.what() << '\n';
  return 1;
}
