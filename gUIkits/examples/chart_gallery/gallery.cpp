#include "gallery.h"
#include "diagram_preview.h"

#include <gChart/gChart.h>
#include <gChart/guikits_chart.h>
#include <flowchart/flowchart_parser_wrapper.h>
#include <flowchart/guikits_flowchart.h>
#include <flowchart_renderer.h>
#include <gUIkits/application_toad.h>
#include <gUIkits/binding_runtime.h>
#include <gUIkits/native_canvas_widget.h>
#include <gUIkits/render_command.h>
#include <gUIkits/widget_registry.h>
#include <gUIkits/widgets/button_widget.h>
#include <gUIkits/widgets/textarea_widget.h>
#include <flexinfographic.h>
#include <guikits_infographic.h>
#include <mindmap_layout.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>

extern "C" {
MindmapDiagram *mindmap_parse(const char *input);
void mindmap_free(MindmapDiagram *diagram);
}

namespace chart_gallery {
namespace {

using namespace gUIkits;
namespace fs = std::filesystem;
constexpr float plot_width = 460.0f;
constexpr float plot_height = 310.0f;
constexpr auto font = "sans-serif";
constexpr std::array family_ids{"show-gchart", "show-infographic", "show-mermaid", "show-dotgraph"};
constexpr std::array<const char *, 4> kCardThemes{"default", "dark", "macarons", "vintage"};

constexpr auto chart_controller = R"toad(
  var chart_kind = "kline";
  var tick_seq = 0;
  var day_num = 6;
  var last_close = 193;
  var zoom_on = false;
  var theme_idx = 0;
  var live_on = false;
  var live_elapsed = 0.0;

  function kline_option_json() {
    return "{\"title\":{\"text\":\"AAPL Daily K-Line (Toad setOption)\",\"left\":12},\"tooltip\":{\"trigger\":\"axis\"},\"legend\":{\"show\":true,\"top\":6,\"right\":16},\"grid\":{\"left\":56,\"right\":24,\"top\":46,\"bottom\":54},\"xAxis\":{\"type\":\"category\"},\"yAxis\":{\"type\":\"value\",\"scale\":true},\"dataZoom\":[{\"type\":\"inside\",\"start\":0,\"end\":100},{\"type\":\"slider\",\"start\":0,\"end\":100,\"height\":18,\"bottom\":8}],\"series\":[{\"name\":\"AAPL\",\"type\":\"candlestick\",\"data\":[[\"D1\",172,178,170,180],[\"D2\",178,175,173,181],[\"D3\",175,184,174,186],[\"D4\",184,181,179,187],[\"D5\",181,189,180,191],[\"D6\",189,193,187,195]]},{\"name\":\"MA5\",\"type\":\"line\",\"smooth\":true,\"data\":[[\"D1\",174],[\"D2\",176],[\"D3\",179],[\"D4\",181],[\"D5\",184],[\"D6\",187]]}]}";
  };

  function bar_option_json() {
    return "{\"title\":{\"text\":\"Quarterly Revenue (Toad setOption)\",\"left\":12},\"tooltip\":{\"trigger\":\"axis\"},\"legend\":{\"show\":true,\"top\":6,\"right\":16},\"grid\":{\"left\":56,\"right\":24,\"top\":46,\"bottom\":54},\"xAxis\":{\"type\":\"category\"},\"yAxis\":{\"type\":\"value\"},\"dataZoom\":[{\"type\":\"inside\",\"start\":0,\"end\":100},{\"type\":\"slider\",\"start\":0,\"end\":100,\"height\":18,\"bottom\":8}],\"series\":[{\"name\":\"Revenue\",\"type\":\"bar\",\"data\":[[\"Q1\",42],[\"Q2\",68],[\"Q3\",55],[\"Q4\",89],[\"Q5\",74],[\"Q6\",96]]}]}";
  };

  function area_option_json() {
    return "{\"title\":{\"text\":\"Throughput Trend (Toad setOption)\",\"left\":12},\"tooltip\":{\"trigger\":\"axis\"},\"legend\":{\"show\":true,\"top\":6,\"right\":16},\"grid\":{\"left\":56,\"right\":24,\"top\":46,\"bottom\":54},\"xAxis\":{\"type\":\"category\"},\"yAxis\":{\"type\":\"value\"},\"dataZoom\":[{\"type\":\"inside\",\"start\":0,\"end\":100},{\"type\":\"slider\",\"start\":0,\"end\":100,\"height\":18,\"bottom\":8}],\"series\":[{\"name\":\"RPS\",\"type\":\"line\",\"smooth\":true,\"areaStyle\":{\"opacity\":0.28},\"data\":[[\"T1\",120],[\"T2\",148],[\"T3\",135],[\"T4\",172],[\"T5\",164],[\"T6\",195]]}]}";
  };

  function on_mount() {
    return map {mutations: list(
      map {type: "set_binding_string", name: "toad_chart_cmd", value: kline_option_json()},
      map {type: "set_binding_string", name: "toad_cmd_label", value: "Toad -> setOption({ title: 'AAPL Daily K-Line', series: [candlestick, line] })"}
    )};
  };

  function select_chart_point(event) {
    if (!event.item_present || event.target.id == "") { return null; };
    var label = event.item_id;
    if (event.series_id != "" && event.series_id != event.item_id) {
      label = label + " (" + event.series_id + ")";
    };
    label = label + ": " + to_str(event.item_value);
    return map {mutations: list(
      map {type: "set_attribute", target: event.target, name: "data-chart-selection", value: event.item_id},
      map {type: "set_attribute", target: event.target, name: "data-chart-selection-series", value: event.series_id},
      map {type: "set_binding_string", name: "chart_selection", value: label}
    )};
  };

  function toad_set_kline(event) {
    chart_kind = "kline";
    day_num = 6;
    last_close = 193;
    zoom_on = false;
    return map {mutations: list(
      map {type: "set_binding_string", name: "toad_chart_cmd", value: kline_option_json()},
      map {type: "set_binding_string", name: "toad_cmd_label", value: "Toad -> setOption(K-Line + MA5)"},
      map {type: "set_binding_string", name: "chart_selection", value: "Switched to K-Line via Toad setOption"}
    )};
  };

  function toad_set_bar(event) {
    chart_kind = "bar";
    day_num = 6;
    last_close = 96;
    zoom_on = false;
    return map {mutations: list(
      map {type: "set_binding_string", name: "toad_chart_cmd", value: bar_option_json()},
      map {type: "set_binding_string", name: "toad_cmd_label", value: "Toad -> setOption(Bar Chart)"},
      map {type: "set_binding_string", name: "chart_selection", value: "Switched to Bar via Toad setOption"}
    )};
  };

  function toad_set_area(event) {
    chart_kind = "area";
    day_num = 6;
    last_close = 195;
    zoom_on = false;
    return map {mutations: list(
      map {type: "set_binding_string", name: "toad_chart_cmd", value: area_option_json()},
      map {type: "set_binding_string", name: "toad_cmd_label", value: "Toad -> setOption(Area Line)"},
      map {type: "set_binding_string", name: "chart_selection", value: "Switched to Area via Toad setOption"}
    )};
  };

  function make_tick_mutations() {
    tick_seq = tick_seq + 1;
    day_num = day_num + 1;
    var delta = 4;
    if (tick_seq == 2 || tick_seq == 5 || tick_seq == 8 || tick_seq == 11) {
      delta = -3;
    };
    if (tick_seq == 3 || tick_seq == 7 || tick_seq == 10) {
      delta = 6;
    };
    var open = last_close;
    var close = open + delta;
    if (close < 30) { close = 45; };
    last_close = close;
    var low = open - 2;
    var high = close + 3;
    if (close < open) {
      low = close - 3;
      high = open + 2;
    };
    var cmd = "";
    var summary = "";
    if (chart_kind == "kline") {
      var lbl = "D" + to_str(day_num);
      cmd = "{\"append\":{\"seriesIndex\":0,\"data\":[[\"" + lbl + "\"," + to_str(open) + "," + to_str(close) + "," + to_str(low) + "," + to_str(high) + "]]},\"seq\":" + to_str(tick_seq) + "}";
      summary = "Toad -> appendData(seriesIndex: 0, [" + lbl + ", " + to_str(open) + ", " + to_str(close) + ", " + to_str(low) + ", " + to_str(high) + "])";
    } else {
      var prefix = "Q";
      if (chart_kind == "area") { prefix = "T"; };
      var lbl = prefix + to_str(day_num);
      cmd = "{\"append\":{\"seriesIndex\":0,\"data\":[[\"" + lbl + "\"," + to_str(close) + "]]},\"seq\":" + to_str(tick_seq) + "}";
      summary = "Toad -> appendData(seriesIndex: 0, [" + lbl + ", " + to_str(close) + "])";
    };
    return map {mutations: list(
      map {type: "set_binding_string", name: "toad_chart_cmd", value: cmd},
      map {type: "set_binding_string", name: "toad_cmd_label", value: summary}
    )};
  };

  function toad_append_tick(event) {
    return make_tick_mutations();
  };

  function toad_toggle_zoom(event) {
    zoom_on = !zoom_on;
    tick_seq = tick_seq + 1;
    var start = 0;
    var summary = "Toad -> dispatchAction({ type: 'dataZoom', start: 0, end: 100 })";
    if (zoom_on) {
      start = 40;
      summary = "Toad -> dispatchAction({ type: 'dataZoom', start: 40, end: 100 })";
    };
    var cmd = "{\"action\":{\"type\":\"dataZoom\",\"start\":" + to_str(start) + ",\"end\":100},\"seq\":" + to_str(tick_seq) + "}";
    return map {mutations: list(
      map {type: "set_binding_string", name: "toad_chart_cmd", value: cmd},
      map {type: "set_binding_string", name: "toad_cmd_label", value: summary}
    )};
  };

  function toad_cycle_theme(event) {
    theme_idx = theme_idx + 1;
    if (theme_idx >= 4) { theme_idx = 0; };
    var name = "default";
    if (theme_idx == 1) { name = "dark"; };
    if (theme_idx == 2) { name = "macarons"; };
    if (theme_idx == 3) { name = "vintage"; };
    var cmd = "{\"theme\":\"" + name + "\"}";
    return map {mutations: list(
      map {type: "set_binding_string", name: "toad_chart_cmd", value: cmd},
      map {type: "set_binding_string", name: "toad_cmd_label", value: "Toad -> setTheme('" + name + "')"}
    )};
  };

  function toad_toggle_live(event) {
    live_on = !live_on;
    live_elapsed = 0.0;
    var lbl = "Live: Off";
    var pressed = "false";
    var info = "Toad live stream paused";
    if (live_on) {
      lbl = "Live: On";
      pressed = "true";
      info = "Toad live stream active (on_frame -> appendData)";
    };
    return map {mutations: list(
      map {type: "set_binding_string", name: "toad_live_label", value: lbl},
      map {type: "set_attribute", target: event.target, name: "aria-pressed", value: pressed},
      map {type: "set_binding_string", name: "toad_cmd_label", value: info}
    )};
  };

  function on_frame(delta) {
    if (!live_on) { return null; };
    live_elapsed = live_elapsed + delta;
    if (live_elapsed < 0.8) { return null; };
    live_elapsed = 0.0;
    return make_tick_mutations();
  };

  export("on_mount");
  export("on_frame");
  export("select_chart_point");
  export("toad_set_kline");
  export("toad_set_bar");
  export("toad_set_area");
  export("toad_append_tick");
  export("toad_toggle_zoom");
  export("toad_cycle_theme");
  export("toad_toggle_live");
)toad";

std::string read_asset(const fs::path &path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) throw std::runtime_error("Cannot open " + path.string());
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

Element &element(Box &box, const std::string &id) {
  auto *result = box.get_by_id(id);
  if (!result) throw std::runtime_error("Missing chart gallery element " + id);
  return *result;
}

struct CanvasFit {
  float scale, x, y;
};

CanvasFit fit(const Element &element, float width, float height) {
  const float scale = (std::min)(element.width() / width, element.height() / height);
  return {scale, (element.width() - width * scale) * 0.5f,
          (element.height() - height * scale) * 0.5f};
}

Element *flowchart(Box &box, const Sample &sample) {
  FlowchartDiagram *parsed = nullptr;
  const auto status = flowchart_parse_ex(sample.source.c_str(), &parsed);
  const std::unique_ptr<FlowchartDiagram, decltype(&flowchart_diagram_free)>
      diagram(parsed, &flowchart_diagram_free);
  if (status != FLOWCHART_PARSE_COMPLETE || !diagram) {
    throw std::runtime_error(flowchart_get_last_error());
  }
  constexpr float text_size = 15.0f;
  for (auto *node = diagram->nodes; node; node = node->next) {
    stun::graphics::TextMetrics metrics{};
    if (!box.measure_text(node->label ? node->label : node->id, font, text_size, false, metrics)) {
      throw std::runtime_error("Cannot measure flowchart labels");
    }
    flowchart_set_node_size(diagram.get(), node->id, metrics.width + 38, metrics.height + 22);
  }
  mermaid::flowchart::FlowchartRenderer renderer;
  auto layout = renderer.layout(diagram.get());
  layout.options.primary_color = "#e2edff";
  layout.options.background_color = "#ffffff";
  layout.options.line_color = "#435473";
  layout.options.text_color = "#142443";
  layout.options.font_family = font;
  layout.options.font_size = text_size;
  return mermaid::flowchart::create_guikits_flowchart(box, layout);
}

Element *mindmap(Box &box, const Sample &sample) {
  const std::unique_ptr<MindmapDiagram, decltype(&mindmap_free)>
      diagram(mindmap_parse(sample.source.c_str()), &mindmap_free);
  if (!diagram) throw std::runtime_error("Cannot parse the Mermaid mind map");
  constexpr float text_size = 15.0f;
  std::vector<stun::graphics::TextMetrics> label_metrics;
  mermaid::mindmap::Layout layout;
  const auto status = mermaid::mindmap::layout_mindmap(*diagram, [&](const MindmapNode &node) {
    stun::graphics::TextMetrics metrics{};
    if (!box.measure_text(node.label, font, text_size, false, metrics)) {
      throw std::runtime_error("Cannot measure mind map labels");
    }
    label_metrics.push_back(metrics);
    return std::pair<double, double>{metrics.width + 28, metrics.height + 20};
  }, layout);
  if (!status) throw std::runtime_error(status.message);
  if (layout.geometry.nodes.empty()) throw std::runtime_error("Mind map has no nodes");
  std::vector<std::string> labels;
  for (const auto *node : layout.nodes) labels.emplace_back(node->label ? node->label : "");

  NativeCanvasWidget::Callbacks callbacks;
  callbacks.paint = [labels = std::move(labels), metrics = std::move(label_metrics),
                     graph = std::move(layout.geometry)](
                        const Element &element, RenderCommandList &commands) {
    const auto placement = fit(element, float(graph.width + 32), float(graph.height + 32));
    commands.save();
    commands.translate(placement.x, placement.y);
    commands.scale(placement.scale, placement.scale);
    commands.translate(16, 16);
    const auto edge = Paint::solid(Color::from_hex("#8093b8"));
    const auto fill = Paint::solid(Color::from_hex("#e3edff"));
    const auto root_fill = Paint::solid(Color::from_hex("#d3e2ff"));
    const auto text = Color::from_hex("#142443");
    for (const auto &node : graph.nodes) {
      if (node.parent == graphlayout::TreeNoParent) continue;
      const auto &parent = graph.nodes[node.parent];
      commands.draw_line(float(parent.x + parent.width * 0.5), float(parent.y + parent.height),
                         float(node.x + node.width * 0.5), float(node.y), edge, 1.5f);
    }
    for (std::size_t i = 0; i < labels.size(); ++i) {
      const auto &node = graph.nodes[i];
      commands.draw_rect(float(node.x), float(node.y), float(node.width), float(node.height),
                         8, node.parent == graphlayout::TreeNoParent ? root_fill : fill, edge, 1);
      commands.draw_text(labels[i], float(node.x + (node.width - metrics[i].width) / 2),
                         float(node.y + (node.height - metrics[i].height) / 2),
                         font, text_size, false, text);
    }
    commands.restore();
  };
  return box.create_widget<NativeCanvasWidget>("div", {}, std::move(callbacks));
}

Element *make_preview(Box &box, const Sample &sample, const fs::path &assets) {
  switch (sample.kind) {
    case Kind::Mark: {
      std::string spec = sample.source;
      if (std::string_view(sample.id) == "image") {
        for (const auto *file : {"local-preview.jpg", "remote-preview.jpg"}) {
          const auto path = nlohmann::json((assets / file).generic_u8string()).dump();
          const auto marker = nlohmann::json(file).dump();
          const auto pos = spec.find(marker);
          if (pos != std::string::npos) spec.replace(pos, marker.size(), path);
        }
      }
      gChart::Option chart;
      std::string error;
      if (!gChart::parse_option(spec, chart, error)) {
        throw std::runtime_error(error.empty() ? "No chart parsed" : error);
      }
      const auto view = gChart::api::create_guikits_chart(
          box, chart, {plot_width, plot_height, sample.id, sample.name});
      if (!view) throw std::runtime_error(view.error);
      view.plot->set_element_id(std::string("plot-") + sample.id);
      return view.root;
    }
    case Kind::Infographic: {
      flex::modules::infographic::FlexInfographic engine;
      auto parsed = engine.parse(sample.source);
      if (!parsed.success) throw std::runtime_error(parsed.get_error());
      const auto view = flex::modules::infographic::create_guikits_infographic(
          box, *parsed.infographic, {plot_width, plot_height, sample.id, sample.name});
      if (!view) throw std::runtime_error(view.error);
      return view.root;
    }
    case Kind::Flowchart:
      return flowchart(box, sample);
    case Kind::Mindmap:
      return mindmap(box, sample);
    case Kind::Block:
    case Kind::C4:
    case Kind::ClassDiagram:
    case Kind::ER:
    case Kind::StateDiagram:
      return mermaid_graph(box, sample);
    case Kind::Gantt:
    case Kind::Journey:
    case Kind::Kanban:
    case Kind::Sequence:
    case Kind::Timeline:
      return mermaid_story(box, sample);
    case Kind::Quadrant:
    case Kind::Sankey:
    case Kind::XYChart:
      return mermaid_chart(box, sample);
    case Kind::Dot:
      return dot_preview(box, sample.source, sample.polyline);
  }
  throw std::logic_error("Unknown chart gallery renderer");
}

} // namespace

void check(const gUIkits::GCanvasWindowHostResult &result) {
  if (!result) {
    throw std::runtime_error(result.error.message + " " + result.error.application_error.message);
  }
}

std::unique_ptr<gUIkits::GCanvasWindowHost> open(const fs::path &assets, int width, bool visible) {
  auto registry = gUIkits::WidgetRegistry::builtins();
  if (const auto reg = gChart::api::register_chart_widget(registry)) {
    throw std::runtime_error("Failed to register <chart/> widget: " + reg.message);
  }

  gUIkits::DesktopApplicationBuilder builder;
  gUIkits::ToadControllerOptions toad_options;
  toad_options.execution_mode = gUIkits::ToadExecutionMode::Interpreter;
  builder.xml_entry(read_asset(assets / "chart-gallery.html"))
      .widget_registry(std::move(registry))
      .stylesheet(read_asset(assets / "chart-gallery.css"))
      .binding_input_string("chart_selection", "")
      .binding_input_string("toad_chart_cmd", "")
      .binding_input_string("toad_cmd_label", "Ready — Toad setOption")
      .binding_input_string("toad_live_label", "Live: Off")
      .script(chart_controller, gUIkits::make_toad_desktop_module_factory(toad_options),
              "chart-gallery");
  gUIkits::GCanvasWindowHostConfig config;
  config.window.title = "gUIkits Chart Gallery";
  config.window.width = width;
  config.window.height = 760;
  config.window.visible = visible;
  config.window.backend = gcanvas::Backend::OpenGL;
  config.frame_mode = gUIkits::GCanvasWindowHostFrameMode::Continuous;
  auto built = gUIkits::GCanvasWindowHost::create(config, std::move(builder));
  if (!built) {
    throw std::runtime_error(built.error.message + " " + built.error.application_error.message);
  }
  return std::move(built.host);
}

Gallery::Gallery(gUIkits::Box &box, fs::path assets)
    : box_(box),
      assets_(std::move(assets)),
      cards_(samples().size(), nullptr),
      card_focus_buttons_(samples().size(), nullptr),
      previews_(samples().size(), nullptr),
      card_theme_index_(samples().size(), 0) {
  for (std::size_t i = 0; i < families.size(); ++i) {
    element(box_, family_ids[i]).on_click([this, i] { show_family(families[i]); });
  }
  auto &list = element(box_, "sample-list");
  const auto &cats = categories();
  const auto &catalog = samples();
  bool inserted_toad_cat = false;
  auto append_toad_button = [&] {
    if (inserted_toad_cat) return;
    inserted_toad_cat = true;
    auto *toad_btn = box_.create_widget<ButtonWidget>(
        "button", "category-toad-script", "Toad Scripted (Live)");
    toad_btn->add_class("category-btn");
    toad_btn->on_click([this] { select_toad_playground(); });
    list.append(toad_btn);
    toad_category_button_ = toad_btn;
  };
  for (const auto &cat : cats) {
    if (cat.family != Family::gChart && !inserted_toad_cat) {
      append_toad_button();
    }
    std::size_t count = 0;
    for (const auto &s : catalog) {
      if (std::string_view(s.category) == cat.id) ++count;
    }
    const std::string label = std::string(cat.name) + " (" + std::to_string(count) + ")";
    auto *button = box_.create_widget<ButtonWidget>("button", std::string("category-") + cat.id, label);
    button->add_class("category-btn");
    const std::string cat_id = cat.id;
    button->on_click([this, cat_id] { select_category(cat_id); });
    list.append(button);
    category_buttons_.push_back(button);
  }
  append_toad_button();
  element(box_, "close-source").on_click([this] { show_source(false); });
}

void Gallery::show_family(Family family) {
  for (const auto &cat : categories()) {
    if (cat.family == family) {
      select_category(cat.id);
      return;
    }
  }
}

void Gallery::sync_header_and_layout() {
  auto &title = element(box_, "sample-title");
  auto &subtitle = element(box_, "sample-subtitle");
  if (toad_playground_active_) {
    title.set_text("Toad Scripted");
    subtitle.set_text("JS-like setOption · appendData · dispatchAction · theme");
    return;
  }

  const auto &catalog = samples();
  const auto &sample = catalog.at(active_index_);
  const Category *cat = find_category(active_category_id_);
  std::size_t cat_count = 0;
  for (const auto &s : catalog) {
    if (std::string_view(s.category) == active_category_id_) ++cat_count;
  }

  if (single_mode_) {
    title.set_text(sample.name);
    subtitle.set_text(std::string(cat ? cat->name : "") + " · Focused view");
  } else {
    title.set_text(cat ? cat->name : sample.name);
    subtitle.set_text(std::to_string(cat_count) + (cat_count == 1 ? " chart · Active: " : " charts · Active: ") +
                      sample.name);
  }

  auto &stage = element(box_, "chart-stage");
  stage.toggle_class("layout-grid", !single_mode_);
  stage.toggle_class("layout-single", single_mode_);
}

void Gallery::show_source(bool visible) {
  source_visible_ = visible;
  element(box_, "chart-stage").toggle_class("is-hidden", visible || toad_playground_active_);
  element(box_, "toad-playground-panel").toggle_class("is-hidden", visible || !toad_playground_active_);
  element(box_, "sample-source").toggle_class("is-hidden", !visible);
  element(box_, "close-source").toggle_class("is-hidden", !visible);
  element(box_, "chart-selection").toggle_class("is-hidden", visible || (!active_plot_ && !toad_playground_active_));
}

void Gallery::ensure_card(std::size_t index) {
  if (cards_[index]) return;
  const auto &sample = samples().at(index);
  auto &stage = element(box_, "chart-stage");

  auto *card = box_.create("article", std::string("card-") + sample.id);
  card->add_class("chart-card");
  card->set_attribute("data-card-sample", sample.id);
  card->set_attribute("data-category", sample.category);

  auto *header = box_.create("div");
  header->add_class("chart-card-header");
  auto *card_title = box_.create("span");
  card_title->add_class("chart-card-title");
  card_title->set_text(sample.name);
  card_title->on_click([this, index] {
    if (active_index_ != index) {
      set_active_sample(index, /*preserve_selection=*/true);
    }
  });
  header->append(card_title);

  auto *actions = box_.create("div");
  actions->add_class("chart-card-actions");

  if (sample.kind == Kind::Mark) {
    auto *theme_btn = box_.create_widget<ButtonWidget>(
        "button", std::string("theme-") + sample.id, "Theme");
    theme_btn->add_class("card-btn");
    theme_btn->set_attribute("aria-pressed", "false");
    const std::string sample_id = sample.id;
    theme_btn->on_click([this, index, sample_id, theme_btn] {
      const std::size_t next = (card_theme_index_[index] + 1) % kCardThemes.size();
      card_theme_index_[index] = next;
      const char *theme_name = kCardThemes[next];
      if (auto *plot = box_.get_by_id("plot-" + sample_id)) {
        plot->set_attribute("data-chart-theme", theme_name);
        plot->mark_paint_dirty();
      }
      theme_btn->set_text(next == 0 ? "Theme" : (std::string("Theme: ") + theme_name));
      theme_btn->set_attribute("aria-pressed", next == 0 ? "false" : "true");
    });
    actions->append(theme_btn);
  }

  auto *focus_btn = box_.create_widget<ButtonWidget>(
      "button", std::string("select-") + sample.id, "Focus");
  focus_btn->add_class("card-btn");
  focus_btn->on_click([this, index] {
    if (single_mode_ && active_index_ == index) {
      set_single_mode(false);
    } else {
      select(index, /*focus_single=*/true);
    }
  });
  actions->append(focus_btn);

  auto *src_btn = box_.create_widget<ButtonWidget>(
      "button", std::string("source-") + sample.id, "Source");
  src_btn->add_class("card-btn");
  src_btn->on_click([this, index] {
    select(index, /*focus_single=*/true);
    show_source(true);
  });
  actions->append(src_btn);

  header->append(actions);
  card->append(header);

  auto *body = box_.create("div");
  body->add_class("chart-card-body");

  auto *preview = make_preview(box_, sample, assets_);
  preview->add_class("chart-preview");
  if (sample.family == Family::Mermaid || sample.family == Family::DotGraph) {
    preview->add_class("diagram-preview");
  }
  preview->set_attribute("data-sample", sample.id);
  body->append(preview);
  card->append(body);

  stage.append(card);
  cards_[index] = card;
  card_focus_buttons_[index] = focus_btn;
  previews_[index] = preview;
}

void Gallery::set_active_sample(std::size_t index, bool preserve_selection) {
  const auto &sample = samples().at(index);
  const bool changed = (active_index_ != index) || !active_plot_;
  if (active_index_ < cards_.size() && cards_[active_index_]) {
    cards_[active_index_]->remove_class("is-active");
  }
  active_index_ = index;

  if (cards_[index]) {
    cards_[index]->add_class("is-active");
  }

  auto *next_plot = box_.get_by_id(std::string("plot-") + sample.id);
  if (active_plot_ && (!preserve_selection || active_plot_ != next_plot)) {
    active_plot_->remove_attribute("data-chart-selection");
    active_plot_->remove_attribute("data-chart-selection-series");
  }
  if (!preserve_selection && next_plot) {
    next_plot->remove_attribute("data-chart-selection");
    next_plot->remove_attribute("data-chart-selection-series");
  }
  active_plot_ = next_plot;
  if (!preserve_selection && changed) {
    box_.bindings().inputs().set_string("chart_selection", active_plot_ ? "Click a mark to inspect it" : "");
    box_.bindings().update();
  }
  element(box_, "chart-selection").toggle_class("is-hidden", source_visible_ || !active_plot_);
  element(box_, "sample-source").widget_as<TextAreaWidget>()->set_text(sample.source);
  sync_header_and_layout();
}

void Gallery::apply_stage_visibility() {
  const auto &catalog = samples();
  auto &status = element(box_, "chart-error");
  status.add_class("is-hidden");
  std::string errors;

  for (std::size_t i = 0; i < catalog.size(); ++i) {
    const bool in_cat = (std::string_view(catalog[i].category) == active_category_id_);
    const bool visible = !toad_playground_active_ && (single_mode_ ? (i == active_index_) : in_cat);
    if (visible) {
      try {
        ensure_card(i);
      } catch (const std::exception &error) {
        if (!errors.empty()) errors += " | ";
        errors += std::string("Unable to render ") + catalog[i].name + ". " + error.what();
      }
    }
    if (cards_[i]) {
      cards_[i]->toggle_class("is-hidden", !visible);
      cards_[i]->toggle_class("is-active", visible && i == active_index_);
    }
    if (previews_[i]) {
      previews_[i]->toggle_class("is-hidden", !visible);
    }
    if (card_focus_buttons_[i]) {
      const bool is_focused = single_mode_ && (i == active_index_);
      card_focus_buttons_[i]->set_text(is_focused ? "Back to grid" : "Focus");
    }
  }

  if (!errors.empty()) {
    status.set_text(errors);
    status.remove_class("is-hidden");
  }
}

void Gallery::select_category(std::string_view category_id) {
  if (category_id == "toad-script") {
    select_toad_playground();
    return;
  }
  const Category *cat = find_category(category_id);
  if (!cat) return;
  const auto &catalog = samples();
  std::size_t first_idx = 0;
  bool found = false;
  for (std::size_t i = 0; i < catalog.size(); ++i) {
    if (std::string_view(catalog[i].category) == cat->id) {
      first_idx = i;
      found = true;
      break;
    }
  }
  if (!found) return;
  select(first_idx, /*focus_single=*/false);
}

void Gallery::select_toad_playground() {
  active_family_ = Family::gChart;
  active_category_id_ = "toad-script";
  toad_playground_active_ = true;
  single_mode_ = false;
  source_visible_ = false;

  for (std::size_t i = 0; i < families.size(); ++i) {
    element(box_, family_ids[i]).set_attribute("aria-pressed",
                                              families[i] == Family::gChart ? "true" : "false");
  }
  const auto &cats = categories();
  for (std::size_t i = 0; i < category_buttons_.size(); ++i) {
    category_buttons_[i]->toggle_class("is-hidden", cats[i].family != Family::gChart);
    category_buttons_[i]->set_attribute("aria-pressed", "false");
  }
  if (toad_category_button_) {
    toad_category_button_->remove_class("is-hidden");
    toad_category_button_->set_attribute("aria-pressed", "true");
  }

  apply_stage_visibility();
  element(box_, "chart-stage").add_class("is-hidden");
  element(box_, "sample-source").add_class("is-hidden");
  element(box_, "close-source").add_class("is-hidden");
  element(box_, "chart-error").add_class("is-hidden");
  element(box_, "toad-playground-panel").remove_class("is-hidden");
  if (auto *plot = box_.get_by_id("toad-playground")) {
    plot->remove_attribute("data-chart-selection");
    plot->remove_attribute("data-chart-selection-series");
    plot->mark_paint_dirty();
  }
  box_.bindings().inputs().set_string("chart_selection", "Click a candle or bar to inspect via Toad");
  box_.bindings().update();
  element(box_, "chart-selection").remove_class("is-hidden");
  sync_header_and_layout();
}

void Gallery::set_single_mode(bool single) {
  if (toad_playground_active_ || single_mode_ == single) return;
  single_mode_ = single;
  apply_stage_visibility();
  element(box_, "chart-stage").set_scroll_offset(0, 0);
  sync_header_and_layout();
}

void Gallery::select(std::size_t index, bool focus_single) {
  const auto &sample = samples().at(index);
  active_family_ = sample.family;
  active_category_id_ = sample.category;
  toad_playground_active_ = false;
  single_mode_ = focus_single;

  for (std::size_t i = 0; i < families.size(); ++i) {
    element(box_, family_ids[i]).set_attribute("aria-pressed",
                                              families[i] == active_family_ ? "true" : "false");
  }
  const auto &cats = categories();
  for (std::size_t i = 0; i < category_buttons_.size(); ++i) {
    category_buttons_[i]->toggle_class("is-hidden", cats[i].family != active_family_);
    category_buttons_[i]->set_attribute("aria-pressed",
                                        std::string_view(cats[i].id) == active_category_id_ ? "true" : "false");
  }
  if (toad_category_button_) {
    toad_category_button_->toggle_class("is-hidden", active_family_ != Family::gChart);
    toad_category_button_->set_attribute("aria-pressed", "false");
  }

  active_index_ = index;
  apply_stage_visibility();
  set_active_sample(index, /*preserve_selection=*/false);
  element(box_, "chart-stage").set_scroll_offset(0, 0);
  show_source(false);
}

} // namespace chart_gallery
