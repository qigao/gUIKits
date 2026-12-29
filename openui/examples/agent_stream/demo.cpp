#include "demo.h"

#include <gUIkits/components/button_widget.h>
#include <gUIkits/components/label_widget.h>
#include <gUIkits/components/registry.h>
#include <gUIkits/core/box.h>
#include <json_parser.h>

#include <stdexcept>

namespace agent_demo {
using namespace gUIkits;
using namespace openui;

namespace {
constexpr auto pulse = R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">
  <rect width="24" height="24" rx="6" fill="#12665e"/>
  <path d="M3 12H7L10 6L14 18L17 12H21" fill="none" stroke="white" stroke-width="2" stroke-linejoin="round"/>
</svg>)";

constexpr auto ui = R"(
<ui name="Agent stream">
  <main id="workspace">
    <section id="sidebar">
      <label class="eyebrow" text="AGENT PLAYGROUND"/>
      <label class="heading" text="Service latency"/>
      <div id="form"/>
      <section id="review" aria-label="Host confirmation">
        <label class="eyebrow" text="HOST CONFIRMATION"/>
        <label class="line" text="Destination   Local simulator"/>
        <label id="reviewAction" class="line" text="Action   Filter latency samples"/>
        <label id="summary" class="line" aria-live="polite" tabindex="-1" text="No request pending"/>
        <div id="decisions">
          <button id="reject" text="Cancel"/>
          <button id="confirm" text="Apply locally"/>
        </div>
      </section>
      <section id="history" aria-label="Report tools">
        <label class="eyebrow" text="REPORT TOOLS"/>
        <button id="editReport" text="Add latency range"/>
        <label class="line" id="historyStatus" aria-live="polite" text="No report saved this session"/>
        <div id="historyButtons">
          <button id="saveReport" text="Save report"/>
          <button id="restoreReport" text="Restore"/>
        </div>
      </section>
    </section>
    <section id="output">
      <label class="eyebrow" text="STREAMED RESPONSE"/>
      <div id="results" role="region" aria-label="Latest latency report" tabindex="0"/>
    </section>
  </main>
</ui>)";

// A fixed local message. Only this trusted fixture receives the grant.
constexpr auto form = R"(~~~guikits
{"v":2,"type":"form","id":"filter","title":"Sample filters","submit":"Review filters","children":[
  {"type":"select","id":"service","label":"Service","value":"api","options":[
    {"key":"api","text":"API"},{"key":"worker","text":"Worker"}]},
  {"type":"checkbox","id":"slow","label":"Only samples over 100 ms"}
]}
~~~
)";

void check(bool ok, const char* what) {
  if (!ok) throw std::runtime_error(what);
}

std::string fence(const std::string& body) {
  return "~~~guikits\n" + body + "\n~~~\n";
}

int latency_at(bool worker, int minute) {
  constexpr int api_ms[] = {48, 124, 62, 78, 156, 81, 104, 66, 122, 93, 131, 74};
  constexpr int worker_ms[] = {112, 85, 137, 173, 94, 128, 96, 142, 113, 203, 83, 154};
  return worker ? worker_ms[minute % 12] : api_ms[minute % 12];
}

std::string sample_time(int minute) {
  return std::to_string(10 + minute / 60) + (minute % 60 < 10 ? ":0" : ":") +
         std::to_string(minute % 60);
}

std::string report_root(bool range, OpenUILibrary library) {
  if (library == OpenUILibrary::ReactUI)
    return std::string("root = Stack([heading, controls, metrics, ") +
           (range ? "range, " : "") + "plot, rows], \"column\", \"s\")\n";
  return std::string("root = Stack([title, progress, live, high, stats, ") +
         (range ? "range, " : "") + "plot, tools, rows])\n";
}

std::string react_report(const std::string& title) {
  return "title = CardHeader(\"" + title + "\")\n" + R"ui(heading = Stack([title,peak], "row", "s", "center", null, true)
controls = Stack([source, filter], "row", "m")
source = FormControl("Refresh", Select("live",[SelectItem("off","Off"),SelectItem("on","Every 2 s")],null,null,$live))
filter = FormControl("Samples", Select("high",[SelectItem("all","All"),SelectItem("above","≥ mean")],null,null,$high))
$live = "off"
$high = "all"
samples = $live == "on" ? feed : seed
shown = $high == "above" ? @Sort(@Filter(samples,"ms",">=",mean),"ms","desc") : samples
metrics = Stack([count, average], "row", "m")
count = Card([TextContent("Showing","small"),TextContent(@Count(shown) + " of " + @Count(samples),"large-heavy")])
average = Card([TextContent("Mean (ms)","small"),TextContent("" + @Round(mean,1),"large-heavy")])
plot = BarChart(shown.time, [Series("Latency",shown.ms)], "grouped", null, "ms", 184)
rows = Table([Col("Time",shown.time),Col("Latency",@Each(shown,"r",@FormatLatency(r.ms)))])
)ui";
}

void register_library(AgentStreamSession& session, OpenUILibrary library) {
  check(session.set_openui_library(library), "Cannot select the report library");
  check(session.register_openui_function({
    "FormatLatency", "Format an integer latency with a unit",
    {{"value", OpenUIType::Number}, {"unit", OpenUIType::String, "ms"}}, OpenUIType::String,
    [](const JsonValue::Object& args) {
      return args.at("value").dump() + " " + args.at("unit").get<std::string>();
    }
  }), "Cannot register report functions");
  check(session.register_openui_action({
    "FindPeak", "Find peak latency in the selected samples",
    {{"service", OpenUIType::String, {}, false, {"api", "worker"}}, {"samples", OpenUIType::Array}}
  }), "Cannot register report actions");
}

// The simulator accepts only its own bounded sample set. The event is
// frozen before review, even when a live refresh would otherwise be due.
std::string peak_summary(const std::string& json, bool confirmed) {
  const auto event = JsonValue::parse(json);
  const auto& params = event.at("params");
  const auto& samples = params.at("samples").as_array();
  const auto service = params.at("service").get<std::string>();
  const auto& form_state = event.at("formState");
  const auto& selected = (form_state.contains("filters") ? form_state.at("filters") : form_state).at("high");
  const auto& value = selected.at("value");
  const bool high = selected.at("componentType") == "Select" ? value == "above" : value.get<bool>();
  check(event.value("type", "") == "FindPeak" && params.size() == 2 &&
        (service == "worker" || service == "api") && !samples.empty() && samples.size() <= 6,
        "Unknown report action");
  const bool worker = service == "worker";
  const std::string title = worker ? "Worker" : "API";
  int peak = 0;
  std::string time;
  for (const auto& row : samples) {
    const auto stamp = row.at("time").get<std::string>();
    int minute = 0;
    while (minute < 65 && sample_time(minute) != stamp) ++minute;
    check(row.size() == 2 && minute < 65 && row.at("ms").get<long long>() == latency_at(worker, minute),
          "Unknown sample");
    if (confirmed && latency_at(worker, minute) > peak) {
      peak = latency_at(worker, minute);
      time = stamp;
    }
  }
  if (confirmed) return title + " peak   " + std::to_string(peak) + " ms at " + time;
  return title + "  /  " + std::to_string(samples.size()) + (samples.size() == 1 ? " sample" : " samples") +
         (high ? "  /  ≥ average" : "");
}
} // namespace

DesktopApplicationBuilder builder() {
  using namespace gUIkits::style;
  StyleLayerSpec layer;
  layer.rule({id("workspace")}).apply("flex w-full h-full box-border bg-[#edf2f7] text-[#14233e] text-[15px] gap-[18px] p-[20px]");
  layer.rule({id("sidebar")}).apply("flex flex-col w-[340px] shrink-0 gap-[14px] overflow-auto");
  layer.rule({id("output")}).apply("flex flex-col min-w-[0] min-h-[0] bg-white p-[20px] gap-[10px] rounded-[14px]").set("flex", "1");
  layer.rule({id("results")}).set("flex", "1");
  layer.rule({id("results"), cls("md-header")}).apply("items-center gap-[8px]");
  layer.rule({id("results"), cls("agent-wrap")}).min_width(390).set("flex-wrap", "nowrap");
  layer.rule({id("results"), cls("agent-chart")}).apply("h-[184px]").max_height(830);
  layer.rule({id("results"), cls("agent-table")}).apply("h-[204px]");
  layer.rule({id("results"), cls("agent-table"), child_part("header")}).apply("h-[36px]");
  layer.rule({id("results"), cls("agent-table"), child_part("row")}).apply("h-[28px]");
  layer.rule({cls("eyebrow")}).apply("shrink-0 h-[20px] text-[12px] text-[#3d5a87]").set("font-weight", "700");
  layer.rule({cls("heading")}).apply("shrink-0 h-[34px] text-[25px]").set("font-weight", "700");
  for (auto name : {"review", "history"})
    layer.rule({id(name)}).apply("flex flex-col shrink-0 gap-[8px] p-[16px] bg-white rounded-[10px]");
  layer.rule({cls("line")}).apply("h-[24px] shrink-0 text-[14px]");
  layer.rule({id("summary")}).apply("text-[#155a55]").set("font-weight", "700");
  for (auto name : {"decisions", "historyButtons"})
    layer.rule({id(name)}).apply("flex gap-[8px] h-[40px] shrink-0");
  for (auto name : {"reject", "confirm", "saveReport", "restoreReport"}) {
    layer.rule({id(name)}).apply("rounded-[6px] bg-[#e6edf7] text-[#163154]").set("flex", "1");
    layer.rule({id(name).state("focus-visible")}).set("outline", "2px solid #2563eb");
  }
  layer.rule({id("confirm")}).apply("bg-[#12665e] text-white");
  layer.rule({id("editReport")}).apply("rounded-[6px] h-[38px] shrink-0 bg-[#e6edf7] text-[#163154]");
  layer.rule({id("editReport").state("focus-visible")}).set("outline", "2px solid #2563eb");
  layer.rule({id("confirm").attr("aria-disabled", "true")}).apply("bg-[#687b90]");
  layer.rule({id("workspace")}).max_width(820).apply("flex-col overflow-auto");
  layer.rule({id("sidebar")}).max_width(820).apply("w-full overflow-visible");
  layer.rule({id("output")}).max_width(820).apply("min-h-[680px]");
  DesktopApplicationBuilder result;
  result.widget_registry(components::standard_registry()).xml_entry(ui)
        .style_layer(agent_preview_styles()).style_layer(std::move(layer));
  return result;
}

Demo::Demo(Box& box, bool openui, OpenUILibrary library)
    : box_(box), openui_(openui), library_(library),
      form_(box, *box.get_by_id("form"), AgentProtocol::InteractiveV2),
      results_(box, *box.get_by_id("results"), 1) {
  auto& session = form_.stream();
  check(session.append(0, form) == AgentAppend::Accepted && session.finish() && form_.flush(),
        "Cannot mount the filter");
  authorize_filter();
  // A layout pass recomputes visibility. Keep unavailable report actions out
  // of the Markdown layout and tab order for the lifetime of the demo.
  if (!openui_) box.get_by_id("history")->set_attribute("hidden");
  if (openui_) {
    box.get_by_id("editReport")->on_click([this] { history_ = History::Edit; });
    box.get_by_id("saveReport")->on_click([this] { history_ = History::Save; });
    box.get_by_id("restoreReport")->on_click([this] { history_ = History::Restore; });
  }
  start(false, false);
  for (auto name : {"confirm", "reject"}) box.get_by_id(name)->widget_as<ButtonWidget>()->set_disabled(true);
  box.get_by_id("confirm")->on_click([this] { if (displayed_) decision_ = Decision::Confirm; });
  box.get_by_id("reject")->on_click([this] { if (displayed_) decision_ = Decision::Reject; });
  tick(0);
}

Demo::~Demo() {
  box_.get_by_id("editReport")->on_click({});
  box_.get_by_id("saveReport")->on_click({});
  box_.get_by_id("restoreReport")->on_click({});
  box_.get_by_id("confirm")->on_click({});
  box_.get_by_id("reject")->on_click({});
}

void Demo::authorize_filter() {
  check(form_.authorize({form_.stream().generation(), "filter", "filter_latency", {"service", "slow"}}),
        "Cannot authorize the filter");
}

void Demo::authorize_report() {
  auto basis = stream_->snapshot();
  auto previous = granted_.lock();
  if (displayed_ || patch_ || basis->pending_effect) {
    if (previous) results_.revoke(previous->generation(), "peak");
    granted_.reset();
    return;
  }
  if (previous == basis) return;
  const auto* button = basis->find("peak");
  check(button && button->actions.size() == 1 &&
        button->actions.front().kind == OpenUIAction::Kind::Custom &&
        button->actions.front().target == "FindPeak" &&
        results_.authorize({basis->generation(), "peak", "FindPeak", {}}), "Cannot authorize peak review");
  granted_ = basis;
}

void Demo::show_review(std::uint64_t sequence, const std::string& action, const std::string& summary) {
  displayed_ = sequence;
  box_.get_by_id("reviewAction")->widget_as<LabelWidget>()->set_text(action);
  box_.get_by_id("summary")->widget_as<LabelWidget>()->set_text(summary);
  for (auto name : {"confirm", "reject"})
    box_.get_by_id(name)->widget_as<ButtonWidget>()->set_disabled(!sequence);
  if (sequence) {
    box_.set_focus(box_.get_by_id("reject"));
    // Scrolling to the button alone can leave the request above the viewport.
    constexpr float insets[] = {12, 0, 12, 0};
    auto* panel = box_.get_by_id("review");
    for (auto id : {"sidebar", "workspace"}) {
      auto* parent = box_.get_by_id(id);
      if (parent->height() >= panel->height() + 24)
        parent->scroll_descendant_into_view(panel, insets, insets);
    }
  }
}

void Demo::review_peak() {
  auto click = results_.take_event(stream_->generation());
  if (!click || displayed_ || patch_ || history_ != History::None) return;
  auto basis = stream_->snapshot();
  check(click->control_id == "peak" && click->action == "FindPeak" &&
        click->generation == basis->generation() && click->revision == basis->revision() &&
        stream_->begin_openui_action(*basis, click->control_id), "Unexpected report action");
  auto paused = stream_->snapshot();
  peak_event_ = stream_->openui_event_json(*paused, {"high"}, library_ == OpenUILibrary::ReactUI ? "" : "filters");
  check(peak_event_ && results_.show({paused}), "Cannot review samples");
  form_.revoke("filter");
  show_review(click->sequence, "Action   Find peak latency", peak_summary(*peak_event_, false));
  update_report_buttons();
}

void Demo::review() {
  if (peak_event_) {
    if (decision_ == Decision::None) return;
    const bool confirmed = decision_ == Decision::Confirm;
    decision_ = Decision::None;
    std::string result = "No request pending";
    if (confirmed) {
      check(stream_->start_openui_event(*stream_->snapshot()), "Review expired");
      result = peak_summary(*peak_event_, true);
    }
    check(stream_->resume_openui_action(*stream_->snapshot(), confirmed) &&
          results_.show({stream_->snapshot()}), "Cannot finish peak review");
    show_review(0, "Action   Find peak latency", result);
    peak_event_.reset();
    authorize_filter();
    update_report_buttons();
    return;
  }
  if (decision_ == Decision::Confirm) {
    if (auto json = form_.confirm_event(displayed_)) receive(*json);
  } else if (decision_ == Decision::Reject) {
    form_.reject_event(displayed_);
  }
  decision_ = Decision::None;
  const auto* request = form_.pending_event();
  const auto sequence = request ? request->sequence : 0;
  if (sequence == displayed_) return;
  std::string summary = "No request pending";
  if (request) {
    // Display frozen values in a host-owned panel, independent of later edits.
    const auto& service = std::get<std::string>(request->fields.at(0).value);
    const bool slow = std::get<bool>(request->fields.at(1).value);
    summary = service + (slow ? "  /  Over 100 ms" : "  /  All samples");
  }
  show_review(sequence, "Action   Filter latency samples", summary);
  if (!sequence) box_.set_focus(field("filter"));
}

void Demo::receive(const std::string& json) {
  std::unique_ptr<json_value_t, decltype(&json_free)> root(json_parse(json.data(), json.size()), json_free);
  check(root && json_get_string(root.get(), "action") &&
        std::string_view(json_get_string(root.get(), "action")) == "filter_latency", "Unexpected action");
  const auto* fields = json_object_get(root.get(), "fields");
  check(fields && json_get_string(fields, "service") && json_object_get(fields, "slow") &&
        json_type(json_object_get(fields, "slow")) == JSON_BOOL, "Missing filter");
  const std::string_view service = json_get_string(fields, "service");
  check(service == "api" || service == "worker", "Unknown service");
  start(service == "worker", json_get_bool(fields, "slow", false));
}

void Demo::start(bool worker, bool slow) {
  if (stream_) stream_->cancel();
  stream_ = std::make_unique<AgentStreamSession>(
      openui_ ? AgentProtocol::OpenUI : AgentProtocol::DisplayV1);
  cursor_ = 0;
  deadline_ = now_;
  chunks_.clear();
  std::string labels;
  std::vector<std::string> samples, chart;
  for (int i = 0; i < 6; ++i) {
    const auto ms = latency_at(worker, i);
    if (slow && ms <= 100) continue;
    const auto time = sample_time(i);
    if (!labels.empty()) labels += ",";
    labels += "\"" + time + "\"";
    if (openui_) samples.push_back("{time:\"" + time + "\",ms:" + std::to_string(ms) + "}");
    else samples.push_back("[\"" + time + "\",\"" + std::to_string(ms) + " ms\"]");
    chart.push_back(std::to_string(ms));
  }
  std::string heading = worker ? "Worker" : "API";
  heading += slow ? " / Over 100 ms" : " / All samples";
  if (openui_) {
    register_library(*stream_, library_);
    history_ = History::None;
    patch_.reset();
    update_report_buttons();
    box_.get_by_id("historyStatus")->widget_as<LabelWidget>()->set_text("Receiving samples…");
    // A raw OpenUI response uses forward references and redefines values
    // as samples arrive. The same trusted form can drive either protocol.
    std::string report = report_root(false, library_) +
        "peak = Button(\"Find peak\", @FindPeak(\"" + (worker ? "worker" : "api") + "\",shown))\n"
        "feed = Query(\"demo_latency\",{service:\"" + (worker ? "worker" : "api") +
        "\",slow:" + (slow ? "true" : "false") + "},seed,2)\n"
        "mean = @Avg(samples.ms)\n";
    if (library_ == OpenUILibrary::ReactUI) report += react_report(heading);
    else report += std::string("$show = true\nshowRows = Checkbox(\"Table\", $show)\n") +
        "tools = Row([showRows, peak])\n"
        "$live = false\nlive = Checkbox(\"Refresh every 2 seconds\", $live)\n"
        "samples = $live ? feed : seed\n"
        "$high = false\nhigh = Checkbox(\"At or above average\", $high)\n"
        "title = Label(\"" + heading + "\")\n"
        "progress = Progress(percent, \"Latency samples\")\npercent = 0\n"
        "shown = $high ? @Sort(@Filter(samples,\"ms\",\">=\",mean),\"ms\",\"desc\") : samples\n"
        "stats = Label(\"Showing \" + @Count(shown) + \" of \" + @Count(samples) + "
        "\"   •   Overall average \" + @Round(mean,1) + \" ms\")\n"
        "plot = Chart({xAxis:{type:\"category\",data:shown.time},yAxis:{type:\"value\"},"
        "series:[{type:\"bar\",data:shown.ms}]})\n"
        "rows = $show ? Table([\"Time\",\"Latency\"], @Each(shown,\"r\",[r.time,@FormatLatency(r.ms)])) : null\n";
    chunks_.push_back(std::move(report));
    std::string rows;
    for (size_t i = 0; i < chart.size(); ++i) {
      if (i) rows += ",";
      rows += samples[i];
      chunks_.push_back("seed = [" + rows + "]\n");
      if (library_ == OpenUILibrary::Native)
        chunks_.back() += "percent = " + std::to_string(100 * (i + 1) / chart.size()) + "\n";
    }
    return;
  }
  chunks_.push_back("## ![Latency](pulse) " + heading + "\n\n" +
      fence(R"({"type":"progress","id":"progress","label":"Latency samples","value":0})"));
  // Send the chart header with its first complete point to avoid a flash
  // of incomplete source before the renderer can create the plot.
  chart.front() = "~~~gcharts\n{\"xAxis\":{\"type\":\"category\",\"data\":[" + labels +
      "]},\"yAxis\":{\"type\":\"value\"},\"series\":[{\"type\":\"bar\",\"data\":[" + chart.front();
  for (size_t i = 0; i < chart.size(); ++i)
    chunks_.push_back(chart[i] + (i + 1 == chart.size() ? "]}]}\n~~~\n" : ","));
  for (size_t i = 0; i < samples.size(); ++i) {
    const std::string op = i == 0 ? R"("type":"table","columns":["Time","Latency"])" : R"("op":"append")";
    chunks_.push_back(fence("{\"id\":\"rows\"," + op + ",\"rows\":[" + samples[i] + "]}") +
        fence(R"({"op":"update","id":"progress","value":)" +
              std::to_string(100 * (i + 1) / samples.size()) + "}"));
  }
}

void Demo::update_report_buttons() {
  auto* host = box_.get_by_id("editReport");
  auto* edit = host->widget_as<ButtonWidget>();
  const bool busy = !stream_->closed() || patch_.has_value() || peak_event_.has_value();
  const char* label = stream_->closed() && report().find("range") ? "Remove latency range" : "Add latency range";
  host->set_text(label);
  edit->set_text(label);
  edit->set_disabled(busy);
  box_.get_by_id("saveReport")->widget_as<ButtonWidget>()->set_disabled(busy);
  box_.get_by_id("restoreReport")->widget_as<ButtonWidget>()->set_disabled(busy || saved_.empty());
}

void Demo::update_history() {
  if (!patch_ && history_ == History::None) return;
  auto* status = box_.get_by_id("historyStatus")->widget_as<LabelWidget>();
  if (patch_) {
    if (now_ < deadline_) return;
    const auto tail = report().find("range") ? "range = null" :
        "range = Label(\"Latency range   \" + @Min(shown.ms) + \"–\" + @Max(shown.ms) + \" ms\")";
    check(patch_->append(patch_->size(), tail) == AgentAppend::Accepted, "Cannot append report edit");
    if (patch_->finish(*stream_)) {
      check(results_.show({stream_->snapshot()}), "Cannot display updated report");
      status->set_text(report().find("range") ? "Latency range added" : "Latency range removed");
    } else {
      status->set_text("Report changed. Try again.");
    }
    patch_.reset();
  } else if (history_ == History::Edit) {
    // Simulate a second agent response. The old report remains usable until
    // both assignments arrive. Input in the meantime invalidates this edit.
    patch_.emplace(stream_->snapshot());
    const auto root = report_root(!report().find("range"), library_);
    check(patch_->append(0, root) == AgentAppend::Accepted, "Cannot start report edit");
    deadline_ = now_ + std::chrono::milliseconds(450);
    status->set_text("Receiving report edit…");
  } else if (history_ == History::Save) {
    auto saved = stream_->save_openui_message(*stream_->snapshot(),
        {{"library", library_ == OpenUILibrary::ReactUI ? "openuiLibrary" : "gUIkits"}});
    check(saved.has_value(), "Cannot save report");
    saved_ = std::move(*saved);
    status->set_text("Report saved for this session");
  } else if (!saved_.empty()) {
    auto restored = std::make_unique<AgentStreamSession>(AgentProtocol::OpenUI);
    register_library(*restored, library_);
    check(restored->restore_openui_message(saved_) && results_.show({restored->snapshot()}),
          "Cannot restore report");
    stream_ = std::move(restored);
    status->set_text("Saved report restored");
  }
  history_ = History::None;
  update_report_buttons();
}

void Demo::refresh_samples() {
  if (patch_) return; // Do not invalidate a report edit with a timer tick.
  const auto due = stream_->next_openui_refresh();
  if (!due || now_ < *due) return;
  for (const auto& call : stream_->poll_openui_queries(now_)) {
    const auto& request = call.request;
    const auto args = JsonValue::parse(request.arguments);
    // This host only accepts the demo's local, read-only sample source.
    if (request.name != "feed" || request.tool != "demo_latency" || request.refresh_seconds != 2 ||
        args.size() != 2 || !args.contains("service") || !args.at("service").is_string() ||
        !args.contains("slow") || !args.at("slow").is_boolean() ||
        (args.value("service", "") != "api" && args.value("service", "") != "worker")) {
      results_.complete_openui_query(*stream_, call, std::nullopt);
      continue;
    }
    const bool worker = args.value("service", "") == "worker";
    const bool slow = args.at("slow").get<bool>();
    // One simulated minute per refresh. Keep a sliding six-minute window.
    live_step_ = (live_step_ + 1) % 60;
    auto rows = JsonValue::array();
    for (int i = live_step_; i < live_step_ + 6; ++i) {
      const auto ms = latency_at(worker, i);
      if (!slow || ms > 100)
        rows.push_back(JsonValue::Object{{"time", sample_time(i)}, {"ms", ms}});
    }
    const auto data = rows.dump();
    check(results_.complete_openui_query(*stream_, call, data), "Cannot update live samples");
  }
}

void Demo::tick(double seconds) {
  tick_at(now_ + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds)));
}

std::optional<Demo::Clock::time_point> Demo::next_wake() const {
  if (cursor_ < chunks_.size() || patch_) return deadline_;
  return stream_->next_openui_refresh();
}

void Demo::tick_at(Clock::time_point now) {
  now_ = now;
  const bool reviewing_peak = peak_event_.has_value();
  const bool show_result = reviewing_peak && decision_ == Decision::Confirm &&
                           box_.get_by_id("workspace")->can_scroll_y();
  review();
  if (peak_event_) return;
  if (cursor_ == chunks_.size()) {
    if (openui_) {
      check(results_.sync_openui_fields(*stream_), "Could not update samples");
      review_peak();
      update_history();
      refresh_samples();
      authorize_report();
      // On a stacked layout the report button and the answer can be more
      // than a viewport apart. Leave the new answer in view.
      if (reviewing_peak) box_.set_focus(show_result ? box_.get_by_id("summary") : result_field("peak"));
    }
    return;
  }
  if (now_ < deadline_) return;
  deadline_ = now_ + std::chrono::milliseconds(280);
  check(stream_->append(stream_->source().size(), chunks_[cursor_++]) == AgentAppend::Accepted,
        "Could not stream report");
  check(cursor_ == chunks_.size() ? stream_->finish() : stream_->flush(), "Invalid report");
  check(results_.show({stream_->snapshot()}), "Could not show report");
  if (openui_ && stream_->closed()) {
    update_report_buttons();
    authorize_report();
    box_.get_by_id("historyStatus")->widget_as<LabelWidget>()->set_text(
        saved_.empty() ? "No report saved this session" : "Saved report available");
  }
  if (!openui_ && cursor_ == 1)
    check(results_.set_images(stream_->generation(), {{"pulse", {{}, pulse, 24, 24}}}),
          "Cannot attach the report icon");
}
} // namespace agent_demo
