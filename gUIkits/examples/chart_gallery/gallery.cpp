#include <gUIkits/components/registry.h>
#include "gallery.h"
#include <gChart/diagrams.h>

#include <gChart/gChart.h>
#include <gChart/guikits_chart.h>
#include <gUIkits/application_toad.h>
#include <gUIkits/binding_runtime.h>
#include <gUIkits/native_canvas_widget.h>
#include <gUIkits/render_command.h>
#include <gUIkits/core/widget_registry.h>
#include <gUIkits/components/button_widget.h>
#include <gUIkits/components/textarea_widget.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace chart_gallery {
namespace {

using namespace gUIkits;
namespace fs = std::filesystem;
constexpr float plot_width = 460.0f;
constexpr float plot_height = 310.0f;
constexpr std::array family_ids{"show-gchart", "show-infographic", "show-mermaid", "show-dotgraph"};
constexpr std::array<const char *, 4> kCardThemes{"default", "dark", "macarons", "vintage"};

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

Element *make_preview(Box &box, const Sample &sample, const fs::path &assets) {
  switch (sample.kind) {
    case Kind::Mark: {
      std::string spec = sample.source;
      if (std::string_view(sample.id) == "image") {
        for (const auto *file : {"local-preview.jpg", "remote-preview.jpg"}) {
          const auto path = gChart::Option((assets / file).generic_u8string()).dump();
          const auto marker = gChart::Option(file).dump();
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
    default:
      return gChart::diagrams::create(box, {sample.id, sample.name, sample.kind,
                                             sample.source, sample.polyline}, plot_width, plot_height);
  }
}

} // namespace

void check(const gUIkits::GCanvasWindowHostResult &result) {
  if (!result) {
    throw std::runtime_error(result.error.message + " " + result.error.application_error.message);
  }
}

std::unique_ptr<gUIkits::GCanvasWindowHost> open(const fs::path &assets, int width, bool visible) {
  auto registry = gUIkits::components::standard_registry();
  if (const auto reg = gChart::api::register_chart_widget(registry)) {
    throw std::runtime_error("Failed to register <chart/> widget: " + reg.message);
  }

  gUIkits::DesktopApplicationBuilder builder;
  gUIkits::ToadControllerOptions toad_options;
  toad_options.execution_mode = gUIkits::ToadExecutionMode::Interpreter;
  builder.xml_entry(read_asset(assets / "chart-gallery.html"))
      .css_entry(read_asset(assets / "chart-gallery.css"))
      .widget_registry(std::move(registry))
      .binding_input_string("chart_selection", "")
      .binding_input_string("toad_chart_cmd", "")
      .binding_input_string("toad_cmd_label", "Ready — Toad setOption")
      .binding_input_string("toad_live_label", "Live: Off")
      .binding_input_string("chart_run", "")
      .script(read_asset(assets / "chart-gallery.toad"), gUIkits::make_toad_desktop_module_factory(toad_options),
              "chart-gallery");
  gUIkits::GCanvasWindowHostConfig config;
  config.window.title = "gUIkits Chart Gallery";
  config.window.width = width;
  config.window.height = 760;
  config.window.visible = visible;
  config.window.backend = gcanvas::Backend::Vulkan;
  config.frame_mode = gUIkits::GCanvasWindowHostFrameMode::Adaptive;
  config.adaptive_idle_interval_seconds = .1; // Toad live data timer.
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
