#include <openui/agent_preview.h>
#include <gUIkits/components/button_widget.h>
#include <gUIkits/components/checkbox_widget.h>
#include <gUIkits/components/input_widget.h>
#include <gUIkits/components/select_widget.h>
#include <gUIkits/components/label_widget.h>
#include <gUIkits/components/progressbar_widget.h>
#include <gUIkits/components/table_widget.h>
#include <gUIkits/core/box.h>
#include <gUIkits/event.h>
#include <json_parser.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>

namespace {
using namespace openui;
using namespace gUIkits;
void check(bool ok, const std::string& what) {
  if (!ok) throw std::runtime_error(what);
}
void push(AgentStreamSession& s, std::string_view bytes) {
  check(s.append(s.source().size(), bytes) == AgentAppend::Accepted && s.flush(), "append program");
}
void accepted(const AgentSnapshot& model) {
  check(model.blocks.size() == 1 && model.blocks.front().creates,
        model.blocks.empty() ? "missing root" : "no component: " + model.blocks.front().error);
  check(model.diagnostics.empty(), model.diagnostics.empty() ? "" : model.diagnostics.front());
}
void fixture(const std::string& source) {
  AgentStreamSession s(AgentProtocol::OpenUI);
  for (size_t i = 0; i < source.size(); ++i) push(s, std::string_view(source).substr(i, 1));
  check(s.finish(), "finish");
  auto model = s.snapshot();
  accepted(*model);
  check(model->openui() && model->controls.size() == 6 &&
        model->find("summary")->text == "Server 🇸🇬" && model->find("cpu")->value == 75 &&
        model->find("details")->rows.at(1).at(1) == "112 ms" &&
        model->find("plot")->kind == AgentKind::Chart, "fixture fields");
  Box box(nullptr);
  box.set_viewport(760, 1000);
  box.load_style_layer(agent_preview_styles());
  auto* host = box.create("div");
  box.set_root(host);
  AgentTranscriptWindow window(box, *host, 1);
  check(window.show({model}), "display snapshot");
  box.update();
  auto* plot = window.find(s.generation(), "plot");
  check(plot && plot->attribute("data-chart-state") && *plot->attribute("data-chart-state") == "completed" &&
        plot->height() == 280, "native chart");
  check(window.find(s.generation(), "details")->widget_as<TableWidget>(), "native table");
}

void streaming_regions() {
  for (auto protocol : {AgentProtocol::OpenUI, AgentProtocol::OpenUIMessage}) {
    std::string header = protocol == AgentProtocol::OpenUIMessage ? "]]>openui:content\n" : "";
    header += R"ui(root = Stack([count,plot,ask])
count = Label("Regions " + readings.length)
plot = Chart({geo:{map:"world"},series:[{type:"scatter",coordinateSystem:"geo",data:readings}]})
ask = Button("Inspect",@ToAssistant("Review",readings))
readings = [
)ui";
    const std::string first = "{name:\"Singapore\",value:46,flag:\"🇸🇬\"}";
    AgentStreamSession s(protocol);
    push(s,header + first);
    check(!s.snapshot()->find("plot"), "incomplete geo record is private until delimited");
    push(s,",");
    const auto draft = s.snapshot();
    accepted(*draft);
    const auto* plot = draft->find("plot");
    check(plot && draft->find("count")->text == "Regions 1" && plot->text.find("🇸🇬") != std::string::npos &&
          !s.begin_openui_action(*draft,"ask") && draft->requests.empty(), "one read-only geo row");
    const std::string second = "\n{name:\"Japan\",flag:\"🇯🇵\",value:1.32e2}";
    for (const char c : second) {
      push(s,std::string_view(&c,1));
      check(s.snapshot()->find("plot") == plot, "partial second region preserves the first frame");
    }
    push(s,"]\n");
    if (protocol == AgentProtocol::OpenUIMessage)
      push(s,"]]>openui:context\nroot = Label(\"ignored\")\n]]>openui:end\n");
    check(s.finish(), "commit geographic program");
    accepted(*s.snapshot());
    const auto option = JsonValue::parse(s.snapshot()->find("plot")->text);
    const auto& series = option.at("series")[0];
    check(series.at("data").size() == 2 && series.at("data")[1].at("value") == 132 &&
          draft->find("count")->text == "Regions 1" && !s.begin_openui_action(*draft,"ask") &&
          s.begin_openui_action(*s.snapshot(),"ask"), "committed records and immutable stale frame");
    check(s.snapshot()->pending_effect && s.snapshot()->pending_effect->params.at("context")[1].at("flag") == "🇯🇵",
          "review sees both complete records");

    AgentStreamSession cancelled(protocol);
    push(cancelled,header + first + ",");
    check(cancelled.snapshot()->find("plot"), "pending geographic frame");
    cancelled.cancel();
    check(cancelled.snapshot()->cancelled() && !cancelled.snapshot()->find("plot"),
          "cancelling discards uncommitted geographic data");

    AgentStreamSession unused(protocol);
    push(unused,"root = Label(\"unchanged\")\n");
    auto stable = unused.snapshot();
    push(unused,"unused = [" + first + ",");
    check(unused.snapshot() == stable, "unreferenced record arrays leave the view alone");
  }
}

void streaming_region_dataset() {
  Box box(nullptr);
  box.set_viewport(640, 640);
  box.load_style_layer(agent_preview_styles());
  auto* host = box.create("div");
  box.set_root(host);
  AgentPreview preview(box, *host, AgentProtocol::OpenUI);
  auto& s = preview.stream();
  push(s,R"ui(root = Stack([map,table])
map = Chart({geo:{map:"world",center:"Singapore",roam:true},dataset:{source:rows},series:[{type:"scatter",coordinateSystem:"geo"}]})
table = Table(["区域","延迟"],@Each(rows,"r",[r[0],r[1] + " ms"]))
rows = [
  ["Singapore",46],
)ui");
  check(preview.flush(), "first region in dataset");
  box.update();
  auto* map = preview.find("map");
  auto* table = preview.find("table");
  const auto draft = s.snapshot();
  accepted(*draft);
  check(map && table && draft->find("table")->rows.size() == 1 &&
        draft->find("table")->rows[0][1] == "46 ms", "one table row from shared dataset");
  auto hover = [&] {
    auto move = Event::mouse_move(map->absolute_x() + map->width()/2, map->absolute_y() + map->height()/2);
    box.dispatch_event(move);
    const auto* name = map->attribute("data-chart-hover");
    return name && *name == "Singapore";
  };
  check(!hover(), "partial map is read only");
  push(s,"  [\"Japan\",132]\n]\n");
  check(s.finish() && preview.flush(), "complete shared dataset");
  box.update();
  accepted(*s.snapshot());
  check(preview.find("map") == map && preview.find("table") == table && hover() &&
        s.snapshot()->find("table")->rows.at(1).at(1) == "132 ms",
        "shared dataset keeps native widgets and enables hit testing after completion");
}

JsonValue map_frames(std::string_view source) {
  AgentStreamSession s(AgentProtocol::OpenUI);
  auto frames = JsonValue::array();
  auto record = [&] {
    const auto page = s.snapshot();
    accepted(*page);
    const auto* plot = page->find("world");
    const auto* table = page->find("details");
    check(plot && table, "regional map and measured rows");
    auto frame = JsonValue::object();
    frame["option"] = JsonValue::parse(plot->text);
    auto rows = JsonValue::array();
    for (const auto& row : table->rows) rows.push_back(JsonValue::Array{row.at(0),row.at(1)});
    frame["rows"] = std::move(rows);
    if (page->closed()) {
      check(s.begin_openui_action(*page, "ask", {"$near","$alerts"}), "review map selection");
      const auto review = s.snapshot();
      const auto event = s.openui_event_json(*review);
      check(event && s.resume_openui_action(*review,false), "close local map preview");
      frame["event"] = JsonValue::parse(*event);
    }
    frames.push_back(std::move(frame));
  };
  for (;;) {
    const auto end = source.find('\n');
    if (end == source.npos) break;
    auto line = source.substr(0,end+1);
    push(s,line);
    const auto last = line.find_last_not_of(" \t\r\n");
    if (last != line.npos && line[last] == ',' && s.snapshot()->find("details")) record();
    source.remove_prefix(line.size());
  }
  if (!source.empty()) push(s,source);
  check(s.finish(), "complete regional plot");
  record();
  for (std::string_view change : {"alerts","scale","all","scale"}) {
    if (change == "scale")
      check(s.apply_openui_action(*s.snapshot(),"scale"), "toggle map scale");
    else check(s.edit_openui_fields(*s.snapshot(),{{"filter",change == "alerts"}}), "filter map readings");
    record();
  }
  return frames;
}

void projection() {
  Box box(nullptr);
  box.set_viewport(640, 640);
  box.load_style_layer(agent_preview_styles());
  auto* host = box.create("div");
  box.set_root(host);
  AgentPreview preview(box, *host, AgentProtocol::OpenUI);
  auto& s = preview.stream();
  auto add = [&](std::string_view bytes) {
    push(s, bytes);
    check(preview.flush(), "project");
    box.update_time(16);
    box.update();
  };
  add("root = Card(\"Server\", [label, cpu])\r\ncpu = Progress(15)\n");
  auto* root = preview.find("root");
  check(root && !preview.find("label") && preview.find("cpu") && !s.snapshot()->diagnostics.empty(),
        "render later sibling first");
  const auto before = s.snapshot();
  add("label = Label(\"👩🏽‍💻");
  check(s.snapshot() == before, "incomplete statement does not republish");
  add("\")\ncpu = Progress(75)\n");
  accepted(*s.snapshot());
  auto* bar = preview.find("cpu");
  check(root == preview.find("root") && bar->widget_as<ProgressBarWidget>()->value() == 75 &&
        preview.find("label")->widget_as<LabelWidget>()->text() == "👩🏽‍💻", "out of order resolution");
  add("cpu = Progress(80)\n");
  check(preview.find("cpu") == bar && bar->widget_as<ProgressBarWidget>()->value() == 80, "stable value update");
  add("cpu = Label(\"changed kind\")\n");
  check(preview.find("cpu")->widget_as<LabelWidget>(), "changed child type");
  const auto old_count = root->child_count();
  add("root = Card(null, [cpu])\n");
  check(root == preview.find("root") && !preview.find("label") && root->child_count() + 1 == old_count, "shrink");
  add("root = Stack([Label(\"new root\")])");
  check(s.finish() && preview.flush() && root != preview.find("root") && host->child_count() == 1,
        "unterminated last line and root replacement");
}

void runtime() {
  Box box(nullptr);
  box.set_viewport(640, 720);
  box.load_style_layer(agent_preview_styles());
  auto* host = box.create("div");
  box.set_root(host);
  AgentPreview view(box, *host, AgentProtocol::OpenUI);
  auto& s = view.stream();
  push(s, R"($count = 2
root = Stack([total, bar, inc, reset, run, ask])
total = Label("Total " + $count)
data = Query("metrics", {limit: $count}, {value: 10})
bar = Progress(data.value)
inc = Button("Add", @Set($count, $count + 1))
reset = Button("Reset", @Reset($count))
save = Mutation("save", {count: $count})
run = Button("Save", @Run(save))
ask = Button("Ask", @ToAssistant("Show details"))
)");
  const AgentPermission permit{s.generation(), "inc", "review_increment", {}};
  check(view.flush() && !view.authorize(permit) && s.snapshot()->requests.empty(), "disable during stream");
  check(s.finish() && view.flush(), "publish runtime");
  auto initial = s.snapshot();
  accepted(*initial);
  check(initial->requests.size() == 2 && initial->requests[0].tool == "metrics" &&
        initial->requests[1].kind == OpenUIRequest::Kind::Mutation &&
        initial->find("run")->actions.at(0).target == "save" &&
        initial->find("ask")->actions.at(0).value == "\"Show details\"", "reviewable requests");
  check(view.authorize(permit), "grant for finished program");
  box.update();
  box.set_focus(view.find("inc"));
  auto event = Event::key_down(KeyCode::Enter);
  box.dispatch_event(event);
  auto request = view.take_event();
  check(request && request->revision == initial->revision() && request->generation == s.generation() &&
        s.apply_openui_action(*initial, request->control_id), "apply reviewed action");
  check(view.flush() && view.find("inc")->widget_as<ButtonWidget>()->is_disabled() &&
        s.snapshot()->find("total")->text == "Total 3" && initial->find("total")->text == "Total 2",
        "immutable snapshot and renewed consent");
  check(!s.resolve_openui(*initial, "data", R"({"value":77})") &&
        !s.apply_openui_action(*initial, "inc"), "reject stale reply");
  auto basis = s.snapshot();
  check(!s.resolve_openui(*basis, "data", R"({"value":101})") && s.snapshot() == basis,
        "reject invalid response atomically");
  check(s.resolve_openui(*basis, "data", R"({"value":42})") && s.snapshot()->find("bar")->value == 42,
        "update response");
  check(s.apply_openui_action(*s.snapshot(), "reset") && s.snapshot()->find("bar")->value == 10 &&
        s.snapshot()->find("total")->text == "Total 2", "new arguments use fallback");
  check(s.apply_openui_action(*s.snapshot(), "inc") && s.snapshot()->find("bar")->value == 10,
        "returning to prior arguments does not resurrect stale data");
  check(!s.apply_openui_action(*s.snapshot(), "run") && !s.apply_openui_action(*s.snapshot(), "ask"),
        "external actions never execute");
  check(s.set_openui_state(*s.snapshot(), "$count", "8") &&
        s.snapshot()->requests.front().arguments == R"({"limit":8})", "explicit state update");
}

void fields() {
  Box box(nullptr);
  box.set_viewport(640, 900);
  box.load_style_layer(agent_preview_styles());
  auto* host = box.create("div");
  box.set_root(host);
  AgentPreview view(box, *host, AgentProtocol::OpenUI);
  auto& s = view.stream();
  auto frame = [&] {
    check(view.flush(), "sync fields");
    box.update_time(300);
    box.update();
  };
  push(s, R"($q = ""
$enabled = false
$service = "api"
root = Stack([hint,q,svc,enabled,summary,clear,mirror])
hint = $enabled ? null : Label("Inactive")
q = Input("Query", $q, "Search")
svc = Select("Service",$service,[{key:"api",text:"API"},{key:"worker",text:"Worker"}])
enabled = Checkbox("Active",$enabled)
summary = Label($q + $service + ($enabled ? "yes" : "no"))
clear = Button("Reset", @Reset($q,$enabled,$service))
mirror = Input("Also query", $q)
)");
  accepted(*s.snapshot());
  frame();
  auto* input = view.find("q")->widget_as<InputWidget>();
  auto* select = view.find("svc")->widget_as<SelectWidget>();
  auto* active = view.find("enabled")->widget_as<CheckboxWidget>();
  check(input->is_disabled() && select->is_disabled() && active->is_disabled(), "sealed fields only");
  check(s.finish(), "finish form");
  frame();
  auto start = s.snapshot();
  check(!input->is_disabled() && !select->is_disabled() && !active->is_disabled(), "enable fields");
  check(view.authorize({s.generation(), "clear", "review_reset", {}}), "grant reset");
  box.set_focus(view.find("clear"));
  auto enter = Event::key_down(KeyCode::Enter);
  box.dispatch_event(enter);
  check(view.pending_event(), "pending reset");
  box.set_focus(view.find("q"));
  auto typing = Event::text_input("🇸🇬 👩🏽‍💻");
  box.dispatch_event(typing);
  input->select_all();
  select->set_selected_index(1);
  active->set_checked(true);
  check(!view.take_event(), "edited after click");
  frame();
  const auto edited = s.snapshot();
  check(view.find("q")->widget_as<InputWidget>() == input && input->has_selection() &&
        box.focused_element() == view.find("q") && !view.find("hint"), "keep editor on sibling removal");
  check(edited->revision() == start->revision() + 1 && start->find("summary")->text == "apino" &&
        edited->find("summary")->text == "🇸🇬 👩🏽‍💻workeryes" &&
        view.find("mirror")->widget_as<InputWidget>()->text() == input->text() &&
        view.find("clear")->widget_as<ButtonWidget>()->is_disabled(), "batch and invalidate grant");
  frame();
  check(edited == s.snapshot() && !s.edit_openui_fields(*start, {{"enabled", false}}) &&
        !s.edit_openui_fields(*edited, {{"svc", std::string("bad")}}) &&
        !s.edit_openui_fields(*edited, {{"q", true}}) &&
        !s.edit_openui_fields(*edited, {{"mirror", std::string("a")}, {"q", std::string("b")}}) &&
        s.snapshot() == edited, "no idle publish, stale, invalid or conflicting edits");
  check(s.set_openui_state(*edited, "$q", R"("changed")"), "host change");
  frame();
  check(input->text() == "changed" && s.apply_openui_action(*s.snapshot(), "clear"), "host projection");
  frame();
  check(input->text().empty() && !active->is_checked() && select->selected_value() == "api", "multi-reset");
  input->set_password(true);
  input->set_text("private");
  frame();
  check(s.snapshot()->find("q")->initial_value.empty(), "exclude password input");

  Box transcript(nullptr);
  auto* list = transcript.create("div");
  transcript.set_root(list);
  AgentTranscriptWindow window(transcript, *list, 1);
  auto basis = s.snapshot();
  check(window.show({basis}), "window form");
  auto* toggle = window.find(s.generation(), "enabled")->widget_as<CheckboxWidget>();
  toggle->set_checked(true);
  check(window.openui_edits(*basis).size() == 1 && window.sync_openui_fields(s) &&
        window.openui_edits(*basis).empty() && s.snapshot()->find("summary")->text == "apiyes",
        "window edit and publish");
  check(window.show({}) && !window.sync_openui_fields(s), "evicted form");
}

void query_fields() {
  Box box(nullptr);
  box.set_viewport(640, 720);
  auto* host = box.create("div");
  box.set_root(host);
  AgentPreview view(box, *host, AgentProtocol::OpenUI);
  auto& s = view.stream();
  push(s, R"($q = ""
$on = false
root = Stack([field,choice,title,clock])
field = Input("Filter",$q)
choice = Checkbox("Today",$on)
items = Query("search",{text:$q,today:$on},"waiting")
time = Query("time",{},"?")
title = Label(items)
clock = Label(time)
)");
  check(s.finish() && view.flush(), "show query fields");
  box.update();
  auto initial = s.poll_openui_queries();
  check(initial.size() == 2, "initial form reads");
  auto* editor = view.find("field");
  box.set_focus(editor);
  auto typing = Event::text_input("👩🏽‍💻");
  box.dispatch_event(typing);
  editor->widget_as<InputWidget>()->select_all();
  check(!view.complete_openui_query(initial[0], R"("late")") &&
        s.snapshot()->find("field")->initial_value == "👩🏽‍💻" &&
        s.snapshot()->find("title")->text == "waiting" &&
        view.complete_openui_query(initial[1], R"("noon")") &&
        view.find("clock")->widget_as<LabelWidget>()->text() == "noon" &&
        box.focused_element() == editor && editor->widget_as<InputWidget>()->has_selection(),
        "typing wins over a stale reply without dropping an independent reply");

  Box transcript(nullptr);
  auto* list = transcript.create("div");
  transcript.set_root(list);
  AgentTranscriptWindow window(transcript, *list, 2);
  AgentStreamSession earlier(AgentProtocol::OpenUI);
  push(earlier, "root = Label(\"Earlier\")\n");
  check(earlier.finish() && window.show({earlier.snapshot(), s.snapshot()}), "show transcript queries");
  auto* neighbor = window.message(earlier.generation());
  auto next = s.poll_openui_queries();
  window.find(s.generation(), "choice")->widget_as<CheckboxWidget>()->set_checked(true);
  check(next.size() == 1 && !window.complete_openui_query(s, next[0], R"("ignored")") &&
        s.snapshot()->find("choice")->checked && s.snapshot()->find("title")->text == "waiting",
        "mount edits invalidate an older filter");
  next = s.poll_openui_queries();
  check(next.size() == 1 && next[0].request.arguments == R"({"text":"👩🏽‍💻","today":true})" &&
        window.complete_openui_query(s, next[0], R"("updated")") &&
        window.find(s.generation(), "title")->widget_as<LabelWidget>()->text() == "updated" &&
        neighbor == window.message(earlier.generation()) && window.visible_count() == 2,
        "only refresh the message owning the accepted reply");
}

void live_table() {
  Box box(nullptr);
  box.set_viewport(480, 420);
  box.load_style_layer(agent_preview_styles());
  auto* host = box.create("div");
  box.set_root(host);
  AgentPreview view(box, *host, AgentProtocol::OpenUI);
  auto& s = view.stream();
  push(s, R"(root = Stack([rows])
data = Query("measure",{},[1,2,3,4,5,6,7,8])
rows = Table(["Time","Value"],@Each(data,"i",["t" + i,"" + i]))
)");
  check(s.finish() && view.flush(), "mount live table");
  box.update();
  auto* elem = view.find("rows");
  auto* table = elem->widget_as<TableWidget>();
  const auto x = elem->absolute_x() + 15;
  const auto y = elem->absolute_y() + 54;
  check(table->handle_event(Event::mouse_wheel(x,y,0,-3), *elem) &&
        table->handle_event(Event::mouse_down(x,y), *elem) && table->selected_row() == 2,
        "scroll into live table");
  auto batch = s.poll_openui_queries();
  check(batch.size() == 1 && view.complete_openui_query(batch[0], "[8,7,6,5,4,3,2,1]") &&
        s.snapshot()->find("rows")->rows.front().at(0) == "t8", "refresh table cells");
  box.update();
  check(view.find("rows") == elem && table->selected_row() == 2 &&
        table->handle_event(Event::mouse_down(x,y), *elem) && table->selected_row() == 2,
        "retain scroll position and selection after data changes");
}

void pending_form() {
  Box box(nullptr);
  auto* host = box.create("div");
  box.set_root(host);
  AgentPreview view(box, *host, AgentProtocol::OpenUI);
  auto& s = view.stream();
  push(s, R"($tool = "a"
root = Stack([choice,title,send])
choice = Select("Source",$tool,[{key:"a",text:"A"},{key:"b",text:"B"}])
data = Query($tool,{},"waiting")
title = Label(data)
send = Button("Send",Action([@Run(data),@ToAssistant(data)]))
)");
  check(s.finish() && view.flush(), "form with query");
  accepted(*s.snapshot());
  check(s.resolve_openui(*s.snapshot(),"data",R"("first")") && view.flush(), "initial tool reply");
  auto* choice = view.find("choice")->widget_as<SelectWidget>();
  choice->set_selected_index(1);
  check(view.flush() && s.snapshot()->find("title")->text == "waiting",
        "tool change invalidates result even with identical arguments");
  const AgentPermission grant{s.generation(), "send", "review_send", {}};
  check(view.authorize(grant) && s.begin_openui_action(*s.snapshot(), "send") && view.flush() &&
        choice->is_disabled() && !view.authorize(grant) &&
        !s.edit_openui_fields(*s.snapshot(), {{"choice",std::string("a")}}), "lock pending form");
  auto paused = s.snapshot();
  check(paused->pending_effect && paused->pending_effect->request &&
        paused->pending_effect->request->tool == "b" &&
        !s.resume_openui_action(*paused,true,"42") && s.snapshot() == paused &&
        s.resume_openui_action(*paused,false) && view.flush() && !choice->is_disabled() &&
        view.authorize(grant), "invalid continuation stays paused, rejection unlocks form");
}

void sequences() {
  AgentStreamSession s(AgentProtocol::OpenUI);
  push(s, R"($n = 2
$text = "start"
root = Stack([bar, label, add, bad, go, clear])
bar = Progress($n)
label = Label($text)
add = Button("Compute", Action([@Set($n,$n+1),Action([@Set($n,$n*2)]),@Set($text,""+$n)]))
bad = Button("Invalid", Action([@Set($text,"bad"),@Set($n,101)]))
save = Mutation("save",{count:$n})
go = Button("Save",Action([@Set($n,$n+1),@Run(save),@Set($text,save.status),@ToAssistant($text),@Reset($n)]))
clear = Button("Reset",@Reset($n,$text))
)");
  check(s.finish(), "seal sequences");
  auto start = s.snapshot();
  accepted(*start);
  check(start->find("add")->actions.size() == 3 && s.apply_openui_action(*start, "add") &&
        s.snapshot()->revision() == start->revision() + 1 && s.snapshot()->find("label")->text == "6",
        "ordered action expressions");
  auto previous = s.snapshot();
  check(!s.apply_openui_action(*previous, "bad") && s.snapshot() == previous &&
        s.apply_openui_action(*previous, "clear"), "rollback invalid segment");
  auto initial = s.snapshot();
  check(!s.apply_openui_action(*initial, "go") && s.snapshot() == initial &&
        s.begin_openui_action(*initial, "go"), "external sequence requires explicit start");
  auto run = s.snapshot();
  check(run->pending_effect && run->pending_effect->request &&
        run->pending_effect->request->arguments == R"({"count":3})" && run->find("label")->text == "start" &&
        !s.set_openui_state(*run, "$n", "5") && !s.begin_openui_action(*run,"add") &&
        !s.apply_openui_patch(*run, "label = Label(\"interrupt\")") &&
        !s.resume_openui_action(*initial,true) && !s.resume_openui_action(*run,true,"{") &&
        run == s.snapshot(), "deferred arguments and locked continuation");
  check(s.resume_openui_action(*run, true, R"({"status":"saved"})"), "resume with result");
  auto ask = s.snapshot();
  check(ask->pending_effect && !ask->pending_effect->request && ask->pending_effect->message == "saved" &&
        ask->find("label")->text == "saved" && !s.resume_openui_action(*run,false) &&
        s.resume_openui_action(*ask,true) && !s.snapshot()->pending_effect &&
        s.snapshot()->find("bar")->value == 2 && !s.resume_openui_action(*ask,true), "approved once");
  check(s.begin_openui_action(*s.snapshot(), "go") && s.resume_openui_action(*s.snapshot(), false) &&
        !s.snapshot()->pending_effect && s.snapshot()->find("bar")->value == 3, "denial skips remaining steps");
}

JsonValue mutation_states() {
  AgentStreamSession s(AgentProtocol::OpenUI);
  // Record the full result, independent of the language's string conversion
  // for objects ("[object Object]").
  check(s.register_openui_function({"Snapshot", "", {{"data", OpenUIType::Object}}, OpenUIType::String,
        [](const auto& args) { return args.at("data").dump(); }}), "register mutation trace");
  push(s, R"($count = 1
$summary = "waiting"
$tool = "save_item"
root = Stack([detail, phase, output, send, failed])
save = Mutation($tool, {count:$count})
phase = Label(save.status)
detail = Label($summary)
output = Label(@Snapshot(save))
failed = save.status == "error" ? Label(save.error) : null
send = Button("Submit", Action([@Run(save), @Set($summary,"Item " + save.data.id), @Reset($count)]))
)");
  check(s.finish(), "finish mutation report");
  accepted(*s.snapshot());
  auto trace = JsonValue::array();
  auto record = [&] {
    trace.push_back(JsonValue::parse(s.snapshot()->find("output")->text));
  };
  record();
  check(s.snapshot()->find("phase")->text == "idle" && !s.start_openui_mutation(*s.snapshot()) &&
        s.set_openui_state(*s.snapshot(), "$count", "3") &&
        s.begin_openui_action(*s.snapshot(), "send"), "prepare a write");
  auto pending = s.snapshot();
  check(pending->pending_effect && !pending->pending_effect->running &&
        pending->pending_effect->request->arguments == R"({"count":3})" &&
        pending->find("phase")->text == "idle" && !s.complete_openui_mutation(*pending, true, "{}") &&
        s.start_openui_mutation(*pending), "publish loading only after approval");
  auto running = s.snapshot();
  record();
  check(running->pending_effect->running && running->find("phase")->text == "loading" &&
        !s.start_openui_mutation(*pending) && !s.start_openui_mutation(*running) &&
        !s.complete_openui_mutation(*pending, false, "stale") &&
        !s.resume_openui_action(*running, true) && !s.complete_openui_mutation(*running, true, "{") &&
        s.snapshot() == running && s.complete_openui_mutation(*running, true, R"({"id":7})") &&
        !s.complete_openui_mutation(*running, true, "{}"), "claim once and validate completion");
  record();
  check(!s.snapshot()->pending_effect && s.snapshot()->find("phase")->text == "success" &&
        s.snapshot()->find("detail")->text == "Item 7" &&
        s.snapshot()->requests.front().arguments == R"({"count":1})",
        "data visible to the continuation and success survives form reset");
  check(s.set_openui_state(*s.snapshot(), "$count", "8") &&
        s.begin_openui_action(*s.snapshot(), "send") && s.start_openui_mutation(*s.snapshot()),
        "run another mutation");
  record();
  check(s.complete_openui_mutation(*s.snapshot(), false, "Busy \"🔒\"") &&
        !s.snapshot()->pending_effect && s.snapshot()->find("failed") &&
        s.snapshot()->find("failed")->text == "Busy \"🔒\"" &&
        s.snapshot()->requests.front().arguments == R"({"count":8})" &&
        s.snapshot()->find("detail")->text == "Item 7", "failure skips remaining steps");
  record();
  check(s.set_openui_state(*s.snapshot(), "$tool", R"("different")") &&
        s.snapshot()->find("phase")->text == "idle" && !s.snapshot()->find("failed") &&
        s.begin_openui_action(*s.snapshot(), "send") && s.resume_openui_action(*s.snapshot(), false) &&
        s.snapshot()->find("phase")->text == "idle", "tool change resets result and denial is not a failure");
  check(s.begin_openui_action(*s.snapshot(), "send") && s.start_openui_mutation(*s.snapshot()) &&
        s.resume_openui_action(*s.snapshot(), false) && !s.snapshot()->pending_effect,
        "host can end a running continuation without replaying the write");
  return trace;
}

void functions() {
  AgentStreamSession s(AgentProtocol::OpenUI);
  push(s, R"(root = Stack([summary, tags, table, stats, select])
$query = "🇸🇬"
data = Query("reports", {}, {rows:[]})
matches = @Filter(data.rows, "region.name", "contains", $query)
ordered = @Sort(matches, "value", "desc")
summary = Label("Total " + @Sum(ordered.value) + ", avg " + @Round(@Avg(ordered.value), 1))
tags = Row(@Each(ordered, "r", Badge(r.name, "green")))
table = Table(["Name", "Value"], @Each(ordered, "r", [r.name, "" + r.value]))
stats = Label("Range " + @Min(ordered.value) + "-" + @Max(ordered.value))
select = Button("Pick", @Set($query, @First(ordered).name))
)");
  check(s.finish(), "seal data program");
  auto initial = s.snapshot();
  accepted(*initial);
  check(initial->find("summary")->text == "Total 0, avg 0" &&
        initial->find("tags")->children.empty(), "empty query fallback");
  check(s.resolve_openui(*initial, "data", R"({"rows":[
    {"name":"A","value":2,"region":{"name":"SG 🇸🇬"}},
    {"name":"B","value":"10","region":{"name":"🇸🇬"}},
    {"name":"C","value":20,"region":{"name":"HK"}},
    {"name":"D","value":10,"region":{"name":"🇸🇬"}}]})"), "deliver data");
  auto result = s.snapshot();
  auto& badges = result->find("tags")->children;
  check(result->find("summary")->text == "Total 22, avg 7.3" &&
        result->find("stats")->text == "Range 2-10" && badges.size() == 3 &&
        result->controls.at(badges[0])->text == "B" && result->controls.at(badges[1])->text == "D" &&
        result->find("table")->rows.at(2).at(0) == "A", "stable numeric sort, nested path, inline template");
  check(s.apply_openui_action(*result, "select") && s.snapshot()->find("table")->rows.empty() &&
        s.set_openui_state(*s.snapshot(), "$query", R"("HK")") &&
        s.snapshot()->find("summary")->text == "Total 20, avg 20" &&
        result->find("table")->rows.size() == 3, "filter evaluated on action and state change");

  AgentStreamSession mixed(AgentProtocol::OpenUIMarkdown);
  push(mixed, "~~~openui\nroot = Stack([line])\nline = Label(\"Last \" + @Last(@Ceil([1.1,2.1])))\n~~~\n");
  check(mixed.finish() && mixed.snapshot()->find("line") &&
        mixed.snapshot()->find("line")->text == "Last 3", "display functions in Markdown");

  AgentStreamSession streaming(AgentProtocol::OpenUI);
  push(streaming, "root = Stack([tags, total])\ntags = Row(@Each(data, \"r\", Label(r + suffix)))\n"
                  "data = [\"one\",\"two\"]\ntotal = Label(\"Rows \" + @Count(data))\n");
  check(!streaming.snapshot()->find("tags") && streaming.snapshot()->find("total")->text == "Rows 2",
        "missing template field leaves siblings visible");
  push(streaming, "suffix = \"!\"\n");
  check(streaming.finish() && streaming.snapshot()->find("tags")->children.size() == 2,
        "resolve template reference");

  AgentStreamSession scope(AgentProtocol::OpenUI);
  push(scope, R"($n = 1
r = 10
offset = r + $n
root = Stack([cells, add])
cells = Row(@Each([1,2], "r", Label("" + (r + offset))))
add = Button("Add", Action([@Set($n, offset), @Set($n, offset)]))
)");
  check(scope.finish(), "seal scoped program");
  accepted(*scope.snapshot());
  auto first_cell = [&] {
    auto model = scope.snapshot();
    return model->controls.at(model->find("cells")->children.at(0))->text;
  };
  check(first_cell() == "12" && scope.apply_openui_action(*scope.snapshot(), "add") &&
        first_cell() == "32", "template scope and per-step cache invalidation");
}

void expressions() {
  AgentStreamSession s(AgentProtocol::OpenUI);
  push(s, R"ui(root = Stack([label, numbers, code, linked, next, detail, sorted, filtered])
sorted = Label("" + @Sort(["东京","Worker","12","2","api","API","上海","Cache"],""))
filtered = Label("" + @Count(@Filter([1,"1","01",true,{}],"","==",[1])))
$index = 0
$key = "unit price"
$order = [{name:"茶", "unit price":"6"}, {name:"咖啡", "unit price":9}]
current = $order[$index]
label = Label(($index+1) + "/" + $order.length + " " + current.name + " " + current[$key] * 2)
numbers = Label("" + (true+null) + "/" + (4/0) + "/" + (3%0) + "/" + ((1.0 == "1") && ("01" != "1")) + "/" + (0e2 ? "bad" : "ok"))
code = Label("🇸🇬👩🏽‍💻".length + " " + "A🚀中"[3] + ("🚀"[0] || "-") + ("🚀"[1] || "-") + (null[0] || "-"))
linked = Label("" + (current == $order[$index]) + "/" + ($order[0] != $order[1]) + "/" + ([1] == [1]))
next = Button("Next",Action([@Set($index,($index+1)%$order.length),@Set($key,fields[0])]))
fields = ["unit price"]
detail = Label(prices.text)
prices = Query("price", {name:$order[$index].name,unit:current[$key]}, {text:"pending"})
)ui");
  check(s.finish(), "finish indexed labels");
  auto first = s.snapshot();
  accepted(*first);
  check(first->find("label")->text == "1/2 茶 12" && first->find("numbers")->text == "1/0/0/true/ok" &&
        first->find("sorted")->text == "2,12,api,API,Cache,Worker,上海,东京" && first->find("filtered")->text == "3" &&
        first->find("code")->text == "11 中---" && first->find("linked")->text == "true/true/false" &&
        first->requests.at(0).arguments == R"({"name":"茶","unit":"6"})", "index, coercion and UTF-16 lengths");
  auto initial = s.poll_openui_queries();
  check(initial.size() == 1 && s.apply_openui_action(*first, "next"), "navigate");
  auto second = s.snapshot();
  check(second->find("label")->text == "2/2 咖啡 18" && first->find("label")->text == "1/2 茶 12" &&
        second->requests.at(0).arguments == R"({"name":"咖啡","unit":9})" &&
        !s.complete_openui_query(initial.front(), R"({"text":"stale"})") &&
        s.resolve_openui(*second, "prices", R"({"text":"ok"})") &&
        s.snapshot()->find("detail")->text == "ok", "indexed query re-evaluated on edit");
  auto saved = s.save_openui_message(*s.snapshot());
  AgentStreamSession again(AgentProtocol::OpenUI);
  check(saved && again.restore_openui_message(*saved) && again.snapshot()->find("label")->text == "2/2 咖啡 18" &&
        again.apply_openui_action(*again.snapshot(), "next") && again.snapshot()->find("label")->text == "1/2 茶 12",
        "replay state, then wrap around");

  AgentStreamSession mixed(AgentProtocol::OpenUIMarkdown);
  push(mixed, "~~~openui\nroot = Stack([row])\nrow = Label(matrix.0 + \" / \" + matrix[0])\n"
              "matrix = [[\"A\",1],[\"B\",2]]\n~~~\n");
  check(mixed.finish() && mixed.snapshot()->find("row") && mixed.snapshot()->find("row")->text == "A,B / A,1",
        "column projection versus row lookup inside Markdown");
}

void messages() {
  const OpenUIAttributes attrs{{"library", "gUIkits@1.0"}, {"tag", "a + b/🇸🇬"}};
  const std::string program = R"($name = "initial"
$high = false
root = Stack([query,toggle,summary,plot,load,send])
query = Input("Name", $name)
toggle = Checkbox("High", $high)
summary = Label($name + ($high ? " high" : " all"))
samples = $high ? [9] : [1,9]
plot = Chart({series:[{type:"bar",data:samples}]})
metrics = Query("metrics", {}, 7)
load = Progress(metrics)
send = Button("Send", @ToAssistant($name)))";
  AgentStreamSession s(AgentProtocol::OpenUI);
  push(s, program);
  check(!s.save_openui_message(*s.snapshot()) && s.finish(), "only save completed streams");
  auto original = s.snapshot();
  accepted(*original);
  const std::string text = "👩🏽‍💻 🇸🇬 ]]>openui:content?tag=x";
  check(s.edit_openui_fields(*original, {{"query", text}, {"toggle", true}}) &&
        s.resolve_openui(*s.snapshot(), "metrics", "73"), "prepare state and transient response");
  const auto saved = s.save_openui_message(*s.snapshot(), attrs);
  auto chat = s.save_openui_message(*s.snapshot(), attrs, OpenUIStateFormat::Chat);
  AgentStreamSession chat_copy(AgentProtocol::OpenUI);
  check(chat && JsonValue::parse(*parse_openui_message(*chat).context)[0].at("$name").get<std::string>() == text &&
        chat_copy.restore_openui_message(*chat) && chat_copy.snapshot()->find("query")->initial_value == text,
        "chat assistant context round trip");
  check(saved && !s.save_openui_message(*original) &&
        saved->find("]]>openui:content?library=gUIkits%401.0&tag=a+%2B+b%2F") == 0, "encoded attributes");
  auto message = parse_openui_message(*saved);
  check(message.content == program && message.attributes == attrs && message.end &&
        message.context && message.context->find("73") == std::string::npos &&
        build_openui_message(message) == *saved, "lossless program and local state only");
  check(s.begin_openui_action(*s.snapshot(), "send") && !s.save_openui_message(*s.snapshot()) &&
        !s.openui_user_message(*s.snapshot()), "reject lossy inline content markers in a user turn");

  Box box(nullptr);
  auto* host = box.create("div");
  box.set_root(host);
  AgentPreview restored(box, *host, AgentProtocol::OpenUI);
  auto& fresh = restored.stream();
  check(fresh.restore_openui_message(*saved) && restored.flush(), "restore saved form");
  const auto model = fresh.snapshot();
  accepted(*model);
  check(fresh.generation() != s.generation() && fresh.closed() && fresh.source() == program &&
        model->revision() == 1 && !model->pending_effect && model->find("load")->value == 7 &&
        model->find("summary")->text == text + " high" && model->find("plot")->text.find("[9]") != std::string::npos &&
        restored.find("query")->widget_as<InputWidget>()->text() == text &&
        restored.find("toggle")->widget_as<CheckboxWidget>()->is_checked() &&
        restored.find("send")->widget_as<ButtonWidget>()->is_disabled() &&
        !fresh.restore_openui_message(*saved) && !fresh.apply_openui_action(*original, "send"),
        "restore once, no replay of results, actions or grants");

  AgentStreamSession wire(AgentProtocol::OpenUIMessage);
  for (size_t i = 0; i < saved->size(); ++i) {
    push(wire, std::string_view(*saved).substr(i, 1));
    check(wire.snapshot()->requests.empty() && !wire.closed(), "wire cannot seal or issue requests");
  }
  check(wire.finish(), "finish stored content");
  accepted(*wire.snapshot());
  check(wire.snapshot()->find("summary")->text == "initial all" && wire.source() == *saved,
        "streaming stored input never trusts context");
  AgentStreamSession retry(AgentProtocol::OpenUIMessage);
  push(retry, "old]]>openui:content\r\nroot = Label(\"one\")\r\n");
  check(retry.snapshot()->find("root")->text == "one", "inline content restart");
  push(retry, "]]>openui:context\nroot = Label(\"never\")\n]]>openui:end\n");
  check(retry.snapshot()->find("root")->text == "one", "ignore context during streaming");
  push(retry, "]]>openui:content\nroot = Label(\"two\")\n");
  check(retry.finish() && retry.snapshot()->find("root")->text == "two", "restart replaces earlier lines");
  check(parse_openui_message("a\r\n]]>open", true).content == "a" &&
        parse_openui_message("a]]>openui:cont", true).content == "a" &&
        parse_openui_message("a]]>openui:end").content == "a]]>openui:end" &&
        parse_openui_message("legacy\n").content == "legacy\n", "incomplete markers and legacy content");
  AgentStreamSession invalid(AgentProtocol::OpenUI);
  for (auto context : {"{", R"({"formState":{"$unknown":"x"}})", R"({"formState":{"$high":42}})",
                       R"({"formState":{"name":true}})", R"({"formState":[]})", "[]", "[{},{}]",
                       R"(["User clicked: test"])", R"([{"$missing":0}])"}) {
    check(!invalid.restore_openui_message(build_openui_message({program,context,{},true})) &&
          !invalid.closed() && invalid.source().empty() && !invalid.snapshot(), "invalid restore rolls back");
  }
  check(!invalid.restore_openui_message(build_openui_message({program, {}, {}, false})) &&
        !invalid.restore_openui_message(std::string(192*1024+1, 'x')) &&
        invalid.restore_openui_message(*saved), "fresh session remains reusable");
}

void patches() {
  Box box(nullptr);
  box.set_viewport(720, 900);
  box.load_style_layer(agent_preview_styles());
  auto* host = box.create("div");
  box.set_root(host);
  AgentPreview view(box, *host, AgentProtocol::OpenUI);
  auto& s = view.stream();
  const std::string original = R"(root = Stack([q,bar,discard,reset])
$q = ""
q = Input("Query",$q)
data = Query("load",{id:1},{cpu:2})
bar = Progress(data.cpu)
discard = Label("Old")
reset = Button("Reset",@Reset($q))
$keep = preset
preset = "standby"
$remove = 5
)";
  push(s, original);
  check(s.finish() && s.resolve_openui(*s.snapshot(),"data",R"({"cpu":64})") && view.flush(),
        "mount query before editing");
  box.update();
  auto* field = view.find("q");
  auto* input = field->widget_as<InputWidget>();
  auto* bar = view.find("bar");
  box.set_focus(field);
  OpenUIPatch stale(s.snapshot());
  check(stale.append(0, "root = Label(\"stale\")") == AgentAppend::Accepted, "start patch");
  auto type = Event::text_input("👩🏽‍💻");
  box.dispatch_event(type);
  input->select_all();
  check(!view.finish_openui_patch(stale) && s.snapshot()->find("q")->initial_value == "👩🏽‍💻",
        "same-frame keystroke supersedes pending patch");
  const auto before = s.snapshot();
  check(view.authorize({s.generation(), "reset", "review", {}}), "grant before patch");
  const std::string update = R"(root = Stack([header,q,bar,reset])
header = Label("🇸🇬 " + $q)
$remove = null
$q = "new default")";
  OpenUIPatch patch(before);
  check(patch.append(1, "x") == AgentAppend::Gap && patch.append(0, "r") == AgentAppend::Accepted &&
        patch.append(0, "r") == AgentAppend::Duplicate && patch.append(0, "x") == AgentAppend::Conflict,
        "patch byte offset contract");
  for (size_t i = 1; i < update.size(); ++i) {
    check(patch.append(i, std::string_view(update).substr(i, 1)) == AgentAppend::Accepted &&
          view.flush() && s.snapshot() == before && view.find("discard"), "partial patch stays offscreen");
  }
  check(view.finish_openui_patch(patch) && patch.append(0,"r") == AgentAppend::Closed &&
        !patch.finish(s), "one atomic commit");
  box.update();
  auto updated = s.snapshot();
  check(updated->generation() == before->generation() && updated->revision() == before->revision() + 1 &&
        updated->find("header")->text == "🇸🇬 👩🏽‍💻" && !view.find("discard") && before->find("discard") &&
        view.find("q") == field && box.focused_element() == field && input->has_selection() &&
        bar == view.find("bar") && updated->find("bar")->value == 64 &&
        view.find("reset")->widget_as<ButtonWidget>()->is_disabled(), "retain editors and data, revoke grants");
  const auto merged = s.openui_content();
  check(s.source() == original && merged.find("discard") == merged.npos && merged.find("$remove") == merged.npos &&
        merged.find("preset =") != merged.npos && merged.find("$keep =") != merged.npos &&
        !s.apply_openui_patch(*before, update), "retain state dependency and original transport bytes");
  for (const auto* invalid : {"", "root = null", "q = null", "root = Stack([missing])",
                              "root = Stack([q,", "bar = Progress(300)", "bar = bar", "bar = Unknown()",
                              "```openui-lang\nbar = Progress(1)", "```js\nbar = Progress(5)\n```"}) {
    check(!s.apply_openui_patch(*updated,invalid) && s.snapshot() == updated && s.openui_content() == merged,
          std::string("invalid patch must roll back: ") + invalid);
  }
  OpenUIPatch cancelled(updated);
  check(cancelled.append(0, std::string(65537, 'a')) == AgentAppend::CapacityExceeded &&
        cancelled.append(0, update) == AgentAppend::Accepted, "bounded patch buffer");
  cancelled.cancel();
  check(!cancelled.finish(s) && s.snapshot() == updated, "cancel edit");
  std::string too_many;
  for (int i = 0; i < 256; ++i) too_many += "$x" + std::to_string(i) + " = 1\n";
  const std::string too_big = "$big = \"" + std::string(65520, 'a') + "\"";
  check(!s.apply_openui_patch(*updated, too_many) && !s.apply_openui_patch(*updated, too_big) &&
        s.snapshot() == updated && s.openui_content() == merged, "merged program respects both limits");
  auto saved = s.save_openui_message(*updated);
  AgentStreamSession reopened(AgentProtocol::OpenUI);
  check(saved && parse_openui_message(*saved).content == merged && reopened.restore_openui_message(*saved) &&
        reopened.snapshot()->find("header")->text == "🇸🇬 👩🏽‍💻" &&
        reopened.apply_openui_action(*reopened.snapshot(), "reset") &&
        reopened.snapshot()->find("q")->initial_value == "new default", "persist edits and reset to new default");
  check(s.apply_openui_patch(*updated, "Changed source\n\n```openui-lang\ndata = Query(\"load\",{id:2},{cpu:3})\n```") &&
        s.snapshot()->find("bar")->value == 3 && s.snapshot()->find("header"), "fenced edit invalidates changed query");
  check(s.resolve_openui(*s.snapshot(),"data",R"({"cpu":86})") &&
        s.apply_openui_patch(*s.snapshot(), "data = Mutation(\"load\",{id:2})\nbar = Progress(data.cpu || 4)") &&
        s.snapshot()->find("bar")->value == 4, "a mutation cannot inherit a query result");
  AgentStreamSession framed(AgentProtocol::OpenUIMessage);
  push(framed, *saved);
  check(framed.finish() && framed.apply_openui_patch(*framed.snapshot(),"header = Label(\"patched\")") &&
        framed.snapshot()->find("header")->text == "patched" && framed.source() == *saved &&
        framed.openui_content().find("]]>openui:") == std::string::npos, "patch framed response content only");
  check(framed.set_openui_state(*framed.snapshot(), "$q", R"("edited")") &&
        framed.apply_openui_patch(*framed.snapshot(), "$q = null\n$q = \"recreated\"") &&
        framed.snapshot()->find("q")->initial_value == "recreated", "deleting state discards its override");
  check(openui_edit_prompt().find("name = null") != std::string::npos &&
        openui_edit_prompt().find("Start with root") == std::string::npos, "edit prompt");
}

OpenUIFunction formatter() {
  using T = OpenUIType;
  return {"Fmt", "Add a delta and prefix",
          {{"value", T::Number}, {"delta", T::Number, 1}, {"caption", T::String, {}, true}},
          T::String, [](const JsonValue::Object& args) {
    auto prefix = args.count("caption") ? args.at("caption").get<std::string>() : "";
    return prefix + JsonValue(args.at("value").get<double>() + args.at("delta").get<double>()).dump();
  }};
}

void custom_functions() {
  using T = OpenUIType;
  AgentStreamSession s(AgentProtocol::OpenUI);
  check(s.openui_library_schema() == openui_schema() && s.openui_system_prompt() == openui_prompt(),
        "no implicit functions");
  for (auto name : {"", "1bad", "@Bad", "Set", "Action", "Query", "Mutation", "OpenUrl", "Sum", "Chart"}) {
    auto bad = formatter();
    bad.name = name;
    check(!s.register_openui_function(bad), "reject invalid and reserved names");
  }
  auto bad = formatter();
  bad.params[0].default_value = "x";
  check(!s.register_openui_function(bad), "validate parameter defaults");
  bad = formatter();
  bad.params.push_back(bad.params.front());
  check(!s.register_openui_function(bad), "reject repeated names");
  check(s.register_openui_function(formatter()) && !s.register_openui_function(formatter()) &&
        s.openui_system_prompt(true).find("@Fmt(value: number, delta?: number = 1, caption?: string)") !=
        std::string::npos, "typed prompt for edits");
  auto schema = JsonValue::parse(s.openui_library_schema());
  check(schema.at("functions").at("Fmt").at("params").at("properties").at("delta").at("default").get<int>() == 1,
        "publish defaults in function schema");
  push(s, R"($n = 3
$msg = "-"
root = Stack([header, rows, change])
header = Label(@Fmt($n,null,"🇸🇬 ") + " " + $msg)
rows = Table(["value"],@Each([2,4],"r",[@Fmt(r,2)]))
change = Button("Change",Action([@Set($n,5),@Set($msg,@Fmt($n))]))
)");
  check(s.snapshot()->find("header") && s.snapshot()->find("header")->text == "🇸🇬 4 -" &&
        !s.register_openui_function({"Later", "", {}, T::Number, [](const auto&) { return 1; }}) &&
        s.finish(), "invoke in streaming preview and freeze registration");
  accepted(*s.snapshot());
  check(s.snapshot()->find("rows")->rows.at(1).at(0) == "6" &&
        s.apply_openui_action(*s.snapshot(), "change") &&
        s.snapshot()->find("header")->text == "🇸🇬 6 6", "host functions in loops and ordered actions");
  check(s.apply_openui_patch(*s.snapshot(), "header = Label(@Fmt($n,10,$msg))") &&
        s.snapshot()->find("header")->text == "615", "reuse library across patches");
  auto saved = s.save_openui_message(*s.snapshot());
  AgentStreamSession restored(AgentProtocol::OpenUI);
  check(saved && !restored.restore_openui_message(*saved) && restored.register_openui_function(formatter()) &&
        restored.restore_openui_message(*saved) && restored.snapshot()->find("header")->text == "615",
        "callbacks are not serialized");
  auto stable = s.snapshot();
  check(!s.apply_openui_patch(*stable, "header = Label(@Fmt(\"invalid\"))") &&
        !s.apply_openui_patch(*stable, "header = Label(Fmt($n))") &&
        s.snapshot() == stable, "invalid functions cannot replace good UI");
  AgentStreamSession mixed(AgentProtocol::OpenUIMarkdown);
  check(!mixed.register_openui_function(formatter()), "embedded programs cannot acquire callbacks");

  AgentStreamSession diagnostics(AgentProtocol::OpenUI);
  check(diagnostics.register_openui_function(formatter()) &&
        diagnostics.register_openui_function({"Fail", "", {}, T::Any, [](const auto&) -> JsonValue {
          throw std::runtime_error("private host details");
        }}) && diagnostics.register_openui_function({"Wrong", "", {}, T::String,
          [](const auto&) { return 5; }}) &&
        diagnostics.register_openui_function({"Large", "", {}, T::Array, [](const auto&) {
          return JsonValue::Array(4000, 0.7);
        }}) && diagnostics.register_openui_function({"Infinite", "", {}, T::Any, [](const auto&) {
          return JsonValue::array({std::numeric_limits<double>::infinity()});
        }}), "register error cases");
  push(diagnostics, R"(root = Label(@Fmt(3,"oops") + "/" + @Fmt(1,2,"v",4) + "/" + (@Fmt() || "-") + "/" + (@Fmt(null) || "-") + "/" + (@Fail() || "-") + "/" + (@Wrong() || "-") + "/" + (@Infinite() || "-") + "/" + (@Large() || "-"))
)");
  check(diagnostics.finish() && diagnostics.snapshot()->find("root") &&
        diagnostics.snapshot()->find("root")->text == "4/v3/-/-/-/-/-/-" &&
        diagnostics.snapshot()->diagnostics.size() == 8, "defaults, excess args and null on errors");
  for (const auto& d : diagnostics.snapshot()->diagnostics)
    check(d.find("private") == d.npos, "host details never enter diagnostics");

  AgentStreamSession input(AgentProtocol::OpenUIMessage);
  int count = 0;
  bool reentrant = false;
  check(input.register_openui_function({"Read", "", {{"data", T::Object}}, T::String,
    [&](const JsonValue::Object& args) {
      ++count;
      reentrant |= input.finish() || input.flush() ||
                   input.append(input.source().size(), "x") == AgentAppend::Accepted ||
                   input.set_openui_state(*input.snapshot(), "$x", "4") ||
                   !input.poll_openui_queries().empty();
      input.cancel();
      return args.at("data").at("text");
    }}), "register object callback");
  push(input, "$x = 0\nroot = Label(@Read(q) || \"waiting\")\nq = Query(\"read\", {}, null)\n");
  check(input.finish() && input.snapshot()->find("root")->text == "waiting" &&
        input.snapshot()->diagnostics.empty() && !count, "defer unresolved runtime arguments");
  auto reads = input.poll_openui_queries();
  check(reads.size() == 1 && input.complete_openui_query(reads[0], R"({"text":"ok"})") &&
        !reentrant && count == 1 && input.snapshot()->find("root")->text == "ok",
        "evaluate a fresh response without reentry");
  check(input.apply_openui_patch(*input.snapshot(),
        "root = Stack([go])\ngo = Button(\"Go\", Action([@Set($x,2),@Set($x,@Read(1))]))") &&
        !input.apply_openui_action(*input.snapshot(), "go") && count == 1,
        "function errors abort a local action segment");
}

OpenUIActionDefinition review_action() {
  using T = OpenUIType;
  return {"Review", "Review samples", {{"tag", T::String},
          {"format", T::String, "plain", false, {"plain", "markdown"}}, {"extra", T::Boolean, {}, true}}};
}

void register_actions(AgentStreamSession& session) {
  using T = OpenUIType;
  check(session.register_openui_action(review_action()) &&
        session.register_openui_action({"Ping","Signal",{}}) &&
        session.register_openui_action({"FindPeak","Find peak latency in the selected samples",
          {{"service", T::String, {}, false, {"api", "worker"}}, {"samples", T::Array}}}) &&
        session.register_openui_action({"Inspect","",
          {{"payload", T::Object}, {"index", T::Number}, {"context", T::Any, {}, true}}}) &&
        session.enable_openui_url_events(), "configure action library");
}

JsonValue action_events(std::string_view expression, std::string_view mode, bool turns = false) {
  AgentStreamSession session(AgentProtocol::OpenUI);
  register_actions(session);
  push(session, R"(root = Stack([title,live,service,go])
$title = "🇸🇬 👩🏽‍💻"
$live = false
$service = "api"
title = Input("Title",$title)
live = Checkbox("Live",$live)
service = Select("Service",$service,[{key:"api",text:"API"}])
go = Button("Review",onPress)
onPress = )" + std::string(expression) + "\n");
  check(session.finish(), "finish action event fixture");
  accepted(*session.snapshot());
  check(session.begin_openui_action(*session.snapshot(), "go"), "start action event fixture");
  auto events = JsonValue::array();
  std::vector<std::string> fields;
  if (mode != "none") fields = {"title", "live", "service"};
  const auto form = mode == "named" ? "report" : "";
  while (session.snapshot()->pending_effect) {
    auto basis = session.snapshot();
    if (turns) {
      auto turn = session.openui_user_message(*basis, fields, form);
      check(turn.has_value() == (basis->pending_effect->event_type == "continue_conversation"),
            "only ToAssistant produces a user message");
      if (turn) events.push_back(*turn);
    } else {
      auto event = session.openui_event_json(*basis, fields, form);
      check(event.has_value(), "encode event");
      events.push_back(JsonValue::parse(*event));
    }
    check(session.start_openui_event(*basis) && session.resume_openui_action(*session.snapshot(), true),
          "claim and resume event");
  }
  return events;
}

void custom_actions() {
  using T = OpenUIType;
  using K = OpenUIAction::Kind;
  AgentStreamSession s(AgentProtocol::OpenUI);
  for (const char* name : {"", "bad.name", "ToAssistant", "Set", "OpenUrl", "Action", "Query",
                           "Label", "Count", "custom_action", "continue_conversation", "open_url",
                           "constructor", "prototype"}) {
    check(!s.register_openui_action({name,"",{}}), "reject reserved action");
  }
  auto invalid = review_action();
  invalid.params[1].choices.push_back("plain");
  check(!s.register_openui_action(invalid), "reject duplicate enum values");
  invalid.params[1].choices = {"markdown"};
  check(!s.register_openui_action(invalid), "enum default must be an option");
  invalid.params[1] = {"format", T::Number, {}, false, {"0","1"}};
  check(!s.register_openui_action(invalid), "enum applies only to strings");
  check(s.register_openui_function(formatter()) && !s.register_openui_action({"Fmt","",{}}),
        "function cannot be used as a host action");
  register_actions(s);
  auto fn = formatter();
  fn.name = "Ping";
  check(!s.register_openui_action(review_action()) && !s.register_openui_function(fn) &&
        s.openui_system_prompt().find("@Review(tag: string, format?: string in [\"plain\",\"markdown\"]") !=
        std::string::npos && s.openui_system_prompt(true).find("@OpenUrl(url)") != std::string::npos &&
        openui_prompt().find("@OpenUrl(") == std::string::npos, "reserved names and action prompt");
  auto schema = JsonValue::parse(s.openui_library_schema());
  check(schema.contains("functions") && schema.at("actions").at("Review").at("params")
        .at("properties").at("format").at("enum").size() == 2, "expose enum schema alongside functions");
  push(s, R"($n = 1
$text = "initial"
$on = false
$secret = "not part of the form"
root = Stack([title,flag,privateField,count,review,go,ask,link])
title = Input("Title",$text)
flag = Checkbox("Flag",$on)
privateField = Input("Private",$secret)
count = Label("" + $n)
review = Button("Review",@Review($text))
go = Button("Go",Action([@Set($n,$n+1),@Review(@Fmt($n),null,$on),@Set($text,"after"),@ToAssistant($text,{n:$n,ok:$on,values:[0,"🇸🇬"]}),@Reset($n)]))
ask = Button("Ask",@ToAssistant("Explain",false))
link = Button("Link",@OpenUrl("https://example.org"))
)");
  check(!s.begin_openui_action(*s.snapshot(), "go") && !s.enable_openui_url_events(false) &&
        !s.register_openui_action({"Late","",{}}) && s.finish(), "no events during streaming");
  auto ready = s.snapshot();
  accepted(*ready);
  const auto& action = ready->find("review")->actions.front();
  check(action.kind == K::Custom && action.target == "Review" &&
        JsonValue::parse(action.value).at("format").get<std::string>() == "plain" &&
        ready->find("ask")->actions.front().value == R"("Explain")" &&
        ready->find("link")->actions.front().kind == K::OpenUrl &&
        !s.openui_event_json(*ready) && !s.apply_openui_action(*ready,"go"), "preview is not a dispatch");
  check(s.edit_openui_fields(*ready, {{"flag", true}, {"title", std::string("👩🏽‍💻")}}) &&
        !s.begin_openui_action(*ready,"review") && s.begin_openui_action(*s.snapshot(),"go"),
        "click only on the current revision");
  auto pending = s.snapshot();
  check(pending->pending_effect && pending->pending_effect->event_type == "Review" &&
        pending->pending_effect->params.at("tag").get<std::string>() == "3" &&
        pending->pending_effect->params.at("extra").get<bool>() && pending->find("count")->text == "2" &&
        !s.save_openui_message(*pending) && !s.edit_openui_fields(*pending, {{"flag",false}}) &&
        !s.start_openui_mutation(*pending), "resolve arguments after Set and freeze during review");
  auto minimal = s.openui_event_json(*pending);
  auto named = s.openui_event_json(*pending, {"title", "flag"}, "filters");
  check(minimal && JsonValue::parse(*minimal).at("formState").empty() &&
        !JsonValue::parse(*minimal).contains("formName") && named &&
        named->find("not part") == std::string::npos && named->find("privateField") == std::string::npos &&
        JsonValue::parse(*named).at("formState").at("filters").at("title").at("value")
        .get<std::string>() == "👩🏽‍💻" && JsonValue::parse(*named).at("formName").get<std::string>() == "filters" &&
        !s.openui_event_json(*pending, {"title","title"}) && !s.openui_event_json(*pending, {"count"}) &&
        !s.openui_event_json(*pending, {"missing"}) && !s.openui_event_json(*pending, {"$secret"}) &&
        !s.openui_event_json(*pending, {"flag"}, "bad name") && !s.openui_event_json(*pending, {}, "empty"),
        "project only named input controls");
  check(s.resume_openui_action(*pending,true) && !s.openui_event_json(*pending) &&
        !s.resume_openui_action(*pending,true), "consume the exact pending event once");
  auto ask = s.snapshot();
  check(ask->pending_effect.has_value(), "assistant step");
  const auto& assistant = *ask->pending_effect;
  auto turn = s.openui_user_message(*ask, {"title"}, "filters");
  check(turn && !s.openui_user_message(*pending) && !s.openui_user_message(*ask,{"private"}) &&
        parse_openui_message(*turn).content == "after", "build a chat user turn only from the active step");
  auto turn_context = JsonValue::parse(*parse_openui_message(*turn).context);
  check(turn_context.size() == 3 && turn_context[0].get<std::string>() == "User clicked: after" &&
        turn_context[1].at("filters").at("title").at("value").get<std::string>() == "after" &&
        turn_context[2].at("values")[1].get<std::string>() == "🇸🇬", "chat turn slots");
  check(assistant.event_type == "continue_conversation" && assistant.message == "after" &&
        assistant.params.at("context").at("n").get<int>() == 2 &&
        assistant.params.at("context").at("ok").get<bool>() &&
        assistant.params.at("context").at("values")[1].get<std::string>() == "🇸🇬" &&
        s.resume_openui_action(*ask,false) && !s.snapshot()->pending_effect &&
        s.snapshot()->find("count")->text == "2", "denial stops the rest of the plan");
  auto saved = s.save_openui_message(*s.snapshot());
  AgentStreamSession restored(AgentProtocol::OpenUI);
  check(saved && restored.register_openui_function(formatter()) && !restored.restore_openui_message(*saved),
        "an archive never grants actions");
  register_actions(restored);
  check(restored.restore_openui_message(*saved) &&
        restored.apply_openui_patch(*restored.snapshot(), "review = Button(\"Ping\",@Ping())") &&
        restored.begin_openui_action(*restored.snapshot(),"review") &&
        restored.snapshot()->pending_effect->event_type == "Ping" &&
        restored.snapshot()->pending_effect->params.empty(), "registered zero-argument action after restore and edit");
  auto stable = s.snapshot();
  for (auto expr : {"@Review()", "@Review(3)", "@Review(null)", "@Review(\"abc\",\"unknown\")",
                    "@Review(\"x\",null,1)", "@Review(\"abc\",null,true,4)", "@Ping(\"x\")", "@Fmt(3)",
                    "@ToAssistant(1)", "@ToAssistant(\"x\",false,1)", "@Unknown()", "Review(\"x\")",
                    "@ToAssistant(\"x\",{text:\"\\u0000\"})", "@OpenUrl(1)"}) {
    check(!s.apply_openui_patch(*stable, "review = Button(\"Bad\"," + std::string(expr) + ")") &&
          s.snapshot() == stable, std::string("invalid action accepted: ") + expr);
  }
  check(!s.apply_openui_patch(*stable, "count = Label(@Review(\"abc\"))") &&
        s.apply_openui_patch(*stable, "review = Button(\"Bad\",Action([@Set($n,5),@Review($n)]))"),
        "actions are not expressions, later operands are deferred");
  stable = s.snapshot();
  check(!s.begin_openui_action(*stable,"review") && s.snapshot() == stable &&
        stable->find("count")->text == "2", "mistyped event rolls back staged edits");
  AgentStreamSession mixed(AgentProtocol::OpenUIMarkdown);
  check(!mixed.enable_openui_url_events() && !mixed.register_openui_action(review_action()),
        "no host actions in Markdown");
  AgentStreamSession framed(AgentProtocol::OpenUIMessage);
  check(framed.register_openui_action(review_action()), "framed actions");
  push(framed, "root = Stack([go])\nq = Query(\"fetch\",{},null)\ngo = Button(\"Go\",@Review(q.tag))");
  check(framed.finish() && !framed.begin_openui_action(*framed.snapshot(),"go") &&
        framed.resolve_openui(*framed.snapshot(),"q",R"({"tag":"ready"})") &&
        framed.begin_openui_action(*framed.snapshot(),"go") &&
        framed.snapshot()->pending_effect->params.at("tag").get<std::string>() == "ready",
        "wait for a required dynamic parameter");
  auto events = action_events(
      R"(Action([@Review("ok"),@Ping(),@ToAssistant("keep",false),@ToAssistant("omit",null),@OpenUrl("https://example.org")]))",
      "named");
  check(events.size() == 5 && events[0].at("params").size() == 2 &&
        !events[2].at("params").at("context").get<bool>() && events[3].at("params").empty() &&
        events[4].at("type").get<std::string>() == "open_url", "typed action wire events");
  auto turns = action_events(
      R"(Action([@Ping(),@ToAssistant("Hi"),@ToAssistant("False",false),@ToAssistant("Marker","]]>openui:content")]))",
      "none", true);
  check(turns.size() == 3 && JsonValue::parse(*parse_openui_message(turns[0].get<std::string>()).context).size() == 1 &&
        !JsonValue::parse(*parse_openui_message(turns[1].get<std::string>()).context)[2].get<bool>() &&
        JsonValue::parse(*parse_openui_message(turns[2].get<std::string>()).context)[2].get<std::string>() ==
        "]]>openui:content", "context-only and marker-safe chat turns");
}

void shared_actions() {
  using K = OpenUIAction::Kind;
  AgentStreamSession s(AgentProtocol::OpenUI);
  register_actions(s);
  push(s, R"($mode = false
root = Stack([a,b,mode])
mode = Checkbox("Mode",$mode)
a = Button("A",shared)
b = Button("B",alias)
alias = shared
)");
  check(!s.snapshot()->find("a") && !s.snapshot()->diagnostics.empty(), "wait for named plan");
  push(s, R"(shared = $mode ? notify : local
local = Action([@Set($mode,true)])
notify = Action([@Set($mode,false),@Review("review"),@ToAssistant("ok")])
)");
  check(s.finish(), "finish shared actions");
  auto first = s.snapshot();
  accepted(*first);
  check(first->find("a")->actions.front().kind == K::Set && s.apply_openui_action(*first,"b"),
        "shared local plan resolves a forward reference");
  auto next = s.snapshot();
  check(next->find("a")->actions.size() == 3 && next->find("b")->actions[1].target == "Review" &&
        !s.apply_openui_action(*next,"a") && s.begin_openui_action(*next,"a") &&
        s.snapshot()->pending_effect && s.snapshot()->pending_effect->event_type == "Review" &&
        s.snapshot()->find("a")->actions.size() == 1 && s.resume_openui_action(*s.snapshot(),true) &&
        s.snapshot()->pending_effect->message == "ok" && s.resume_openui_action(*s.snapshot(),true),
        "conditional plan stays frozen as the button changes");
  auto stable = s.snapshot();
  check(!s.apply_openui_patch(*stable, "shared = alias") && !s.apply_openui_patch(*stable, "shared = $mode") &&
        s.snapshot() == stable && s.apply_openui_patch(*stable, "shared = @Ping()") &&
        s.snapshot()->find("a")->actions.front().target == "Ping" &&
        s.snapshot()->find("b")->actions.front().target == "Ping", "shared action edit and cycle rejection");
}

void event_delivery() {
  AgentStreamSession session(AgentProtocol::OpenUI);
  register_actions(session);
  int calls = 0;
  check(session.register_openui_function({"Read", "Read a label", {}, OpenUIType::String,
      [&](const auto&) { ++calls; return "ok"; }}), "register claim probe");
  push(session, R"($n = 0
root = Stack([title,count,phase,go,bad])
title = Label(@Read())
count = Progress($n)
save = Mutation("write",{n:$n})
phase = Label(save.status)
go = Button("Go",Action([@Run(save),@Review(save.data.tag),@ToAssistant("Saved",save.data),@Set($n,1)]))
bad = Button("Bad",Action([@Ping(),@Set($n,500)]))
)");
  check(session.finish() && session.begin_openui_action(*session.snapshot(), "go"), "begin with mutation");
  auto write = session.snapshot();
  check(!session.start_openui_event(*write) && !session.openui_event_json(*write) &&
        session.start_openui_mutation(*write) &&
        session.complete_openui_mutation(*session.snapshot(),true,R"({"tag":"updated","id":42})"),
        "only mutation claim can start a write");
  auto proposed = session.snapshot();
  const auto preview = session.openui_event_json(*proposed);
  const int before = calls;
  check(preview && JsonValue::parse(*preview).at("params").at("tag").get<std::string>() == "updated" &&
        session.start_openui_event(*proposed), "use the response in the next custom action");
  auto running = session.snapshot();
  check(calls == before && !proposed->pending_effect->running && running->pending_effect->running &&
        running->revision() == proposed->revision() + 1 && running->find("phase")->text == "success" &&
        session.openui_event_json(*running) == preview && !session.start_openui_event(*proposed) &&
        !session.start_openui_event(*running) && !session.complete_openui_mutation(*running,true,"null") &&
        !session.resume_openui_action(*proposed,true) && session.resume_openui_action(*running,true),
        "claim once, retain reviewed data, reject stale or mismatched replies");
  auto ask = session.snapshot();
  check(ask->pending_effect && ask->pending_effect->params.at("context").at("id").get<int>() == 42 &&
        session.start_openui_event(*ask) && session.resume_openui_action(*session.snapshot(),false) &&
        session.snapshot()->find("count")->value == 0, "delivery failure stops later local edits");
  check(session.begin_openui_action(*session.snapshot(), "bad") && session.start_openui_event(*session.snapshot()),
        "claim before a failing continuation");
  auto sent = session.snapshot();
  check(!session.resume_openui_action(*sent,true) && session.snapshot() == sent &&
        !session.start_openui_event(*sent) && session.resume_openui_action(*sent,false) &&
        !session.snapshot()->pending_effect && session.snapshot()->find("count")->value == 0,
        "failed continuation cannot make an already sent event claimable again");
}

void event_variables() {
  AgentStreamSession s(AgentProtocol::OpenUI);
  int reads = 0;
  check(s.register_openui_function({"Read", "", {}, OpenUIType::Number,
      [&](const auto&) { ++reads; return 42; }}), "register default probe");
  push(s, R"ui($n = 1
$title = "Local"
$data = {tags:["📊",true],price:3.5}
$empty = null
$secret = "not selected"
$number = @Read()
root = Stack([input,go,skip])
input = Input("Title",$title)
go = Button("Send", Action([@Set($n,2),@ToAssistant("First"),@Reset($n),@ToAssistant("Last",$n)]))
skip = Button("Skip", @ToAssistant("No extras"))
)ui");
  check(s.finish(), "prepare projected variables");
  auto before = s.snapshot();
  for (const auto& invalid : std::vector<std::vector<std::string>>{
           {"$n","$n"}, {"n"}, {"input"}, {"$n+1"}, {"$unknown"}, {"$"}, std::vector<std::string>(17,"$n")})
    check(!s.begin_openui_action(*before,"go",invalid) && s.snapshot() == before,
          "reject invalid selection before starting an action");
  check(s.begin_openui_action(*before,"go",{"$n","$data","$empty","$number"}) && reads == 1,
        "freeze only selected defaults");
  auto first = s.snapshot();
  const auto wire = s.openui_event_json(*first, {"input"}, "review");
  auto state = JsonValue::parse(wire.value()).at("formState");
  check(state.size() == 5 && state.at("$n").get<int>() == 2 && state.at("$empty").is_null() &&
        state.at("$data").at("tags")[0] == "📊" && state.at("$number").get<int>() == 42 &&
        state.at("review").at("input").at("value") == "Local" && !state.contains("$secret"),
        "variables at the top level, control under the form");
  auto turn = parse_openui_message(s.openui_user_message(*first).value());
  auto values = JsonValue::parse(turn.context.value());
  check(values.size() == 2 && values[1].size() == 4 && values[1].at("$n").get<int>() == 2 &&
        s.start_openui_event(*first) && s.openui_event_json(*s.snapshot(), {"input"}, "review") == wire &&
        !s.openui_event_json(*first) && reads == 1, "state-only chat slot, no recomputation on review");
  check(s.resume_openui_action(*s.snapshot(),true) && reads == 2, "capture anew after reset");
  auto last = s.snapshot();
  turn = parse_openui_message(s.openui_user_message(*last).value());
  values = JsonValue::parse(turn.context.value());
  check(values.size() == 3 && values[1].at("$n").get<int>() == 1 && values[2].get<int>() == 1 &&
        first->pending_effect->state_variables.at("$n").get<int>() == 2 &&
        s.resume_openui_action(*last,false), "distinct event states and context");
  check(s.begin_openui_action(*s.snapshot(),"skip") && s.snapshot()->pending_effect->state_variables.empty() &&
        JsonValue::parse(*s.openui_event_json(*s.snapshot())).at("formState").empty() &&
        s.resume_openui_action(*s.snapshot(),false), "selection does not carry over to another click");
  check(s.set_openui_state(*s.snapshot(),"$data","\"" + std::string(65496,'x') + "\""),
        "prepare bounded state");
  auto stable = s.snapshot();
  check(!s.begin_openui_action(*stable,"go",{"$data"}) && s.snapshot() == stable &&
        !s.snapshot()->pending_effect, "reject oversized event atomically");
}

void event_limits() {
  AgentStreamSession session(AgentProtocol::OpenUI);
  register_actions(session);
  int previews = 0;
  check(session.register_openui_function({"Tag", "Read a tag", {}, OpenUIType::String,
    [&](const auto&) { ++previews; return "tag"; }}), "register preview probe");
  push(session, R"($large = "short"
$title = "ok"
root = Stack([a,b,c,title])
title = Input("Title",$title)
a = Button("A",common)
b = Button("B",common)
c = Button("C",Action([@Ping(),common]))
common = Action([@Review(@Tag()),@ToAssistant("Explain",$large)])
)");
  check(previews == 1 && session.finish() && previews == 2, "one shared preview per published revision");
  auto ready = session.snapshot();
  check(ready->find("a")->actions[0].value == ready->find("b")->actions[0].value &&
        ready->find("c")->actions[1].value.empty() && session.begin_openui_action(*ready,"c") &&
        session.snapshot()->pending_effect->event_type == "Ping" &&
        session.resume_openui_action(*session.snapshot(),true) &&
        session.snapshot()->pending_effect->event_type == "Review" &&
        session.resume_openui_action(*session.snapshot(),false), "reusing a preview keeps later steps deferred");
  check(session.apply_openui_patch(*session.snapshot(), "common = @ToAssistant(\"Review\",$large)") &&
        session.edit_openui_fields(*session.snapshot(), {{"title",std::string(1024,'a')}}) &&
        session.set_openui_state(*session.snapshot(),"$large","\"" + std::string(65000,'x') + "\"") &&
        session.begin_openui_action(*session.snapshot(),"a"), "large reviewed context below limit");
  auto paused = session.snapshot();
  check(session.openui_event_json(*paused) && !session.openui_event_json(*paused,{"title"}) &&
        !session.openui_user_message(*paused,{"title"}) && session.resume_openui_action(*paused,false),
        "size budget covers optional field data too");
  auto stable = session.snapshot();
  check(!session.apply_openui_patch(*stable,"common = @Inspect({text:$large},1,$large)") &&
        !session.set_openui_state(*stable,"$large","\"" + std::string(65530,'x') + "\"") &&
        session.snapshot() == stable, "oversized argument lists and events do not replace good UI");
}

void queries() {
  using namespace std::chrono_literals;
  using Clock = AgentStreamSession::QueryClock;
  const auto t = Clock::time_point{};
  AgentStreamSession s(AgentProtocol::OpenUI);
  push(s, R"($service = "api"
$period = 2
root = Stack([summary, dependent, other, refresh, write])
health = Query("get", {service:$service}, {cpu:0}, $period)
summary = Progress(health.cpu)
key = health.cpu
child = Query("detail", {id:key}, {note:"..."})
dependent = Label(child.note)
clock = Query("time", {}, "?", 0.5)
other = Label(clock)
refresh = Button("Refresh", @Run(health))
save = Mutation("save", {id:key})
write = Button("Save", @Run(save))
)");
  check(s.poll_openui_queries(t).empty() && !s.next_openui_refresh(), "no polling previews");
  check(s.finish(), "finish scheduled program");
  accepted(*s.snapshot());
  check(s.snapshot()->requests.size() == 4 && s.next_openui_refresh() == Clock::time_point::min(),
        "deduplicate referenced reads and expose initial deadline");
  auto initial = s.poll_openui_queries(t);
  check(initial.size() == 2 && initial[0].request.tool == "get" &&
        initial[0].request.refresh_seconds == 2 && !initial[0].request.has_result &&
        initial[1].request.tool == "time" && !s.next_openui_refresh() &&
        s.poll_openui_queries(t + 10s).empty(), "wait for dependencies and avoid overlap");
  auto forged = initial[0];
  forged.request.arguments = "{}";
  check(!s.complete_openui_query(forged, "1"), "reject a mismatched ticket");
  check(s.complete_openui_query(initial[1], R"("ready")") &&
        !s.complete_openui_query(initial[1], R"("replayed")") &&
        s.snapshot()->find("other")->text == "ready" && s.next_openui_refresh() == t + 500ms,
        "one response per ticket");
  check(s.complete_openui_query(initial[0], R"({"cpu":12})") &&
        s.snapshot()->find("summary")->value == 12, "accept independent out-of-order replies");
  auto detail = s.poll_openui_queries(t);
  check(detail.size() == 1 && detail[0].request.arguments == R"({"id":12})" &&
        detail[0].request.dependencies == std::vector<std::string>{"health"} &&
        s.complete_openui_query(detail[0], R"({"note":"ok"})") &&
        s.snapshot()->find("dependent")->text == "ok", "track reads through a cached alias");
  auto current = s.snapshot();
  check(s.poll_openui_queries(t + 499ms).empty(), "fractional interval");
  auto tick = s.poll_openui_queries(t + 500ms);
  check(tick.size() == 1 && tick[0].request.has_result &&
        !s.complete_openui_query(tick[0], "invalid") && s.snapshot() == current &&
        s.next_openui_refresh() == t + 1s, "bad JSON keeps the previous data");
  auto missed = s.poll_openui_queries(t + 20s);
  check(missed.size() == 2 && s.complete_openui_query(missed[0], R"( { "cpu": 12 } )") &&
        s.complete_openui_query(missed[1], std::nullopt) && s.snapshot() == current &&
        s.next_openui_refresh() == t + 20500ms, "coalesce missed ticks and skip unchanged renders");
  check(s.apply_openui_patch(*current, "$period = 0.25") &&
        s.next_openui_refresh() == t + 20250ms, "retime without discarding last good data");
  auto again = s.poll_openui_queries(t + 20250ms);
  check(again.size() == 1 && s.complete_openui_query(again.front(), R"({"cpu":24})") &&
        s.snapshot()->find("dependent")->text == "...", "new arguments invalidate dependent result");
  auto old = s.poll_openui_queries(t + 20250ms);
  check(old.size() == 1 && old[0].request.name == "child" &&
        s.set_openui_state(*s.snapshot(), "$service", R"("worker")") &&
        s.set_openui_state(*s.snapshot(), "$service", R"("api")") &&
        !s.complete_openui_query(old.front(), R"({"note":"late"})"), "retire obsolete reads");
  auto active = s.poll_openui_queries(t + 20250ms);
  check(active.size() == 1 && active.front().request.name == "health" &&
        s.begin_openui_action(*s.snapshot(), "write") && s.snapshot()->pending_effect &&
        !s.next_openui_refresh() && s.poll_openui_queries(t + 30s).empty() &&
        !s.complete_openui_query(active.front(), R"({"cpu":1})") &&
        s.resume_openui_action(*s.snapshot(), false), "pause reads during a reviewed action");
  auto after = s.poll_openui_queries(t + 30s);
  s.cancel_openui_queries();
  check(after.size() == 2 && !s.complete_openui_query(after.front(), "{}") &&
        s.poll_openui_queries(t + 30s).size() == 2, "cancel and restart with fresh tickets");
  auto base = s.snapshot();
  for (auto patch : {"$period = -1", "$period = \"5\"", "$period = 1e100",
                     "save = Mutation(\"save\",{},1)"})
    check(!s.apply_openui_patch(*base, patch) && s.snapshot() == base, "invalid refresh declaration");

  AgentStreamSession once(AgentProtocol::OpenUIMessage);
  push(once, "root = Label(item)\nitem = Query(\"read\", {}, \"blank\", null)\n");
  check(once.finish(), "finish one-shot");
  auto first = once.poll_openui_queries(t);
  check(first.size() == 1 && !once.complete_openui_query(initial.front(), R"("wrong")") &&
        once.resolve_openui(*once.snapshot(), "item", R"("manual")") &&
        !once.complete_openui_query(first.front(), R"("late")") && !once.next_openui_refresh(),
        "session and manual reply isolation");
  auto manual = once.snapshot();
  check(!s.request_openui_refresh(*s.snapshot(), "save") &&
        !once.request_openui_refresh(*manual, "absent") &&
        once.request_openui_refresh(*manual, "item"), "refresh only available queries");
  auto retry = once.poll_openui_queries(t);
  check(retry.size() == 1 && once.request_openui_refresh(*manual, "item") &&
        once.request_openui_refresh(*manual, "item") && once.poll_openui_queries(t).empty() &&
        once.complete_openui_query(retry.front(), R"("first")") &&
        !once.request_openui_refresh(*manual, "item"), "queue one retry while active");
  auto queued = once.poll_openui_queries(t);
  check(queued.size() == 1 && once.complete_openui_query(queued.front(), std::nullopt) &&
        once.snapshot()->find("root")->text == "first" && !once.next_openui_refresh(),
        "coalesce repeat requests and retain the last valid one-shot result");
}

JsonValue query_calls(std::string_view program) {
  using namespace std::chrono_literals;
  using Clock = AgentStreamSession::QueryClock;
  AgentStreamSession s(AgentProtocol::OpenUI);
  push(s, program);
  check(s.finish(), "finish query fixture");
  accepted(*s.snapshot());
  check(s.snapshot()->find("title")->text == "waiting" && s.snapshot()->find("summary")->text == "...",
        "show query fallbacks");
  auto trace = JsonValue::array();
  auto poll = [&](Clock::time_point now) {
    for (int round = 0; round < 3; ++round) {
      const auto calls = s.poll_openui_queries(now);
      if (calls.empty()) return;
      check(calls.size() == 1, "wait for parent read");
      const auto& req = calls.front().request;
      const auto args = JsonValue::parse(req.arguments);
      trace.push_back(JsonValue::Object{{"tool", req.tool}, {"args", args}});
      auto reply = req.tool == "detail" ? R"({"note":"ok"})" : args.value("team", "") == "a" ?
                   R"({"text":"ready","id":5})" : R"({"text":"ready","id":9})";
      check(s.complete_openui_query(calls.front(), reply), "settle query fixture");
    }
    check(false, "unexpected query loop");
  };
  const auto start = Clock::time_point{};
  poll(start);
  check(s.request_openui_refresh(*s.snapshot(), "child"), "invalidate child");
  poll(start);
  check(s.set_openui_state(*s.snapshot(), "$team", R"("b")"), "change team");
  poll(start);
  poll(start + 59999ms);
  check(trace.size() == 5, "no early refresh in native fixture");
  poll(start + 60s);
  return trace;
}

void embedded() {
  const std::string source = "Intro\n\n~~~openui\nroot = Stack([a, b])\na = Label(\"First\")\n";
  AgentStreamSession plain;
  push(plain, source + "~~~\n");
  check(plain.snapshot()->blocks.empty(), "display v1 remains unchanged");
  AgentStreamSession mixed(AgentProtocol::OpenUIMarkdown);
  push(mixed, source);
  check(mixed.snapshot()->find("a") && !mixed.snapshot()->find("b"), "embedded forward reference");
  push(mixed, "b = Progress(90)\n~~~\n\n~~~guikits\n{\"type\":\"label\",\"id\":\"c\",\"text\":\"OK\"}\n~~~\n");
  auto first = mixed.snapshot()->controls.at(0);
  push(mixed, "\n~~~openui-lang\nroot = Stack([d])\nd = Label(\"Second\")\n~~~\n");
  check(mixed.finish() && mixed.snapshot()->find("b") && mixed.snapshot()->find("c") &&
        mixed.snapshot()->find("d") && mixed.snapshot()->controls.at(0) == first, "mixed JSON and DSL");
  AgentStreamSession form(AgentProtocol::OpenUIMarkdown);
  push(form, "~~~openui\n$v = true\nroot = Stack([flag])\nflag = Checkbox(\"Edit\", $v)\n~~~\n");
  check(form.finish() && form.snapshot()->controls.empty() &&
        form.snapshot()->blocks.front().state == AgentBlockState::Error, "mixed mode is display only");
}

void errors() {
  for (const char* program : {
      "root = other\nother = root", "root = Unknown(\"x\")",
      "root = Progress(101)", "root = Label(\"bad\") junk",
      "root = Label([1][])","root = Label([1][0)", "root = Label([1][0,1])",
      "root = Button(\"Show\", data[0])\ndata = [{type:\"continue_conversation\"}]",
      "root = Label(\"\" + (1e308 * 1e308))",
      "root = Label(\"\" + @Filter([],\"n\",\"?\",0))",
      "root = Label(\"\" + @Sort([],\"n\",\"sideways\"))",
      "root = Label(\"\" + @Each([1],\"bad.var\",1))",
      "root = Stack(@Each([1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17],\"n\",Label(\"\"+n)))",
      "root = Stack(@Each([1],\"n\",Button(\"X\",@ToAssistant(\"X\"))))",
      "root = Input(\"Q\", \"literal\")", "$v = 42\nroot = Checkbox(\"Q\", $v)",
      "$v = \"\"\nroot = Stack([Input(\"Q\", $v)])", "root = Button(\"Q\", Action([]))",
      "$v = 0\nroot = Button(\"Q\",@Reset($v,$v,$v,$v,$v,$v,$v,$v,$v,$v,$v,$v,$v,$v,$v,$v,$v))",
      "root = Stack([Button(\"a\", @OpenUrl(\"x\"))])",
      "root = Table([\"A\"], [[\"one\", \"two\"]])", "root = Label(\"unterminated)",
      "root = Label(@Unknown(1))", "root = Stack([{type:\"button\",text:\"inject\"}])"}) {
    AgentStreamSession s(AgentProtocol::OpenUI);
    push(s, program);
    check(s.finish() && s.snapshot()->controls.empty() &&
          s.snapshot()->blocks.front().state == AgentBlockState::Error, std::string("unexpected success: ") + program);
  }
  AgentStreamSession s(AgentProtocol::OpenUI);
  check(s.append(0, std::string(65537, 'a')) == AgentAppend::CapacityExceeded, "source limit");
  push(s, "page = Stack([a])\na = TextContent(\"Fallback\")\n");
  check(s.snapshot()->find("page") && s.snapshot()->diagnostics.front() == "no-root", "library root fallback");
  s.cancel();
  check(s.snapshot()->cancelled() && !s.set_openui_state(*s.snapshot(), "$v", "1"), "cancel");
  AgentStreamSession capped(AgentProtocol::OpenUI);
  std::string many;
  for (int i = 0; i < 257; ++i) many += "root = Label(\"X\")\n";
  push(capped, many);
  check(capped.finish() && capped.snapshot()->blocks.front().state == AgentBlockState::Error,
        "statement limit remains in force at EOF");

  AgentStreamSession limits(AgentProtocol::OpenUI);
  push(limits, "$x = 0\nroot = Stack([t,go])\nt = Label(q)\nq = Query(\"fetch\",{},\"none\")\n"
               "save = Mutation(\"save\",{})\ngo = Button(\"Send\",@Run(save))");
  check(limits.finish(), "finish update limits");
  auto basis = limits.snapshot();
  accepted(*basis);
  std::string numbers = "[0.7";
  for (int i = 0; i < 4000; ++i) numbers += ",0.7";
  numbers += ']';
  check(limits.set_openui_state(*basis, "$x", numbers), "preserve exact numeric input tokens");
  basis = limits.snapshot();
  auto saved = limits.save_openui_message(*basis);
  check(saved && saved->find(numbers) != saved->npos, "archive decimal literals without expansion");
  const auto too_large = "\"" + std::string(65535, 'x') + "\"";
  const auto reads = limits.poll_openui_queries();
  check(reads.size() == 1 && !limits.set_openui_state(*basis, "$x", too_large) &&
        !limits.complete_openui_query(reads.front(), too_large) && limits.snapshot() == basis,
        "reject JSON exceeding the input size limit");
  check(limits.begin_openui_action(*basis, "go"), "begin bounded write");
  auto paused = limits.snapshot();
  check(!limits.resume_openui_action(*paused, true, too_large) && limits.snapshot() == paused &&
        limits.start_openui_mutation(*paused), "reject large raw reply without unpausing");
  auto running = limits.snapshot();
  check(!limits.complete_openui_mutation(*running, true, "\"" + std::string(65532, 'x') + "\"") &&
        !limits.complete_openui_mutation(*running, false, std::string(12000, '\x01')) &&
        !limits.complete_openui_mutation(*running, true, std::string(24, '[') + "1" + std::string(24, ']')) &&
        limits.snapshot() == running && limits.complete_openui_mutation(*running, true, "null"),
        "include the mutation envelope in result limits");
}
} // namespace

int main(int argc, char** argv) try {
  check(argc == 2, "expected dashboard path");
  std::string arg = argv[1];
  if (arg == "--schema") { std::cout << openui_schema(); return 0; }
  if (arg == "--map") {
    std::cout << map_frames(std::string(std::istreambuf_iterator<char>(std::cin), {})).dump();
    return 0;
  }
  if (arg == "--function-schema") {
    AgentStreamSession session(AgentProtocol::OpenUI);
    check(session.register_openui_function(formatter()), "register formatter");
    std::cout << session.openui_library_schema();
    return 0;
  }
  if (arg == "--prompt") { std::cout << openui_prompt(); return 0; }
  if (arg == "--action-schema") {
    AgentStreamSession session(AgentProtocol::OpenUI);
    register_actions(session);
    std::cout << session.openui_library_schema();
    return 0;
  }
  if (arg == "--action-events" || arg == "--user-turns") {
    auto input = JsonValue::parse(std::string(std::istreambuf_iterator<char>(std::cin), {}));
    std::cout << action_events(input[0].get<std::string>(), input[1].get<std::string>(), arg == "--user-turns").dump();
    return 0;
  }
  if (arg == "--mutation-states") { std::cout << mutation_states().dump(); return 0; }
  if (arg == "--query-calls") {
    std::cout << query_calls(std::string(std::istreambuf_iterator<char>(std::cin), {})).dump();
    return 0;
  }
  if (arg == "--merge") {
    std::string input(std::istreambuf_iterator<char>(std::cin), {});
    std::unique_ptr<json_value_t, decltype(&json_free)> pair(json_parse(input.data(), input.size()), json_free);
    check(pair && json_type(pair.get()) == JSON_ARRAY && json_array_size(pair.get()) == 2, "expected edit pair");
    auto merged = merge_openui_statements(json_string(json_array_get(pair.get(), 0)),
                                          json_string(json_array_get(pair.get(), 1)));
    check(bool(merged), "merge failed");
    std::cout << *merged;
    return 0;
  }
  if (arg == "--restore" || arg == "--restore-chat") {
    std::string stored(std::istreambuf_iterator<char>(std::cin), {});
    AgentStreamSession session(AgentProtocol::OpenUI);
    check(session.restore_openui_message(stored), "restore reference message");
    auto model = session.snapshot();
    accepted(*model);
    check(model->find("summary") && model->find("summary")->text == "🇸🇬 👩🏽‍💻 high",
          "reference form state applied to native expressions");
    auto saved = session.save_openui_message(*model, parse_openui_message(stored).attributes,
        arg == "--restore-chat" ? OpenUIStateFormat::Chat : OpenUIStateFormat::FormState);
    check(saved.has_value(), "re-export reference message");
    std::cout << *saved;
    return 0;
  }
  if (arg == "--messages" || arg == "--prefixes") {
    std::string input(std::istreambuf_iterator<char>(std::cin), {});
    std::unique_ptr<json_value_t, decltype(&json_free)> cases(json_parse(input.data(), input.size()), json_free);
    check(cases && json_type(cases.get()) == JSON_ARRAY, "expected array of messages");
    for (size_t i = 0; i < json_array_size(cases.get()); ++i) {
      auto* item = json_array_get(cases.get(), i);
      check(json_type(item) == JSON_STRING, "expected message text");
      auto parsed = parse_openui_message({json_string(item), json_string_len(item)}, arg == "--prefixes");
      auto wire = build_openui_message(parsed);
      std::unique_ptr<json_value_t, decltype(&json_free)> str(json_create_string_n(wire.data(), wire.size()), json_free);
      size_t size = 0;
      std::unique_ptr<char, decltype(&json_serialize_free)> encoded(json_serialize(str.get(), &size), json_serialize_free);
      check(bool(encoded), "encode message");
      std::cout.write(encoded.get(), static_cast<std::streamsize>(size)) << '\n';
    }
    return 0;
  }
  if (arg == "--evaluate" || arg == "--custom-evaluate") {
    AgentStreamSession s(AgentProtocol::OpenUI);
    if (arg == "--custom-evaluate") check(s.register_openui_function(formatter()), "register formatter");
    std::string expression(std::istreambuf_iterator<char>(std::cin), {});
    push(s, "root = Label(source.text)\nsource = Query(\"fixture\", {value:" + expression + "}, {text:\"\"})");
    check(s.finish(), "evaluate expression");
    accepted(*s.snapshot());
    std::cout << s.snapshot()->requests.at(0).arguments;
    return 0;
  }
  if (arg == "--compare") {
    AgentStreamSession s(AgentProtocol::OpenUI);
    push(s, std::string(std::istreambuf_iterator<char>(std::cin), {}));
    check(s.finish(), "finish reference case");
    accepted(*s.snapshot());
    for (const auto& node : s.snapshot()->controls) {
      std::cout << node->id << '\t';
      if (node->kind == AgentKind::Progress) std::cout << node->value;
      else if (node->kind != AgentKind::Chart) std::cout << node->text;
      if (!node->binding.empty()) std::cout << '\t' << node->binding;
      for (const auto& action : node->actions) {
        using K = OpenUIAction::Kind;
        const auto name = action.kind == K::Set ? "Set" : action.kind == K::Reset ? "Reset" :
                          action.kind == K::Run ? "Run" : action.kind == K::Custom ? action.target.c_str() :
                          action.kind == K::OpenUrl ? "OpenUrl" : "ToAssistant";
        std::cout << '\t' << name << ' ' << action.target;
      }
      std::cout << '\n';
    }
    return 0;
  }
  std::ifstream file(arg, std::ios::binary);
  check(file.good(), "open fixture");
  fixture(std::string(std::istreambuf_iterator<char>(file), {}));
  streaming_regions();
  streaming_region_dataset();
  projection();
  runtime();
  fields();
  query_fields();
  live_table();
  pending_form();
  sequences();
  mutation_states();
  functions();
  expressions();
  messages();
  patches();
  queries();
  custom_functions();
  custom_actions();
  shared_actions();
  event_delivery();
  event_variables();
  event_limits();
  embedded();
  errors();
  return 0;
} catch (const std::exception& e) {
  std::cerr << e.what() << '\n';
  return 1;
}
