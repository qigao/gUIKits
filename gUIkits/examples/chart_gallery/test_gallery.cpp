#include "gallery.h"
#include <gChart/markdown_chart.h>

#include <gUIkits/render_command.h>
#include <gUIkits/render_manager.h>
#include <gUIkits/computed_style.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

void require(bool condition, const std::string &message) {
  if (!condition) throw std::runtime_error(message);
}

void activate(gUIkits::DesktopApplication &app, const char *id) {
  auto *button = app.box().get_by_id(id);
  require(button != nullptr, std::string("Missing control ") + id);
  app.box().set_focus(button);
  auto down = gUIkits::Event::key_down(gUIkits::KeyCode::Enter);
  auto up = gUIkits::Event::key_up(gUIkits::KeyCode::Enter);
  require(app.dispatch_event(down) && app.dispatch_event(up), std::string("Cannot activate ") + id);
}

gUIkits::RenderCommandList plot_commands(gUIkits::Box &box, const std::string &selector) {
  auto *plot = box.query_selector(selector);
  require(plot && plot->widget, "Missing chart widget " + selector);
  gUIkits::RenderCommandList commands(box.renderer_capabilities());
  plot->widget->emit_render_commands(*plot, commands);
  return commands;
}

template <typename Command>
void require_draw(gUIkits::Box &box, const char *selector) {
  const auto plot = plot_commands(box, selector);
  require(std::any_of(plot.commands().begin(), plot.commands().end(),
                      [](const auto &command) { return std::holds_alternative<Command>(command); }),
          std::string("No chart drawing for ") + selector);
}

void verify_chart(gUIkits::Box &box, std::string_view id) {
  using namespace gUIkits;
  const auto plot = plot_commands(box, "[data-sample=" + std::string(id) + "] [data-slot=chart-plot]");
  const auto &commands = plot.commands();
  const auto has_text = [&](std::string_view label) {
    return std::any_of(commands.begin(), commands.end(), [&](const auto &command) {
      const auto *text = std::get_if<DrawTextCommand>(&command);
      return text && text->text == label;
    });
  };

  if (id == "arc") {
    require(std::count_if(commands.begin(), commands.end(), [](const auto &command) {
      const auto *path = std::get_if<FillPathCommand>(&command);
      return path && std::count(path->d.begin(), path->d.end(), 'A') == 4;
    }) == 4, "Donut slices must include both inner and outer arcs");
    require(std::none_of(commands.begin(), commands.end(), [](const auto &command) {
      return std::holds_alternative<StrokePathCommand>(command);
    }), "The donut has Cartesian grid lines");
  } else if (id == "radar") {
    require(has_text("Latency") && has_text("Recovery") && !has_text("0"),
            "Radar categories must be placed around a polar grid");
    require(std::count_if(commands.begin(), commands.end(), [](const auto &command) {
      return std::holds_alternative<DrawCircleCommand>(command);
    }) == 5, "Missing radar vertices");
  } else if (id == "errorbar") {
    require(std::count_if(commands.begin(), commands.end(), [](const auto &command) {
      const auto *path = std::get_if<StrokePathCommand>(&command);
      if (!path || std::count(path->d.begin(), path->d.end(), 'M') != 3) return false;
      std::istringstream coordinates(path->d);
      char move, line;
      float x1, x2, top, bottom;
      return coordinates >> move >> x1 >> top >> line >> x2 >> bottom &&
             move == 'M' && line == 'L' && x1 == x2 && top < bottom;
    }) == 6, "Error bars must span the encoded intervals");
  } else if (id == "rect") {
    require(has_text("09:00") && has_text("15:00"), "Heatmap rows must use categorical labels");
    require(std::count_if(commands.begin(), commands.end(), [](const auto &command) {
      const auto *cell = std::get_if<DrawRectCommand>(&command);
      return cell && cell->height > 40.0f;
    }) == 9, "Heatmap cells must fill their row bands");
  } else if (id == "boxplot") {
    std::vector<float> centers;
    int aligned = 0;
    for (const auto &command : commands) {
      if (const auto *whisker = std::get_if<StrokePathCommand>(&command);
          whisker && std::count(whisker->d.begin(), whisker->d.end(), 'M') == 4) {
        std::istringstream coordinates(whisker->d);
        char move;
        float cx = 0.0f;
        if (coordinates >> move >> cx) centers.push_back(cx);
      }
    }
    for (const auto &command : commands) {
      if (const auto *box = std::get_if<DrawRectCommand>(&command); box && box->height > 4.0f) {
        const float boxCenter = box->x + box->width / 2.0f;
        if (std::any_of(centers.begin(), centers.end(),
                        [&](float cx) { return std::abs(boxCenter - cx) < 0.25f; })) {
          ++aligned;
        }
      }
    }
    require(centers.size() == 3 && aligned == 3, "Box plot quartiles and capped whiskers must share a center");
  } else if (id == "point") {
    std::vector<float> points;
    for (const auto &command : commands) {
      if (const auto *circle = std::get_if<DrawCircleCommand>(&command)) {
        points.push_back(circle->cx);
      }
    }
    std::sort(points.begin(), points.end());
    require(points.size() == 12 && std::abs(points[5] - points[6]) < 0.05f &&
            points[10] - points[9] > points[8] - points[7],
            "Scatter points must use a shared, proportional numeric X scale");
  }
}

bool visible(gUIkits::Box &box, const char *selector) {
  const auto *element = box.query_selector(selector);
  return element && element->is_visible();
}

bool draws_label(const gUIkits::RenderCommandList &drawing, std::string_view label) {
  return std::any_of(drawing.commands().begin(), drawing.commands().end(), [&](const auto &command) {
    const auto *text = std::get_if<gUIkits::DrawTextCommand>(&command);
    return text && text->text == label;
  });
}

gUIkits::RenderCommandList dot_commands(gUIkits::Box &box, std::string_view id) {
  using namespace gUIkits;
  const auto selector = "[data-sample=" + std::string(id) + "]";
  auto *viewport = box.query_selector(selector);
  auto *graph = box.query_selector(selector + " .fitted-dotgraph");
  require(viewport, "Missing DOT viewport in " + std::string(id));
  if (graph) {
    const auto &style = graph->computed_style();
    const float scale = style.transform_scale_x == 1.0f ? style.transform_scale : style.transform_scale_x;
    require(scale > 0.0f && graph->width() * scale <= viewport->width() + 1.0f &&
            graph->height() * scale <= viewport->height() + 1.0f, "DOT content exceeds its viewport in " + std::string(id));
  } else {
    require(viewport->widget != nullptr,
            "DOT preview must be a native interactive diagram widget in " + std::string(id));
  }

  RenderFrame frame;
  frame.root = viewport;
  frame.viewport = {1160.0f, 760.0f, 1.0f};
  RenderManager manager(nullptr);
  return manager.build_frame_commands(frame, box.renderer_capabilities());
}

void verify_mermaid(gUIkits::Box &box, std::string_view id) {
  using namespace gUIkits;
  const auto selector = "[data-sample=" + std::string(id) + "]";
  const auto drawing = box.query_selector(selector + " .fitted-dotgraph")
      ? dot_commands(box, id) : plot_commands(box, selector);
  if (id == "flowchart") {
    for (const auto *label : {"Build", "Tests pass?", "Publish", "Fix and retry", "Notify team", "Yes", "No"})
      require(draws_label(drawing, label), std::string("Flowchart omitted ") + label);
    const auto filled_paths = std::count_if(drawing.commands().begin(), drawing.commands().end(),
        [](const auto &command) { return std::holds_alternative<FillPathCommand>(command); });
    require(filled_paths == 5, "Flowchart must draw its decision diamond and four arrows");
    return;
  }

  if (id != "mindmap") {
    static const std::map<std::string_view, std::pair<std::string_view, std::string_view>> labels{
        {"block", {"Web gateway", "Artifact store"}}, {"c4", {"Operator", "Release console"}},
        {"class", {"Repository", "SqlRepository"}}, {"er", {"CUSTOMER", "ORDER"}},
        {"gantt", {"Discovery", "Launch"}}, {"journey", {"Open console", "Confirm result"}},
        {"kanban", {"Draft release notes", "Verify build"}}, {"quadrant", {"Search", "Migration"}},
        {"sankey", {"Gateway", "Origin"}}, {"sequence", {"Fetch project", "Return project"}},
        {"state", {"Queued", "Published"}}, {"milestone-timeline", {"Prototype", "Release toolkit"}},
        {"xy", {"Jan", "Jun"}}};
    const auto expected = labels.find(id);
    require(expected != labels.end(), "Missing Mermaid coverage for " + std::string(id));
    require(draws_label(drawing, expected->second.first) && draws_label(drawing, expected->second.second),
            "Missing rendered data in " + std::string(id));
    require(std::any_of(drawing.commands().begin(), drawing.commands().end(), [](const auto &command) {
      return std::holds_alternative<DrawRectCommand>(command) ||
             std::holds_alternative<DrawCircleCommand>(command) ||
             std::holds_alternative<FillPathCommand>(command);
    }), "No rendered geometry in " + std::string(id));
    if (id == "block") {
      require(std::count_if(drawing.commands().begin(), drawing.commands().end(), [](const auto &command) {
        return std::holds_alternative<DrawRectCommand>(command);
      }) == 4, "Each deployment block must appear once");
    } else if (id == "state") {
      require(draws_label(drawing, "Start") && draws_label(drawing, "End") &&
              !draws_label(drawing, "[*]"), "State markers must be attached to their transitions");
    } else if (id == "kanban") {
      require(draws_label(drawing, "Backlog") && draws_label(drawing, "In progress") && draws_label(drawing, "Done"),
              "The Kanban column headers are missing");
    } else if (id == "sequence") {
      constexpr std::string_view expected_order[]{"Client", "API", "Store"};
      std::vector<float> participants;
      for (const auto &command : drawing.commands()) {
        const auto *text = std::get_if<DrawTextCommand>(&command);
        if (text && (text->text == "Client" || text->text == "API" || text->text == "Store")) {
          require(participants.size() < std::size(expected_order) && text->text == expected_order[participants.size()],
                  "The sequence must preserve participant declaration order");
          participants.push_back(text->x);
        }
      }
      require(participants.size() == 3 && std::is_sorted(participants.begin(), participants.end()),
              "Sequence lifelines must follow participant order");
    } else if (id == "gantt") {
      require(draws_label(drawing, "Planning") && draws_label(drawing, "Delivery"),
              "The Gantt task sections are missing");
      require(std::count_if(drawing.commands().begin(), drawing.commands().end(), [](const auto &command) {
        return std::holds_alternative<FillPathCommand>(command);
      }) == 1, "The Gantt schedule needs a launch milestone");
    }
    return;
  }
  std::size_t centered_labels = 0;
  const DrawRectCommand *node = nullptr;
  for (const auto &command : drawing.commands()) {
    if (const auto *rect = std::get_if<DrawRectCommand>(&command)) node = rect;
    if (const auto *text = std::get_if<DrawTextCommand>(&command); text && node) {
      require(text->y > node->y && text->y + text->size <= node->y + node->height,
              "Mind-map label is outside its node");
      ++centered_labels;
    }
  }
  require(centered_labels == 7 && draws_label(drawing, "Desktop") && draws_label(drawing, "Examples"),
          "Mind map omitted part of its hierarchy");
}

void verify_dotgraph(gUIkits::Box &box, std::string_view id) {
  using namespace gUIkits;
  const auto drawing = dot_commands(box, id);
  const auto text_position = [&](std::string_view label) -> std::optional<std::pair<float, float>> {
    for (const auto &command : drawing.commands()) {
      if (const auto *text = std::get_if<DrawTextCommand>(&command);
          text && text->text == label) {
        return std::pair{text->x, text->y};
      }
    }
    return std::nullopt;
  };
  if (id == "dependency-graph") {
    for (const auto *label : {"Client", "API", "Cache", "Database", "read", "write"})
      require(draws_label(drawing, label), std::string("DOT dependencies omitted ") + label);
    const auto client = text_position("Client");
    const auto api = text_position("API");
    require(client && api && client->first < api->first, "DOT ignored left-to-right rank direction");
  } else if (id == "clustered-graph") {
    for (const auto *label : {"Input", "Output", "Ingest", "Validate", "Transform", "Deliver"})
      require(draws_label(drawing, label), std::string("Clustered DOT graph omitted ") + label);
    const auto ingest = text_position("Ingest");
    const auto deliver = text_position("Deliver");
    require(ingest && deliver && ingest->second < deliver->second, "DOT ignored top-to-bottom rank direction");
  } else if (id == "undirected-graph") {
    require(draws_label(drawing, "router") && draws_label(drawing, "desktop"),
            "The undirected graph lost nodes or links");
    const auto router = text_position("router");
    const auto desktop = text_position("desktop");
    require(router && desktop && router->second > desktop->second, "DOT ignored bottom-to-top rank direction");
  } else if (id == "reverse-graph") {
    const auto preview = text_position("preview");
    const auto source = text_position("source_file");
    require(preview && source && preview->first > source->first, "DOT ignored right-to-left rank direction");
  } else if (id == "node-shapes") {
    for (const auto *label : {"Ellipse", "Box", "Circle", "Diamond", "Name|Value",
                              "Plaintext", "Double", "Triangle", "Hexagon",
                              "Parallelogram", "Cylinder", "Note", "Component", "Folder"})
      require(draws_label(drawing, label), std::string("DOT shape gallery omitted ") + label);
  } else {
    throw std::runtime_error("Missing DOT coverage for " + std::string(id));
  }
}

void verify_infographic(gUIkits::Box &box, std::string_view id) {
  using namespace gUIkits;
  const auto selector = "[data-sample=" + std::string(id) + "] [data-renderer=infographic]";
  const auto *viewport = box.query_selector(selector);
  require(viewport && viewport->height() <= 411.0f, "Infographic expanded past its frame in " + std::string(id));
  const auto plot = plot_commands(box, selector);
  const auto &commands = plot.commands();
  require(std::any_of(commands.begin(), commands.end(), [](const auto &command) {
    return std::holds_alternative<DrawRectCommand>(command) ||
           std::holds_alternative<FillPathCommand>(command) ||
           std::holds_alternative<DrawCircleCommand>(command);
  }), "Infographic frame has no artwork for " + std::string(id));

  const auto has_label = [&](std::string_view label) {
    return std::any_of(commands.begin(), commands.end(), [&](const auto &command) {
      const auto *text = std::get_if<DrawTextCommand>(&command);
      return text && text->text == label;
    });
  };
  if (id == "process" || id == "zigzag" || id == "circular") {
    require(has_label("Build") && has_label("Launch"),
            "The frame clipped later infographic steps in " + std::string(id));
  }
  if (id == "tree") {
    require(has_label("Desktop") && has_label("Mobile"), "The frame clipped nested tree labels");
  }
}

void click_chart(gUIkits::GCanvasWindowHost &host, std::string_view id) {
  auto &app = host.application();
  auto &box = app.box();
  auto *plot = box.get_by_id("plot-" + std::string(id));
  require(plot && plot->widget, "Missing interactive plot " + std::string(id));

  if (id == "arc") {
    auto center = gUIkits::Event::mouse_up(plot->absolute_x() + plot->width() / 2.0f,
                                          plot->absolute_y() + plot->height() / 2.0f);
    require(!plot->widget->activated_item(*plot, center), "The donut hole must not select a slice");
  }
  for (float y = 2; y < plot->height(); y += 4) {
    for (float x = 2; x < plot->width(); x += 4) {
      auto up = gUIkits::Event::mouse_up(plot->absolute_x() + x, plot->absolute_y() + y);
      const auto item = plot->widget->activated_item(*plot, up);
      if (!item) continue;
      if (id == "bar" && item->id != "Jan") continue;
      if (id == "arc" && item->id != "Direct") continue;
      const std::string plot_selector = "#plot-" + std::string(id);
      const auto before = plot_commands(box, plot_selector).signature();
      auto down = gUIkits::Event::mouse_down(up.x, up.y);
      const auto pressed = app.dispatch_event(down);
      require(static_cast<bool>(pressed), "Cannot press plot " + std::string(id) + ". " + pressed.error.message);
      const auto released = app.dispatch_event(up);
      require(static_cast<bool>(released), "Cannot select mark " + std::string(id) + ". " + released.error.message);
      chart_gallery::check(host.pump_once(0));

      const auto *selected = plot->attribute("data-chart-selection");
      if (!selected || *selected != item->id) {
        const auto *hdr = box.get_by_id("preview-header");
        const auto *stg = box.get_by_id("chart-stage");
        const auto *tpp = box.get_by_id("toad-playground-panel");
        const auto *card = box.get_by_id("card-" + std::string(id));
        throw std::runtime_error(
            "Toad did not select the clicked mark in " + std::string(id) +
            " (expected=" + item->id + ", got=" + (selected ? *selected : "<null>") +
            ", click=" + std::to_string(up.x) + "," + std::to_string(up.y) +
            ", plot=" + std::to_string(plot->absolute_x()) + "," + std::to_string(plot->absolute_y()) +
            " " + std::to_string(plot->width()) + "x" + std::to_string(plot->height()) +
            ", hdr_h=" + std::to_string(hdr ? hdr->height() : -1.0f) +
            ", stg=" + std::to_string(stg ? stg->absolute_y() : -1.0f) + " h=" + std::to_string(stg ? stg->height() : -1.0f) +
            ", card_y=" + std::to_string(card ? card->absolute_y() : -1.0f) +
            ", tpp_vis=" + std::to_string(tpp && tpp->is_visible() ? 1 : 0) + ")");
      }
      const auto *series = plot->attribute("data-chart-selection-series");
      require(series && *series == item->series, "Toad received the wrong series in " + std::string(id));
      require(plot_commands(box, plot_selector).signature() != before,
              "Selection did not change the drawing in " + std::string(id));
      const auto readout = box.get_by_id("chart-selection")->text();
      require(readout.find(item->id) == 0, "Missing selection readout for " + std::string(id));
      if (id == "bar") require(readout == "Jan: 28", "Wrong bar value delivered to Toad");
      if (id == "arc") require(readout == "Direct: 45", "Wrong donut slice delivered to Toad");
      if (id == "geoshape") require(readout.find(": ") != std::string::npos,
                                    "Geoshape selection should include numeric region value");
      return;
    }
  }
  throw std::runtime_error("No clickable mark in " + std::string(id));
}

void verify_toad_playground_and_themes(gUIkits::GCanvasWindowHost &host, chart_gallery::Gallery &gallery) {
  auto &app = host.application();
  auto &box = app.box();

  // 1. Open the Toad Scripted (Live) playground from the sidebar
  activate(app, "show-gchart");
  chart_gallery::check(host.pump_once(0.05));
  activate(app, "category-toad-script");
  chart_gallery::check(host.pump_once(0.05));
  require(gallery.toad_playground_active(), "Toad Scripted category did not activate playground");
  require(box.get_by_id("toad-playground-panel")->is_visible() &&
              !box.get_by_id("chart-stage")->is_visible(),
          "Toad playground visibility mismatch");

  auto *plot = box.get_by_id("toad-playground");
  require(plot && plot->widget && plot->width() > 100.0f && plot->height() > 100.0f,
          "Missing or unsized #toad-playground chart widget");
  const auto initial_cmds = plot_commands(box, "#toad-playground");
  require(draws_label(initial_cmds, "AAPL Daily K-Line (Toad setOption)"),
          "Toad on_mount did not initialize the K-Line chart via setOption");
  const auto *init_err = plot->attribute("data-chart-error");
  require(!init_err || init_err->empty(),
          "Initial Toad K-Line reported error: " + (init_err ? *init_err : ""));

  // 2. appendData (+ Tick) appends D7 candle
  const auto before_tick = initial_cmds.signature();
  activate(app, "toad-btn-tick");
  chart_gallery::check(host.pump_once(0.05));
  const auto after_tick_cmds = plot_commands(box, "#toad-playground");
  require(after_tick_cmds.signature() != before_tick && draws_label(after_tick_cmds, "D7"),
          "Toad appendData (+ Tick) did not append D7 candle");

  // 3. dispatchAction (Zoom 50%)
  const auto before_zoom = after_tick_cmds.signature();
  activate(app, "toad-btn-zoom");
  chart_gallery::check(host.pump_once(0.05));
  require(plot_commands(box, "#toad-playground").signature() != before_zoom,
          "Toad dispatchAction (dataZoom) did not update chart rendering");

  // 4. setTheme (Theme cycle -> dark)
  const auto before_theme = plot_commands(box, "#toad-playground").signature();
  activate(app, "toad-btn-theme");
  chart_gallery::check(host.pump_once(0.05));
  const auto *theme_attr = plot->attribute("data-chart-theme");
  require(theme_attr && *theme_attr == "dark", "Toad theme button did not switch to dark theme");
  require(plot_commands(box, "#toad-playground").signature() != before_theme,
          "Toad dark theme switch did not repaint chart");

  // 5. setOption (Bar) + appendData (Q7)
  activate(app, "toad-btn-bar");
  chart_gallery::check(host.pump_once(0.05));
  require(draws_label(plot_commands(box, "#toad-playground"), "Quarterly Revenue (Toad setOption)"),
          "Toad setOption(Bar) did not render Bar chart");
  const float start = plot->widget->motion_progress().value_or(-1.0f);
  const auto* token = box.get_by_id("toad-chart-group")->attribute("data-motion-run");
  require(token && *token == "bar" && start >= 0 && start < 1 && !plot->widget->needs_frame_update(*plot),
          "Toad should restart the chart's CSS motion without a second widget clock");
  chart_gallery::check(host.pump_once(0.10));
  (void)plot_commands(box, "#toad-playground");
  const float mid = plot->widget->motion_progress().value_or(-1.0f);
  require(mid > start && mid < 1, "The bar chart should follow Motion during the reveal");
  activate(app, "toad-btn-tick");
  chart_gallery::check(host.pump_once(0.05));
  require(draws_label(plot_commands(box, "#toad-playground"), "Q7"),
          "Toad appendData did not append Q7 bar");
  require(plot->widget->motion_progress().value_or(-1.0f) >= mid,
          "Appending a live point should not restart the entire chart reveal");

  // 6. setOption (Area) + on_frame Live streaming toggle
  activate(app, "toad-btn-area");
  chart_gallery::check(host.pump_once(0.05));
  require(draws_label(plot_commands(box, "#toad-playground"), "Throughput Trend (Toad setOption)"),
          "Toad setOption(Area) did not render Area chart");
  auto *live_btn = box.get_by_id("toad-btn-live");
  require(live_btn != nullptr, "Missing #toad-btn-live");
  activate(app, "toad-btn-live");
  chart_gallery::check(host.pump_once(0.05));
  require(live_btn->attribute("aria-pressed") && *live_btn->attribute("aria-pressed") == "true",
          "Toad live streaming toggle did not activate");
  for (int f = 0; f < 20; ++f) chart_gallery::check(host.pump_once(0.05));
  require(draws_label(plot_commands(box, "#toad-playground"), "T7"),
          "Toad on_frame live stream did not append T7 tick");
  activate(app, "toad-btn-live");
  chart_gallery::check(host.pump_once(0.05));
  require(live_btn->attribute("aria-pressed") && *live_btn->attribute("aria-pressed") == "false",
          "Toad live streaming toggle did not deactivate");

  // 7. Click selection on Toad-scripted K-Line
  activate(app, "toad-btn-kline");
  chart_gallery::check(host.pump_once(0.05));
  bool selected_toad = false;
  for (float y = 30; y < plot->height() - 30 && !selected_toad; y += 6) {
    for (float x = 30; x < plot->width() - 30 && !selected_toad; x += 6) {
      auto up = gUIkits::Event::mouse_up(plot->absolute_x() + x, plot->absolute_y() + y);
      const auto item = plot->widget->activated_item(*plot, up);
      if (!item) continue;
      auto down = gUIkits::Event::mouse_down(up.x, up.y);
      require(static_cast<bool>(app.dispatch_event(down)) && static_cast<bool>(app.dispatch_event(up)),
              "Cannot click datum on #toad-playground");
      chart_gallery::check(host.pump_once(0.05));
      const auto *sel = plot->attribute("data-chart-selection");
      require(sel && *sel == item->id, "Toad select_chart_point did not select clicked playground mark");
      selected_toad = true;
    }
  }
  require(selected_toad, "No selectable mark found on #toad-playground");
  const auto *final_err = plot->attribute("data-chart-error");
  require(!final_err || final_err->empty(),
          "Toad playground reported error: " + (final_err ? *final_err : ""));

  // 8. Per-card Theme button on catalog gChart card
  activate(app, "category-basic");
  chart_gallery::check(host.pump_once(0.05));
  auto *bar_plot = box.get_by_id("plot-bar");
  require(bar_plot != nullptr, "Missing #plot-bar for per-card theme check");
  const auto bar_default_sig = plot_commands(box, "#plot-bar").signature();
  activate(app, "theme-bar");
  chart_gallery::check(host.pump_once(0.05));
  const auto *bar_theme = bar_plot->attribute("data-chart-theme");
  require(bar_theme && *bar_theme == "dark", "Per-card Theme button did not set dark theme on bar chart");
  require(plot_commands(box, "#plot-bar").signature() != bar_default_sig,
          "Per-card dark theme did not repaint bar chart");
}

} // namespace

int main(int, char **argv) {
  using namespace chart_gallery;
  try {
    const auto assets = std::filesystem::absolute(argv[0]).parent_path();
    auto host = open(assets, 1160, false);
    auto &app = host->application();
    auto &box = app.box();
    Gallery gallery(box, assets);
    const auto &catalog = samples();
    const auto &cats = categories();

    // Markdown previews must own their commands after the temporary tree is gone.
    check(host->pump_once(0));
    const auto elements = box.owned_element_count();
    for (const auto &sample : catalog) {
      if (sample.family == Family::gChart) continue;
      const auto language = sample.family == Family::Mermaid ? "mermaid" :
                            sample.family == Family::DotGraph ? "dot" : "infographic";
      auto plot = gChart::api::create_markdown_diagram(*box.root(), language, sample.source);
      gUIkits::RenderCommandList drawing(box.renderer_capabilities());
      plot->emit_render_commands(*box.root(), drawing);
      require(std::any_of(drawing.commands().begin(), drawing.commands().end(), [](const auto &cmd) {
        return std::holds_alternative<gUIkits::DrawTextCommand>(cmd) ||
               std::holds_alternative<gUIkits::FillPathCommand>(cmd) ||
               std::holds_alternative<gUIkits::DrawLineCommand>(cmd);
      }), std::string("Empty Markdown diagram: ") + sample.id);
      require(box.owned_element_count() == elements, "Markdown leaked elements into the gallery");
    }

    // 0. Verify removed header toolbar buttons are absent
    for (const char *removed : {"toggle-layout", "refresh-data", "toggle-live", "toggle-3d", "toggle-source"}) {
      require(box.get_by_id(removed) == nullptr,
              std::string("Header toolbar button should be removed: ") + removed);
    }

    // 1. Verify categorized left nav & multi-chart grid mode across all categories
    for (const auto &cat : cats) {
      gallery.select_category(cat.id);
      check(host->pump_once(0.05));
      require(!gallery.single_mode(), std::string("Category ") + cat.id + " did not open in multi-chart grid mode");

      // Sidebar should stay compact (categories for active family only, never 62 flat buttons)
      std::size_t visible_nav = 0;
      for (const auto &c : cats) {
        auto *btn = box.get_by_id(std::string("category-") + c.id);
        require(btn != nullptr, std::string("Missing category button ") + c.id);
        if (btn->is_visible()) ++visible_nav;
      }
      if (auto *toad_btn = box.get_by_id("category-toad-script"); toad_btn && toad_btn->is_visible()) {
        ++visible_nav;
      }
      require(visible_nav >= 1 && visible_nav <= 10,
              std::string("Unexpected visible sidebar category count: ") + std::to_string(visible_nav));

      std::vector<gUIkits::Element *> visible_cards;
      for (const auto &s : catalog) {
        if (std::string_view(s.category) != cat.id) continue;
        auto *card = box.get_by_id(std::string("card-") + s.id);
        auto *preview = box.query_selector(std::string("[data-sample=\"") + s.id + "\"]");
        require(card && card->is_visible() && preview && preview->is_visible() &&
                    preview->width() > 0 && preview->height() > 0,
                std::string("Missing visible grid card for ") + s.id + " in category " + cat.id +
                    ". " + box.get_by_id("chart-error")->text());
        visible_cards.push_back(card);
      }
      require(!visible_cards.empty(), std::string("Empty category ") + cat.id);
      if (visible_cards.size() >= 2) {
        // 2-column grid at 1160px: first two cards must be side-by-side on the first row
        require(visible_cards[1]->absolute_x() > visible_cards[0]->absolute_x() + 100.0f &&
                    std::abs(visible_cards[1]->absolute_y() - visible_cards[0]->absolute_y()) < 2.0f,
                std::string("Category ") + cat.id + " did not lay out multiple charts side-by-side in grid mode");
      }
    }

    // Verify family + category keyboard activation, multi-category GPU paint-texture safety,
    // and live multi-chart clicking right inside Grid mode
    activate(app, "show-gchart");
    check(host->pump_once(0.05));
    for (const char *cat_btn : {"category-maps", "category-3d-bars", "category-3d-surfaces", "category-3d-scatter"}) {
      activate(app, cat_btn);
      check(host->pump_once(0.05));
      check(host->pump_once(0.05));
    }
    require(visible(box, "[data-sample=scatter3d-echart]") &&
                visible(box, "[data-sample=scatter3d-markarea-echart]") &&
                visible(box, "[data-sample=graph3d-echart]"),
            "3D Scatter & Lines category did not render multiple 3D charts cleanly after other categories");
    activate(app, "category-stock");
    check(host->pump_once(0));
    require(visible(box, "[data-sample=stock-kline-volume-echart]") &&
                visible(box, "[data-sample=stock-macd-bollinger-echart]") &&
                visible(box, "[data-sample=stock-ohlc-echart]") &&
                !visible(box, "[data-sample=bar]"),
            "Stock category did not show multiple financial charts simultaneously");
    activate(app, "category-basic");
    check(host->pump_once(0));
    click_chart(*host, "bar");
    click_chart(*host, "line");

    // Verify per-card Focus <-> Back to grid toggle
    activate(app, "select-bar");
    check(host->pump_once(0));
    require(gallery.single_mode(), "Card Focus button did not switch to single view");
    activate(app, "select-bar");
    check(host->pump_once(0));
    require(!gallery.single_mode(), "Card Back to grid button did not return to grid view");

    // 2. Verify every single one of the 93 samples in detail
    std::set<std::string_view> ids;
    std::set<Kind> mermaid_categories;
    std::size_t dot_examples = 0;
    for (std::size_t i = 0; i < catalog.size(); ++i) {
      const auto &sample = catalog[i];
      const std::string_view id = sample.id;
      require(ids.insert(id).second, "Duplicate sample ID " + std::string(id));
      gallery.select(i, /*focus_single=*/true);
      check(host->pump_once(0.25));
      auto *preview = box.query_selector(std::string("[data-sample=\"") + sample.id + "\"]");
      require(preview && preview->is_visible() && preview->width() > 0 && preview->height() > 0,
              std::string("Missing visible preview for ") + sample.id + ". " +
                  box.get_by_id("chart-error")->text());
      if (id == "image") {
        require_draw<gUIkits::DrawImageCommand>(box, "[data-sample=image] [data-slot=chart-plot]");
      }
      if (id == "arc" || id == "radar" || id == "errorbar" || id == "rect" || id == "point" || id == "boxplot") {
        verify_chart(box, id);
      }
      if (sample.kind == Kind::Mark) click_chart(*host, id);
      if (sample.kind == Kind::Infographic) verify_infographic(box, id);
      if (sample.family == Family::Mermaid || sample.family == Family::DotGraph) {
        check(host->pump_once(0));
        if (sample.family == Family::Mermaid) {
          mermaid_categories.insert(sample.kind);
          verify_mermaid(box, id);
        } else {
          ++dot_examples;
          verify_dotgraph(box, id);
        }
      }
    }
    require(mermaid_categories.size() == 15, "Missing Mermaid categories");
    require(dot_examples == 5, "Missing DOT examples");
    // Verify hover tooltip and source view GPU frames on non-ASCII / map / stock / matrix charts
    for (const char *id : {"geoshape", "china-map-echart", "map3d-echart", "globe3d-echart",
                           "stock-intraday-echart", "stock-kline-volume-echart",
                           "stock-macd-bollinger-echart", "stock-ohlc-echart", "matrix-echart"}) {
      const auto it = std::find_if(catalog.begin(), catalog.end(),
          [id](const auto &s) { return std::string_view(s.id) == id; });
      require(it != catalog.end(), std::string("Missing UTF-8 check sample ") + id);
      gallery.select(static_cast<std::size_t>(it - catalog.begin()), /*focus_single=*/true);
      check(host->pump_once(0.05));
      if (auto *plot = box.get_by_id(std::string("plot-") + id)) {
        for (float fy : {0.25f, 0.5f, 0.72f}) {
          for (float fx : {0.25f, 0.5f, 0.75f}) {
            auto mv = gUIkits::Event::mouse_move(
                plot->absolute_x() + plot->width() * fx,
                plot->absolute_y() + plot->height() * fy);
            (void)app.dispatch_event(mv);
            check(host->pump_once(0.02));
          }
        }
      }
      const std::string src_id = std::string("source-") + id;
      activate(app, src_id.c_str());
      check(host->pump_once(0.05));
      activate(app, "close-source");
      check(host->pump_once(0.05));
    }

    // Verify source view renders cleanly on every sample in the catalog
    for (std::size_t i = 0; i < catalog.size(); ++i) {
      gallery.select(i, /*focus_single=*/true);
      const std::string src_id = std::string("source-") + catalog[i].id;
      activate(app, src_id.c_str());
      check(host->pump_once(0.02));
      activate(app, "close-source");
    }

    verify_toad_playground_and_themes(*host, gallery);
    activate(app, "show-mermaid");
    check(host->pump_once(0));
    require(visible(box, "[data-sample=flowchart]") && visible(box, "[data-sample=mindmap]"),
            "The Mermaid family did not display multiple diagrams in its first category");
    verify_mermaid(box, "flowchart");
    activate(app, "select-mindmap");
    check(host->pump_once(0));
    require(visible(box, "[data-sample=mindmap]") && !visible(box, "[data-sample=flowchart]"),
            "The card Focus control did not focus the mind map");
    activate(app, "source-mindmap");
    check(host->pump_once(0));
    require(box.get_by_id("sample-source")->is_visible() &&
                box.get_by_id("close-source")->is_visible() &&
                !box.get_by_id("chart-stage")->is_visible(),
            "The card Source control did not switch the preview");
    activate(app, "close-source");
    check(host->pump_once(0));
    require(box.get_by_id("chart-stage")->is_visible() && !box.get_by_id("sample-source")->is_visible(),
            "Back to charts button did not restore the preview");
    check(host->request_close());
    check(host->pump_once(0));
    host.reset();

    auto compact = open(assets, 440, false);
    auto &compact_box = compact->application().box();
    Gallery compact_gallery(compact_box, assets);
    compact_gallery.select_category("basic");
    check(compact->pump_once(0));
    for (const char *cid : {"stock", "maps", "statistical", "3d-scatter"}) {
      compact_gallery.select_category(cid);
      check(compact->pump_once(0.02));
    }
    compact_gallery.select_category("basic");
    check(compact->pump_once(0));
    const auto &list = *compact_box.get_by_id("sample-list");
    const auto &workspace = *compact_box.get_by_id("workspace");
    require(workspace.absolute_y() > list.absolute_y() && workspace.width() <= 440,
            "The compact gallery layout does not fit the window");
    const auto *bar_card = compact_box.get_by_id("card-bar");
    const auto *line_card = compact_box.get_by_id("card-line");
    require(bar_card && line_card && line_card->absolute_y() > bar_card->absolute_y(),
            "Compact grid should stack chart cards into a single column");
    const auto process = std::find_if(catalog.begin(), catalog.end(),
        [](const auto &sample) { return std::string_view(sample.id) == "process"; });
    require(process != catalog.end(), "Missing process infographic");
    compact_gallery.select(static_cast<std::size_t>(process - catalog.begin()), /*focus_single=*/true);
    check(compact->pump_once(0));
    verify_infographic(compact_box, "process");
    for (std::size_t i = 0; i < catalog.size(); ++i) {
      const auto &sample = catalog[i];
      if (sample.family != Family::Mermaid && sample.family != Family::DotGraph) continue;
      compact_gallery.select(i, /*focus_single=*/true);
      check(compact->pump_once(0));
      check(compact->pump_once(0));
      if (sample.family == Family::Mermaid) verify_mermaid(compact_box, sample.id);
      else verify_dotgraph(compact_box, sample.id);
    }
    check(compact->request_close());
    check(compact->pump_once(0));
    std::cout << catalog.size() << " gallery previews across " << cats.size()
              << " categories passed (multi-chart grid, focus view, chart geometry, Toad selection, infographic sizing, Mermaid and DOT drawing, keyboard navigation, and compact layout)\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "gUIkits Chart Gallery: " << error.what() << '\n';
    return 1;
  }
}
