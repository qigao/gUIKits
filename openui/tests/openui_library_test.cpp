#include <openui/streaming.h>
#include <gUIkits/components/accordion_widget.h>
#include <gUIkits/components/button_widget.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/components/datepicker_widget.h>
#include <gUIkits/components/radio_widget.h>
#include <gUIkits/components/select_widget.h>
#include <gUIkits/components/slider_widget.h>
#include <gUIkits/components/spinner_widget.h>
#include <gUIkits/components/switch_widget.h>
#include <gUIkits/components/table_widget.h>
#include <gUIkits/components/tabs_widget.h>
#include <gUIkits/components/textarea_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/event.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
using namespace openui;
using namespace gUIkits;
using Value = JsonValue;
constexpr auto library = OpenUILibrary::ReactUI;

void check(bool ok, const std::string& what) {
  if (!ok) throw std::runtime_error(what);
}

const AgentControl& get(const AgentSnapshot& model, const std::string& key) {
  auto* result = model.find(key);
  check(result != nullptr, "Missing control " + key);
  return *result;
}

void append(AgentStreamSession& s, std::string_view bytes) {
  check(s.append(s.source().size(), bytes) == AgentAppend::Accepted && s.flush(), "append program");
}

void seal(AgentStreamSession& s) {
  check(s.finish(), "finish");
  auto model = s.snapshot();
  check(model->blocks.size() == 1 && model->blocks.front().creates,
        model->blocks.empty() ? "missing root" : "no component: " + model->blocks.front().error);
  check(model->diagnostics.empty(), model->diagnostics.empty() ? "" : model->diagnostics.front());
}

void load(AgentStreamSession& s, std::string_view bytes) {
  check(s.set_openui_library(library), "select React UI signatures");
  append(s, bytes);
  seal(s);
}

Value report(const AgentSnapshot& model) {
  auto chart = Value::parse(get(model, "trend").text);
  auto out = Value::object();
  out["labels"] = chart.at("xAxis").at("data");
  out["values"] = chart.at("series")[0].at("data");
  for (const auto* key : {"total", "average"}) {
    const auto& card = get(model, key);
    out[key] = model.controls.at(card.children.at(1))->text;
  }
  out["columns"] = Value::array();
  out["rows"] = Value::array();
  if (auto* table = model.find("table")) {
    for (const auto& col : table->columns) out["columns"].push_back(col);
    for (const auto& row : table->rows) {
      auto cells = Value::array();
      for (const auto& v : row) cells.push_back(v);
      out["rows"].push_back(std::move(cells));
    }
  } else out["empty"] = get(model, "results").text;
  return out;
}

void fixture(const std::string& source) {
  AgentStreamSession s(AgentProtocol::OpenUI);
  check(s.openui_library() == OpenUILibrary::Native && s.set_openui_library(library) &&
        s.openui_library_schema() == openui_schema(library) && s.openui_system_prompt() == openui_prompt(library) &&
        s.openui_system_prompt(true).find("Series(") != std::string::npos, "library configuration");
  bool partial = false;
  size_t records = 0;
  for (size_t i = 0; i < source.size(); ++i) {
    append(s, std::string_view(source).substr(i, 1));
    check(s.snapshot()->requests.empty() && !s.snapshot()->pending_effect, "inert partial report");
    if (s.snapshot()->find("heading") && !s.snapshot()->find("trend")) partial = true;
    if (auto* table = s.snapshot()->find("table")) {
      if (table->rows.size() != records) {
        auto frame = report(*s.snapshot());
        ++records;
        check(table->rows.size() == records && frame.at("labels").size() == records &&
              frame.at("values").size() == records && frame.at("total") == std::to_string(records),
              "sample rows project atomically " + std::to_string(records));
      }
    }
  }
  check(partial && records == 6 && !s.set_openui_library(OpenUILibrary::Native), "stable library during stream");
  seal(s);
  auto initial = s.snapshot();
  check(get(*initial, "heading").text == "Service latency\nSingapore 🇸🇬" &&
        get(*initial, "controls").kind == AgentKind::Row && get(*initial, "search").binding == "$search" &&
        get(*initial, "order").items.at(1).key == "ms" &&
        get(*initial, "table").rows.at(0).at(0) == "10:05", "initial report");
  check(s.edit_openui_fields(*initial, {{"search", std::string("api")}, {"order", std::string("ms")}}),
        "edit filters");
  auto filtered = s.snapshot();
  auto projected = report(*filtered);
  check(projected.at("total") == "3" && projected.at("average") == "88.7 ms" &&
        projected.at("rows")[0][1] == "api" && projected.at("values")[0].get<int>() == 156 &&
        projected.at("labels")[2] == "10:00" && get(*initial,"table").rows.size() == 6,
        "synchronized chart and columns");
  check(s.apply_openui_patch(*filtered, "heading = CardHeader(\"Updated\")") &&
        get(*s.snapshot(),"heading").text == "Updated" && report(*s.snapshot()).dump() == projected.dump(),
        "patch keeps current report state");
  auto archive = s.save_openui_message(*s.snapshot());
  AgentStreamSession copy(AgentProtocol::OpenUI);
  check(archive && copy.set_openui_library(library) && copy.restore_openui_message(*archive) &&
        report(*copy.snapshot()).dump() == projected.dump(), "restore report");
  check(copy.set_openui_state(*copy.snapshot(), "$search", R"("unknown")") &&
        report(*copy.snapshot()).at("empty") == "No matching samples", "empty result");
}

struct Preview {
  Box box{nullptr};
  Element* host = box.create("div");
  AgentPreview view{box, *host, AgentProtocol::OpenUI};
  AgentStreamSession& s = view.stream();
  Preview() {
    box.set_viewport(800, 1000);
    box.set_root(host);
    box.load_style_layer(agent_preview_styles());
    check(s.set_openui_library(library), "preview configuration");
  }
  void frame() {
    check(view.flush(), "project report");
    box.update_time(300);
    box.update();
  }
  void chart(const std::string& key) {
    auto* element = view.find(key);
    check(element && element->attribute("data-chart-state") &&
          *element->attribute("data-chart-state") == "completed", "native chart " + key);
  }
};

void interactive(const std::string& source) {
  Preview ui;
  append(ui.s, source);
  ui.frame();
  auto* field = ui.view.find("search")->widget_as<InputWidget>();
  auto* order = ui.view.find("order")->widget_as<SelectWidget>();
  check(field->is_disabled() && order->is_disabled(), "lock input while streaming");
  seal(ui.s);
  ui.frame();
  ui.chart("trend");
  auto* table = ui.view.find("table")->widget_as<TableWidget>();
  check(!field->is_disabled() && !order->is_disabled() && table, "native widgets");
  ui.box.set_focus(ui.view.find("search"));
  auto typing = Event::text_input("api");
  ui.box.dispatch_event(typing);
  order->set_selected_index(1);
  ui.frame();
  check(ui.view.find("table")->widget_as<TableWidget>() == table &&
        ui.box.focused_element() == ui.view.find("search") &&
        get(*ui.s.snapshot(),"table").rows.at(0).at(2) == "156", "edit rendered report");
  ui.chart("trend");
}

void charts() {
  for (const auto* kind : {"LineChart","AreaChart","BarChart","HorizontalBarChart","RadarChart",
                            "PieChart","RadialChart","SingleStackedBarChart","ScatterChart"}) {
    Preview ui;
    const std::string type(kind);
    auto args = type == "ScatterChart" ? R"([ScatterSeries("A",[Point(1,2),Point(2,4,5)])])" :
        type == "PieChart" || type == "RadialChart" || type == "SingleStackedBarChart" ?
          R"(["A","B","C"],[1,2,3])" : R"(["A","B","C"],[Series("first",[1,2,3])])";
    append(ui.s, "root = Stack([plot])\nplot = " + type + "(" + args + ")\n");
    seal(ui.s);
    ui.frame();
    ui.chart("plot");
  }
  AgentStreamSession s(AgentProtocol::OpenUI);
  load(s, R"(root = Stack([plot, table])
plot = LineChart(["Date","Visits"], rows, "natural")
table = Table([Col("Name",["a","b"]),Col("Status",@Each([1],"n",Tag("OK")))])
rows = Query("stats",{},[["today",2]])
)");
  auto batch = s.poll_openui_queries();
  check(batch.size() == 1 && s.complete_openui_query(batch[0], R"([["A",null],["B",3]])") &&
        get(*s.snapshot(),"table").rows.at(1).at(1).empty(), "query and padded columns");
  auto option = Value::parse(get(*s.snapshot(),"plot").text);
  check(option.at("series")[0].at("data")[0].is_null() && option.at("series")[0].at("smooth").get<bool>() &&
        option.at("xAxis").at("data")[1] == "B", "query table converted to chart");
  auto before = s.snapshot();
  check(!s.apply_openui_patch(*before, R"(plot = LineChart(["x"],[Series("A",[1,2])]))") &&
        before == s.snapshot(), "reject mismatched chart");
}

Value chart_points(const AgentSnapshot& page) {
  const auto& control = get(page,"plot");
  const auto option = Value::parse(control.text);
  const auto& series = option.at("series");
  const auto& name = control.openui_info->component;
  auto data = Value::array();
  if (name == "PieChart" || name == "RadialChart") {
    for (const auto& item : series[0].at("data").as_array()) data.push_back(item.at("value"));
  } else if (name == "SingleStackedBarChart") {
    for (const auto& item : series.as_array()) data.push_back(item.at("data")[0]);
  } else if (name == "RadarChart") {
    for (const auto& item : series[0].at("data").as_array()) data.push_back(item.at("value"));
  } else {
    for (const auto& item : series.as_array()) data.push_back(item.at("data"));
  }
  return data;
}

Value inline_frames(const Value& cases, bool native_chart = false) {
  auto frames = Value::array();
  for (const auto& chunks : cases.as_array()) {
    AgentStreamSession session(AgentProtocol::OpenUI);
    check(session.set_openui_library(library), "select inline data profile");
    if (native_chart) check(session.register_openui_native_component("Chart"), "add inline plot");
    auto read_frame = [&] {
      const auto& page = *session.snapshot();
      check(page.requests.empty() && !page.pending_effect && page.diagnostics.empty(), "inert data frame");
      const auto& control = get(page,"plot");
      if (native_chart) return Value::parse(control.text);
      if (control.kind == AgentKind::Chart) return chart_points(page);
      auto rows = Value::array();
      for (const auto& row : control.rows) {
        auto cells = Value::array();
        for (const auto& cell : row) cells.push_back(cell);
        rows.push_back(std::move(cells));
      }
      return rows;
    };
    for (const auto& chunk : chunks.as_array()) {
      append(session, chunk.get<std::string>());
      frames.push_back(read_frame());
    }
    seal(session);
    check(read_frame().dump() == frames.back().dump(), "unchanged data after finish");
  }
  return frames;
}

void inline_data() {
  for (const std::string type : {"LineChart","AreaChart","BarChart","HorizontalBarChart","RadarChart",
                                  "PieChart","RadialChart","SingleStackedBarChart","ScatterChart"}) {
    Preview ui;
    auto& s = ui.s;
    const bool points = type == "ScatterChart";
    const bool values = type == "PieChart" || type == "RadialChart" || type == "SingleStackedBarChart";
    std::string lead = "root = Stack([plot])\nplot = " + type + "(";
    if (!points) lead += R"(["A","B","C"],)";
    if (!values) lead += points ? R"([ScatterSeries("Q",)" : R"([Series("Q",)";
    append(s, lead + (points ? "[Point(1,2)," : "[1,"));
    auto first = s.snapshot();
    check(chart_points(*first).dump() == (values ? "[1]" : points ? "[[[1,2]]]" :
          type == "RadarChart" ? "[[1,null,null]]" : "[[1]]"), "first value in " + type);
    ui.frame();
    ui.chart("plot");
    auto* plot = ui.view.find("plot");
    append(s, points ? "Point(2,1" : "1");
    check(s.snapshot() == first, "hold partial point in " + type);
    append(s, points ? "2)," : "2,");
    ui.frame();
    ui.chart("plot");
    check(ui.view.find("plot") == plot && chart_points(*s.snapshot()).dump() ==
          (values ? "[1,12]" : points ? "[[[1,2],[2,12]]]" :
           type == "RadarChart" ? "[[1,12,null]]" : "[[1,12]]"), "extend plot in place " + type);
    append(s, values ? "3])" : points ? "Point(3,4,5)])])" : "3])])");
    auto last = chart_points(*s.snapshot());
    seal(s);
    ui.frame();
    ui.chart("plot");
    check(ui.view.find("plot") == plot && chart_points(*s.snapshot()).dump() == last.dump() &&
          last.dump() == (values ? "[1,12,3]" : points ? "[[[1,2],[2,12],[3,4,5]]]" : "[[1,12,3]]"),
          "complete inline plot " + type);
  }
  Preview table;
  append(table.s, "root = Stack([grid])\ngrid = Table([Col(\"City\", [\"A,]🇸🇬\", \"B");
  auto first = table.s.snapshot();
  check(get(*first,"grid").rows.at(0).at(0) == "A,]🇸🇬" && get(*first,"grid").rows.size() == 1,
        "only complete inline cells");
  table.frame();
  auto* grid = table.view.find("grid");
  append(table.s, "\" ]),\r\n Col(\"Sales\", [-1.25,3e");
  table.frame();
  const auto& partial = get(*table.s.snapshot(),"grid");
  check(grid && table.view.find("grid") == grid && partial.rows.size() == 2 &&
        partial.rows[0][1] == "-1.25" && partial.rows[1][1].empty(), "grow columns without a partial exponent");
  append(table.s, "2],\"number\")])");
  seal(table.s);
  table.frame();
  check(table.view.find("grid") == grid && get(*table.s.snapshot(),"grid").rows[1][1] == "300",
        "promote an inline table");

  for (auto protocol : {AgentProtocol::OpenUI, AgentProtocol::OpenUIMessage, AgentProtocol::OpenUIMarkdown}) {
    AgentStreamSession broken(protocol);
    check(broken.set_openui_library(library), "configure strict plot");
    if (protocol == AgentProtocol::OpenUIMarkdown) append(broken, "~~~openui\n");
    append(broken, "root = Stack([plot])\nplot = BarChart([\"a\",\"b\"], [Series(\"Q\", [5,");
    check(chart_points(*broken.snapshot()).dump() == "[[5]]", "incomplete series preview");
    append(broken, "null]) , Series(\"V\", [4])])");
    if (protocol == AgentProtocol::OpenUIMarkdown) append(broken, "\n~~~\n");
    check(broken.finish() && !broken.snapshot()->find("plot") &&
          broken.snapshot()->blocks.at(0).state == AgentBlockState::Error, "reject short series on commit");
  }
}

Value collection_frames(const Value& cases) {
  auto frames = Value::array();
  for (const auto& chunks : cases.as_array()) {
    AgentStreamSession s(AgentProtocol::OpenUI);
    check(s.set_openui_library(library), "select collection profile");
    auto read_frame = [&] {
      auto model = s.snapshot();
      check(model->requests.empty() && !model->pending_effect && model->diagnostics.empty(),
            "inert collection preview " + s.source());
      const auto& field = get(*model,"feed");
      auto items = Value::array();
      if (field.kind == AgentKind::FieldGroup) {
        for (const auto& item : field.openui_info->group->items) items.push_back(item.label);
      } else if (field.kind == AgentKind::Select || field.kind == AgentKind::List) {
        for (const auto& item : field.items) items.push_back(item.text);
      } else if (field.kind == AgentKind::Table) {
        for (const auto& row : field.rows) items.push_back(row[0]);
      } else if (field.kind == AgentKind::Tabs || field.kind == AgentKind::Accordion) {
        for (size_t i = 0; i < field.panels.size(); ++i) {
          const auto& panel = field.panels[i];
          auto labels = Value::array();
          for (auto index : model->controls.at(field.children.at(i))->children)
            labels.push_back(model->controls.at(index)->text);
          items.push_back(Value::Array{panel.key, panel.title, labels});
        }
      } else {
        for (auto index : field.children) {
          const auto& item = *model->controls.at(index);
          if (item.openui_info && item.openui_info->item_context.count("itemTitle"))
            items.push_back(item.openui_info->item_context.at("itemTitle"));
          else items.push_back(item.text);
        }
      }
      return items;
    };
    for (const auto& chunk : chunks.as_array()) {
      append(s,chunk.get<std::string>());
      frames.push_back(read_frame());
    }
    seal(s);
    check(read_frame() == frames.back(), "last collection preview matches final items");
  }
  return frames;
}

void streaming_fields() {
  Preview ui;
  auto& s = ui.s;
  append(s, R"ui(root = Stack([ticket])
ticket = Form("request",Buttons([submit]),[FormControl("Method",RadioGroup("method",[RadioItem("Local","Later","local"),)ui");
  check(s.snapshot()->find("request-method") && !s.snapshot()->find("submit") &&
        !s.begin_openui_action(*s.snapshot(),"submit"), "preview fields while button references are unresolved");
  s.cancel();
  check(!s.snapshot()->find("request-method"), "discard the incomplete form on cancellation");

  Preview visible;
  auto& form = visible.s;
  append(form, R"ui(root = Stack([ticket])
submit = Button("Confirm")
ticket = Form("request",Buttons([submit]),[FormControl("Method",RadioGroup("method",[RadioItem("Local","Later","local"),)ui");
  visible.frame();
  auto* field = visible.view.find("request-method");
  check(field && field->child_count() == 1, "first complete item in a nested form");
  auto* first = field->child_at(0);
  const auto before = form.snapshot();
  check(first->widget_as<RadioWidget>()->is_disabled() && !visible.view.authorize({form.generation(),"submit","go",{}}),
        "preview has no active form controls");
  const std::string second = R"ui(RadioItem("Tokyo 🇯🇵","Live","jp"))ui";
  for (size_t i = 0; i < second.size(); ++i) {
    append(form,std::string_view(second).substr(i,1));
    check(get(*form.snapshot(),"request-method").items.size() == (i + 1 == second.size() ? 2 : 1),
          "only complete options become visible");
  }
  visible.frame();
  check(visible.view.find("request-method") == field && field->child_at(0) == first &&
        field->child_at(1)->widget_as<RadioWidget>()->is_disabled() &&
        get(*before,"request-method").items.size() == 1, "grow a radio group in place");
  append(form, R"ui(],"jp"))])ui");
  append(form,")");
  seal(form);
  visible.frame();
  check(!first->widget_as<RadioWidget>()->is_disabled() && field->child_at(1)->widget_as<RadioWidget>()->is_checked() &&
        visible.view.authorize({form.generation(),"submit","go",{}}), "activate after the complete default arrives");

  AgentStreamSession options(AgentProtocol::OpenUIMessage);
  check(options.set_openui_library(library), "framed choice definition");
  append(options, "]]>openui:content\r\nroot = Stack([region])\r\nregion = Chips(\"cities\",null,items)\r\n");
  append(options, "items = [ChipItem(\"sg\",\"Singapore\"),\r\nChipItem(\"tok");
  check(get(*options.snapshot(),"region").openui_info->group->items.size() == 1, "partial referenced item array");
  append(options,"yo\",\"Tokyo\")]\r\n]]>openui:end");
  seal(options);
  check(get(*options.snapshot(),"region").openui_info->group->items.size() == 2, "complete referenced item array");
}

void row_actions() {
  Preview ui;
  auto& s = ui.s;
  append(s, "root = Stack([tbl, status])\r\nstatus = Label($result)\r\n$result = \"-\"\r\n");
  auto before = s.snapshot();
  append(s, "tbl = Table([\r\n  Col(\"[Name]\", rows.name),\r\n");
  check(s.snapshot() == before, "wait for multiline table before publishing");
  append(s, R"ui(  Col("Open", @Each(rows,"r",
    Button("Review",Action([
      @Set($result, r.id + " selected"),
      @Set($hide,true),
      @ToAssistant($result + " · " + r.name, {key:r.id}),
      @Set($result, r.name + " done")
    ]))
  ))
])
rows = $hide ? [] : QueryResult
QueryResult = [{id:1,name:"A ] } \""},{id:2,name:"B"}]
$hide = false
)ui");
  seal(s);
  ui.frame();
  auto basis = s.snapshot();
  check(get(*basis,"tbl-c2-b1").actions[0].value == R"("1 selected")" &&
        get(*basis,"tbl-c2-b2").actions[0].value == R"("2 selected")" &&
        *ui.view.find("tbl")->attribute("role") == "table" &&
        *ui.view.find("tbl-c2-b2")->attribute("aria-label") == "Review B", "row-local preview values");
  check(s.begin_openui_action(*basis,"tbl-c2-b2"), "activate second row");
  ui.frame();
  const auto paused = s.snapshot();
  check(!ui.view.find("tbl-c2-b2") && paused->pending_effect &&
        paused->pending_effect->message == "2 selected · B" &&
        get(*paused,"status").text == "2 selected", "keep row after hiding button");
  check(s.start_openui_event(*paused) && s.resume_openui_action(*s.snapshot(), true) &&
        get(*s.snapshot(),"status").text == "B done" && !s.begin_openui_action(*basis,"tbl-c2-b1"),
        "resume with original row and reject stale click");
  check(s.apply_openui_patch(*s.snapshot(), "root = Stack([\n status,\n Label(\"A ] } B\")\n])\n"),
        "multiline patch preserves brackets in text");

  AgentStreamSession choices(AgentProtocol::OpenUI);
  load(choices, R"ui(root = Stack(@Each(["A","B"],"item",Button(item,@ToAssistant(item))))
)ui");
  check(get(*choices.snapshot(),"ui-b1").actions[0].value == R"("A")" &&
        get(*choices.snapshot(),"ui-b2").actions[0].value == R"("B")" &&
        choices.begin_openui_action(*choices.snapshot(),"ui-b2") &&
        choices.snapshot()->pending_effect->message == "B", "per-item actions outside tables");

  AgentStreamSession injected(AgentProtocol::OpenUI);
  check(injected.set_openui_library(library), "table mode");
  append(injected, R"ui(root = Stack([tbl])
tbl = Table([Col("Injected", rows, "action")])
rows = Query("list",{},[])
)ui");
  seal(injected);
  const auto reads = injected.poll_openui_queries();
  check(reads.size() == 1 && !injected.complete_openui_query(reads.front(),
        R"([{"type":"button","id":"forged","text":"Test"}])") &&
        !injected.snapshot()->find("forged"), "a query result cannot create table actions");

  AgentStreamSession malformed(AgentProtocol::OpenUI);
  check(malformed.set_openui_library(library), "recover multiline mode");
  append(malformed, "bad = Table([\n  Col(\"oops\", [])\nroot = Stack([Label(\"ok\")])\n");
  check(malformed.finish() && malformed.snapshot()->blocks.front().creates &&
        !malformed.snapshot()->diagnostics.empty(), "unclosed array does not swallow a new statement");
}

Value region_steps(const std::string& source) {
  AgentStreamSession session(AgentProtocol::OpenUI);
  load(session, source);
  auto frames = Value::array();
  for (const std::string step : {"", "next", "next", "next", "previous", "previous"}) {
    if (!step.empty()) check(session.apply_openui_action(*session.snapshot(), step), "change region");
    auto page = session.snapshot();
    auto frame = Value::object();
    frame["values"] = Value::parse(get(*page,"trend").text).at("series")[0].at("data");
    frame["health"] = get(*page,"health").text;
    auto errors = Value::array();
    for (const auto& row : get(*page,"services").rows) errors.push_back(row.at(2));
    frame["errors"] = std::move(errors);
    check(session.begin_openui_action(*page, "ask", {"$index"}), "request regional analysis");
    auto paused = session.snapshot();
    const auto event = session.openui_event_json(*paused);
    check(event && session.resume_openui_action(*paused, false), "preview regional context");
    frame["event"] = Value::parse(*event);
    frames.push_back(std::move(frame));
  }
  return frames;
}

Value ticket_edits(const std::string& source) {
  Value runs = Value::array();
  for (bool sorted : {false, true}) {
    for (int index = 1; index <= 3; ++index) {
      AgentStreamSession s(AgentProtocol::OpenUI);
      load(s,source);
      if (sorted) check(s.apply_openui_action(*s.snapshot(),"sort"), "sort tickets");
      check(s.apply_openui_action(*s.snapshot(),"tickets-c3-b" + std::to_string(index)), "edit row");
      auto current = s.snapshot();
      auto out = Value::object();
      out["title"] = get(*current,"editor").text;
      out["draft"] = get(*current,"edit-title").initial_value;
      check(s.edit_openui_fields(*current, {{"edit-title",std::string("Revised 👩🏽‍💻")}}) &&
            s.apply_openui_action(*s.snapshot(),"save"), "commit edited ticket");
      auto result = s.snapshot();
      check(!result->find("editor"), "editor closed");
      out["status"] = get(*result,"status").text;
      auto titles = Value::array();
      const auto& rows = get(*result,"tickets").children;
      for (size_t i = 1; i < rows.size(); ++i) {
        const auto& cells = result->controls.at(rows[i])->children;
        titles.push_back(result->controls.at(cells.at(1))->text);
      }
      out["rows"] = std::move(titles);
      runs.push_back(std::move(out));
    }
  }
  return runs;
}

// Replay the same host replies as the reference renderer. Collect the
// requests emitted by the program independently of the supplied replies.
Value task_flow(const Value& input) {
  AgentStreamSession s(AgentProtocol::OpenUI);
  load(s,input.at("source").get<std::string>());
  auto calls = Value::array(), states = Value::array();
  auto record = [&](const OpenUIRequest& request) {
    calls.push_back(Value::array({request.tool,Value::parse(request.arguments)}));
  };
  const auto initial = s.poll_openui_queries();
  check(initial.size() == 1, "single initial query");
  record(initial.front().request);
  check(s.complete_openui_query(initial.front(),input.at("initial").dump()), "initial task list");
  for (const auto& step : input.at("steps").as_array()) {
    std::vector<OpenUIField> edits;
    for (const auto& [id,field] : step.at("edits").as_object())
      edits.push_back({id,field.get<std::string>()});
    if (!edits.empty()) check(s.edit_openui_fields(*s.snapshot(),edits), "task form edit");
    check(s.begin_openui_action(*s.snapshot(),step.at("button").get<std::string>()), "task action");
    if (const auto paused = s.snapshot(); paused->pending_effect) {
      check(paused->pending_effect->request.has_value() && s.start_openui_mutation(*paused), "claim task write");
      record(*paused->pending_effect->request);
      const bool fail = step.contains("error");
      check(s.complete_openui_mutation(*s.snapshot(), !fail, step.value("error","{}")), "complete task write");
      if (!fail) {
        const auto refresh = s.snapshot();
        check(refresh->pending_effect && refresh->pending_effect->request &&
              refresh->pending_effect->request->kind == OpenUIRequest::Kind::Query, "refresh task list");
        record(*refresh->pending_effect->request);
        check(s.resume_openui_action(*refresh,true,step.at("reply").dump()), "complete task refresh");
      }
    }
    const auto model = s.snapshot();
    check(!model->pending_effect && model->diagnostics.empty() && s.poll_openui_queries().empty(),
          "no duplicate query after task action");
    const auto& rows = get(*model,"board").children;
    auto data = Value::array();
    for (size_t i = 1; i < rows.size(); ++i) {
      const auto& cells = model->controls.at(rows[i])->children;
      data.push_back(Value::array({model->controls.at(cells.at(0))->text,model->controls.at(cells.at(1))->text}));
    }
    const auto* editor = model->find("edit-draft");
    states.push_back(Value::array({get(*model,"newTask-title").initial_value,editor != nullptr,
        editor ? editor->initial_value : "", model->find("feedback") || model->find("issue"), std::move(data)}));
  }
  return Value::Object{{"calls",std::move(calls)},{"states",std::move(states)}};
}

void forms() {
  {
    Preview named;
    append(named.s, R"(root = Stack([search, amount, choices])
search = FormControl("Search", Input("search"))
amount = FormControl("Amount", Input("amount",null,"text",{numeric:true}), "Enter a number")
choices = CheckBoxGroup("choices",[CheckBoxItem("One","First","a",true),CheckBoxItem("Two","Second","b")],{minLength:2})
)");
    seal(named.s);
    named.frame();
    check(named.view.find("search")->widget_as<InputWidget>() &&
          named.view.find("amount")->widget_as<InputWidget>() &&
          named.view.find("choices")->has_attribute("aria-invalid"), "field wins shared FormControl ID");
    check(named.s.edit_openui_fields(*named.s.snapshot(), {{"amount",std::string("+-3")}}) &&
          !get(*named.s.snapshot(),"amount").openui_info->validation_error.empty(), "reject two signs");
    check(named.s.edit_openui_fields(*named.s.snapshot(), {{"amount",std::string("+3")}}) &&
          get(*named.s.snapshot(),"amount").openui_info->validation_error.empty(), "accept positive number");
  }
  Preview ui;
  auto& s = ui.s;
  append(s, R"(root = Stack([entry, other, outside])
entry = Form("report", Buttons([send]), [FormControl("Name", Input("name",null,"text",{required:true,minLength:2})), FormControl("Notes",TextArea("note","Optional",4)), range, level])
range = FormControl("Range", Select("days",[SelectItem("7","Week"),SelectItem("30","Month")],null,{required:true}))
level = FormControl("Priority", RadioGroup("level",[RadioItem("Low","Later","lo"),RadioItem("High","Now","hi")],"lo"))
send = Button("Submit")
other = Form("private", Buttons([Button("Other")]), [FormControl("Internal", Input("name"))])
outside = Input("tag")
)");
  seal(s);
  ui.frame();
  check(!s.begin_openui_action(*s.snapshot(),"send") &&
        !ui.view.authorize({s.generation(),"send","accept",{}}) &&
        ui.view.find("report-name")->has_attribute("aria-invalid"), "enforce required fields");
  auto* area = ui.view.find("report-note");
  check(area && area->widget_as<TextAreaWidget>() && area->height() == 108, "native 4 row editor");
  auto* text = area->widget_as<TextAreaWidget>();
  const std::string note = "one\n👨🏿‍💻\n]]>openui:context";
  text->set_text(note);
  ui.view.find("report-name")->widget_as<InputWidget>()->set_text("😀");
  ui.view.find("report-days")->widget_as<SelectWidget>()->set_selected_index(1);
  auto* level = ui.view.find("report-level");
  check(level && level->child_count() == 2 && *level->attribute("role") == "radiogroup" &&
        level->child_at(0)->widget_as<RadioWidget>()->is_checked() &&
        *level->child_at(1)->attribute("aria-description") == "Now", "native radio labels and default");
  ui.box.set_focus(level->child_at(0));
  auto right = Event::key_down(KeyCode::Right);
  ui.box.dispatch_event(right);
  ui.view.find("private-name")->widget_as<InputWidget>()->set_text("secret");
  ui.view.find("outside")->widget_as<InputWidget>()->set_text("label");
  ui.frame();
  auto ready = s.snapshot();
  check(get(*ready,"report-note").initial_value == note &&
        get(*ready,"report-days").initial_value == "30" &&
        get(*ready,"report-level").initial_value == "hi" &&
        ui.box.focused_element() == level->child_at(1) && level->child_at(1)->tab_index == 0 &&
        !level->child_at(0)->widget_as<RadioWidget>()->is_checked() && level->child_at(0)->tab_index < 0 &&
        !ui.view.find("report-name")->has_attribute("aria-invalid") &&
        ui.view.authorize({s.generation(),"send","accept",{}}), "editable local fields");
  for (auto format : {OpenUIStateFormat::FormState, OpenUIStateFormat::Chat}) {
    auto saved = s.save_openui_message(*ready, {}, format);
    AgentStreamSession copy(AgentProtocol::OpenUI);
    check(saved && copy.set_openui_library(library) && copy.restore_openui_message(*saved) &&
          get(*copy.snapshot(),"report-note").initial_value == note &&
          get(*copy.snapshot(),"report-days").initial_value == "30" &&
          get(*copy.snapshot(),"report-level").initial_value == "hi" &&
          get(*copy.snapshot(),"private-name").initial_value == "secret" &&
          get(*copy.snapshot(),"outside").initial_value == "label", "restore scoped local fields");
    auto msg = parse_openui_message(*saved);
    msg.context = R"({"formState":{"report":{"name":{"componentType":"Select","value":"other"}}}})";
    AgentStreamSession invalid(AgentProtocol::OpenUI);
    check(invalid.set_openui_library(library) && !invalid.restore_openui_message(build_openui_message(msg)) &&
          !invalid.snapshot() && invalid.restore_openui_message(*saved), "reject mismatched archived type");
  }
  check(s.begin_openui_action(*ready,"send"), "start implicit assistant event");
  auto pending = s.snapshot();
  ui.frame();
  check(level->child_at(1)->widget_as<RadioWidget>()->is_disabled() &&
        !level->child_at(1)->focusable && !s.edit_openui_fields(*pending, {{"report-level",std::string("lo")}}),
        "frozen radio selection during event review");
  auto event = s.openui_event_json(*pending, {"report-name","report-level","report-note"});
  check(event && event->find("secret") == std::string::npos && event->find("days") == std::string::npos &&
        !s.openui_event_json(*pending, {"private-name"}) && !s.openui_event_json(*pending, {"outside"}) &&
        !s.openui_event_json(*pending, {"report-name"}, "private"), "only reviewed fields in this form");
  auto data = Value::parse(*event);
  auto& state = data.at("formState").at("report");
  check(data.at("formName") == "report" && data.at("humanFriendlyMessage") == "Submit" &&
        state.at("level").at("componentType") == "RadioGroup" && state.at("level").at("value") == "hi" &&
        state.at("note").at("value") == note &&
        state.at("name").at("value") == "😀", "event uses library names and components");
  auto turn = s.openui_user_message(*pending, {"report-note"});
  check(turn && parse_openui_message(*turn).context &&
        Value::parse(*parse_openui_message(*turn).context)[1].at("report").at("note").at("value") == note,
        "chat context uses same field projection");
  check(s.resume_openui_action(*pending, false) && s.begin_openui_action(*s.snapshot(),"other-b1") &&
        s.snapshot()->pending_effect->form_name == "private", "inline form action scope");
}

void radios() {
  Preview ui;
  auto& s = ui.s;
  append(s, R"(root = Stack([level,status,reset])
level = RadioGroup("tier",[RadioItem("Low","Later","lo"),RadioItem("High","Now","hi")],null,{required:true,minLength:2},$level)
status = TextContent("Tier " + $level)
reset = Button("Reset", @Reset($level))
$level = ""
)");
  ui.frame();
  auto* field = ui.view.find("level");
  auto* first = field->child_at(0);
  auto* last = field->child_at(1);
  auto* lo = first->widget_as<RadioWidget>();
  auto* hi = last->widget_as<RadioWidget>();
  check(lo->is_disabled() && hi->is_disabled() && !first->focusable && last->tab_index < 0,
        "radio preview is non-interactive");
  seal(s);
  ui.frame();
  check(!lo->is_checked() && !hi->is_checked() && field->has_attribute("aria-required") &&
        field->has_attribute("aria-invalid") && first->tab_index == 0 && last->tab_index < 0 &&
        get(*s.snapshot(),"level").items.at(1).key == "hi", "required radio starts unselected");
  int changes = 0;
  lo->set_change_callback([&](const auto&,const auto&) { ++changes; });
  hi->set_change_callback([&](const auto&,const auto&) { ++changes; });
  auto press = [&](KeyCode code) {
    auto key = Event::key_down(code);
    ui.box.dispatch_event(key);
  };
  ui.box.set_focus(first);
  press(KeyCode::Space);
  press(KeyCode::Up);
  check(hi->is_checked() && !lo->is_checked() && ui.box.focused_element() == last, "radio wrap up");
  press(KeyCode::Down);
  press(KeyCode::End);
  press(KeyCode::Home);
  press(KeyCode::Left);
  ui.frame();
  check(hi->is_checked() && !lo->is_checked() && *last->attribute("aria-checked") == "true" &&
        !field->has_attribute("aria-invalid") && changes == 6 &&
        get(*s.snapshot(),"status").text == "Tier hi", "arrow changes project atomically without echo");
  check(ui.view.authorize({s.generation(),"reset","review",{}}), "make next button focusable");
  press(KeyCode::Tab);
  check(ui.box.focused_element() == ui.view.find("reset"), "Tab leaves the radio group");
  auto back = Event::key_down(KeyCode::Tab, static_cast<int>(KeyMod::Shift));
  ui.box.dispatch_event(back);
  check(ui.box.focused_element() == last, "Shift+Tab enters the selected option");
  auto before = s.snapshot();
  check(!s.edit_openui_fields(*before, {{"level",std::string("missing")}}) &&
        !s.edit_openui_fields(*before, {{"level",Value::array({"hi"})}}) &&
        s.edit_openui_fields(*before, {{"level",std::string("lo")}}), "scalar radio edit");
  ui.frame();
  check(lo->is_checked() && !hi->is_checked() && first->tab_index == 0 && changes == 6 &&
        get(*before,"level").initial_value == "hi" && get(*s.snapshot(),"status").text == "Tier lo" &&
        s.apply_openui_action(*s.snapshot(),"reset"), "passive replay of radio edits");
  ui.frame();
  check(!lo->is_checked() && !hi->is_checked() && field->has_attribute("aria-invalid") && changes == 6 &&
        get(*s.snapshot(),"level").initial_value.empty(), "reset required radio");
}

Value option_steps() {
  Preview ui;
  const std::string source = R"ui(root = Stack([countries,areas,period,plans])
countries = Chips("countries","multiple",[ChipItem("sg","Singapore 🇸🇬"),ChipItem("au","Australia 🇦🇺"),ChipItem("jp","Japan 🇯🇵")],null,"jp")
areas = OptionCards("areas","multiple",[OptionCard("a","A","First"),OptionCard("b","B","Second"),OptionCard("c","C","Third",null,true)],null,["c"])
period = Chips("period","single",[ChipItem("day","Daily"),ChipItem("week","Weekly",null,true),ChipItem("year","Yearly")],{required:true},["day"])
plans = OptionCards("plans","single",[OptionCard("a","Starter","Choose a plan"),OptionCard("b","Pro","No longer available",null,true),OptionCard("c","Team","Shared workspace")],null,"b")
)ui";
  append(ui.s,source);
  ui.frame();
  auto* plans = ui.view.find("plans");
  check(plans->child_at(0)->widget_as<RadioWidget>()->is_disabled(), "card inert until finish");
  seal(ui.s);
  ui.frame();
  check(*plans->child_at(2)->attribute("aria-description") == "Shared workspace" &&
        plans->child_at(0)->tab_index == 0 && plans->child_at(1)->tab_index == -1 &&
        plans->child_at(1)->widget_as<RadioWidget>()->is_checked(), "disabled card default");
  auto frames = Value::array();
  auto change = [&](const char* field, std::initializer_list<size_t> positions, const Value& expected) {
    auto indices = Value::array();
    for (auto i : positions) {
      auto* item = ui.view.find(field)->child_at(i);
      auto x = item->absolute_x() + item->width() * .5f;
      auto y = item->absolute_y() + item->height() * .5f;
      auto down = Event::mouse_down(x,y);
      auto up = Event::mouse_up(x,y);
      ui.box.dispatch_event(down);
      ui.box.dispatch_event(up);
      indices.push_back(static_cast<int>(i));
    }
    ui.frame();
    const auto& value = get(*ui.s.snapshot(),field).openui_info->group->value;
    check(value == expected, std::string("selection ") + field + " expected " + expected.dump() + " got " + value.dump());
    frames.push_back(Value::Object{{"field",field},{"indices",indices},{"value",value}});
  };
  change("countries",{1,0},Value::array({"jp","au","sg"}));
  change("countries",{2,2},Value::array({"au","sg","jp"}));
  change("countries",{1,0,2},Value::array());
  change("areas",{1,0,2},Value::array({"c","b","a"}));
  change("areas",{1},Value::array({"c","a"}));
  change("period",{0},"");
  check(ui.view.find("period")->has_attribute("aria-invalid"), "single chip can be cleared");
  change("period",{1},"");
  change("period",{2},"year");
  check(!ui.view.find("period")->has_attribute("aria-invalid"), "select a required chip");
  change("plans",{2},"c");
  change("plans",{1},"c");
  change("plans",{2},"");
  check(!ui.s.edit_openui_fields(*ui.s.snapshot(), {{"plans",Value("b")}}), "cannot select disabled card");
  auto saved = ui.s.save_openui_message(*ui.s.snapshot());
  AgentStreamSession restored(AgentProtocol::OpenUI);
  check(saved && restored.set_openui_library(library) && restored.restore_openui_message(*saved) &&
        get(*restored.snapshot(),"areas").openui_info->group->value == Value::array({"c","a"}) &&
        get(*restored.snapshot(),"plans").openui_info->group->value == "", "restore cleared and ordered choices");
  return Value::Object{{"source",source},{"frames",frames}};
}

void groups() {
  Preview ui;
  auto& s = ui.s;
  append(s, R"ui(root = Stack([prefs, toggles, range, chips, cards, status, reset, apply])
prefs = CheckBoxGroup("services",[CheckBoxItem("API","HTTP","api"),CheckBoxItem("Worker","Jobs","worker",true)],null,$services)
toggles = SwitchGroup("polling",[SwitchItem("Live",null,"active")],"clear",$polling)
range = Slider("latency","discrete",0,100,5,[5,50],"Latency",null,$window)
chips = Chips("colors","multiple",[ChipItem("red","Red"),ChipItem("blue","Blue",null,true)],null,["blue"])
cards = OptionCards("country",null,[OptionCard("sg","Singapore 🇸🇬"),OptionCard("jp","Japan 🇯🇵")],null,"sg")
status = TextContent(($services.api ? "api" : "-") + ($polling.active ? " live " : " off ") + @First($window) + "-" + @Last($window))
reset = Button("Reset", @Reset($services,$polling,$window))
apply = Button("Explain", @ToAssistant("Explain"))
$services = {api:false,worker:true}
$polling = {active:false}
$window = [10,80]
)ui");
  ui.frame();
  auto* check_element = ui.view.find("prefs")->child_at(0);
  auto* toggle_element = ui.view.find("toggles")->child_at(0);
  auto* slider_element = ui.view.find("range")->child_at(0);
  auto* toggle = toggle_element->widget_as<SwitchWidget>();
  auto* slider = slider_element->widget_as<SliderWidget>();
  check(check_element->widget_as<CheckboxWidget>()->is_disabled() && toggle->is_disabled() &&
        slider->is_disabled(), "group inert while receiving");
  seal(s);
  ui.frame();
  auto initial = s.snapshot();
  check(!slider->is_disabled() && slider->value() == 10 && ui.view.find("range")->child_count() == 2 &&
        ui.view.find("chips")->child_at(1)->widget_as<CheckboxWidget>()->is_disabled(), "group initial values");
  int changes = 0;
  slider->set_change_callback([&](float) { ++changes; });
  toggle->set_change_callback([&](bool) { ++changes; });
  auto press = [&](Element* element, KeyCode code) {
    ui.box.set_focus(element);
    auto key = Event::key_down(code);
    ui.box.dispatch_event(key);
  };
  press(check_element, KeyCode::Space);
  press(toggle_element, KeyCode::Space);
  press(slider_element, KeyCode::Right);
  press(ui.view.find("chips")->child_at(0), KeyCode::Space);
  press(ui.view.find("cards")->child_at(0), KeyCode::Down);
  ui.frame();
  auto edited = s.snapshot();
  check(edited->revision() == initial->revision() + 1 && changes == 2 &&
        get(*edited,"status").text == "api live 15-80" && get(*initial,"status").text == "- off 10-80",
        "atomic group editing and no callback echo");
  check(!s.edit_openui_fields(*edited, {{"range", Value::array({83,44})}}) &&
        !s.edit_openui_fields(*edited, {{"range", Value::array({12,45})}}) &&
        !s.edit_openui_fields(*edited, {{"chips", Value::array({"red"})}}) &&
        !s.edit_openui_fields(*edited, {{"prefs", Value::object()}}) &&
        !s.edit_openui_fields(*edited, {{"cards", Value("missing")}}), "invalid or disabled options");
  auto archive = s.save_openui_message(*edited);
  AgentStreamSession restored(AgentProtocol::OpenUI);
  check(archive && restored.set_openui_library(library) && restored.restore_openui_message(*archive) &&
        get(*restored.snapshot(),"cards").openui_info->group->value == "jp" &&
        get(*restored.snapshot(),"chips").openui_info->group->value.size() == 2 &&
        get(*restored.snapshot(),"status").text == "api live 15-80", "restore selections and bounds");
  for (auto forged : {R"(["red"])", "null", R"("blue")"}) {
    auto msg = parse_openui_message(*archive);
    msg.context = std::string(R"({"formState":{"colors":{"componentType":"Chips","value":)") + forged + "}}}";
    AgentStreamSession invalid(AgentProtocol::OpenUI);
    check(invalid.set_openui_library(library) && !invalid.restore_openui_message(build_openui_message(msg)) &&
          !invalid.snapshot(), "restored selections must preserve type and locked choices");
  }
  check(s.begin_openui_action(*edited,"apply"), "propose group action");
  ui.frame();
  auto event = s.openui_event_json(*s.snapshot(), {"prefs","range","chips","cards"});
  check(event && slider->is_disabled() && toggle->is_disabled(), "pending groups locked");
  auto state = Value::parse(*event).at("formState");
  check(state.at("services").at("value").at("api").get<bool>() && !state.contains("polling") &&
        state.at("latency").at("value")[0].get<int>() == 15 && state.at("country").at("value") == "jp" &&
        state.at("colors").at("value")[0] == "blue" &&
        state.at("colors").at("value")[1] == "red", "group JSON projection in selection order");
  check(s.resume_openui_action(*s.snapshot(),false) && s.apply_openui_action(*s.snapshot(),"reset"),
        "reset bound groups");
  ui.frame();
  check(changes == 2 && !toggle->is_checked() && slider->value() == 10 &&
        ui.view.find("range")->child_at(0) == slider_element, "passive reset and editor reuse");

  Preview alternate;
  append(alternate.s, R"(root = Stack([field], "row", "s", null, null, true)
field = DatePicker("value","range")
)");
  seal(alternate.s);
  alternate.frame();
  check(alternate.view.find("field")->has_attribute("data-columns"), "range has two columns");
  check(alternate.s.apply_openui_patch(*alternate.s.snapshot(),
        R"(field = SwitchGroup("value",[SwitchItem("Live",null,"enabled")]))"), "change group type");
  alternate.frame();
  auto* updated = alternate.view.find("field");
  check(!updated->has_attribute("data-columns") && updated->child_count() == 1 &&
        updated->child_at(0)->widget_as<SwitchWidget>() && updated->parent_elem()->has_class("agent-row-item") &&
        updated->parent_elem()->has_class("agent-wrap-item"), "clean group editor and restore parent row styles");
}

void editors() {
  Preview ui;
  auto& s = ui.s;
  append(s, R"ui(root = Stack([day, span, summary, edit])
day = DatePicker("asOf", "single", {required:true}, $when)
span = DatePicker("dates","range",null,$interval)
summary = TextContent($when + " through " + $interval.to)
edit = EditableTable("orders", columns, rows)
columns = [{key:"item",header:"Name",type:"text"},{key:"qty",header:"Count",type:"number"},{key:"ship",type:"date-single"},{key:"state",type:"select",options:[{value:"new",label:"New"},{value:"ok",label:"Ready"}]}]
rows = [{id:"one",values:["Tea",2,"2024-02-29","new"]},{id:"two",values:["Coffee",1,"2024-04-01","ok"]}]
$when = "2024-02-28"
$interval = {from:"2024-02-27",to:"2024-02-29"}
)ui");
  ui.frame();
  auto* date = ui.view.find("day")->child_at(0);
  auto* table = ui.view.find("edit");
  auto* amount = table->child_at(5)->widget_as<InputWidget>();
  check(date->widget_as<DatePickerWidget>() && amount->is_disabled(), "inert calendar and grid");
  seal(s);
  ui.frame();
  check(!amount->is_disabled() && table->child_count() == 12 &&
        table->child_at(4)->absolute_x() < table->child_at(5)->absolute_x() &&
        table->child_at(4)->absolute_y() < table->child_at(8)->absolute_y(), "editable grid geometry");
  auto press = [&](Element* elem, KeyCode code) {
    ui.box.set_focus(elem);
    auto ev = Event::key_down(code);
    ui.box.dispatch_event(ev);
  };
  press(date, KeyCode::Right);
  press(ui.view.find("span")->child_at(1),KeyCode::Right);
  press(table->child_at(6),KeyCode::Right);
  press(table->child_at(7),KeyCode::Down);
  amount->set_text("-");
  ui.frame();
  check(get(*s.snapshot(),"summary").text == "2024-02-29 through 2024-03-01" &&
        table->has_attribute("aria-invalid") && !s.begin_openui_action(*s.snapshot(),"edit-save") &&
        amount->text() == "-", "leap year and invalid numeric draft");
  amount->set_text("12.5");
  ui.frame();
  auto changed = s.snapshot();
  check(!table->has_attribute("aria-invalid") && !s.set_openui_state(*changed,"$when",R"("2025-02-29")") &&
        !s.edit_openui_fields(*changed, {{"edit",Value::array()}}), "validate dates and row identities");
  auto archive = s.save_openui_message(*changed);
  AgentStreamSession copy(AgentProtocol::OpenUI);
  check(archive && copy.set_openui_library(library) && copy.restore_openui_message(*archive) &&
        copy.begin_openui_action(*copy.snapshot(),"edit-save"), "restore table edits");
  auto event = copy.openui_event_json(*copy.snapshot(), {"edit"});
  check(event && !copy.openui_event_json(*copy.snapshot(),{"day"}), "table owns its submission");
  auto state = Value::parse(*event);
  auto& field = state.at("formState").at("orders").at("orders");
  auto& row = field.at("value")[0];
  check(state.at("humanFriendlyMessage") == "Save Changes" && field.at("componentType") == "EditableTable" &&
        row.at("id") == "one" && row.at("values")[1].get<double>() == 12.5 &&
        row.at("values")[2] == "2024-03-01" && row.at("values")[3] == "ok", "typed editable table payload");
  check(s.apply_openui_action(*changed,"edit-reset"), "reset table");
  ui.frame();
  check(amount->text() == "2" && table->child_at(7)->widget_as<SelectWidget>()->selected_value() == "new" &&
        get(*s.snapshot(),"day").openui_info->group->value == "2024-02-29", "reset leaves dates alone");
  press(date,KeyCode::Delete);
  ui.frame();
  check(ui.view.find("day")->has_attribute("aria-invalid") && get(*s.snapshot(),"day").openui_info->group->value == "",
        "clear date without synthesizing today");
}

void streaming_panels() {
  for (const auto* name : {"Tabs","Accordion"}) {
    const bool tabs = std::string_view(name) == "Tabs";
    const std::string item = tabs ? "TabItem" : "AccordionItem";
    Preview ui;
    auto send = [&](const std::string& bytes) {
      append(ui.s,bytes);
      ui.frame();
      check(ui.s.snapshot()->diagnostics.empty() && ui.s.snapshot()->requests.empty(), "inert panel draft");
    };
    send(std::string("root = Stack([views])\nviews = ") + name + "([early,late])\n");
    auto* views = ui.view.find("views");
    check(views && get(*ui.s.snapshot(),"views").panels.empty(), "mount pending panel group");
    auto waiting = [&] {
      auto* busy = ui.box.query_selector(".agent-waiting");
      return busy && busy->is_effectively_visible() && busy->widget_as<SpinnerWidget>()->is_spinning() &&
             !busy->focusable && busy->parent_elem() && busy->parent_elem()->has_attribute("aria-busy");
    };
    check(waiting() && (!tabs || !views->focusable), "accessible native indicator before the first panel");
    send("late = " + item + "(\"late\",\"Second\",[plot])\n");
    check(views == ui.view.find("views") && get(*ui.s.snapshot(),"views").panels.size() == 1 &&
          waiting() && (!tabs || views->focusable),
          "show a named panel before its sibling resolves");
    send("plot = BarChart([\"SG\"],[Series(\"ms\",[42])])\n");
    auto* plot = ui.view.find("plot");
    check(plot && plot->is_effectively_visible() && !ui.box.query_selector(".agent-waiting"),
          "first available panel replaces the indicator");
    send("early = " + item + "(\"early\",\"First\",[])\n");
    const auto& panels = get(*ui.s.snapshot(),"views").panels;
    check(panels.size() == 2 && panels[0].key == "early" && panels[1].key == "late" &&
          views == ui.view.find("views") && plot == ui.view.find("plot") && plot->is_effectively_visible(),
          "restore declaration order without losing the viewed page");
    seal(ui.s);
    ui.frame();
    check(plot->is_effectively_visible() && !ui.box.query_selector(".agent-waiting"),
          "seal keeps active page without an indicator in an intentionally empty panel");

    Preview generated;
    auto& s = generated.s;
    append(s,std::string("root = Stack([views])\nviews = ") + name + "(@Each(rows,\"r\"," + item +
             "(r.id,r.name,[Label(r.name),BarChart([r.name],[Series(\"ms\",[r.ms])])])))\n"
             "rows = [{id:\"sg\",name:\"新加坡\",ms:42},");
    generated.frame();
    const auto& first = get(*s.snapshot(),"views");
    check(first.panels.size() == 1 && first.panels[0].key == "sg" && first.panels[0].title == "新加坡",
          "preview the first data-driven page");
    append(s,"{id:\"jp\",name:\"东京\",ms:68}]");
    seal(s);
    generated.frame();
    auto page = s.snapshot();
    const auto& group = get(*page,"views");
    check(group.panels.size() == 2 && group.panels[1].key == "jp", "append a data-driven page");
    const auto& children = page->controls.at(group.children.at(1))->children;
    check(children.size() == 2 && page->controls.at(children[0])->text == "东京" &&
          Value::parse(page->controls.at(children[1])->text).at("series")[0].at("data")[0] == 68,
          "each panel sees its own row");
    check(!s.apply_openui_patch(*page, R"(rows = [{id:"x",name:"A",ms:1},{id:"x",name:"B",ms:2}])") &&
          s.snapshot() == page, "reject duplicate generated panel keys atomically");
    check(!s.apply_openui_patch(*page, "rows = [1,2,3,4,5,6,7,8,9]") && s.snapshot() == page,
          "check the panel count before evaluating row templates");
    check(s.apply_openui_patch(*page,"rows = []"), "allow an empty data set");
    generated.frame();
    check(get(*s.snapshot(),"views").panels.empty() && !generated.box.query_selector(".agent-waiting") &&
          (!tabs || !generated.view.find("views")->focusable), "empty data stops loading and clears navigation");
  }
}

void panels() {
  Preview ui;
  append(ui.s, R"(root = Stack([nav])
nav = Tabs([TabItem("a","First",[first]), TabItem("b","Second",[second])])
first = TextContent("One")
second = TextContent("Two")
)");
  seal(ui.s);
  ui.frame();
  auto* tabs = ui.view.find("nav")->widget_as<TabsWidget>();
  tabs->set_active_id("b");
  check(ui.s.apply_openui_patch(*ui.s.snapshot(), R"(second = TextContent("Changed"))"), "patch page");
  ui.frame();
  check(tabs->active_id() == "b" && ui.view.find("second")->is_effectively_visible(), "keep active tab");
  check(ui.s.apply_openui_patch(*ui.s.snapshot(),
        R"(nav = Tabs([TabItem("c","New",[]),TabItem("a","First",[first]),TabItem("b","Renamed",[second])]))"),
        "prepend page and rename active tab");
  ui.frame();
  check(tabs->active_id() == "b" && tabs->active_index() == 2 && ui.view.find("second")->is_effectively_visible(),
        "keep selection by panel key");
  check(ui.s.apply_openui_patch(*ui.s.snapshot(), R"(nav = Tabs([TabItem("c","Revised",[second])]))"),
        "replace tab descriptors");
  ui.frame();
  check(tabs->tabs().size() == 1 && tabs->active_id() == "c" && !ui.view.find("first") &&
        ui.view.find("second")->is_effectively_visible(), "release removed tab pages");

  check(ui.s.apply_openui_patch(*ui.s.snapshot(),
        R"(nav = Accordion([AccordionItem("x","Left",[first]),AccordionItem("y","Right",[second])])
first = TextContent("One"))"),
        "mount accordion");
  ui.frame();
  auto* accordion = ui.view.find("nav");
  accordion->child_at(0)->widget_as<AccordionWidget>()->collapse("x");
  accordion->child_at(2)->widget_as<AccordionWidget>()->expand("y");
  check(ui.s.apply_openui_patch(*ui.s.snapshot(),
        R"(nav = Accordion([AccordionItem("x","Left",[first]),AccordionItem("y","Renamed",[second])]))"),
        "rename section");
  ui.frame();
  check(!ui.view.find("first")->is_effectively_visible() && ui.view.find("second")->is_effectively_visible(),
        "keep expanded and collapsed sections by key");
  accordion->child_at(2)->widget_as<AccordionWidget>()->collapse("y");
  check(ui.s.apply_openui_patch(*ui.s.snapshot(),
        R"(nav = Accordion([AccordionItem("y","Right",[second]),AccordionItem("x","Left",[first])]))"),
        "reorder collapsed sections");
  ui.frame();
  check(!ui.view.find("first")->is_effectively_visible() && !ui.view.find("second")->is_effectively_visible(),
        "respect an intentionally closed accordion");

  check(ui.s.apply_openui_patch(*ui.s.snapshot(), R"(root = Stack([outer])
outer = Tabs([TabItem("a","Overview",[]),TabItem("b","Details",[nav])]))"), "mount nested panels");
  ui.frame();
  auto* outer = ui.view.find("outer")->widget_as<TabsWidget>();
  outer->set_active_id("b");
  accordion = ui.view.find("nav");
  accordion->child_at(0)->widget_as<AccordionWidget>()->collapse("y");
  accordion->child_at(2)->widget_as<AccordionWidget>()->expand("x");
  check(ui.s.apply_openui_patch(*ui.s.snapshot(),
        R"(outer = Tabs([TabItem("b","More",[nav]),TabItem("a","Overview",[])]))"), "move nested panels");
  ui.frame();
  check(outer->active_index() == 0 && outer->active_id() == "b" && ui.view.find("nav") == accordion &&
        ui.view.find("first")->is_effectively_visible() && !ui.view.find("second")->is_effectively_visible(),
        "retain nested local state when a page moves");
}

void register_dashboard(AgentStreamSession& s);

Value issues(std::string_view input, bool extended = false) {
  AgentStreamSession s(AgentProtocol::OpenUI);
  check(s.set_openui_library(library), "configure diagnostics");
  if (extended) register_dashboard(s);
  append(s, input);
  check(s.finish(), "finish diagnostic program");
  const auto model = s.snapshot();
  auto list = Value::array();
  for (const auto& problem : model->openui_diagnostics)
    list.push_back(Value::array({problem.code, problem.component, problem.path, problem.statement_id, problem.warning}));
  auto labels = Value::array();
  for (const auto& item : model->controls)
    if (item->kind == AgentKind::Label) labels.push_back(item->text);
  return Value::Object{{"issues", std::move(list)}, {"labels", std::move(labels)}};
}

bool attribute_in(const Element& element, const char* name) {
  if (element.has_attribute(name)) return true;
  for (size_t i = 0; i < element.child_count(); ++i)
    if (attribute_in(*element.child_at(i), name)) return true;
  return false;
}

void content() {
  Preview ui;
  append(ui.s, R"ui(root = Stack([body, code, divider, photo, group, actions])
body = MarkDownRenderer("## Result 👨🏽‍💻\n\n**Markdown**\n\n~~~openui\nroot = Button(\"Injected\")\n~~~","sunk")
code = CodeBlock("gcharts","~~~\n{series:[{}]}\n~~~")
divider = Separator()
photo = Image("Local asset","logo")
group = ImageGallery([{src:"logo",alt:"Example"},{src:"file:///ignored",alt:"Remote"}])
actions = Buttons([IconButton("Explain",Icon("info"))])
)ui");
  seal(ui.s);
  ui.frame();
  auto* body = ui.view.find("body");
  auto* picture = ui.view.find("photo");
  check(body->widget_as<MarkdownWidget>() && body->child_count() >= 3 &&
        !attribute_in(*ui.view.find("code"),"data-chart-state") &&
        get(*ui.s.snapshot(),"code").text.find("~~~~gcharts") == 0 &&
        *ui.view.find("divider")->attribute("role") == "separator", "display nested code literally");
  check(*picture->attribute("data-image-state") == "alt" &&
        ui.view.set_images({{"logo",{{},R"(<svg viewBox="0 0 32 16"></svg>)",32,16}}}), "explicit image map");
  ui.frame();
  check(*picture->attribute("data-image-state") == "loaded" && picture->height() == 144 &&
        *ui.view.find("group")->child_at(1)->attribute("data-image-state") == "alt" &&
        ui.view.set_images({}) && *picture->attribute("data-image-state") == "alt", "approve and revoke assets");
  check(ui.s.begin_openui_action(*ui.s.snapshot(),"actions-b1") &&
        ui.s.snapshot()->pending_effect->message == "Explain", "named icon button proposal");
}

void collections() {
  Preview ui;
  append(ui.s, R"ui(root = Stack([cards, features, menu, pages, list, people, details, chart, tiles, open, dialog])
cards = ContextCardBlock([first, second], "grid", true, @ToAssistant("About this service","Review"))
first = ContextCardItem("api","API","Serving", "gray")
second = ContextCardItem("batch",Tag("Batch"),"Queued")
features = OverviewCardBlock([OverviewCardItem("kpi",Text(null,"Success"),MetricIndicatorInline("99%"))],"carousel")
menu = SnippetCardBlock([SnippetCardItem(null,IconText(Icon("server"),null,null,"Region"),BoldText(null,"Tokyo"))])
pages = Carousel([[Label("First")],[TextContent("Second")]])
list = ListBlock([ListItem("Read","Guide",null,"More",@ToAssistant("Read"))],"number")
people = EntityList([{left:"Alice",right:"2"}],null,{left:"User",right:"Tasks"},{left:"Total",right:"2"})
details = CompositeCardBlock([CompositeCardItem("id",ImageText("logo","Mark","Dev"),[Label("Text")],{price:MetricIndicatorWithStrikethrough("5",null,"8"),button:show})])
show = Button("Details",@Set($open,true))
chart = Slice("July",42)
tiles = VisualCardBlock([VisualCardItem(BoldText(null,"Load"),"m","bg",Tag("OK"))])
$open = false
open = Button("Open",@Set($open,true))
dialog = Modal("Details",$open,[TextContent("More")])
)ui");
  seal(ui.s);
  ui.frame();
  auto model = ui.s.snapshot();
  check(get(*model,"cards").kind == AgentKind::Grid && get(*model,"pages").panels.size() == 2 &&
        get(*model,"features").panels.size() == 1 && get(*model,"people").rows[1][0] == "Total" &&
        get(*model,"chart").text == "July  42" && !model->find("dialog"), "collection layouts");
  check(ui.s.begin_openui_action(*model,"cards-item2"), "select second card");
  const auto& effect = *ui.s.snapshot()->pending_effect;
  auto context = effect.params.at("context").get<std::string>();
  check(context.find("Review\nSelected item: ") == 0 && context.find(R"("itemId":"batch")") != context.npos &&
        context.find(R"("itemIndex":1)") != context.npos, "card context");
  check(ui.s.resume_openui_action(*ui.s.snapshot(),false) &&
        ui.s.apply_openui_action(*ui.s.snapshot(),"show"), "open details from footer");
  ui.frame();
  check(ui.view.find("dialog") && ui.s.apply_openui_action(*ui.s.snapshot(),"dialog-close"),
        "close with the reactive binding");
  ui.frame();
  check(!ui.view.find("dialog") && ui.s.begin_openui_action(*ui.s.snapshot(),"list-item1") &&
        ui.s.snapshot()->pending_effect->message == "Read", "list action");
}

void recovery() {
  AgentStreamSession s(AgentProtocol::OpenUI);
  check(s.set_openui_library(library), "diagnostic session");
  append(s, R"(root = Stack([head, bad, fallback, stats, submit])
head = CardHeader("Live")
bad = Label(42)
fallback = TextContent(@Unknown() || "Unavailable")
stats = Label(data)
data = Query("stats", {}, "Pending")
submit = Button("Submit")
)");
  check(s.finish(), "finish partial report");
  auto page = s.snapshot();
  check(!page->find("bad") && get(*page,"head").text == "Live" &&
        get(*page,"fallback").text == "Unavailable" && get(*page,"stats").text == "Pending" &&
        page->openui_diagnostics.size() == 2 && page->openui_diagnostics[0].statement_id == "bad" &&
        page->openui_diagnostics[0].path == "/text" && page->openui_diagnostics[1].code == "unknown-function" &&
        page->requests.empty() && s.poll_openui_queries().empty() &&
        !s.begin_openui_action(*page, "submit"), "recover siblings without effects");
  check(issues("page = Stack([])").at("issues")[0][4].get<bool>() &&
        issues("not a program").at("issues")[0][0] == "parse-failed", "entry diagnostics");
  AgentStreamSession retry(AgentProtocol::OpenUI);
  check(retry.set_openui_library(library), "retry profile");
  append(retry, "root = Stack([label])\nlabel = Label(false)\n");
  check(!retry.snapshot()->openui_diagnostics.empty(), "preview error");
  append(retry, "label = Label(\"Fixed\")\n");
  seal(retry);
  check(retry.snapshot()->openui_diagnostics.empty() && get(*retry.snapshot(),"label").text == "Fixed",
        "replace bad declaration");
}

Value preview_tree(const AgentSnapshot& model, size_t index) {
  const auto& control = *model.controls.at(index);
  auto tree = Value::array();
  tree.push_back(control.openui_info.value().component);
  if (control.kind == AgentKind::Label || control.kind == AgentKind::Button ||
      control.kind == AgentKind::RichText) tree.push_back(control.text);
  for (auto child : control.children) tree.push_back(preview_tree(model,child));
  return tree;
}

Value streaming_trees(const Value& chunks) {
  AgentStreamSession s(AgentProtocol::OpenUI);
  check(s.set_openui_library(library), "select inline library");
  auto trees = Value::array();
  for (size_t i = 0; i < chunks.size(); ++i) {
    append(s, chunks[i].get<std::string>());
    const auto model = s.snapshot();
    const auto& block = model->blocks.at(0);
    check(!model->closed() && block.creates && block.state == AgentBlockState::Preview &&
          model->diagnostics.empty() && model->requests.empty(), "preview chunk " + std::to_string(i));
    trees.push_back(preview_tree(*model,block.target));
  }
  seal(s);
  check(trees[trees.size()-1].dump() == preview_tree(*s.snapshot(),s.snapshot()->blocks.at(0).target).dump(),
        "last preview matches final controls");
  return trees;
}

void headings() {
  Preview ui;
  load(ui.s, R"ui(root = Stack([title,other])
title = CardHeader("Report\nSingapore", "Data from 4 sites")
other = Label("Status")
)ui");
  ui.frame();
  auto* title = ui.view.find("title");
  auto* next = ui.view.find("other");
  check(title && title->text() == "Report\nSingapore" && *title->attribute("role") == "heading" &&
        *title->attribute("aria-level") == "2" && title->parent_elem()->child_at(1)->text() == "Data from 4 sites" &&
        get(*ui.s.snapshot(),"title").text == "Report\nSingapore\nData from 4 sites", "two-line heading semantics");
  auto patch = [&](const char* edit) {
    check(ui.s.apply_openui_patch(*ui.s.snapshot(),edit), "update heading");
    ui.frame();
    check(ui.view.find("other") == next, "retain sibling while changing a header");
  };
  patch("title = InlineHeader(\"Region\")");
  check(ui.view.find("title") == title && *title->attribute("aria-level") == "3" &&
        title->parent_elem()->child_at(1)->attribute("hidden"), "clear a stale subtitle");
  patch("title = Label(\"Plain\")");
  auto* plain = ui.view.find("title");
  check(plain && plain != title && !plain->attribute("role") && plain->text() == "Plain", "switch to plain label");
  patch("title = CardHeader(null,\"No title\")");
  check(ui.view.find("title") == title && title->attribute("hidden") &&
        title->parent_elem()->child_at(1)->text() == "No title", "subtitle without a title");
  patch("title = CardHeader(\"Restored\")");
  check(!title->attribute("hidden") && title->text() == "Restored", "restore a hidden title");
}

void inline_stream() {
  Preview ui;
  auto& s = ui.s;
  append(s, R"(root = Stack([CardHeader("Summ)");
  auto first = s.snapshot();
  check(preview_tree(*first,0).dump() == R"(["Stack",["CardHeader","Summ"]])", "partial inline heading");
  append(s, "ary\"), Card([TextContent(\"");
  for (auto byte : std::string("你好 🇸🇬 👩🏽‍💻")) append(s, {&byte,1});
  append(s, R"raw( \"ok\" [)]\u0021"),Button("Review"),)raw");
  check(preview_tree(*s.snapshot(),0).dump() ==
        R"raw(["Stack",["CardHeader","Summary"],["Card",["TextContent","你好 🇸🇬 👩🏽‍💻 \"ok\" [)]!"],["Button","Review"]]])raw",
        "nested inline controls and UTF-8");
  ui.frame();
  check(ui.view.find("ui-b1") && ui.view.find("ui-b1")->widget_as<ButtonWidget>()->is_disabled() &&
        !s.begin_openui_action(*s.snapshot(),"ui-b1") && !s.save_openui_message(*s.snapshot()),
        "draft can't act or persist");
  append(s, R"(LineChart(["A","B"],[Series("Time",[1,)");
  auto incomplete = s.snapshot();
  check(incomplete->controls.size() == 6 && incomplete->controls.back()->kind == AgentKind::Chart &&
        Value::parse(incomplete->controls.back()->text).at("series")[0].at("data").dump() == "[1]",
        "retain completed siblings and the first delimited value");
  append(s, "2])])");
  check(s.snapshot()->controls.size() == 6 && s.snapshot()->controls.back()->kind == AgentKind::Chart,
        "show complete chart before parent closes");
  append(s, "])])");
  seal(s);
  ui.frame();
  check(s.snapshot()->blocks.front().state == AgentBlockState::Committed &&
        !s.begin_openui_action(*incomplete,"ui-b1") && s.begin_openui_action(*s.snapshot(),"ui-b1"),
        "only final plan is live");
  check(preview_tree(*first,0).dump() == R"(["Stack",["CardHeader","Summ"]])", "immutable preview");

  AgentStreamSession escaped(AgentProtocol::OpenUI);
  check(escaped.set_openui_library(library), "configure escaped emoji");
  append(escaped, "root = Stack([msg])\nmsg = Label(\"Unicode ");
  const auto plain = escaped.snapshot();
  append(escaped, "\\uD83C");
  check(escaped.snapshot() == plain, "hold an incomplete surrogate pair");
  append(escaped, "\\uDDF8\\uD83C\\uDDEC \\ud83d\\udc69\\ud83c\\udffd\\u200d\\ud83d\\udcbb");
  check(get(*escaped.snapshot(),"msg").text == "Unicode 🇸🇬 👩🏽‍💻", "escaped Unicode in an open string");
  append(escaped,"\")");
  seal(escaped);

  for (auto protocol : {AgentProtocol::OpenUI, AgentProtocol::OpenUIMessage}) {
    AgentStreamSession body(protocol);
    check(body.set_openui_library(library), "configure draft protocol");
    if (protocol == AgentProtocol::OpenUIMessage) append(body, "]]>openui:content\r\n");
    append(body, "root = Stack([title,extra])\r\ntitle = Label(\"A\")\r\n");
    append(body, "extra = TextContent(\"B");
    auto partial = body.snapshot();
    check(get(*partial,"extra").text == "B" && get(*partial,"title").text == "A", "pending reference");
    append(body, "\\u00");
    check(body.snapshot() == partial, "do not publish an incomplete escape");
    append(body, "21");
    check(get(*body.snapshot(),"extra").text == "B!", "complete split escape");
    auto rev = body.snapshot()->revision();
    body.cancel();
    check(body.snapshot()->cancelled() && body.snapshot()->revision() > rev &&
          body.snapshot()->blocks.size() == 1 && !body.snapshot()->find("extra") &&
          get(*body.snapshot(),"title").text == "A", "cancel restores the last complete statement");
  }

  AgentStreamSession malformed(AgentProtocol::OpenUI);
  check(malformed.set_openui_library(library), "configure truncated input");
  append(malformed, "root = Stack([Button(\"click\"),Label(\"A");
  check(malformed.snapshot()->find("ui-b1") && malformed.finish() &&
        malformed.snapshot()->blocks.front().state == AgentBlockState::Error &&
        !malformed.snapshot()->find("ui-b1") && !malformed.begin_openui_action(*malformed.snapshot(),"ui-b1"),
        "draft closers are never accepted by finish");

  AgentStreamSession data(AgentProtocol::OpenUI);
  check(data.set_openui_library(library), "configure draft query");
  append(data, "result = Query(\"status\", {}, \"loading\")\nroot = Stack([Label(result),Label(\"Hi");
  check(data.snapshot()->requests.empty() && data.snapshot()->controls.at(1)->text == "loading",
        "draft query has no host request");
  append(data, "\")])");
  seal(data);
  check(data.snapshot()->requests.size() == 1, "publish query once on finish");

  AgentStreamSession custom(AgentProtocol::OpenUI);
  int invocations = 0;
  check(custom.set_openui_library(library) && custom.register_openui_function({
    "FetchName", "Host value", {}, OpenUIType::String,
    [&](const Value::Object&) { ++invocations; return Value("host value"); }
  }), "register preview callback");
  append(custom, "root = Stack([Label(\"local");
  check(custom.snapshot()->controls.at(1)->text == "local", "unrelated extensions allow drafts");
  append(custom, "\"),Label(@FetchName())])");
  check(!invocations && custom.snapshot()->controls.size() == 2, "draft never invokes a host function");
  seal(custom);
  check(invocations == 1 && custom.snapshot()->controls.at(2)->text == "host value", "evaluate on commit");

  AgentStreamSession replaced(AgentProtocol::OpenUI);
  check(replaced.set_openui_library(library), "select redefinition profile");
  append(replaced, "root = Stack([title])\ntitle = Label(\"old\")\n");
  auto stable = replaced.snapshot();
  append(replaced, "title = Label(\"updated\")");
  check(stable == replaced.snapshot(), "preserve existing definition until commit");
  seal(replaced);
  check(get(*replaced.snapshot(),"title").text == "updated", "commit redefinition");

  AgentStreamSession forward(AgentProtocol::OpenUI);
  check(forward.set_openui_library(library), "configure forward references");
  append(forward, "root = Stack([Label(\"present\"),later])\n");
  check(forward.snapshot()->diagnostics.empty() && forward.finish() &&
        forward.snapshot()->openui_diagnostics.at(0).code == "unresolved", "report missing reference at finish");

  AgentStreamSession mixed(AgentProtocol::OpenUIMarkdown);
  check(mixed.set_openui_library(library), "select inline fence profile");
  append(mixed, "Report\n\n```openui\nroot = Stack([TextContent(\"数据");
  check(mixed.snapshot()->blocks.at(0).state == AgentBlockState::Preview &&
        mixed.snapshot()->controls.at(1)->text == "数据", "partial Markdown fence");
  append(mixed, "\")])\n```\n");
  seal(mixed);
}

void long_text_stream() {
  for (auto protocol : {AgentProtocol::OpenUI, AgentProtocol::OpenUIMessage, AgentProtocol::OpenUIMarkdown}) {
    AgentStreamSession s(protocol);
    check(s.set_openui_library(library), "configure long text");
    if (protocol == AgentProtocol::OpenUIMessage) append(s, "]]>openui:content\r\n");
    if (protocol == AgentProtocol::OpenUIMarkdown) append(s, "Report\n\n~~~openui\n");
    append(s, "root = Stack([intro,body,code])\nintro = Label(\"Ready\")\nbody = MarkDownRenderer(\n  \"");
    std::string content;
    const std::string chunk = "**项目** 🇸🇬 👩🏽‍💻 " + std::string(725,'a') + "。";
    for (int i = 0; i < 14; ++i) {
      append(s, "\\n\\n" + chunk);
      content += "\n\n" + chunk;
      const auto& text = get(*s.snapshot(),"body");
      check(text.kind == AgentKind::RichText && text.rich_text && text.text == content &&
            !s.snapshot()->closed() && s.snapshot()->requests.empty(), "keep previewing long Markdown");
    }
    auto earlier = s.snapshot();
    append(s, " draft\")\ncode = CodeBlock(\"cpp\",\"" + std::string(5100, 'x'));
    check(get(*s.snapshot(),"body").text == content + " draft" && get(*earlier,"body").text == content &&
          get(*s.snapshot(),"code").text.find(std::string(5100,'x')) != std::string::npos,
          "long code after Markdown, immutable snapshots");
    append(s, " final\")");
    check(get(*s.snapshot(),"code").text.find(" final") != std::string::npos,
          "publish the terminal short batch before newline");
    if (protocol == AgentProtocol::OpenUIMessage) append(s, "\r\n]]>openui:context\r\n{}\r\n]]>openui:end");
    if (protocol == AgentProtocol::OpenUIMarkdown) append(s, "\n~~~\n");
    seal(s);
    check(get(*s.snapshot(),"body").text == content + " draft" &&
          get(*s.snapshot(),"code").text.find(" final") != std::string::npos, "seal long document");
  }

  // Feed single bytes, including UTF-8 fragments that fall on sampling
  // boundaries. The text must progress even if a batch ends inside a scalar.
  AgentStreamSession bytes(AgentProtocol::OpenUIMessage);
  check(bytes.set_openui_library(library), "configure long framed program");
  append(bytes, "]]>openui:content\nroot = Stack([report])\nreport = TextContent(\"");
  std::string text;
  for (int i = 0; i < 3400; ++i) text += "📊🇸🇬进度";
  const auto start = bytes.snapshot()->revision();
  size_t shown = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    append(bytes, std::string_view(text).substr(i,1));
    const auto& current = get(*bytes.snapshot(),"report").text;
    check(current.size() >= shown && current.size() <= i+1 && i+1-current.size() <= 516, "bounded preview lag");
    if (current.size() != shown) {
      check(text.compare(0,current.size(),current) == 0 &&
            (current.size() == text.size() || (static_cast<unsigned char>(text[current.size()]) & 0xc0) != 0x80),
            "never emit split UTF-8");
      shown = current.size();
    }
  }
  check(bytes.snapshot()->revision() - start < 1500, "coalesce large text snapshots");
  append(bytes, "\")");
  check(get(*bytes.snapshot(),"report").text == text, "publish full open statement");
  seal(bytes);
  check(get(*bytes.snapshot(),"report").text == text, "long plain text round trip");

  Preview ui;
  append(ui.s, "root = Stack([first,report])\nfirst = Label(\"Keep\")\nreport = MarkDownRenderer(\"" +
               std::string(5200,'x') + "\\uD83D");
  auto first = ui.s.snapshot();
  check(get(*first,"report").text.size() == 5200, "keep prefix before partial surrogate");
  ui.frame();
  auto* markdown = ui.view.find("report");
  append(ui.s, "\\uDE80\\n\\n" + std::string(512,'a') + "\\");
  ui.frame();
  check(markdown && ui.view.find("report") == markdown &&
        get(*ui.s.snapshot(),"report").text.substr(5200) == "🚀\n\n" + std::string(512,'a'),
        "reuse a projected Markdown widget while waiting for an escape");
  ui.s.cancel();
  check(ui.s.snapshot()->cancelled() && !ui.s.snapshot()->find("report") &&
        get(*ui.s.snapshot(),"first").text == "Keep", "discard long draft on cancellation");

  AgentStreamSession invalid(AgentProtocol::OpenUI);
  check(invalid.set_openui_library(library), "configure invalid draft");
  append(invalid, "root = Stack([TextContent(\"" + std::string(8192,'x'));
  check(invalid.snapshot()->controls.size() == 2 && invalid.finish() &&
        invalid.snapshot()->blocks.at(0).state == AgentBlockState::Error, "strict parse of large unfinished root");
}

void record_boundaries() {
  for (auto protocol : {AgentProtocol::OpenUI, AgentProtocol::OpenUIMessage, AgentProtocol::OpenUIMarkdown}) {
    AgentStreamSession s(protocol);
    check(s.set_openui_library(library), "select record profile");
    if (protocol == AgentProtocol::OpenUIMessage) append(s,"]]>openui:content\n");
    if (protocol == AgentProtocol::OpenUIMarkdown) append(s,"~~~openui\n");
    append(s, R"ui(root = Stack([list,summary])
summary = TextContent(rows.length + "/" + @Count(rows) + " " + rows[0]["odd key"])
list = Table([Col("Keys", rows.key),Col("Mapped",@Each(rows,"rows",rows.key)),Col("Missing",rows.extra)])
rows = [{key:"A\"👩🏽‍💻","odd key":"🇸🇬",extra:true},)ui");
    const auto one = s.snapshot();
    check(get(*one,"summary").text == "1/1 🇸🇬" &&
          get(*one,"list").rows.at(0) == std::vector<std::string>{"A\"👩🏽‍💻","A\"👩🏽‍💻","true"},
          "literal projection respects escaping, indirect keys and loop shadowing");
    append(s,"{key:\"B\"},");
    const auto two = s.snapshot();
    check(get(*two,"list").rows.at(1) == std::vector<std::string>{"B","B",""} &&
          get(*two,"summary").text == "2/2 🇸🇬", "missing flat field projects as null");
    append(s,"{key:\"C\",nested:{id:1},extra:-1}]");
    const auto three = s.snapshot();
    check(get(*three,"summary").text == "3/3 🇸🇬" &&
          get(*three,"list").rows.at(2) == std::vector<std::string>{"C","C","-1"},
          "switch to nested record evaluation without losing the prefix");
    if (protocol == AgentProtocol::OpenUIMarkdown) append(s,"\n~~~\n");
    check(s.finish() && get(*s.snapshot(),"list").rows == get(*three,"list").rows &&
          get(*two,"list").rows.size() == 2 && get(*one,"list").rows.size() == 1,
          "finishing a mixed array preserves all earlier snapshots");
  }
  for (size_t extra : {0u,1u}) {
    AgentStreamSession s(AgentProtocol::OpenUI);
    check(s.set_openui_library(library), "select boundary profile");
    std::string prefix = "root = Stack([total])\ntotal = TextContent(\"\"+@Count(data))\ndata = [";
    // The JSON encoding quotes each x key, adding two bytes per row.
    // Sixty-four {"x":""} rows with separators take 577 bytes.
    for (int i = 0; i < 63; ++i) prefix += "{x:\"" + std::string(1015,'a') + "\"},";
    append(s,prefix);
    const auto first = s.snapshot();
    check(get(*first,"total").text == "63", "large preview before boundary");
    append(s,"{x:\"" + std::string(65536 + extra - 577 - 63 * 1015,'b') + "\"}]");
    if (!extra) {
      check(get(*s.snapshot(),"total").text == "64", "exactly 64 KiB of encoded records");
      seal(s);
      check(get(*s.snapshot(),"total").text == "64", "commit at data limit");
    } else {
      check(get(*s.snapshot(),"total").text == "63" && s.finish() &&
            s.snapshot()->blocks.at(0).state == AgentBlockState::Error, "reject the first excess encoded byte");
    }
    check(get(*first,"total").text == "63", "immutable snapshot near data limit");
  }
}

void data_stream() {
  Preview ui;
  auto& s = ui.s;
  append(s, R"ui(root = Stack([latest,plot,grid])
latest = TextContent(rows.length + " / " + rows[rows.length - 1].key)
plot = LineChart(rows.key,[Series("Samples",rows.ms)])
grid = Table([Col("Key",rows.key),Col("Value",rows.ms)])
rows = [
  {key:"1,]🚀",ms:12,detail:[1,2]},
  {key:"sec)ui");
  auto one = s.snapshot();
  check(get(*one,"grid").rows.size() == 1 && get(*one,"grid").rows[0][0] == "1,]🚀" &&
        get(*one,"latest").text == "1 / 1,]🚀", "one complete record");
  ui.frame();
  auto* plot = ui.view.find("plot");
  auto* grid = ui.view.find("grid");
  check(plot && grid, "mount data preview");
  append(s, "ond\",ms:-1");
  check(s.snapshot() == one, "hold a partial number");
  append(s, "2},\r\n");
  check(get(*s.snapshot(),"grid").rows.at(1).at(1) == "-12" && get(*one,"grid").rows.size() == 1 &&
        get(*s.snapshot(),"latest").text == "2 / second" && get(*one,"latest").text == "1 / 1,]🚀",
        "negative record, immutable earlier frame");
  ui.frame();
  check(ui.view.find("plot") == plot && ui.view.find("grid") == grid, "reuse preview chart and table");
  append(s, R"ui({key:"third",ms:42}])ui");
  auto three = s.snapshot();
  check(get(*three,"grid").rows.size() == 3 && get(*three,"latest").text == "3 / third",
        "last record before line break");
  seal(s);
  ui.frame();
  ui.chart("plot");
  check(ui.view.find("plot") == plot && ui.view.find("grid") == grid &&
        get(*s.snapshot(),"plot").text == get(*three,"plot").text, "promote data preview in place");

  for (auto protocol : {AgentProtocol::OpenUI, AgentProtocol::OpenUIMessage, AgentProtocol::OpenUIMarkdown}) {
    AgentStreamSession stream(protocol);
    check(stream.set_openui_library(library), "select data profile");
    const bool mixed = protocol == AgentProtocol::OpenUIMarkdown;
    if (mixed) append(stream, "Samples\n\n```openui\n");
    if (protocol == AgentProtocol::OpenUIMessage) append(stream, "]]>openui:content\r\n");
    append(stream, "root = Stack([list, summary])\nlist = Table([Col(\"Id\", rows.id),Col(\"Text\",rows.text)])\n"
                   "summary = TextContent(\"\" + @Count(rows))\nrows = [\r\n");
    for (int i = 1; i <= 96; ++i) {
      const auto key = std::to_string(i);
      auto before_row = stream.snapshot();
      const std::string row = "{id:" + key + ",\r\n text:\"🇸🇬, \\\"one\\\" ] 👩🏽‍💻\",values:[-1,2,{x:3}]}";
      if (i == 1 || i == 95) {
        for (char byte : row) append(stream,{&byte,1});
      } else append(stream,row);
      if (i > 1)
        check(get(*stream.snapshot(),"list").rows.size() == static_cast<size_t>(i - 1) &&
              before_row->find("list") == stream.snapshot()->find("list"), "reuse table until row delimiter");
      append(stream,i == 96 ? "]" : ",\r\n");
      const auto& rows = get(*stream.snapshot(),"list").rows;
      check(rows.size() == static_cast<size_t>(i) && rows.back().at(0) == key &&
            rows.back().at(1) == "🇸🇬, \"one\" ] 👩🏽‍💻" && get(*stream.snapshot(),"summary").text == key,
            "progress beyond 4 KiB " + key);
    }
    check(stream.source().size() > 4096 && !stream.closed(), "large data stream stays open");
    if (mixed) append(stream,"\n```\n");
    seal(stream);
    check(get(*stream.snapshot(),"list").rows.size() == 96, "large data stream commits exactly once");
  }

  AgentStreamSession broken(AgentProtocol::OpenUI);
  check(broken.set_openui_library(library), "configure malformed records");
  append(broken, "root = Stack([summary])\nsummary = Label(\"\" + @Count(rows))\nrows = [1,");
  auto good = broken.snapshot();
  append(broken,",2,3]");
  check(broken.snapshot() == good && get(*good,"summary").text == "1" && broken.finish() &&
        !broken.snapshot()->diagnostics.empty() && !broken.snapshot()->find("summary"),
        "stop at the first invalid item and strictly parse the incomplete declaration at finish");
}

void mixed() {
  AgentStreamSession s(AgentProtocol::OpenUIMarkdown);
  check(s.set_openui_library(library), "select mixed library");
  append(s, "Report\n\n```openui-lang\nroot = Card([\n plot\n])\nplot = PieChart(\n");
  check(!s.snapshot()->find("plot"), "wait for chart arguments in an open fence");
  append(s, "[\"A\"],\n[1])\n");
  check(get(*s.snapshot(),"plot").kind == AgentKind::Chart &&
        s.snapshot()->blocks.front().state == AgentBlockState::Preview, "preview multiline chart");
  append(s, "```\n\n```openui\nroot = Stack([Input(\"q\")])\n```\n");
  check(s.finish() && s.snapshot()->blocks.size() == 2 && get(*s.snapshot(),"plot").kind == AgentKind::Chart &&
        s.snapshot()->blocks.back().state == AgentBlockState::Error && !s.snapshot()->find("q"),
        "display-only mixed profile");
  AgentStreamSession native(AgentProtocol::OpenUI);
  append(native, "root = Card([TextContent(\"A\")])\n");
  check(native.finish() && !native.snapshot()->blocks.front().creates, "preserve native signatures");

  AgentStreamSession pages(AgentProtocol::OpenUIMarkdown);
  check(pages.set_openui_library(library), "select multi-fence library");
  append(pages,"```openui\nroot = Stack([a])\na = TextContent(\"first");
  check(get(*pages.snapshot(),"a").text == "first", "first fence draft");
  append(pages,"\")\n```\n\nBetween\n\n~~~openui-lang\nroot = Stack([b])\nb = TextContent(\"second");
  auto second = pages.snapshot();
  check(second->blocks.size() == 2 && get(*second,"a").text == "first" &&
        get(*second,"b").text == "second", "independent second fence draft");
  append(pages,"\\u00");
  check(pages.snapshot()->find("b") == second->find("b"), "preserve draft on split JSON escape");
  append(pages,"21");
  check(get(*pages.snapshot(),"b").text == "second!", "extend second fence draft");
  pages.cancel();
  check(pages.snapshot()->blocks.back().state == AgentBlockState::Cancelled &&
        !pages.snapshot()->find("b") && get(*pages.snapshot(),"a").text == "first",
        "mixed cancellation keeps only completed fences");
}

void transport() {
  for (auto protocol : {AgentProtocol::DisplayV1, AgentProtocol::InteractiveV2}) {
    AgentStreamSession other(protocol);
    check(!other.set_openui_library(library), "reject component overrides on other protocols");
  }
  AgentStreamSession wire(AgentProtocol::OpenUIMessage);
  check(wire.set_openui_library(library), "select framed library");
  append(wire, "]]>openui:content\nroot = TextContent(\"literal ]]>openui:context and ]]>openui:end");
  check(get(*wire.snapshot(),"root").text == "literal ]]>openui:context and ]]>openui:end",
        "only inline content markers restart the program");
  append(wire, "]]>openui:content?library=other");
  check(get(*wire.snapshot(),"root").text.find("library") == std::string::npos, "hide restart metadata");
  append(wire, "\n");
  append(wire, "root = TextContent(\"partial");
  append(wire, "]]>openui:content\r");
  check(get(*wire.snapshot(),"root").text == "partial", "hide split CRLF restart marker");
  append(wire, "\n");
  append(wire, "]]>openui:content\r\nroot = Stack([\r\nLabel(\"old\"),\r\n");
  const std::string source =
      "root = Card([\r\n heading,\r\n Input(\"memo\")\r\n])\r\n"
      "heading = TextContent($title)\r\n$title = \"初始 👩🏽‍💻\"";
  const auto message = build_openui_message({source,
      R"({"formState":{"$title":"untrusted","memo":{"componentType":"Input","value":"override"}}})",
      {{"library","Native"}},true});
  for (size_t i = 0; i < message.size(); ++i) {
    append(wire, std::string_view(message).substr(i,1));
    check(!wire.closed() && !wire.set_openui_library(OpenUILibrary::Native) &&
          wire.snapshot()->requests.empty(), "envelope cannot change profile or seal program");
  }
  check(get(*wire.snapshot(),"heading").text == "初始 👩🏽‍💻", "preview restarted body before finish");
  seal(wire);
  check(wire.openui_content() == source && get(*wire.snapshot(),"memo").initial_value.empty() &&
        get(*wire.snapshot(),"heading").text == "初始 👩🏽‍💻", "ignore incoming context and attributes");
  check(wire.edit_openui_fields(*wire.snapshot(), {{"memo",std::string("edited 🇸🇬")}}) &&
        wire.apply_openui_patch(*wire.snapshot(),"heading = TextContent(\n  $title + \" ✓\"\n)\n"),
        "edit a completed framed program");
  auto saved = wire.save_openui_message(*wire.snapshot(),{},OpenUIStateFormat::Chat);
  AgentStreamSession restored(AgentProtocol::OpenUI);
  check(saved && restored.set_openui_library(library) && restored.restore_openui_message(*saved) &&
        get(*restored.snapshot(),"heading").text == "初始 👩🏽‍💻 ✓" &&
        get(*restored.snapshot(),"memo").initial_value == "edited 🇸🇬" &&
        restored.openui_content() == wire.openui_content(), "restore edited multiline body and local fields");
}

std::string read(std::istream& stream) {
  return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

void native_registry() {
  const auto recovered = issues(R"(root = Stack([Label("OK"),Chart(1),Progress("bad"),Badge(null),Chart(),Label("After")]))",true);
  check(recovered.at("labels") == Value::array({"OK","After"}) && recovered.at("issues").size() == 4 &&
        recovered.at("issues")[0][0] == "type-mismatch" && recovered.at("issues")[0][2] == "/option",
        "an invalid extension must not discard neighboring ReactUI components");
  AgentStreamSession strict(AgentProtocol::OpenUI);
  check(!strict.register_openui_native_component("Progress") && strict.set_openui_library(library),
        "extensions require an explicit ReactUI session");
  append(strict,"root = Stack([Label(\"plain\"),Progress(50)])\n");
  check(strict.finish() && strict.snapshot()->openui_diagnostics.size() == 1 &&
        strict.snapshot()->openui_diagnostics.front().code == "unknown-component" &&
        !strict.register_openui_native_component("Progress"), "no implicit extensions");

  AgentStreamSession s(AgentProtocol::OpenUI);
  check(s.set_openui_library(library), "configure registry");
  for (auto name : {"Card","Stack","Table","Label","Input","Select","Button","TextContent","Unknown"})
    check(!s.register_openui_native_component(name), "cannot override or invent " + std::string(name));
  for (auto alias : {"Bad alias","Query","Set","ActionExpression","constructor","prototype","Label","TableRow"})
    check(!s.register_openui_native_component("Progress",alias), "reserved alias " + std::string(alias));
  check(s.register_openui_native_component("Table","DataTable") &&
        s.register_openui_native_component("Grid") && s.register_openui_native_component("Progress") &&
        !s.register_openui_native_component("Tree","Progress") &&
        !s.set_openui_library(OpenUILibrary::Native), "alias and library selection are stable");
  OpenUIFunction fn{"Percent","Return the percentage.",{},OpenUIType::Number,[](const auto&) {return 25;}};
  check(s.register_openui_function(fn) && s.register_openui_action({"Notify","", {}}) &&
        !s.register_openui_native_component("Badge","Percent") &&
        !s.register_openui_native_component("List","Notify") &&
        !s.register_openui_action({"Grid","",{}}), "component, action and function names are disjoint");
  fn.name = "DataTable";
  check(!s.register_openui_function(fn), "component alias is reserved for calls");
  const auto schema = Value::parse(s.openui_library_schema());
  const auto& defs = schema.at("$defs");
  check(schema.at("properties").size() == 85 && !defs.contains("Chart") &&
        defs.at("DataTable").at("properties").contains("rows") &&
        !defs.at("Table").at("properties").contains("rows") &&
        schema.at("functions").contains("Percent") && schema.at("actions").contains("Notify"),
        "export only selected components and preserve the official Table");
  for (bool edit : {false,true}) {
    auto prompt = s.openui_system_prompt(edit);
    check(prompt.find("DataTable(columns: array, rows: array)") != std::string::npos &&
          prompt.find("Progress(value: number, label?: string)") != std::string::npos &&
          prompt.find("\nChart(") == std::string::npos && prompt.find("gCharts") == std::string::npos,
          "prompt and edit prompt match the registry");
  }
  append(s,"root = Stack([group,standard,alias])\ngroup = Grid(2,[TextContent(\"Ready\"),");
  check(get(*s.snapshot(),"group").children.size() == 1 && !s.register_openui_native_component("List"),
        "incomplete native container can display a standard child");
  append(s,R"ui(Progress(25)])
standard = Table([Col("Site",["A"])])
alias = DataTable(["Status"],[["ok"],)ui");
  check(get(*s.snapshot(),"alias").rows.size() == 1, "stream native table rows under a new name");
  append(s,"[\"done\"]])");
  seal(s);
  const auto first = s.snapshot();
  check(get(*first,"alias").rows.size() == 2 && get(*first,"standard").rows[0][0] == "A" &&
        get(*first,"group").children.size() == 2, "standard and aliased native components coexist");
  check(!s.apply_openui_patch(*first,"alias = Chart({series:[]})") && first == s.snapshot() &&
        s.apply_openui_patch(*first,"alias = DataTable([\"Status\"],[[\"patched\"]])") &&
        get(*s.snapshot(),"alias").rows[0][0] == "patched", "patch respects the same component set");
  check(s.apply_openui_patch(*s.snapshot(),"group = Progress(@Percent())") &&
        get(*s.snapshot(),"group").value == 25, "host function feeds the registered component");
}

void native_form_extensions() {
  auto fields = [](AgentStreamSession& s) {
    check(s.register_openui_native_component("Checkbox","Flag") &&
          s.register_openui_native_component("Input","ShortText") &&
          s.register_openui_native_component("Select","Picker") &&
          s.register_openui_native_component("Button","Submit") &&
          s.register_openui_native_component("Card","Panel"), "register form components");
  };
  Preview ui;
  auto& s = ui.s;
  fields(s);
  append(s, R"ui(root = Stack([summary,editor,outside])
$active = false
$code = "abc"
$mode = "a"
$outside = true
summary = Panel("Details",[TextContent($code),Tag($active ? "on" : "off")])
editor = Form("report",Buttons([send]),[name,active,code,mode])
name = FormControl("Name",Input("owner",null,"text",{required:true}))
active = FormControl("Alerts",Flag("Default",$active))
code = FormControl("Code",ShortText("Fallback",$code))
mode = FormControl("Mode",Picker("Choose",$mode,[{key:"a",text:"A"},{key:"b",text:"B"}]))
send = Submit("Share",@ToAssistant("Send " + $code))
outside = Flag("Outside",$outside)
)ui");
  seal(s);
  ui.frame();
  check(get(*s.snapshot(),"active").text == "Alerts" &&
        get(*s.snapshot(),"code").openui_info->form == "report" &&
        ui.view.find("active")->widget_as<CheckboxWidget>() &&
        ui.view.find("mode")->widget_as<SelectWidget>() &&
        !s.begin_openui_action(*s.snapshot(),"send"), "ReactUI form labels and validation apply to native controls");
  check(s.edit_openui_fields(*s.snapshot(), {{"report-owner",std::string("Lin")},{"active",true},
        {"code",std::string("new")},{"mode",std::string("b")}}), "atomically edit native and standard fields");
  auto ready = s.snapshot();
  check(!s.edit_openui_fields(*ready,{{"active",std::string("yes")}}) &&
        !s.edit_openui_fields(*ready,{{"mode",std::string("absent")}}) && ready == s.snapshot(),
        "reject invalid edits without updating the view");
  auto saved = s.save_openui_message(*ready,{},OpenUIStateFormat::Chat);
  AgentStreamSession copy(AgentProtocol::OpenUI);
  check(saved && copy.set_openui_library(library) && !copy.restore_openui_message(*saved) &&
        !copy.snapshot(), "saved content cannot register components");
  fields(copy);
  check(copy.restore_openui_message(*saved) && get(*copy.snapshot(),"report-owner").initial_value == "Lin" &&
        get(*copy.snapshot(),"active").checked && get(*copy.snapshot(),"mode").initial_value == "b" &&
        get(*copy.snapshot(),"code").initial_value == "new", "restore local fields and explicit bindings together");
  check(s.begin_openui_action(*ready,"send"),"review native submit");
  auto paused = s.snapshot();
  auto event = s.openui_event_json(*paused,{"active","mode","report-owner"});
  check(event && !s.openui_event_json(*paused,{"outside"}) && !s.edit_openui_fields(*paused,{{"active",false}}),
        "only the active form can contribute fields during review");
  auto payload = Value::parse(*event);
  const auto& form = payload.at("formState").at("report");
  check(form.size() == 3 && form.at("active").at("componentType") == "Flag" &&
        form.at("active").at("value") == true && form.at("mode").at("value") == "b" &&
        form.at("owner").at("value") == "Lin" && payload.at("humanFriendlyMessage") == "Send new" &&
        s.resume_openui_action(*paused,false), "registered field names survive event serialization");
  auto original = s.snapshot();
  check(!s.apply_openui_patch(*original,"active = FormControl(\"Bad\",Panel(\"No\",[]))") &&
        !s.apply_openui_patch(*original,"active = FormControl(\"Bad\",Flag(\"A\",true))") &&
        original == s.snapshot(), "invalid native field patches cannot replace the form");
}

void inline_native_charts() {
  for (const auto protocol : {AgentProtocol::OpenUI, AgentProtocol::OpenUIMessage, AgentProtocol::OpenUIMarkdown}) {
    const bool markdown = protocol == AgentProtocol::OpenUIMarkdown;
    const bool message = protocol == AgentProtocol::OpenUIMessage;
    for (bool dataset : {false,true}) for (bool react : {false,true}) {
      if (markdown && !react) continue;
      AgentStreamSession s(protocol);
      if (react) check(s.set_openui_library(library) && s.register_openui_native_component("Chart","GeoPlot"),
                       "register a chart alias");
      std::string start = markdown ? "~~~openui\n" : message ? "]]>openui:content\n" : "";
      start += "root = Stack([plot])\nplot = ";
      start += react ? "GeoPlot(" : "Chart(";
      start += R"({geo:{map:"world"},)";
      start += dataset ? R"(series:{type:"scatter",coordinateSystem:"geo"},dataset:[{source:[)" :
                         R"(series:[{type:"scatter",coordinateSystem:"geo",data:[)";
      start += dataset ? R"(["Singapore",46])" : R"({name:"Singapore",value:46})";
      append(s,start);
      check(!s.snapshot()->find("plot"), "hold an undelimited first chart record");
      append(s,",");
      const auto first = s.snapshot();
      auto rows = [&](const AgentSnapshot& page) -> Value {
        const auto option = Value::parse(get(page,"plot").text);
        return dataset ? option.at("dataset")[0].at("source") : option.at("series")[0].at("data");
      };
      check(rows(*first).size() == 1 && first->requests.empty() && !first->closed(),
            "one complete inline geographic record");
      const std::string second = dataset ? R"(["Japan",1.32e2])" :
          R"({name:"Japan",labelText:"🇯🇵 👩🏽‍💻, ]}",value:1.32e2})";
      for (const char c : second) {
        append(s,std::string_view(&c,1));
        check(first->find("plot") == s.snapshot()->find("plot"),
              "partial exponent, emoji and nested separators preserve the last plot");
      }
      append(s,"]");
      const auto complete = rows(*s.snapshot());
      check(complete.size() == 2 && (dataset ? complete[1][1] : complete[1].at("value")) == 132 &&
            rows(*first).size() == 1, "closing data bracket publishes the last complete row");
      append(s,std::string("}]})\n") + (markdown ? "~~~\n" : message ? "]]>openui:end\n" : ""));
      seal(s);
      check(rows(*s.snapshot()) == complete,"strict final parse agrees with the preview");
    }
  }
  Preview ui;
  check(ui.s.register_openui_native_component("Chart"),"nested inline plot");
  append(ui.s,R"(root = Stack([TextContent("Live"),Chart({series:{type:"line",data:[1,2,3e)");
  ui.frame();
  auto page = ui.s.snapshot();
  check(page->controls.size() == 3 && page->controls.back()->kind == AgentKind::Chart &&
        Value::parse(page->controls.back()->text).at("series").at("data") == Value::array({1,2}),
        "ReactUI container previews a singleton native series");
  ui.s.cancel();
  check(ui.s.snapshot()->cancelled() && ui.s.snapshot()->controls.empty(), "discard provisional chart on cancel");
  for (auto prefix : {R"(xAxis:{data:["A",)",R"(dataset:{source:[[1,2],)",R"(series:[{data:[1,)",
                      R"(series:[{type:"bar",itemStyle:{data:[1,)"}) {
    AgentStreamSession s(AgentProtocol::OpenUI);
    append(s,std::string("root = Chart({") + prefix);
    check(!s.snapshot()->find("root"),"unrelated data or incomplete options must not mount a plot");
  }
}

void native_transports() {
  const std::string start = R"ui(root = Stack([title,map,details])
title = TextContent("Latency")
map = Chart({geo:{map:"world"},dataset:{source:rows},series:[{type:"scatter",coordinateSystem:"geo"}]})
details = Table([Col("Region",rows.0),Col("ms",rows.1,"number")])
rows = [["Singapore",46],)ui";
  const std::string end = "[\"Japan\",132]]\n";
  for (auto protocol : {AgentProtocol::OpenUI, AgentProtocol::OpenUIMessage, AgentProtocol::OpenUIMarkdown}) {
    const bool markdown = protocol == AgentProtocol::OpenUIMarkdown;
    const bool message = protocol == AgentProtocol::OpenUIMessage;
    const std::string prefix = markdown ? "Before\n\n~~~openui\n" : message ? "]]>openui:content?library=Native\n" : "";
    const std::string suffix = markdown ? "~~~\n\nAfter" : message ? "]]>openui:end\n" : "";
    for (bool cancel : {false,true}) {
      AgentStreamSession s(protocol);
      check(s.set_openui_library(library) && s.register_openui_native_component("Chart"),
            "select a chart without enabling interactivity");
      if (markdown) for (auto component : {"Input","Checkbox","Select","Button"})
        check(!s.register_openui_native_component(component,"Extra"),"no extensions for interactive Markdown fields");
      append(s,prefix + start);
      auto draft = s.snapshot();
      check(get(*draft,"map").kind == AgentKind::Chart && get(*draft,"details").rows.size() == 1 &&
            draft->requests.empty() && !draft->closed() && !s.register_openui_native_component("Badge"),
            "one atomic preview with registered native map, protocol " + std::to_string(static_cast<int>(protocol)));
      if (cancel) {
        s.cancel();
        check(!s.snapshot()->find("map") && !s.snapshot()->find("details"), "discard incomplete map and table");
        continue;
      }
      for (const char c : end + suffix) append(s,std::string_view(&c,1));
      seal(s);
      auto page = s.snapshot();
      check(get(*page,"details").rows.at(1).at(0) == "Japan" &&
            Value::parse(get(*page,"map").text).at("dataset").at("source").size() == 2 &&
            get(*draft,"details").rows.size() == 1 && page->requests.empty(),
            "same chart and table in raw programs, messages and Markdown");
    }
  }
  AgentStreamSession limited(AgentProtocol::OpenUI);
  check(limited.set_openui_library(library) && limited.register_openui_native_component("Chart") &&
        limited.register_openui_native_component("Mermaid", "Flow"),
        "mixed chart capacity");
  append(limited,R"ui(root = Stack([a,b])
a = Stack([n,n,n,n,n,n,n,n,n,n,n,n])
b = Stack([r,r,r,r,r,r,r,r,r,r,r,r])
n = Chart({series:[{type:"bar",data:[1]}]})
r = BarChart(["a"],[Series("s",[1])])
)ui");
  seal(limited);
  const auto full = limited.snapshot();
  check(full->controls.size() == 27 &&
        !limited.apply_openui_patch(*full,"root = Stack([a,b,n])") &&
        !limited.apply_openui_patch(*full,"root = Stack([a,b,r])") &&
        !limited.apply_openui_patch(*full,"root = Stack([a,b,Flow(\"graph LR; A --> B\")])") &&
        limited.snapshot() == full, "native and standard plots and diagrams share the same chart limit");
}

void register_dashboard(AgentStreamSession& s) {
  check(s.use_standard_openui_library(), "standard OpenUI registry");
}

Value document_frames(std::string_view source) {
  Stream response;
  auto frames = Value::array();
  while (!source.empty()) {
    const auto end = source.find('\n');
    const auto line = source.substr(0,end == source.npos ? source.size() : end + 1);
    source.remove_prefix(line.size());
    check(response.append(line) == AgentAppend::Accepted && response.flush(), "stream Markdown fixture");
    const auto page = response.snapshot();
    const auto* table = page->find("sites");
    if (!table || table->rows.size() == frames.size()) continue;
    const auto chart = Value::parse(get(*page,"chart").text);
    Value frame = Value::object();
    frame["panels"] = Value::array();
    for (const auto& panel : get(*page,"views").panels)
      frame["panels"].push_back(Value::Array{panel.key,panel.title});
    frame["flow"] = get(*page,"flow").text;
    frame["status"] = get(*page,"status").text;
    frame["progress"] = get(*page,"progress").value;
    frame["labels"] = chart.at("xAxis").at("data");
    frame["values"] = chart.at("series")[0].at("data");
    frame["rows"] = Value::array();
    for (const auto& row : table->rows) frame["rows"].push_back(Value::Array{row.at(0),row.at(1),row.at(2)});
    frames.push_back(std::move(frame));
  }
  check(response.finish() && response.snapshot()->diagnostics.empty(), "finish Markdown fixture");
  const auto fences = MarkdownWidget::top_level_fences(response.snapshot()->document,true);
  check(fences.size() == 1 && fences.front().info == "openui", "one canonical program");
  // The schema's property order carries the positional argument order.
  return Value::Object{{"schema",response.schema()},{"source",fences.front().body},
                       {"frames",std::move(frames)}};
}

Value dashboard_frames(std::string_view source) {
  AgentStreamSession s(AgentProtocol::OpenUI);
  check(s.set_openui_library(library), "select dashboard library");
  register_dashboard(s);
  auto frames = Value::array();
  auto capture = [&] {
    const auto page = s.snapshot();
    auto frame = Value::object();
    frame["option"] = Value::parse(get(*page,"regions").text);
    frame["status"] = get(*page,"status").text;
    frame["average"] = get(*page,"progress").value;
    frame["pending"] = get(*page,"filter").checked;
    if (const auto* table = page->find("table")) {
      auto rows = Value::array();
      for (const auto& row : table->rows) rows.push_back(Value::Array{row.at(0),row.at(1)});
      frame["rows"] = std::move(rows);
    } else {
      const auto bars = Value::parse(get(*page,"bars").text);
      frame["labels"] = bars.at("xAxis").at("data");
      frame["values"] = bars.at("series")[0].at("data");
    }
    if (page->closed()) {
      check(s.begin_openui_action(*page,"send",{"$pending","$details"}),"review rollout");
      const auto paused = s.snapshot();
      const auto event = s.openui_event_json(*paused);
      check(event && s.resume_openui_action(*paused,false),"decline rollout delivery");
      frame["event"] = Value::parse(*event);
    } else {
      check(!s.begin_openui_action(*page,"send") && page->requests.empty() &&
            page->diagnostics.empty(), "read-only rollout draft");
    }
    frames.push_back(std::move(frame));
  };
  size_t count = 0;
  while (!source.empty()) {
    auto end = source.find('\n');
    auto line = source.substr(0,end == source.npos ? end : end+1);
    append(s,line);
    source.remove_prefix(line.size());
    const auto* map = s.snapshot()->find("regions");
    if (map && !source.empty()) {
      const auto n = Value::parse(map->text).at("series")[0].at("data").size();
      if (n > count && n < 4) capture();
      count = n;
    }
  }
  seal(s);
  capture();
  for (std::string_view change : {"filter","view","all","view"}) {
    if (change == "view") check(s.apply_openui_action(*s.snapshot(),"view"),"switch rollout view");
    else check(s.edit_openui_fields(*s.snapshot(),{{"filter",change == "filter"}}),"filter rollout");
    capture();
  }
  return frames;
}

Value gallery(std::string source) {
  auto doc = MarkdownWidget::prepare(std::move(source));
  check(bool(doc), "read gallery");
  auto programs = Value::array();
  for (const auto& fence : MarkdownWidget::top_level_fences(doc,true)) {
    if (fence.info != "openui") continue;
    try {
      Preview ui;
      register_dashboard(ui.s);
      for (size_t offset = 0; offset < fence.body.size(); offset += 23) {
        append(ui.s, std::string_view(fence.body).substr(offset,23));
        ui.frame();
      }
      seal(ui.s);
      ui.frame();
      auto page = ui.s.snapshot();
      for (const auto& control : page->controls) {
        if (control->id.empty()) continue;
        check(ui.view.find(control->id) != nullptr, "mount " + control->id);
        if (control->is_plot()) ui.chart(control->id);
      }
      programs.push_back(fence.body);
    } catch (const std::exception& e) {
      throw std::runtime_error("Gallery " + std::to_string(programs.size()+1) + " " + e.what());
    }
  }
  check(programs.size() >= 15, "missing gallery programs");
  return programs;
}
} // namespace

int main(int argc, char** argv) try {
  check(argc == 2 || argc == 3, "pass analytics.openui and openui_gallery.md");
  const std::string mode = argv[1];
  if (mode == "--schema") std::cout << openui_schema(library);
  else if (mode == "--document") std::cout << document_frames(read(std::cin)).dump();
  else if (mode == "--extended-schema" || mode == "--extended-prompt") {
    AgentStreamSession s(AgentProtocol::OpenUI);
    check(s.set_openui_library(library), "ReactUI base");
    register_dashboard(s);
    std::cout << (mode == "--extended-schema" ? s.openui_library_schema() : s.openui_system_prompt());
  }
  else if (mode == "--prompt") std::cout << openui_prompt(library);
  else if (mode == "--issues") std::cout << issues(read(std::cin)).dump();
  else if (mode == "--extended-issues") std::cout << issues(read(std::cin),true).dump();
  else if (mode == "--stream") std::cout << streaming_trees(Value::parse(read(std::cin))).dump();
  else if (mode == "--inline-data") std::cout << inline_frames(Value::parse(read(std::cin))).dump();
  else if (mode == "--inline-plots") std::cout << inline_frames(Value::parse(read(std::cin)),true).dump();
  else if (mode == "--collections") std::cout << collection_frames(Value::parse(read(std::cin))).dump();
  else if (mode == "--rows") {
    auto chunks = Value::parse(read(std::cin));
    AgentStreamSession s(AgentProtocol::OpenUI);
    check(s.set_openui_library(library), "select data profile");
    auto frames = Value::array();
    for (size_t i = 0; i < chunks.size(); ++i) {
      append(s, chunks[i].get<std::string>());
      check(!s.closed() && s.snapshot()->diagnostics.empty() && s.snapshot()->requests.empty(), "data preview");
      frames.push_back(report(*s.snapshot()));
    }
    seal(s);
    std::cout << frames.dump();
  }
  else if (mode == "--gallery") std::cout << gallery(read(std::cin)).dump();
  else if (mode == "--dashboard") std::cout << dashboard_frames(read(std::cin)).dump();
  else if (mode == "--options") std::cout << option_steps().dump();
  else if (mode == "--regions") std::cout << region_steps(read(std::cin)).dump();
  else if (mode == "--tickets") std::cout << ticket_edits(read(std::cin)).dump();
  else if (mode == "--task-flow") std::cout << task_flow(Value::parse(read(std::cin))).dump();
  else if (mode == "--compare") {
    auto input = Value::parse(read(std::cin));
    AgentStreamSession s(AgentProtocol::OpenUI);
    load(s, input.at("source").get<std::string>());
    check(s.edit_openui_fields(*s.snapshot(), {{"search",input.at("search").get<std::string>()},
                                              {"order",input.at("order").get<std::string>()}}), "filter");
    std::cout << report(*s.snapshot()).dump();
  } else {
    std::ifstream file(mode, std::ios::binary);
    auto source = read(file);
    check(!source.empty(), "read report");
    fixture(source);
    interactive(source);
    charts();
    inline_data();
    streaming_fields();
    row_actions();
    forms();
    radios();
    option_steps();
    groups();
    editors();
    streaming_panels();
    panels();
    content();
    collections();
    recovery();
    headings();
    inline_stream();
    long_text_stream();
    record_boundaries();
    data_stream();
    mixed();
    transport();
    native_registry();
    native_form_extensions();
    inline_native_charts();
    native_transports();
    check(argc == 3, "pass gallery path");
    std::ifstream examples(argv[2], std::ios::binary);
    gallery(read(examples));
  }
  return 0;
} catch (const std::exception& error) {
  std::cerr << error.what() << '\n';
  return 1;
}
