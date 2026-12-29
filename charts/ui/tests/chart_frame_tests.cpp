#include <gUIkits/components/registry.h>
#include <charts/ui/plot_scene.h>
#include <gUIkits/tree/shape.h>
#include <charts/ui/chart_frame.h>
#include <charts/ui/infographic_frame.h>
#include <charts/ui/graph_canvas_widget.h>
#include <charts/ui/graph_edit_document.h>
#include <gUIkits/event.h>
#include <gUIkits/native_canvas_widget.h>
#include <gUIkits/ui_document.h>
#include <gUIkits/ui_xml.h>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <limits>
#include <memory>
#include <thread>

#include <gUIkits/core/box.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/core/element.h>
#include <gUIkits/render_command.h>
#include <gUIkits/render_manager.h>
#include <gUIkits/core/widget.h>
#include <tinytest.hpp>

#include <cmath>
#include <cstdint>
#include <stdexcept>

using charts::ui::ChartFrameOptions;
using charts::ui::ChartTooltipState;

namespace {


class ProbePlotWidget final : public gUIkits::Widget {
 public:
  void emit_render_commands(const gUIkits::Element&,
                            gUIkits::RenderCommandList&) override {}
  const char* type_name() const override { return "ProbePlotWidget"; }
};

class RejectingPlotWidget final : public gUIkits::Widget {
 public:
  void emit_render_commands(const gUIkits::Element&,
                            gUIkits::RenderCommandList&) override {}
  const char* type_name() const override { return "RejectingPlotWidget"; }

 private:
  void sync_host_semantics() override {
    throw std::runtime_error("intentional chart plot bind failure");
  }
};

struct ThemeSnapshot {
  gUIkits::Color card;
  gUIkits::Color text;
  gUIkits::Color tooltip;
  uint64_t command_signature = 0;
  size_t command_count = 0;
  float root_width = 0.0f;
  float surface_width = 0.0f;
};

bool color_near(const gUIkits::Color& lhs, const gUIkits::Color& rhs) {
  constexpr float kTolerance = 0.001f;
  return std::abs(lhs.r - rhs.r) <= kTolerance &&
         std::abs(lhs.g - rhs.g) <= kTolerance &&
         std::abs(lhs.b - rhs.b) <= kTolerance &&
         std::abs(lhs.a - rhs.a) <= kTolerance;
}

ThemeSnapshot render_theme_snapshot(gUIkits::ThemeMode mode,
                                    bool system_dark = false,
                                    float viewport_width = 320.0f) {
  gUIkits::BoxOptions box_options;
  box_options.theme = mode;
  gUIkits::Box box(nullptr, box_options);
  box.load_style_layer(
      ([] {
    using namespace gUIkits;
    using namespace gUIkits::style;
    StyleLayerSpec layer;
    layer.rule({attr("data-slot", "chart")}).set({
        {"width", "100%"},
        {"height", "240px"},
    });
    layer.rule({attr("data-slot", "chart-surface")}).set("height", "120px");
    return layer;
  }()));

  ChartFrameOptions frame_options;
  frame_options.title = "Quarterly revenue with a deliberately long title";
  frame_options.accessible_label = "Quarterly revenue";
  auto frame = charts::ui::create_chart_frame(box, frame_options);
  charts::ui::create_chart_legend_item(
      box, frame, "desktop", "Desktop", "#3b82f6");
  ChartTooltipState tooltip;
  tooltip.active = true;
  tooltip.text = "Desktop: 186";
  tooltip.x = 24.0f;
  tooltip.y = 32.0f;
  charts::ui::set_chart_tooltip_state(frame, tooltip);

  box.set_root(frame.root);
  box.set_viewport(viewport_width, 240.0f);
  gUIkits::MediaEnvironment media;
  media.prefers_dark_scheme = system_dark;
  box.set_media_environment(media);
  box.update();

  gUIkits::RenderFrame render_frame;
  render_frame.root = frame.root;
  render_frame.viewport = {viewport_width, 240.0f, 1.0f};
  gUIkits::RenderManager render_manager(nullptr);
  auto commands = render_manager.build_frame_commands(
      render_frame, gUIkits::graphics::RendererCapabilities{});
  return {
      frame.root->computed_style().background_color,
      frame.root->computed_style().text_color,
      frame.tooltip->computed_style().background_color,
      commands.signature(),
      commands.commands().size(),
      frame.root->width(),
      frame.surface->width(),
  };
}

}  // namespace

spec("PlotScene transitions") {
  it("applies easing and settles zero-duration and timed animations") {
    using charts::ui::PlotEasing;
    using charts::ui::PlotScene;

    check(std::abs(PlotScene::evaluate_easing(PlotEasing::Linear, 0.5f) - 0.5f) < 1e-5f, "%s", "linear midpoint");
    check(PlotScene::evaluate_easing(PlotEasing::EaseOutCubic, 0.5f) > 0.8f, "%s", "easeOutCubic rises faster than linear");
    check(std::abs(PlotScene::evaluate_easing(PlotEasing::EaseInOutCubic, 0.5f) - 0.5f) < 1e-5f, "%s", "easeInOutCubic midpoint");
    check(PlotScene::evaluate_easing(PlotEasing::EaseOutBack, 0.6f) > 1.0f, "%s", "easeOutBack overshoots before settling");
    check(std::abs(PlotScene::evaluate_easing(PlotEasing::EaseOutBack, 1.0f) - 1.0f) < 1e-5f, "%s", "easeOutBack settles at 1.0");

    auto scene = PlotScene::create(400.0f, 300.0f);
    auto* node = scene->object_allocator()->create<gUIkits::tree::Shape>();
    check(!scene->has_active_transitions(), "%s", "empty scene has no active transitions");

    // Zero-duration transition must not divide by zero or produce NaN.
    scene->animate(*node, gUIkits::tree::PropertyID::Opacity, 0.0f, 0.0f, 0.0f, 1.0f);
    check(scene->has_active_transitions(), "%s", "zero-duration transition queued");
    scene->advance(0.016f);
    check(!scene->has_active_transitions(), "%s", "zero-duration transition settles");
    check(std::isfinite(node->opacity()) && std::abs(node->opacity() - 1.0f) < 1e-5f, "%s", "zero-duration transition reaches finite target");

    // Eased transition progresses smoothly and stops when done.
    scene->animate(*node, gUIkits::tree::PropertyID::Opacity, 0.0f, 0.4f, 0.0f, 1.0f,
                   PlotEasing::EaseOutCubic);
    scene->advance(0.2f);
    check(scene->has_active_transitions(), "%s", "transition still active at midpoint");
    check(node->opacity() > 0.8f && node->opacity() < 1.0f, "%s", "eased midpoint value strictly between linear and 1.0");
    scene->advance(0.25f);
    check(!scene->has_active_transitions(), "%s", "transition settles after duration");
    check(std::abs(node->opacity() - 1.0f) < 1e-5f, "%s", "transition finishes at 1.0");
  }
}

spec("ChartFrame provides a Box-owned utility styled semantic shell") {
  it("creates stable slots without global ids") {
    gUIkits::Box box(nullptr);
    ChartFrameOptions options;
    options.title = "Revenue";
    options.chart_id = "revenue";
    options.accessible_label = "Quarterly revenue";
    auto first = charts::ui::create_chart_frame(box, options);
    auto second = charts::ui::create_chart_frame(box, options);

    auto* page = box.create("main");
    page->append(first.root);
    page->append(second.root);
    box.set_root(page);
    box.update();

    check(first.root != second.root);
    check(first.root->element_id_text().empty());
    check(second.root->element_id_text().empty());
    check(*first.root->attribute("data-slot") == "chart");
    check(*first.surface->attribute("aria-label") == "Quarterly revenue");
    check(first.root->computed_style().display == gUIkits::Display::Flex);
    check_true(first.root->computed_style().border_width[0] > 0.0f);
  }

  it("keeps tooltip state aria and utility styling synchronized") {
    gUIkits::Box box(nullptr);
    auto frame = charts::ui::create_chart_frame(box);
    box.set_root(frame.root);
    box.update();

    check(*frame.tooltip->attribute("data-state") == "inactive");
    check(*frame.tooltip->attribute("aria-hidden") == "true");
    check(frame.tooltip->computed_style().display == gUIkits::Display::None);

    ChartTooltipState active;
    active.active = true;
    active.text = "Desktop: 186";
    active.x = 24.0f;
    active.y = 32.0f;
    charts::ui::set_chart_tooltip_state(frame, active);
    box.update();

    check(*frame.tooltip->attribute("data-state") == "active");
    check(*frame.tooltip->attribute("aria-hidden") == "false");
    check(frame.tooltip->computed_style().display == gUIkits::Display::Block);
    check(frame.tooltip->computed_style().get_variable(gUIkits::graphics::Symbol("--tooltip-x")) ==
          "24px");
    const auto x = frame.tooltip->absolute_x();
    const auto y = frame.tooltip->absolute_y();
    active.x = 48.0f;
    active.y = 72.0f;
    charts::ui::set_chart_tooltip_state(frame, active);
    box.update();
    check_true(std::abs(frame.tooltip->absolute_x() - x - 24.0f) < 0.01f);
    check_true(std::abs(frame.tooltip->absolute_y() - y - 40.0f) < 0.01f);

    auto invalid = active;
    invalid.active = false;
    invalid.text = "Invalid";
    invalid.y = std::numeric_limits<float>::quiet_NaN();
    bool rejected = false;
    try {
      charts::ui::set_chart_tooltip_state(frame, invalid);
    } catch (const std::invalid_argument&) {
      rejected = true;
    }
    check_true(rejected);
    check_equal(frame.tooltip->text(), active.text);
    check_equal(*frame.tooltip->attribute("data-state"), "active");
  }

  it("creates legend items and validates required state") {
    gUIkits::Box box(nullptr);
    auto frame = charts::ui::create_chart_frame(box);
    auto* item = charts::ui::create_chart_legend_item(
        box, frame, "desktop", "Desktop", "#3b82f6");
    charts::ui::set_chart_legend_highlighted(*item, true);
    box.set_root(frame.root);
    box.update();

    check(*item->attribute("data-series") == "desktop");
    check(*item->attribute("data-state") == "highlighted");
    check(item->utility_names().count("font-medium") == 1);

    ChartFrameOptions without_legend;
    without_legend.create_legend = false;
    auto no_legend = charts::ui::create_chart_frame(box, without_legend);
    check_throws_as(charts::ui::create_chart_legend_item(
                        box, no_legend, "desktop", "Desktop"),
                    std::logic_error);
  }

  it("keeps deterministic light dark and system render snapshots") {
    const auto light = render_theme_snapshot(gUIkits::ThemeMode::Light);
    const auto dark = render_theme_snapshot(gUIkits::ThemeMode::Dark);
    const auto system_light =
        render_theme_snapshot(gUIkits::ThemeMode::System, false);
    const auto system_dark =
        render_theme_snapshot(gUIkits::ThemeMode::System, true);

    check_true(light.command_count > 0);
    check_true(light.command_count == dark.command_count);
    check_false(color_near(light.card, dark.card));
    check_false(color_near(light.text, dark.text));
    check_false(color_near(light.tooltip, dark.tooltip));
    check(light.command_signature != dark.command_signature);
    check_true(color_near(system_light.card, light.card));
    check_true(color_near(system_light.text, light.text));
    check_true(color_near(system_dark.card, dark.card));
    check_true(color_near(system_dark.tooltip, dark.tooltip));
    check(system_light.command_signature == light.command_signature);
    check(system_dark.command_signature == dark.command_signature);
  }

  it("keeps XML ChartFrame preparation fail-closed before Box ownership") {
    gUIkits::Box box(nullptr);
    auto* page = box.create("main", "page");
    box.set_root(page);
    const auto before = box.owned_element_count();

    ChartFrameOptions empty_label;
    empty_label.accessible_label.clear();
    check_throws_as(charts::ui::create_chart_frame(box, empty_label),
                    std::invalid_argument);
    check_equal(box.owned_element_count(), before);
    check_equal(box.root(), page);
    check_equal(page->child_count(), 0U);

    ChartFrameOptions excessive_id;
    excessive_id.chart_id.assign(70 * 1024, 'x');
    check_throws_as(charts::ui::create_chart_frame(box, excessive_id),
                    std::invalid_argument);
    check_equal(box.owned_element_count(), before);
    check_equal(page->child_count(), 0U);
  }

  it("styles chart title overflow-wrap from chart frame slot rules") {
    gUIkits::Box box(nullptr);
    ChartFrameOptions opts;
    opts.title = "A long descriptive revenue title";
    const auto frame = charts::ui::create_chart_frame(box, opts);
    check_not_null(frame.title);
    check_null(box.root());
    box.set_root(frame.root);
    box.update();
    check(frame.title->computed_style().overflow_wrap ==
          gUIkits::OverflowWrap::Anywhere);
    check_equal(*frame.title->attribute("data-slot"), "chart-title");
  }

  it("reflows deterministic render snapshots when the viewport changes") {
    const auto narrow =
        render_theme_snapshot(gUIkits::ThemeMode::Light, false, 320.0f);
    const auto wide =
        render_theme_snapshot(gUIkits::ThemeMode::Light, false, 640.0f);
    const auto wide_repeat =
        render_theme_snapshot(gUIkits::ThemeMode::Light, false, 640.0f);

    check_true(std::abs(narrow.root_width - 320.0f) <= 0.001f);
    check_true(std::abs(wide.root_width - 640.0f) <= 0.001f);
    check_true(wide.surface_width > narrow.surface_width);
    check(narrow.command_signature != wide.command_signature);
    check(wide.command_signature == wide_repeat.command_signature);
    check_true(wide.command_count == wide_repeat.command_count);
  }
}


spec("ChartFrame and native Plot share one XML publication transaction") {
  it("installs plot, legend and shell as one Box-owned typed component") {
    gUIkits::Box box(nullptr);
    auto* page = box.create("main", "page");
    box.set_root(page);
    const auto before = box.owned_element_count();
    ChartFrameOptions options;
    options.title = "Sales";
    options.chart_id = "sales";
    options.accessible_label = "Sales chart";
    const std::vector<charts::ui::ChartLegendEntry> series = {
        {"desktop", "Desktop", "#3b82f6"},
        {"mobile", "Mobile", "#10b981"}};

    auto assembled = charts::ui::create_chart_frame_with_plot(
        box, options, series, std::make_unique<ProbePlotWidget>(),
        420.0f, 180.0f, "native-probe");

    check(static_cast<bool>(assembled));
    check_null(box.get_by_id("chart-plot"));
    check_equal(box.root(), page);
    check_equal(page->child_count(), 0U);
    check(assembled.plot->parent_elem() == assembled.frame.surface);
    check_not_null(assembled.plot->widget);
    check_equal(*assembled.plot->attribute("data-slot"), "chart-plot");
    check_equal(*assembled.plot->attribute("data-renderer"), "native-probe");
    check_true(std::abs(assembled.plot->layout_width() - 420.0f) <= 0.001f);
    check_true(std::abs(assembled.plot->layout_height() - 180.0f) <= 0.001f);
    check(assembled.frame.legend->child_count() == 2U);
    auto* first = assembled.frame.legend->child_at(0);
    check_equal(*first->attribute("data-series"), "desktop");
    check_equal(*first->attribute("data-slot"), "chart-legend-item");
    check_equal(*first->child_at(1)->attribute("data-slot"), "chart-legend-label");
    check_equal(first->child_at(1)->text(), "Desktop");
    check_true(box.owned_element_count() > before);

    page->append(assembled.frame.root);
    box.update();
    check(assembled.frame.root->computed_style().display == gUIkits::Display::Flex);
    check(first->child_at(0)->computed_style().get_variable(
          gUIkits::graphics::Symbol("--series-color")) == "#3b82f6");
    check_true(color_near(first->child_at(0)->computed_style().background_color,
                          gUIkits::Color(59 / 255.0f, 130 / 255.0f, 246 / 255.0f, 1)));
    const auto second_color = assembled.frame.legend->child_at(1)->child_at(0)->computed_style().background_color;
    check_true(color_near(second_color, gUIkits::Color(16 / 255.0f, 185 / 255.0f, 129 / 255.0f, 1)));
    charts::ui::set_chart_legend_highlighted(*first, true);
    box.update();
    check_equal(*first->attribute("data-state"), "highlighted");
    check(first->utility_names().count("font-medium") == 1);
  }

  it("does not publish a shell if the prepared native plot rejects binding") {
    gUIkits::Box box(nullptr);
    auto* page = box.create("main", "page");
    box.set_root(page);
    const auto before = box.owned_element_count();
    ChartFrameOptions options;
    options.title = "Must not appear";
    std::vector<charts::ui::ChartLegendEntry> series = {
        {"desktop", "Desktop", "#3b82f6"}};

    check_throws_as(
        charts::ui::create_chart_frame_with_plot(
            box, options, series, std::make_unique<RejectingPlotWidget>(),
            300.0f, 150.0f, "native-probe"),
        std::invalid_argument);
    check_equal(box.root(), page);
    check_equal(page->child_count(), 0U);
    check_equal(box.owned_element_count(), before);
    check_null(box.get_by_id("chart-plot"));

    // The same Box remains usable; a failed plot factory never poisons the
    // subsequent XML fragment or its component-local slot index.
    const auto recovered = charts::ui::create_chart_frame_with_plot(
        box, options, series, std::make_unique<ProbePlotWidget>(),
        300.0f, 150.0f, "native-probe");
    check(static_cast<bool>(recovered));
    check_equal(box.root(), page);
  }

  it("rejects invalid plot and legend arguments without altering Box") {
    gUIkits::Box box(nullptr);
    auto* page = box.create("main", "page");
    box.set_root(page);
    const auto before = box.owned_element_count();
    const ChartFrameOptions valid;
    check_throws_as(charts::ui::create_chart_frame_with_plot(
                        box, valid, {}, {}, 300.0f, 150.0f, "native-probe"),
                    std::invalid_argument);
    check_throws_as(charts::ui::create_chart_frame_with_plot(
                        box, valid, {}, std::make_unique<ProbePlotWidget>(),
                        -1.0f, 150.0f, "native-probe"), std::invalid_argument);
    check_throws_as(charts::ui::create_chart_frame_with_plot(
                        box, valid, {{"", "No ID", ""}},
                        std::make_unique<ProbePlotWidget>(),
                        300.0f, 150.0f, "native-probe"), std::invalid_argument);
    auto no_legend = valid;
    no_legend.create_legend = false;
    check_throws_as(charts::ui::create_chart_frame_with_plot(
                        box, no_legend, {{"series", "Label", ""}},
                        std::make_unique<ProbePlotWidget>(),
                        300.0f, 150.0f, "native-probe"), std::invalid_argument);
    check_equal(box.root(), page);
    check_equal(page->child_count(), 0U);
    check_equal(box.owned_element_count(), before);
  }
}


spec("Infographic native Plot uses the same atomic XML component pipeline") {
  it("builds a real Box-owned native infographic with accessible XML slots") {
    gUIkits::Box box(nullptr);
    auto* page = box.create("main", "page");
    box.set_root(page);
    charts::ui::InfographicFrameOptions options;
    options.title = "Data journey";
    options.view_id = "roadmap-7";
    options.accessible_label = "Process infographic";
    options.width = 540.0f;
    options.height = 380.0f;

    const auto result = charts::ui::create_infographic_frame_with_plot(
        box, options, std::make_unique<ProbePlotWidget>());
    check(static_cast<bool>(result));
    check_equal(box.root(), page);
    check_equal(page->child_count(), 0U);
    check_equal(*result.root->attribute("data-slot"), "infographic");
    check_equal(*result.root->attribute("data-infographic"), "roadmap-7");
    check_equal(*result.root->attribute("aria-label"), "Process infographic");
    check_not_null(result.title);
    check_equal(result.title->text(), "Data journey");
    check_equal(*result.surface->attribute("data-slot"), "infographic-surface");
    check_equal(*result.surface->attribute("aria-label"), "Process infographic");
    check_equal(*result.plot->attribute("data-slot"), "infographic-plot");
    check_equal(*result.plot->attribute("data-renderer"), "infographic");
    check(result.plot->parent_elem() == result.surface);
    check_not_null(result.plot->widget);
    check_true(std::abs(result.plot->layout_width() - 540.0f) <= 0.001f);
    check_true(std::abs(result.plot->layout_height() - 380.0f) <= 0.001f);
    check_null(box.get_by_id("infographic"));

    page->append(result.root);
    box.update();
    check(result.root->computed_style().display == gUIkits::Display::Flex);
    check_true(result.root->computed_style().border_width[0] > 0.0f);
  }

  it("supports multiple id-less infographic instances and optional captions") {
    gUIkits::Box box(nullptr);
    charts::ui::InfographicFrameOptions options;
    options.title.clear();
    const auto first = charts::ui::create_infographic_frame_with_plot(
        box, options, std::make_unique<ProbePlotWidget>());
    const auto second = charts::ui::create_infographic_frame_with_plot(
        box, options, std::make_unique<ProbePlotWidget>());
    check(static_cast<bool>(first));
    check(static_cast<bool>(second));
    check_null(first.title);
    check_null(second.title);
    check(first.root != second.root);
    check(first.plot != second.plot);
    auto* page = box.create("main");
    page->append(first.root);
    page->append(second.root);
    box.set_root(page);
    box.update();
    check_equal(page->child_count(), 2U);
  }

  it("rolls back the complete infographic on native Plot binding failure") {
    gUIkits::Box box(nullptr);
    auto* page = box.create("main", "page");
    box.set_root(page);
    const auto before = box.owned_element_count();
    charts::ui::InfographicFrameOptions options;
    options.title = "Should never publish";

    check_throws_as(charts::ui::create_infographic_frame_with_plot(
                        box, options, std::make_unique<RejectingPlotWidget>()),
                    std::invalid_argument);
    check_equal(box.root(), page);
    check_equal(page->child_count(), 0U);
    check_equal(box.owned_element_count(), before);
    check_null(box.get_by_id("infographic-plot"));

    // Failed widget binding did not corrupt the Box ownership transaction.
    const auto recovered = charts::ui::create_infographic_frame_with_plot(
        box, options, std::make_unique<ProbePlotWidget>());
    check(static_cast<bool>(recovered));
    check_equal(box.root(), page);
  }

  it("rejects invalid dimensions, missing accessibility and empty widget") {
    gUIkits::Box box(nullptr);
    auto* page = box.create("main");
    box.set_root(page);
    const auto before = box.owned_element_count();
    charts::ui::InfographicFrameOptions options;
    check_throws_as(charts::ui::create_infographic_frame_with_plot(
                        box, options, {}), std::invalid_argument);
    options.width = -2.0f;
    check_throws_as(charts::ui::create_infographic_frame_with_plot(
                        box, options, std::make_unique<ProbePlotWidget>()),
                    std::invalid_argument);
    options.width = 600.0f;
    options.accessible_label.clear();
    check_throws_as(charts::ui::create_infographic_frame_with_plot(
                        box, options, std::make_unique<ProbePlotWidget>()),
                    std::invalid_argument);
    check_equal(box.root(), page);
    check_equal(page->child_count(), 0U);
    check_equal(box.owned_element_count(), before);
  }
}

// GraphCanvas M0 regression scenarios share ChartUiTest's single TinyTest
// entry point; TinyTest embeds main() in each translation unit.
namespace {

namespace gl = glayout;
using charts::ui::GraphEditDocument;
using charts::ui::GraphEditError;
using charts::ui::GraphEditSnapshot;

GraphEditSnapshot example(bool connected = true) {
  GraphEditSnapshot data;
  // Deliberately reverse ID order. The application adapter must normalize
  // ID→GraphCore index mapping, never persist an unstable solver index.
  data.nodes = {{"beta", 440, 36, 120, 72, false},
                {"alpha", 55, 36, 125, 72, false}};
  data.ports = {{"sink", "beta", gl::Side::West, 0, 36, false},
                {"source", "alpha", gl::Side::East, 125, 36, true}};
  if (connected) data.edges = {{"edge-1", "source", "sink"}};
  return data;
}

GraphEditSnapshot swept_obstacle_graph(bool include_lower_edge = true) {
  GraphEditSnapshot data;
  // Two independent routes. The top route initially crosses x=300 at y=70.
  // An unconnected node moves from y=210 to y=30 and blocks that top route;
  // bottom route y=380 stays outside the complete swept obstacle envelope.
  data.nodes = {
      {"top-left", 30, 30, 100, 80, false},
      {"top-right", 540, 30, 100, 80, false},
      {"lower-left", 30, 340, 100, 80, false},
      {"lower-right", 540, 340, 100, 80, false},
      {"blocker", 300, 210, 110, 60, false}};
  data.ports = {
      {"top-out", "top-left", gl::Side::East, 100, 40, true},
      {"top-in", "top-right", gl::Side::West, 0, 40, false},
      {"lower-out", "lower-left", gl::Side::East, 100, 40, true},
      {"lower-in", "lower-right", gl::Side::West, 0, 40, false}};
  data.edges = {{"top-route", "top-out", "top-in"}};
  if (include_lower_edge)
    data.edges.push_back({"lower-route", "lower-out", "lower-in"});
  return data;
}

const charts::ui::GraphEditRoute *route_by_id(
    const GraphEditSnapshot &snapshot, const std::string &edge_id) {
  for (const auto &route : snapshot.routes)
    if (route.edge_id == edge_id) return &route;
  return nullptr;
}

bool route_points_identical(const charts::ui::GraphEditRoute &a,
                            const charts::ui::GraphEditRoute &b) {
  if (a.edge_id != b.edge_id || a.points.size() != b.points.size())
    return false;
  for (std::size_t i = 0; i < a.points.size(); ++i) {
    if (a.points[i].x != b.points[i].x || a.points[i].y != b.points[i].y)
      return false;
  }
  return true;
}

const charts::ui::GraphEditNode *node_by_id(const GraphEditDocument &model,
                                             const std::string &id) {
  for (const auto &node : model.snapshot().nodes)
    if (node.id == id) return &node;
  return nullptr;
}

} // namespace

spec("GraphCanvas M0 application-owned graph editing") {
  it("normalizes stable IDs, routes measured real ports, and is repeatable") {
    GraphEditDocument a, b;
    auto original = example();
    auto shuffled = original;
    std::reverse(shuffled.nodes.begin(), shuffled.nodes.end());
    std::reverse(shuffled.ports.begin(), shuffled.ports.end());

    check_true(static_cast<bool>(a.initialize(std::move(original))));
    check_true(static_cast<bool>(b.initialize(std::move(shuffled))));
    check_equal(a.snapshot().revision, std::uint64_t{1});
    check_equal(a.snapshot().document_revision, std::uint64_t{1});
    check_equal(a.snapshot().geometry_revision, std::uint64_t{1});
    check_equal(a.snapshot().nodes.front().id, "alpha");
    check_equal(a.snapshot().routes.size(), 1U);
    check_equal(b.snapshot().routes.size(), 1U);
    const auto &left = a.snapshot().routes.front();
    const auto &right = b.snapshot().routes.front();
    check_equal(left.edge_id, "edge-1");
    check_true(left.points.size() >= 2);
    check_equal(left.points.size(), right.points.size());
    for (std::size_t i = 0; i < left.points.size(); ++i) {
      check_equal(left.points[i].x, right.points[i].x);
      check_equal(left.points[i].y, right.points[i].y);
    }
    if (!left.points.empty()) {
      check_within(left.points.front().x, 180.0, 0.0001);
      check_within(left.points.front().y, 72.0, 0.0001);
      check_within(left.points.back().x, 440.0, 0.0001);
      check_within(left.points.back().y, 72.0, 0.0001);
    }
  }

  it("previews without committing, then commits one atomic drag with Undo/Redo") {
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(example())));
    const auto first_rev = model.snapshot().revision;
    const auto first_route = model.snapshot().routes.front().points;

    check_true(static_cast<bool>(model.begin_move("alpha")));
    check_true(static_cast<bool>(model.preview_move(32.0, 14.0)));
    check_true(model.has_preview());
    double px = 0.0, py = 0.0;
    check_true(model.preview_position("alpha", px, py));
    check_equal(px, 87.0);
    check_equal(py, 50.0);
    check_equal(node_by_id(model, "alpha")->x, 55.0);
    check_equal(model.snapshot().revision, first_rev);
    check_equal(model.undo_count(), 0U);
    check_true(static_cast<bool>(model.commit_move()));
    check_false(model.has_preview());
    check_equal(node_by_id(model, "alpha")->x, 87.0);
    check_equal(model.snapshot().revision, first_rev + 1);
    check_equal(model.undo_count(), 1U);
    check_true(static_cast<bool>(model.undo()));
    check_equal(node_by_id(model, "alpha")->x, 55.0);
    check_equal(model.snapshot().revision, first_rev + 2);
    check_equal(model.snapshot().routes.front().points.size(), first_route.size());
    check_true(static_cast<bool>(model.redo()));
    check_equal(node_by_id(model, "alpha")->x, 87.0);
    check_equal(model.snapshot().revision, first_rev + 3);
    check_equal(model.snapshot().document_revision, first_rev + 3);
    check_equal(model.snapshot().geometry_revision, first_rev + 3);
    check_equal(model.undo_count(), 1U);
  }

  it("never commits invalid overlap, NaN, locked nodes or duplicate ports") {
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(example())));
    const auto initial_rev = model.snapshot().revision;
    const auto initial_history = model.undo_count();
    check_true(static_cast<bool>(model.begin_move("alpha")));
    auto invalid = model.preview_move(std::numeric_limits<double>::quiet_NaN(), 0);
    check_false(static_cast<bool>(invalid));
    check(invalid.error == GraphEditError::InvalidGeometry);
    check_true(static_cast<bool>(model.preview_move(420, 0)));
    invalid = model.commit_move(); // overlaps beta, must not shift beta
    check_false(static_cast<bool>(invalid));
    check(invalid.error == GraphEditError::InvalidGeometry);
    check_false(model.has_preview());
    check_equal(model.snapshot().revision, initial_rev);
    check_equal(model.undo_count(), initial_history);
    check_equal(node_by_id(model, "beta")->x, 440.0);
    check_equal(node_by_id(model, "alpha")->x, 55.0);

    auto bad = example();
    bad.ports.push_back(bad.ports.front());
    invalid = model.initialize(std::move(bad));
    check_false(static_cast<bool>(invalid));
    check_equal(model.snapshot().revision, initial_rev);

    bad = example();
    bad.nodes.front().locked = true;
    check_true(static_cast<bool>(model.initialize(std::move(bad))));
    invalid = model.begin_move("beta");
    check_false(static_cast<bool>(invalid));
    check(invalid.error == GraphEditError::LockedNode);
  }

  it("commits real connected routes, rejects missing or duplicate edge IDs") {
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(example(false))));
    check_equal(model.snapshot().routes.size(), 0U);
    check_true(static_cast<bool>(model.connect("source", "sink", "edge-1")));
    check_equal(model.snapshot().routes.size(), 1U);
    const auto rev = model.snapshot().revision;

    const auto duplicate = model.connect("source", "sink", "edge-1");
    check_false(static_cast<bool>(duplicate));
    check(duplicate.error == GraphEditError::InvalidInput);
    const auto missing = model.connect("not-a-port", "sink", "edge-2");
    check_false(static_cast<bool>(missing));
    check(missing.error == GraphEditError::InvalidInput);
    check_equal(model.snapshot().revision, rev);
    check_equal(model.snapshot().edges.size(), 1U);

    check_true(static_cast<bool>(model.undo()));
    check_equal(model.snapshot().edges.size(), 0U);
    check_equal(model.snapshot().routes.size(), 0U);
    check_true(static_cast<bool>(model.redo()));
    check_equal(model.snapshot().routes.size(), 1U);

    GraphEditDocument too_many;
    auto over_cap = example(false);
    over_cap.nodes.clear();
    over_cap.ports.clear();
    for (int i = 0; i < 257; ++i)
      over_cap.nodes.push_back({"node-" + std::to_string(i),
                                 static_cast<double>(i) * 200.0,
                                 0.0, 80.0, 40.0, false});
    const auto cap = too_many.initialize(std::move(over_cap));
    check(cap.error == GraphEditError::CapacityExceeded);
    check_equal(too_many.snapshot().revision, std::uint64_t{0});
  }

  it("uses an invertible viewport transform and pointer-anchored zoom") {
    charts::ui::GraphCanvasViewport view;
    double x, y;
    check_true(view.to_local(70.0, 30.0, x, y));
    check_equal(x, 70.0);
    check_equal(y, 30.0);
    double wx, wy;
    check_true(view.to_world(x, y, wx, wy));
    check_equal(wx, 70.0);
    check_equal(wy, 30.0);
    check_true(view.zoom_at(70.0, 30.0, 1.0));
    check_true(view.to_world(70.0, 30.0, wx, wy));
    check_within(wx, 70.0, 0.00001);
    check_within(wy, 30.0, 0.00001);
    check_false(view.zoom_at(70.0, 30.0,
                             std::numeric_limits<double>::infinity()));
    check_true(view.to_world(70.0, 30.0, wx, wy));
    check_within(wx, 70.0, 0.00001);
  }
}

// M2a group tests reuse the production native GraphOrthogonal adapter and
// existing TinyTest target. No fake router, second graph model or test project.
spec("GraphCanvas layout and topology commands") {
  it("aligns to a locked node and rejects a collision before publishing routes") {
    using Axis = charts::ui::GraphSelectionAxis;
    using Layout = charts::ui::GraphSelectionLayout;
    GraphEditSnapshot source;
    source.nodes = {{"a", 40, 20, 30, 20, true}, {"b", 90, 95, 20, 20},
                    {"other", 215, 50, 30, 25}};
    source.ports = {{"out", "a", gl::Side::South, 15, 20, true},
                    {"in", "b", gl::Side::North, 10, 0, false}};
    source.edges = {{"ab", "out", "in"}};
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(source)));
    const auto before = model.snapshot();
    check_true(static_cast<bool>(model.layout_selection({"b", "a"}, Axis::Horizontal, Layout::AlignCenter)));
    const auto &aligned = model.snapshot();
    check_equal(aligned.nodes[0].x, 40.0);
    check_equal(aligned.nodes[1].x, 45.0);
    check_equal(aligned.nodes[1].y, 95.0);
    check_equal(aligned.nodes[2].x, 215.0);
    check_equal(aligned.routes[0].points.back().x, 55.0);
    check_equal(aligned.revision, before.revision + 1);
    check_true(static_cast<bool>(model.layout_selection({"a", "b"}, Axis::Horizontal, Layout::AlignCenter)));
    check_equal(model.undo_count(), 1U);
    check_true(static_cast<bool>(model.undo()));
    check_equal(model.snapshot().nodes[1].x, 90.0);
    check_equal(model.snapshot().routes[0].points.back().x, 100.0);

    source.nodes.push_back({"obstacle", 42, 92, 28, 25});
    check_true(static_cast<bool>(model.initialize(std::move(source))));
    const auto revision = model.snapshot().revision;
    const auto blocked = model.layout_selection({"a", "b"}, Axis::Horizontal, Layout::AlignCenter);
    check(blocked.error == GraphEditError::InvalidGeometry);
    check_equal(model.snapshot().revision, revision);
    check_equal(model.snapshot().nodes[1].x, 90.0);
    check_equal(model.snapshot().routes[0].points.back().x, 100.0);
    check_equal(model.undo_count(), 0U);
  }

  it("distributes unequal rectangles on either axis with fixed endpoints") {
    using Axis = charts::ui::GraphSelectionAxis;
    using Layout = charts::ui::GraphSelectionLayout;
    GraphEditSnapshot source;
    source.nodes = {{"a", 10, 15, 20, 30, true}, {"b", 50, 75, 40, 20},
                    {"c", 200, 210, 30, 40, true}};
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(source)));
    const std::vector<std::string> selected = {"c", "b", "a"};
    check_true(static_cast<bool>(model.layout_selection(selected, Axis::Horizontal, Layout::Distribute)));
    check_equal(model.snapshot().nodes[0].x, 10.0);
    check_equal(model.snapshot().nodes[1].x, 95.0);
    check_equal(model.snapshot().nodes[1].y, 75.0);
    check_equal(model.snapshot().nodes[2].x, 200.0);
    check_true(static_cast<bool>(model.layout_selection(selected, Axis::Vertical, Layout::Distribute)));
    check_equal(model.snapshot().nodes[0].y, 15.0);
    check_equal(model.snapshot().nodes[1].x, 95.0);
    check_equal(model.snapshot().nodes[1].y, 117.5);
    check_equal(model.snapshot().nodes[2].y, 210.0);
    check_equal(model.undo_count(), 2U);
    check_true(static_cast<bool>(model.undo()));
    check_equal(model.snapshot().nodes[1].y, 75.0);

    source.nodes[1].locked = true;
    check_true(static_cast<bool>(model.initialize(std::move(source))));
    const auto revision = model.snapshot().revision;
    const auto blocked = model.layout_selection(selected, Axis::Horizontal, Layout::Distribute);
    check(blocked.error == GraphEditError::LockedNode);
    check_equal(model.snapshot().revision, revision);
    check_equal(model.snapshot().nodes[1].x, 50.0);
    check_equal(model.undo_count(), 0U);
  }

  it("arranges a connected graph atomically with exact locked coordinates") {
    GraphEditDocument model;
    auto data = example();
    data.nodes[1].locked = true;
    check_true(static_cast<bool>(model.initialize(std::move(data))));
    const auto baseline = model.snapshot();
    check_true(static_cast<bool>(model.begin_move("beta")));
    check(model.auto_layout().error == GraphEditError::Busy);
    model.cancel_move();
    check(model.remove_nodes({"beta", "alpha"}).error == GraphEditError::LockedNode);
    check_equal(model.snapshot().revision, baseline.revision);
    check_equal(model.undo_count(), 0U);

    check_true(static_cast<bool>(model.auto_layout()));
    const auto arranged = model.snapshot();
    check_equal(arranged.revision, baseline.revision + 1);
    check_equal(arranged.nodes[0].x, baseline.nodes[0].x);
    check_equal(arranged.nodes[0].y, baseline.nodes[0].y);
    check(arranged.nodes[1].x < baseline.nodes[1].x);
    check_equal(arranged.ports.size(), baseline.ports.size());
    check_equal(arranged.edges[0].id, baseline.edges[0].id);
    check_equal(arranged.routes[0].points.back().x, arranged.nodes[1].x);
    check_true(static_cast<bool>(model.auto_layout()));
    check_equal(model.undo_count(), 1U);
    check_true(static_cast<bool>(model.undo()));
    check_equal(model.snapshot().nodes[1].x, baseline.nodes[1].x);
    check_true(static_cast<bool>(model.redo()));
    check_equal(model.snapshot().nodes[1].x, arranged.nodes[1].x);
  }

  it("translates a collapsed nested group and reroutes its measured crossing link") {
    GraphEditDocument model;
    auto data = example();
    data.nodes[0].locked = true;
    charts::ui::GraphEditGroup outer;
    outer.id = "outer";
    outer.x = 32; outer.y = 20; outer.width = 170; outer.height = 105;
    outer.collapsed = true;
    outer.proxy_ports = {{"outer-out", "source", gl::Side::East, 170, 52}};
    charts::ui::GraphEditGroup inner;
    inner.id = "inner";
    inner.parent_group_id = "outer";
    inner.x = 8; inner.y = 6; inner.width = 150; inner.height = 90;
    inner.member_node_ids = {"alpha"};
    data.groups = {outer, inner};
    check_true(static_cast<bool>(model.initialize(std::move(data))));
    const auto original = model.snapshot();
    check_true(static_cast<bool>(model.auto_layout()));
    const auto &arranged = model.snapshot();
    const auto &arranged_outer = arranged.groups[1];
    check(arranged_outer.x != outer.x);
    check_true(arranged_outer.collapsed);
    check_equal(arranged.groups[0].x, inner.x);
    check_equal(arranged.groups[0].y, inner.y);
    check_equal(arranged.nodes[0].x - arranged_outer.x, original.nodes[0].x - outer.x);
    check_equal(arranged.nodes[0].y - arranged_outer.y, original.nodes[0].y - outer.y);
    check_equal(arranged.nodes[1].x, original.nodes[1].x);
    check_equal(arranged.nodes[1].y, original.nodes[1].y);
    check_equal(arranged.edges[0].source_port, std::string("source"));
    check_equal(arranged.routes[0].points.front().x, arranged_outer.x + outer.width);
    check_equal(arranged.routes[0].points.front().y, arranged_outer.y + 52);
    check_equal(model.undo_count(), 1U);
    check_true(static_cast<bool>(model.undo()));
    check_equal(model.snapshot().groups[1].x, outer.x);
    check_equal(model.snapshot().routes[0].points.front().x, outer.x + outer.width);
  }

  it("fits the view and deletes a picked link or a node selection through Box") {
    auto document = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(document->initialize(example())));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(charts::ui::register_graph_canvas_widget(registry, document)));
    const auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"GraphCommands\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    check_true(static_cast<bool>(gUIkits::UiDocumentInstantiator::instantiate(box, *compiled.program, registry)));
    auto *root = box.get_by_id("root");
    auto *graph = box.get_by_id("graph");
    check_not_null(root);
    check_not_null(graph);
    if (!root || !graph) return;
    box.set_viewport(832, 160);
    box.load_style_layer(([] {
      using namespace gUIkits;
      using namespace gUIkits::style;
      StyleLayerSpec layer;
      layer.rule({
          {id("root")},
          {id("graph")}
      }).set({
          {"width", "832px"},
          {"height", "160px"},
      });
      return layer;
    }()));
    box.update();
    box.set_focus(graph);
    const auto baseline = document->snapshot().revision;
    const auto control = static_cast<int>(gUIkits::KeyMod::Control);
    const auto shift = static_cast<int>(gUIkits::KeyMod::Shift);
    const auto key = [&](gUIkits::KeyCode code, int modifiers = 0) {
      auto event = gUIkits::Event::key_down(code, modifiers);
      box.dispatch_event(event);
      check_true(event.handled);
    };
    const auto click = [&](float x, float y, int modifiers = 0) {
      auto down = gUIkits::Event::mouse_down(x, y);
      auto up = gUIkits::Event::mouse_up(x, y);
      down.mods = up.mods = modifiers;
      box.dispatch_event(down);
      box.dispatch_event(up);
      check_true(down.handled);
    };
    key(gUIkits::KeyCode::F);
    check_equal(document->snapshot().revision, baseline);
    check_equal(document->undo_count(), 0U);
    gUIkits::Element *alpha = nullptr, *beta = nullptr;
    for (auto *raw : graph->children()) {
      auto *part = static_cast<gUIkits::Element *>(raw);
      const auto *name = part->attribute("part");
      if (name && *name == "node:alpha") alpha = part;
      if (name && *name == "node:beta") beta = part;
    }
    check_not_null(alpha);
    check_not_null(beta);
    if (!alpha || !beta) return;
    check(alpha->x() >= 23.0F);
    check(beta->x() + beta->width() <= 809.0F);
    const float zoom = alpha->width() / 125.0F;
    check(zoom > 1.0F);
    const auto &points = document->snapshot().routes[0].points;
    std::size_t longest = 1;
    for (std::size_t i = 2; i < points.size(); ++i) {
      if (std::hypot(points[i].x - points[i - 1].x, points[i].y - points[i - 1].y) >
          std::hypot(points[longest].x - points[longest - 1].x,
                     points[longest].y - points[longest - 1].y)) longest = i;
    }
    const auto &a = points[longest - 1], &b = points[longest];
    click(alpha->absolute_x() + static_cast<float>((a.x + b.x) / 2 - 55) * zoom,
          alpha->absolute_y() + static_cast<float>((a.y + b.y) / 2 - 36) * zoom + 4.0F);
    const auto *edge = graph->attribute("data-selected-edge");
    check_true(edge && *edge == "edge-1");
    key(gUIkits::KeyCode::Delete);
    check_equal(document->snapshot().nodes.size(), 2U);
    check_equal(document->snapshot().ports.size(), 2U);
    check_true(document->snapshot().edges.empty());
    check_true(document->snapshot().routes.empty());
    check_equal(document->undo_count(), 1U);
    check(document->remove_edge("edge-1").error == GraphEditError::MissingEdge);
    key(gUIkits::KeyCode::Z, control);
    check_equal(document->snapshot().routes.size(), 1U);

    click(alpha->absolute_x() + alpha->width() / 2, alpha->absolute_y() + alpha->height() / 2);
    click(beta->absolute_x() + beta->width() / 2, beta->absolute_y() + beta->height() / 2, shift);
    key(gUIkits::KeyCode::Delete);
    check_true(document->snapshot().nodes.empty());
    check_true(document->snapshot().ports.empty());
    check_true(document->snapshot().routes.empty());
    check_equal(document->undo_count(), 1U);
    key(gUIkits::KeyCode::Z, control);
    check_equal(document->snapshot().nodes.size(), 2U);
    check_equal(document->snapshot().routes.size(), 1U);
  }
}

spec("GraphCanvas M2a stable group proxy and atomic history") {
  it("hides internal subgraph edges but preserves two external group endpoints") {
    GraphEditSnapshot input;
    input.nodes = {{"left", 30, 80, 80, 50, false},
                   {"middle", 180, 80, 80, 50, false},
                   {"outside", 420, 80, 80, 50, false}};
    input.ports = {{"left-out", "left", gl::Side::East, 80, 25, true},
                   {"mid-in", "middle", gl::Side::West, 0, 25, false},
                   {"mid-out", "middle", gl::Side::East, 80, 25, true},
                   {"outside-in", "outside", gl::Side::West, 0, 25, false}};
    input.edges = {{"internal", "left-out", "mid-in"},
                   {"external", "mid-out", "outside-in"}};
    charts::ui::GraphEditGroup left_group;
    left_group.id = "cluster";
    left_group.x = 20;
    left_group.y = 60;
    left_group.width = 290;
    left_group.height = 90;
    left_group.member_node_ids = {"left", "middle"};
    left_group.proxy_ports.push_back(
        {"cluster-out", "mid-out", gl::Side::East, 290, 45});
    charts::ui::GraphEditGroup right_group;
    right_group.id = "output";
    right_group.x = 400;
    right_group.y = 60;
    right_group.width = 120;
    right_group.height = 90;
    right_group.member_node_ids = {"outside"};
    right_group.proxy_ports.push_back(
        {"output-in", "outside-in", gl::Side::West, 0, 45});
    input.groups = {left_group, right_group};

    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(std::move(input))));
    check_equal(doc.snapshot().edges.size(), 2U);
    check_equal(doc.snapshot().routes.size(), 2U);
    const auto *internal_before = route_by_id(doc.snapshot(), "internal");
    check_not_null(internal_before);
    if (!internal_before) return;
    const auto saved_internal = *internal_before;

    check_true(static_cast<bool>(doc.set_group_collapsed("cluster", true)));
    check_equal(doc.snapshot().edges.size(), 2U);
    check_equal(doc.snapshot().routes.size(), 1U);
    check_null(route_by_id(doc.snapshot(), "internal"));
    check_not_null(route_by_id(doc.snapshot(), "external"));
    GraphEditSnapshot one_proxy;
    check_true(static_cast<bool>(doc.visible_snapshot(one_proxy)));
    check_equal(one_proxy.nodes.size(), 2U);
    check_equal(one_proxy.edges.size(), 1U);
    check_equal(one_proxy.edges[0].source_port, "cluster-out");
    check_equal(one_proxy.edges[0].target_port, "outside-in");

    check_true(static_cast<bool>(doc.set_group_collapsed("output", true)));
    GraphEditSnapshot two_proxies;
    check_true(static_cast<bool>(doc.visible_snapshot(two_proxies)));
    check_equal(two_proxies.nodes.size(), 2U);
    check_equal(two_proxies.edges.size(), 1U);
    check_equal(two_proxies.edges[0].source_port, "cluster-out");
    check_equal(two_proxies.edges[0].target_port, "output-in");
    check_equal(doc.snapshot().edges[0].source_port, "mid-out"); // Sorted stable ID.

    check_true(static_cast<bool>(doc.undo()));
    check_false(doc.snapshot().groups[1].collapsed);
    check_true(static_cast<bool>(doc.undo()));
    check_equal(doc.snapshot().routes.size(), 2U);
    const auto *restored = route_by_id(doc.snapshot(), "internal");
    check_not_null(restored);
    if (restored)
      check_true(route_points_identical(saved_internal, *restored));
    check_true(static_cast<bool>(doc.redo()));
    check_equal(doc.snapshot().routes.size(), 1U);
  }

  it("projects a collapsed group without rewriting original graph identities") {
    auto graph = example();
    charts::ui::GraphEditGroup group;
    group.id = "pack";
    group.x = 40.0;
    group.y = 24.0;
    group.width = 170.0;
    group.height = 130.0;
    group.member_node_ids = {"alpha"};
    group.proxy_ports.push_back(
        {"pack-out", "source", gl::Side::East, 170.0, 48.0});
    graph.groups.push_back(group);
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(std::move(graph))));
    const auto original_route = doc.snapshot().routes.front();
    check_within(original_route.points.front().x, 180.0, 0.0001);

    const auto first_revision = doc.snapshot().revision;
    check_true(static_cast<bool>(doc.set_group_collapsed("pack", true)));
    check_equal(doc.snapshot().revision, first_revision + 1);
    check_equal(doc.snapshot().groups.size(), 1U);
    check_true(doc.snapshot().groups.front().collapsed);
    check_equal(doc.snapshot().nodes.size(), 2U);
    check_equal(doc.snapshot().edges[0].source_port, "source");
    check_equal(doc.snapshot().ports.size(), 2U);
    check_equal(doc.snapshot().routes[0].edge_id, "edge-1");
    check_within(doc.snapshot().routes[0].points.front().x, 210.0, 0.0001);
    GraphEditSnapshot view;
    check_true(static_cast<bool>(doc.visible_snapshot(view)));
    check_equal(view.nodes.size(), 2U);
    check_equal(view.edges.size(), 1U);
    check_equal(view.nodes[0].id, "beta"); // View is not a stored second graph.
    check_equal(view.edges[0].source_port, "pack-out");
    bool proxy_found = false;
    for (const auto &node : view.nodes)
      proxy_found = proxy_found || node.id == "group@pack";
    check_true(proxy_found);

    const auto locked = doc.begin_move("alpha");
    check_false(static_cast<bool>(locked));
    check(locked.error == GraphEditError::LockedNode);
    const auto no_op_revision = doc.snapshot().revision;
    const auto undo_count = doc.undo_count();
    charts::ui::GraphRouteWorker worker;
    const auto hidden_move = worker.submit_move(doc, "alpha", 12.0, 0.0, 72);
    check(hidden_move.error == GraphEditError::LockedNode);
    check_false(worker.pending());
    check_equal(doc.snapshot().revision, no_op_revision);
    check_equal(doc.undo_count(), undo_count);
    check_equal(doc.snapshot().nodes.front().x, 55.0);

    check_true(static_cast<bool>(doc.set_group_collapsed("pack", true)));
    check_equal(doc.snapshot().revision, no_op_revision);
    check_true(static_cast<bool>(doc.undo()));
    check_false(doc.snapshot().groups.front().collapsed);
    check_equal(doc.snapshot().routes[0].points.front().x,
                original_route.points.front().x);
    check_true(static_cast<bool>(doc.redo()));
    check_true(doc.snapshot().groups.front().collapsed);
    check_within(doc.snapshot().routes[0].points.front().x, 210.0, 0.0001);
    check_equal(doc.snapshot().document_revision, doc.snapshot().revision);
    check_equal(doc.snapshot().geometry_revision, doc.snapshot().revision);
  }

  it("adds and removes a group as one reversible document transaction") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(example())));
    charts::ui::GraphEditGroup group;
    group.id = "stable";
    group.x = 40.0;
    group.y = 24.0;
    group.width = 170.0;
    group.height = 130.0;
    group.member_node_ids = {"alpha"};
    group.proxy_ports.push_back(
        {"stable-out", "source", gl::Side::East, 170.0, 48.0});
    check_true(static_cast<bool>(doc.add_group(group)));
    check_equal(doc.snapshot().groups.front().id, "stable");
    check_true(static_cast<bool>(doc.set_group_collapsed("stable", true)));
    check_equal(doc.snapshot().groups.front().proxy_ports[0].id, "stable-out");
    check_true(static_cast<bool>(doc.remove_group("stable")));
    check_true(doc.snapshot().groups.empty());
    check_equal(doc.snapshot().edges[0].source_port, "source");
    check_true(static_cast<bool>(doc.undo()));
    check_true(doc.snapshot().groups.front().collapsed);
    check_true(static_cast<bool>(doc.undo()));
    check_false(doc.snapshot().groups.front().collapsed);
    check_true(static_cast<bool>(doc.undo()));
    check_true(doc.snapshot().groups.empty());
    check_true(static_cast<bool>(doc.redo()));
    check_equal(doc.snapshot().groups.front().id, "stable");
  }

  it("rejects missing boundary mappings without publishing partial geometry") {
    GraphEditDocument doc;
    auto graph = example();
    charts::ui::GraphEditGroup group;
    group.id = "unbound";
    group.x = 40.0;
    group.y = 24.0;
    group.width = 170.0;
    group.height = 130.0;
    group.member_node_ids = {"alpha"};
    graph.groups.push_back(group);
    check_true(static_cast<bool>(doc.initialize(std::move(graph))));
    const auto prior = doc.snapshot();
    const auto status = doc.set_group_collapsed("unbound", true);
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::InvalidInput);
    check_equal(doc.snapshot().revision, prior.revision);
    check_false(doc.snapshot().groups.front().collapsed);
    check_equal(doc.snapshot().routes.size(), prior.routes.size());
    check_true(route_points_identical(
        doc.snapshot().routes.front(), prior.routes.front()));
    check_equal(doc.undo_count(), 0U);
    check_equal(doc.redo_count(), 0U);

    group.id = "invalid-proxy";
    group.proxy_ports.push_back(
        {"source", "source", gl::Side::East, 170.0, 48.0});
    auto bad = example();
    bad.groups.push_back(group);
    GraphEditDocument collision_doc;
    const auto collision = collision_doc.initialize(std::move(bad));
    check_false(static_cast<bool>(collision));
    check(collision.error == GraphEditError::InvalidInput);
    check_equal(collision_doc.snapshot().revision, std::uint64_t{0});

    group.proxy_ports.clear();
    group.proxy_ports.push_back(
        {"bad-anchor", "source", gl::Side::East, 160.0, 48.0});
    bad = example();
    bad.groups.push_back(group);
    const auto geometry = collision_doc.initialize(std::move(bad));
    check_false(static_cast<bool>(geometry));
    check(geometry.error == GraphEditError::InvalidGeometry);
    check_equal(collision_doc.snapshot().revision, std::uint64_t{0});
    check_equal(doc.snapshot().revision, prior.revision);
  }

  it("refuses a prepared worker result after a group revision overtakes it") {
    GraphEditDocument doc;
    auto graph = example();
    charts::ui::GraphEditGroup group;
    group.id = "async";
    group.x = 40.0;
    group.y = 24.0;
    group.width = 170.0;
    group.height = 130.0;
    group.member_node_ids = {"alpha"};
    group.proxy_ports.push_back(
        {"async-out", "source", gl::Side::East, 170.0, 48.0});
    graph.groups.push_back(group);
    check_true(static_cast<bool>(doc.initialize(std::move(graph))));
    charts::ui::GraphRouteWorker worker;
    check_true(static_cast<bool>(
        worker.submit_move(doc, "beta", 24.0, 0.0, 71)));
    check_true(static_cast<bool>(doc.set_group_collapsed("async", true)));
    const auto revision = doc.snapshot().revision;
    worker.wait();
    auto prepared = worker.poll();
    check_true(static_cast<bool>(prepared));
    if (!prepared) return;
    const auto rejected = doc.accept_prepared_move(std::move(*prepared), 71);
    check_false(static_cast<bool>(rejected));
    check(rejected.error == GraphEditError::Conflict);
    check_equal(doc.snapshot().revision, revision);
    check_true(doc.snapshot().groups.front().collapsed);
  }
}

// M2c: one logical graph with a three-level parent-local hierarchy.
// Full document coordinates for original leaf nodes stay world-space, while
// "middle" and "inner" group origins are relative to their parent groups.
namespace {
GraphEditSnapshot nested_group_fixture() {
  GraphEditSnapshot data;
  data.nodes = {{"a", 80, 95, 48, 36, false},
                {"b", 170, 95, 48, 36, false},
                {"c", 340, 95, 48, 36, false},
                {"d", 560, 95, 48, 36, false}};
  data.ports = {
      {"a-out", "a", gl::Side::East, 48, 18, true},
      {"b-in", "b", gl::Side::West, 0, 18, false},
      {"b-out", "b", gl::Side::East, 48, 18, true},
      {"c-in", "c", gl::Side::West, 0, 18, false},
      {"c-out", "c", gl::Side::East, 48, 18, true},
      {"d-in", "d", gl::Side::West, 0, 18, false}};
  data.edges = {{"ab", "a-out", "b-in"},
                {"bc", "b-out", "c-in"},
                {"cd", "c-out", "d-in"}};

  charts::ui::GraphEditGroup outer;
  outer.id = "outer";
  outer.x = 20; outer.y = 20; outer.width = 420; outer.height = 240;
  outer.member_node_ids = {"c"};
  outer.proxy_ports.push_back(
      {"outer-out", "c-out", gl::Side::East, 420, 93});

  charts::ui::GraphEditGroup middle;
  middle.id = "middle";
  middle.parent_group_id = "outer";
  middle.x = 30; middle.y = 30; middle.width = 270; middle.height = 180;
  middle.proxy_ports.push_back(
      {"middle-out", "b-out", gl::Side::East, 270, 63});

  charts::ui::GraphEditGroup inner;
  inner.id = "inner";
  inner.parent_group_id = "middle";
  inner.x = 20; inner.y = 20; inner.width = 200; inner.height = 115;
  inner.member_node_ids = {"a", "b"};
  inner.proxy_ports.push_back(
      {"inner-out", "b-out", gl::Side::East, 200, 43});
  data.groups = {outer, middle, inner};
  return data;
}

const charts::ui::GraphEditGroup *group_by_id(
    const GraphEditDocument &doc, std::string_view id) {
  for (const auto &group : doc.snapshot().groups)
    if (group.id.size() == id.size() &&
        std::equal(group.id.begin(), group.id.end(), id.begin()))
      return &group;
  return nullptr;
}
} // namespace

spec("GraphCanvas M2c nested hierarchy, local origins and outermost proxy") {
  it("projects three levels and chooses precisely one outermost collapsed proxy") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(nested_group_fixture())));
    GraphEditSnapshot flat;
    check_true(static_cast<bool>(doc.visible_snapshot(flat)));
    check_equal(flat.nodes.size(), 4U);
    check_equal(flat.edges.size(), 3U);
    check_equal(doc.snapshot().nodes.size(), 4U);
    check_equal(doc.snapshot().ports.size(), 6U);
    check_equal(doc.snapshot().edges.size(), 3U);
    check_equal(doc.snapshot().routes.size(), 3U);

    charts::ui::GraphEditNode world;
    check_true(static_cast<bool>(doc.group_world_rect("outer", world)));
    check_equal(world.x, 20.0); check_equal(world.y, 20.0);
    check_true(static_cast<bool>(doc.group_world_rect("middle", world)));
    check_equal(world.x, 50.0); check_equal(world.y, 50.0);
    check_true(static_cast<bool>(doc.group_world_rect("inner", world)));
    check_equal(world.x, 70.0); check_equal(world.y, 70.0);

    const auto baseline = doc.snapshot();
    check_true(static_cast<bool>(doc.set_group_collapsed("inner", true)));
    GraphEditSnapshot inner_view;
    check_true(static_cast<bool>(doc.visible_snapshot(inner_view)));
    check_equal(inner_view.nodes.size(), 3U); // inner proxy + c + d
    check_equal(inner_view.edges.size(), 2U); // ab internal, bc/cd visible
    check_equal(inner_view.edges[0].id, "bc");
    check_equal(inner_view.edges[0].source_port, "inner-out");
    check_equal(inner_view.edges[1].id, "cd");
    check_equal(doc.snapshot().edges[1].source_port, "b-out");
    check_within(doc.snapshot().routes[0].points.front().x, 270.0, 1e-6);
    check_true(doc.group_is_visible("inner"));
    check_equal(doc.snapshot().nodes.size(), 4U);

    check_true(static_cast<bool>(doc.set_group_collapsed("middle", true)));
    GraphEditSnapshot middle_view;
    check_true(static_cast<bool>(doc.visible_snapshot(middle_view)));
    check_equal(middle_view.nodes.size(), 3U);
    check_equal(middle_view.edges.size(), 2U);
    check_equal(middle_view.edges[0].source_port, "middle-out");
    check_within(doc.snapshot().routes[0].points.front().x, 320.0, 1e-6);
    check_false(doc.group_is_visible("inner"));

    check_true(static_cast<bool>(doc.set_group_collapsed("outer", true)));
    GraphEditSnapshot outer_view;
    check_true(static_cast<bool>(doc.visible_snapshot(outer_view)));
    check_equal(outer_view.nodes.size(), 2U); // outer + d only
    check_equal(outer_view.edges.size(), 1U);
    check_equal(outer_view.edges[0].id, "cd");
    check_equal(outer_view.edges[0].source_port, "outer-out");
    check_equal(outer_view.edges[0].target_port, "d-in");
    check_equal(doc.snapshot().routes.size(), 1U);
    check_within(doc.snapshot().routes[0].points.front().x, 440.0, 1e-6);
    check_false(doc.group_is_visible("middle"));
    check_false(doc.group_is_visible("inner"));
    check_equal(doc.snapshot().edges.size(), 3U);
    check_equal(doc.snapshot().edges[2].source_port, "c-out");

    check_true(static_cast<bool>(doc.undo()));
    check_equal(doc.snapshot().routes.size(), 2U);
    check_equal(doc.snapshot().routes[0].edge_id, "bc");
    check_true(static_cast<bool>(doc.undo()));
    check_within(doc.snapshot().routes[0].points.front().x, 270.0, 1e-6);
    check_true(static_cast<bool>(doc.undo()));
    check_equal(doc.snapshot().routes.size(), baseline.routes.size());
    for (std::size_t i = 0; i < baseline.routes.size(); ++i)
      check_true(route_points_identical(
          doc.snapshot().routes[i], baseline.routes[i]));
    check_equal(doc.snapshot().nodes.size(), baseline.nodes.size());
    check_true(static_cast<bool>(doc.redo()));
    check_true(static_cast<bool>(doc.redo()));
    check_true(static_cast<bool>(doc.redo()));
    check_equal(doc.snapshot().routes.size(), 1U);
  }

  it("normalizes shuffled hierarchy without reindexing original endpoints") {
    auto original = nested_group_fixture();
    auto shuffled = original;
    std::reverse(shuffled.nodes.begin(), shuffled.nodes.end());
    std::reverse(shuffled.ports.begin(), shuffled.ports.end());
    std::reverse(shuffled.edges.begin(), shuffled.edges.end());
    std::reverse(shuffled.groups.begin(), shuffled.groups.end());
    GraphEditDocument a, b;
    check_true(static_cast<bool>(a.initialize(std::move(original))));
    check_true(static_cast<bool>(b.initialize(std::move(shuffled))));
    check_equal(a.snapshot().nodes.size(), b.snapshot().nodes.size());
    check_equal(a.snapshot().groups[0].id, b.snapshot().groups[0].id);
    for (std::size_t i = 0; i < a.snapshot().routes.size(); ++i)
      check_true(route_points_identical(
          a.snapshot().routes[i], b.snapshot().routes[i]));
    for (const auto &id : {"inner", "middle", "outer"}) {
      check_true(static_cast<bool>(a.set_group_collapsed(id, true)));
      check_true(static_cast<bool>(b.set_group_collapsed(id, true)));
      check_equal(a.snapshot().routes.size(), b.snapshot().routes.size());
      for (std::size_t i = 0; i < a.snapshot().routes.size(); ++i)
        check_true(route_points_identical(
            a.snapshot().routes[i], b.snapshot().routes[i]));
    }
  }

  it("moves a parent and then a child while preserving child-local coordinates") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(nested_group_fixture())));
    const auto original = doc.snapshot();
    check_true(static_cast<bool>(doc.begin_group_move("outer")));
    check_true(static_cast<bool>(doc.preview_move(20, 10)));
    double x = 0.0, y = 0.0;
    check_true(doc.preview_position("group@inner", x, y));
    check_equal(x, 90.0); check_equal(y, 80.0);
    check_true(doc.preview_position("a", x, y));
    check_equal(x, 100.0); check_equal(y, 105.0);
    check_equal(node_by_id(doc, "a")->x, 80.0);
    check_equal(doc.snapshot().revision, original.revision);
    check_true(static_cast<bool>(doc.commit_move()));
    const auto *outer = group_by_id(doc, "outer");
    const auto *middle = group_by_id(doc, "middle");
    const auto *inner = group_by_id(doc, "inner");
    check_not_null(outer); check_not_null(middle); check_not_null(inner);
    if (!outer || !middle || !inner) return;
    check_equal(outer->x, 40.0); check_equal(outer->y, 30.0);
    check_equal(middle->x, 30.0); check_equal(middle->y, 30.0);
    check_equal(inner->x, 20.0); check_equal(inner->y, 20.0);
    check_equal(node_by_id(doc, "a")->x, 100.0);
    check_equal(node_by_id(doc, "b")->x, 190.0);
    check_equal(node_by_id(doc, "c")->x, 360.0);
    check_equal(node_by_id(doc, "d")->x, 560.0);
    charts::ui::GraphEditNode resolved;
    check_true(static_cast<bool>(doc.group_world_rect("inner", resolved)));
    check_equal(resolved.x, 90.0); check_equal(resolved.y, 80.0);
    check_equal(doc.undo_count(), 1U);

    check_true(static_cast<bool>(doc.begin_group_move("inner")));
    check_true(static_cast<bool>(doc.preview_move(10, 0)));
    check_true(static_cast<bool>(doc.commit_move()));
    inner = group_by_id(doc, "inner");
    if (!inner) return;
    check_equal(inner->x, 30.0); // local, not world 100
    check_equal(inner->y, 20.0);
    check_equal(node_by_id(doc, "a")->x, 110.0);
    check_equal(node_by_id(doc, "b")->x, 200.0);
    check_equal(node_by_id(doc, "c")->x, 360.0);
    check_equal(doc.undo_count(), 2U);
    check_true(static_cast<bool>(doc.undo()));
    check_equal(node_by_id(doc, "a")->x, 100.0);
    check_equal(group_by_id(doc, "inner")->x, 20.0);
    check_true(static_cast<bool>(doc.undo()));
    check_equal(node_by_id(doc, "a")->x, 80.0);
    check_equal(group_by_id(doc, "outer")->x, 20.0);
    for (std::size_t i = 0; i < original.routes.size(); ++i)
      check_true(route_points_identical(
          doc.snapshot().routes[i], original.routes[i]));
    check_true(static_cast<bool>(doc.redo()));
    check_true(static_cast<bool>(doc.redo()));
    check_equal(node_by_id(doc, "a")->x, 110.0);
    check_equal(group_by_id(doc, "inner")->x, 30.0);
  }

  it("rejects orphan, cycles, duplicate members, unrelated ports and bad locals") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(nested_group_fixture())));
    const auto baseline = doc.snapshot();
    const auto reject_replace = [&](GraphEditSnapshot bad) {
      const auto status = doc.initialize(std::move(bad));
      check_false(static_cast<bool>(status));
      check_equal(doc.snapshot().revision, baseline.revision);
      check_equal(doc.snapshot().routes.size(), baseline.routes.size());
      check_equal(doc.undo_count(), 0U);
    };
    auto bad = nested_group_fixture();
    for (auto &g : bad.groups)
      if (g.id == "middle") g.parent_group_id = "missing";
    reject_replace(std::move(bad));
    bad = nested_group_fixture();
    for (auto &g : bad.groups)
      if (g.id == "outer") g.parent_group_id = "inner";
    reject_replace(std::move(bad));
    bad = nested_group_fixture();
    for (auto &g : bad.groups)
      if (g.id == "middle") g.member_node_ids.push_back("a");
    reject_replace(std::move(bad));
    bad = nested_group_fixture();
    for (auto &g : bad.groups)
      if (g.id == "outer")
        g.proxy_ports[0].original_port_id = "d-in";
    reject_replace(std::move(bad));
    bad = nested_group_fixture();
    for (auto &g : bad.groups)
      if (g.id == "inner") g.x = 1.0e6;
    reject_replace(std::move(bad));

    // An invalid *new* collapse must fail before committing or touching the
    // old route and its exact index/history revision.
    bad = nested_group_fixture();
    for (auto &g : bad.groups)
      if (g.id == "outer") g.proxy_ports.clear();
    GraphEditDocument unbound;
    check_true(static_cast<bool>(unbound.initialize(std::move(bad))));
    const auto first = unbound.snapshot();
    const auto fail = unbound.set_group_collapsed("outer", true);
    check_false(static_cast<bool>(fail));
    check(fail.error == GraphEditError::InvalidInput);
    check_equal(unbound.snapshot().revision, first.revision);
    check_equal(unbound.snapshot().routes.size(), first.routes.size());
    check_equal(unbound.undo_count(), 0U);
  }

  it("rejects hidden descendant moves and stale worker results after ancestor collapse") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(nested_group_fixture())));
    charts::ui::GraphRouteWorker worker;
    check_true(static_cast<bool>(worker.submit_move(
        doc, "c", 10.0, 0.0, 91)));
    check_true(static_cast<bool>(doc.set_group_collapsed("outer", true)));
    const auto revision = doc.snapshot().revision;
    worker.wait();
    auto stale = worker.poll();
    check_true(static_cast<bool>(stale));
    if (!stale) return;
    const auto rejected = doc.accept_prepared_move(std::move(*stale), 91);
    check_false(static_cast<bool>(rejected));
    check(rejected.error == GraphEditError::Conflict);
    check_equal(doc.snapshot().revision, revision);

    const auto member = doc.begin_move("a");
    check_false(static_cast<bool>(member));
    check(member.error == GraphEditError::LockedNode);
    const auto group = doc.begin_group_move("inner");
    check_false(static_cast<bool>(group));
    check(group.error == GraphEditError::LockedNode);
    const auto async_hidden = worker.submit_move(doc, "a", 8.0, 0.0, 92);
    check_false(static_cast<bool>(async_hidden));
    check(async_hidden.error == GraphEditError::LockedNode);
    check_equal(doc.snapshot().revision, revision);
    check_equal(doc.snapshot().routes.size(), 1U);
  }

  it("uses real Box pointer capture for nested child header without moving ancestors") {
    auto doc = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(doc->initialize(nested_group_fixture())));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(registry, doc)));
    auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"NestedGroup\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    const auto mounted = gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry);
    check_true(static_cast<bool>(mounted));
    if (!mounted) return;
    auto *root = box.get_by_id("root");
    auto *graph = box.get_by_id("graph");
    check_not_null(root); check_not_null(graph);
    if (!root || !graph) return;
    root->set_layout_bounds(0, 0, 832, 290);
    graph->set_layout_bounds(0, 0, 832, 290);

    const auto revision = doc->snapshot().revision;
    auto down = gUIkits::Event::mouse_down(90, 78); // inner header y70..90
    auto move = gUIkits::Event::mouse_move(114, 86);
    auto up = gUIkits::Event::mouse_up(114, 86);
    box.dispatch_event(down);
    check_true(down.handled);
    check(box.capturing_element() == graph);
    box.dispatch_event(move);
    check_true(doc->has_preview());
    double x = 0.0, y = 0.0;
    check_true(doc->preview_position("group@inner", x, y));
    check_equal(x, 94.0); check_equal(y, 78.0);
    check_equal(doc->snapshot().revision, revision);
    box.dispatch_event(up);
    check_true(up.handled);
    check_null(box.capturing_element());
    check_false(doc->has_preview());
    check_equal(doc->snapshot().revision, revision + 1);
    check_equal(group_by_id(*doc, "inner")->x, 44.0);
    check_equal(group_by_id(*doc, "middle")->x, 30.0);
    check_equal(group_by_id(*doc, "outer")->x, 20.0);
    check_equal(node_by_id(*doc, "a")->x, 104.0);
    check_equal(node_by_id(*doc, "b")->x, 194.0);
    check_equal(node_by_id(*doc, "c")->x, 340.0);

    auto collapse_down = gUIkits::Event::mouse_down(110, 80);
    auto collapse_up = gUIkits::Event::mouse_up(110, 80);
    box.dispatch_event(collapse_down);
    box.dispatch_event(collapse_up);
    check_true(collapse_up.handled);
    check_true(group_by_id(*doc, "inner")->collapsed);
    GraphEditSnapshot visible;
    check_true(static_cast<bool>(doc->visible_snapshot(visible)));
    check_equal(visible.edges.size(), 2U);
    bool has_proxy = false;
    for (auto *child : graph->children()) {
      auto *part = static_cast<gUIkits::Element *>(child);
      const auto *name = part->attribute("part");
      if (name && *name == "node:group@inner" &&
          part->attribute("aria-hidden") &&
          *part->attribute("aria-hidden") == "false")
        has_proxy = true;
    }
    check_true(has_proxy);

    auto outer_down = gUIkits::Event::mouse_down(36, 28);
    auto outer_up = gUIkits::Event::mouse_up(36, 28);
    box.dispatch_event(outer_down);
    box.dispatch_event(outer_up);
    check_true(outer_up.handled);
    check_true(group_by_id(*doc, "outer")->collapsed);
    check_false(doc->group_is_visible("inner"));
    check_false(doc->group_is_visible("middle"));
    check_equal(doc->snapshot().routes.size(), 1U);
    check_equal(doc->undo_count(), 3U);
    check_true(static_cast<bool>(doc->undo()));
    check_false(group_by_id(*doc, "outer")->collapsed);
    check_true(static_cast<bool>(doc->undo()));
    check_false(group_by_id(*doc, "inner")->collapsed);
    check_true(static_cast<bool>(doc->undo()));
    check_equal(node_by_id(*doc, "a")->x, 80.0);
    check_equal(group_by_id(*doc, "inner")->x, 20.0);
  }
}

// M2d: sibling group crossing and a real file-backed, versioned logical
// document round-trip, reusing original ChartUiTest and native GraphOrthogonal.
namespace {
GraphEditSnapshot sibling_group_fixture() {
  GraphEditSnapshot data;
  data.nodes = {{"left", 80, 95, 80, 50, false},
                {"right", 370, 95, 80, 50, false},
                {"outside", 800, 95, 80, 50, false}};
  data.ports = {
      {"left-out", "left", gl::Side::East, 80, 25, true},
      {"right-in", "right", gl::Side::West, 0, 25, false},
      {"right-out", "right", gl::Side::East, 80, 25, true},
      {"outside-in", "outside", gl::Side::West, 0, 25, false}};
  data.edges = {{"left-right", "left-out", "right-in"},
                {"right-outside", "right-out", "outside-in"}};

  charts::ui::GraphEditGroup root;
  root.id = "root";
  root.x = 20; root.y = 20; root.width = 680; root.height = 270;
  root.proxy_ports.push_back(
      {"root-out", "right-out", gl::Side::East, 680, 100});
  charts::ui::GraphEditGroup left;
  left.id = "left-group";
  left.parent_group_id = "root";
  left.x = 20; left.y = 45; left.width = 180; left.height = 120;
  left.member_node_ids = {"left"};
  left.proxy_ports.push_back(
      {"left-group-out", "left-out", gl::Side::East, 180, 50});
  charts::ui::GraphEditGroup right;
  right.id = "right-group";
  right.parent_group_id = "root";
  right.x = 320; right.y = 45; right.width = 160; right.height = 120;
  right.member_node_ids = {"right"};
  right.proxy_ports.push_back(
      {"right-group-in", "right-in", gl::Side::West, 0, 55});
  right.proxy_ports.push_back(
      {"right-group-out", "right-out", gl::Side::East, 160, 55});
  data.groups = {root, left, right};
  return data;
}
} // namespace

// M2e: real linked Box/WidgetRegistry after the original XML mount.
// The only mutable semantic Element arena is the original Box; repeated
// NodeId/PortId/GroupId insert/delete must not grow it indefinitely.
// M2f: actual editor-native Node/Port topology transactions. JSON document
// replacement from M2d remains an import operation and intentionally clears
// history; these mutations preserve the SAME GraphEditDocument Undo/Redo.
// M2h: nested Ungroup is a single application-owned graph edit, not a
// document reimport. The canonical gLayout still validates the same
// original topology and measured named boundaries before Undo publication.
// M2i: multi-node selection is view-local only; GroupId authoring edits the
// ONE logical GraphEditDocument and never infers a hidden route proxy.
// M2j: all group boundary locations and original PortIds are explicitly
// measured and selected. No nearest-node/edge inference is permitted.
// M2k: rubber-band selection changes only the linked Widget's stable
// original-NodeId selection; there is no second Element tree, route worker
// publication or implicit document Undo step while dragging a rectangle.
spec("GraphCanvas M2k owner-captured marquee selection") {
  it("selects both original nodes on real Box drag then creates one measured Group") {
    auto doc = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(doc->initialize(example())));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(registry, doc)));
    const auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"GraphMarquee\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    check_true(static_cast<bool>(gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry)));
    auto *root = box.get_by_id("root");
    auto *graph = box.get_by_id("graph");
    if (!root || !graph) return;
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    box.update();
    // The standalone TinyTest has no editor.css; restoring the real host
    // extent AFTER layout makes the empty canvas area a real Box hit target.
    // Node semantic children alone are not evidence of host hit-testing.
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    const auto rev = doc->snapshot().revision;
    const auto original_count = box.owned_element_count();
    gUIkits::Element *alpha = nullptr, *beta = nullptr;
    for (auto *raw : graph->children()) {
      auto *part = static_cast<gUIkits::Element *>(raw);
      const auto *name = part->attribute("part");
      if (name && *name == "node:alpha") alpha = part;
      if (name && *name == "node:beta") beta = part;
    }
    check_not_null(alpha); check_not_null(beta);
    if (!alpha || !beta) return;

    // Both mouse endpoints are on empty canvas. Reverse y/x ordering tests
    // the normalized selection bounds, and the native Box holds capture.
    auto down = gUIkits::Event::mouse_down(20, 125);
    box.dispatch_event(down);
    check_true(down.handled);
    check(box.capturing_element() == graph);
    auto move = gUIkits::Event::mouse_move(600, 20);
    box.dispatch_event(move);
    check_true(move.handled);
    check_equal(doc->snapshot().revision, rev);
    check_equal(doc->undo_count(), 0U);
    gUIkits::RenderCommandList drawing(gUIkits::graphics::RendererCapabilities{});
    auto *canvas = static_cast<gUIkits::NativeCanvasWidget *>(graph->widget);
    check_not_null(canvas);
    if (!canvas) return;
    canvas->emit_render_commands(*graph, drawing);
    check_true(drawing.commands().size() > 6U); // actual rubber-band frame
    auto up = gUIkits::Event::mouse_up(600, 20);
    box.dispatch_event(up);
    check_true(up.handled);
    check_null(box.capturing_element());
    box.update();
    // The standalone TinyTest has no editor.css; restoring the real host
    // extent AFTER layout makes the empty canvas area a real Box hit target.
    // Node semantic children alone are not evidence of host hit-testing.
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    check_equal(*alpha->attribute("data-selected"), "true");
    check_equal(*beta->attribute("data-selected"), "true");
    check_equal(doc->snapshot().revision, rev);
    check_equal(doc->undo_count(), 0U);
    check_equal(box.owned_element_count(), original_count);

    auto create = gUIkits::Event::key_down(
        gUIkits::KeyCode::G, static_cast<int>(gUIkits::KeyMod::Control));
    box.dispatch_event(create);
    check_true(create.handled);
    box.update();
    // The standalone TinyTest has no editor.css; restoring the real host
    // extent AFTER layout makes the empty canvas area a real Box hit target.
    // Node semantic children alone are not evidence of host hit-testing.
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    check_equal(doc->snapshot().groups.size(), 1U);
    check_equal(doc->undo_count(), 1U);
    check_equal(doc->snapshot().edges.size(), 1U);
    check_equal(doc->snapshot().routes.size(), 1U);
    check_equal(graph->child_count(), 5U);
    check_equal(box.owned_element_count(), original_count + 1U);
    check(alpha->parent_elem() == graph);
    check(beta->parent_elem() == graph);
    const auto &group = doc->snapshot().groups[0];
    check_equal(group.x, 39.0);
    check_equal(group.y, 20.0);
    check_equal(group.width, 537.0);
    check_equal(group.height, 104.0);
    check_equal(group.member_node_ids.size(), 2U);
    check_equal(group.proxy_ports.size(), 0U);

    auto ungroup = gUIkits::Event::key_down(
        gUIkits::KeyCode::G, static_cast<int>(gUIkits::KeyMod::Control) |
                            static_cast<int>(gUIkits::KeyMod::Shift));
    box.dispatch_event(ungroup);
    check_true(ungroup.handled);
    box.update();
    // The standalone TinyTest has no editor.css; restoring the real host
    // extent AFTER layout makes the empty canvas area a real Box hit target.
    // Node semantic children alone are not evidence of host hit-testing.
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    check_equal(doc->snapshot().groups.size(), 0U);
    check_equal(graph->child_count(), 4U);
    check_equal(box.owned_element_count(), original_count);
    check(alpha->parent_elem() == graph);
    check(beta->parent_elem() == graph);
  }

  it("adds Shift+drag candidates and distinguishes a blank click from Escape") {
    auto doc = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(doc->initialize(example(false))));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(registry, doc)));
    auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"GraphMarqueeAdditive\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    check_true(static_cast<bool>(gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry)));
    auto *root = box.get_by_id("root");
    auto *graph = box.get_by_id("graph");
    if (!root || !graph) return;
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    box.update();
    // The standalone TinyTest has no editor.css; restoring the real host
    // extent AFTER layout makes the empty canvas area a real Box hit target.
    // Node semantic children alone are not evidence of host hit-testing.
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    gUIkits::Element *alpha = nullptr, *beta = nullptr;
    for (auto *raw : graph->children()) {
      auto *part = static_cast<gUIkits::Element *>(raw);
      const auto *name = part->attribute("part");
      if (name && *name == "node:alpha") alpha = part;
      if (name && *name == "node:beta") beta = part;
    }
    if (!alpha || !beta) return;

    auto down = gUIkits::Event::mouse_down(85, 56);
    auto up = gUIkits::Event::mouse_up(85, 56);
    box.dispatch_event(down);
    box.dispatch_event(up);
    box.update();
    // The standalone TinyTest has no editor.css; restoring the real host
    // extent AFTER layout makes the empty canvas area a real Box hit target.
    // Node semantic children alone are not evidence of host hit-testing.
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    check_equal(*alpha->attribute("data-selected"), "true");
    check_equal(*beta->attribute("data-selected"), "false");

    down = gUIkits::Event::mouse_down(425, 125);
    down.mods = static_cast<int>(gUIkits::KeyMod::Shift);
    auto move = gUIkits::Event::mouse_move(580, 20);
    move.mods = down.mods;
    up = gUIkits::Event::mouse_up(580, 20);
    up.mods = down.mods;
    box.dispatch_event(down);
    box.dispatch_event(move);
    box.dispatch_event(up);
    box.update();
    // The standalone TinyTest has no editor.css; restoring the real host
    // extent AFTER layout makes the empty canvas area a real Box hit target.
    // Node semantic children alone are not evidence of host hit-testing.
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    check_true(up.handled);
    check_null(box.capturing_element());
    check_equal(*alpha->attribute("data-selected"), "true");
    check_equal(*beta->attribute("data-selected"), "true");
    check_equal(doc->undo_count(), 0U);

    // Shift+blank subthreshold click must retain both, whereas ordinary
    // blank click clears only the Widget selection after the MouseUp.
    down = gUIkits::Event::mouse_down(700, 130);
    down.mods = static_cast<int>(gUIkits::KeyMod::Shift);
    up = gUIkits::Event::mouse_up(700, 130);
    up.mods = down.mods;
    box.dispatch_event(down); box.dispatch_event(up); box.update();
    check_equal(*alpha->attribute("data-selected"), "true");
    check_equal(*beta->attribute("data-selected"), "true");

    down = gUIkits::Event::mouse_down(700, 130);
    move = gUIkits::Event::mouse_move(20, 16);
    box.dispatch_event(down); box.dispatch_event(move);
    check(box.capturing_element() == graph);
    auto cancel = gUIkits::Event::key_down(gUIkits::KeyCode::Escape);
    box.dispatch_event(cancel);
    check_true(cancel.handled);
    check_null(box.capturing_element());
    box.update();
    // The standalone TinyTest has no editor.css; restoring the real host
    // extent AFTER layout makes the empty canvas area a real Box hit target.
    // Node semantic children alone are not evidence of host hit-testing.
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    check_equal(*alpha->attribute("data-selected"), "true");
    check_equal(*beta->attribute("data-selected"), "true");
    check_equal(doc->undo_count(), 0U);

    down = gUIkits::Event::mouse_down(700, 130);
    up = gUIkits::Event::mouse_up(700, 130);
    box.dispatch_event(down); box.dispatch_event(up); box.update();
    check_equal(*alpha->attribute("data-selected"), "false");
    check_equal(*beta->attribute("data-selected"), "false");
    check_equal(doc->undo_count(), 0U);
    check_equal(doc->snapshot().revision, std::uint64_t{1});
  }

  it("ignores collapsed group proxies as original-node marquee members") {
    auto fixture = example();
    charts::ui::GraphEditGroup collapsed;
    collapsed.id = "all";
    collapsed.x = 39; collapsed.y = 20;
    collapsed.width = 537; collapsed.height = 104;
    collapsed.member_node_ids = {"alpha", "beta"};
    collapsed.collapsed = true; // Original edge is completely internal.
    fixture.groups.push_back(std::move(collapsed));
    auto doc = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(doc->initialize(std::move(fixture))));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(registry, doc)));
    auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"CollapsedMarquee\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    check_true(static_cast<bool>(gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry)));
    auto *root = box.get_by_id("root");
    auto *graph = box.get_by_id("graph");
    if (!root || !graph) return;
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    box.update();
    // The standalone TinyTest has no editor.css; restoring the real host
    // extent AFTER layout makes the empty canvas area a real Box hit target.
    // Node semantic children alone are not evidence of host hit-testing.
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    GraphEditSnapshot visible;
    check_true(static_cast<bool>(doc->visible_snapshot(visible)));
    check_equal(visible.nodes.size(), 1U);
    check_equal(visible.nodes[0].id, "group@all");
    const auto before = doc->snapshot().revision;
    const auto prior_count = box.owned_element_count();

    auto down = gUIkits::Event::mouse_down(20, 150);
    auto move = gUIkits::Event::mouse_move(600, 10);
    auto up = gUIkits::Event::mouse_up(600, 10);
    box.dispatch_event(down);
    check_true(down.handled);
    check(box.capturing_element() == graph);
    box.dispatch_event(move);
    check_true(move.handled);
    box.dispatch_event(up);
    check_true(up.handled);
    check_null(box.capturing_element());
    box.update();
    // The standalone TinyTest has no editor.css; restoring the real host
    // extent AFTER layout makes the empty canvas area a real Box hit target.
    // Node semantic children alone are not evidence of host hit-testing.
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    check_null(box.capturing_element());
    for (auto *raw : graph->children()) {
      auto *part = static_cast<gUIkits::Element *>(raw);
      const auto *key = part->attribute("part");
      if (key && (*key == "node:alpha" || *key == "node:beta"))
        check_equal(*part->attribute("data-selected"), "false");
    }
    auto create = gUIkits::Event::key_down(
        gUIkits::KeyCode::G, static_cast<int>(gUIkits::KeyMod::Control));
    box.dispatch_event(create);
    check_false(create.handled);
    check_equal(doc->snapshot().revision, before);
    check_equal(doc->snapshot().groups.size(), 1U);
    check_equal(doc->undo_count(), 0U);
    check_equal(box.owned_element_count(), prior_count);
  }
}

spec("GraphCanvas M2j explicit measured group boundary port editing") {
  it("authors a nested external port before collapsing a selected child group") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(nested_group_fixture())));
    check_true(static_cast<bool>(
        doc.group_nodes("pair", {"a", "b"}, 8.0)));
    const auto before = doc.snapshot();
    const auto missing = doc.set_group_collapsed("pair", true);
    check_false(static_cast<bool>(missing));
    check(missing.error == GraphEditError::InvalidInput);
    check_equal(doc.snapshot().revision, before.revision);
    check_equal(doc.undo_count(), 1U);

    const charts::ui::GraphEditGroupProxyPort authored{
        "pair-out", "b-out", gl::Side::East, 154.0, 26.0};
    auto status = doc.upsert_group_boundary_port("pair", authored);
    check_true(static_cast<bool>(status));
    if (!status) return;
    check_equal(doc.undo_count(), 2U);
    const auto *pair = group_by_id(doc, "pair");
    check_not_null(pair);
    if (!pair) return;
    check_equal(pair->proxy_ports.size(), 1U);
    check_equal(pair->proxy_ports[0].id, "pair-out");
    check_equal(pair->proxy_ports[0].original_port_id, "b-out");
    const auto rev = doc.snapshot().revision;
    status = doc.set_group_boundary_ports("pair", {authored});
    check_true(static_cast<bool>(status));
    check_equal(doc.snapshot().revision, rev); // identical measured schema
    check_equal(doc.undo_count(), 2U);

    check_true(static_cast<bool>(doc.set_group_collapsed("pair", true)));
    GraphEditSnapshot view;
    check_true(static_cast<bool>(doc.visible_snapshot(view)));
    check_equal(view.edges.size(), 2U); // ab internal; bc and cd external
    check_equal(view.edges[0].id, "bc");
    check_equal(view.edges[0].source_port, "pair-out");
    check_equal(view.edges[0].target_port, "c-in");
    check_equal(doc.snapshot().edges.size(), 3U);
    check_equal(doc.snapshot().edges[1].source_port, "b-out");
    check_equal(doc.snapshot().routes.size(), 2U);
    check_within(doc.snapshot().routes[0].points.front().x, 226.0, 1e-6);
    check_within(doc.snapshot().routes[0].points.front().y, 113.0, 1e-6);

    check_true(static_cast<bool>(doc.undo())); // Expand group.
    check_true(static_cast<bool>(doc.undo())); // Retire binding.
    check_equal(group_by_id(doc, "pair")->proxy_ports.size(), 0U);
    check_equal(doc.snapshot().routes.size(), 3U);
    check_true(static_cast<bool>(doc.redo())); // Restore same PortId.
    check_equal(group_by_id(doc, "pair")->proxy_ports[0].id, "pair-out");
    check_true(static_cast<bool>(doc.redo())); // Collapse again.
    check_equal(doc.snapshot().routes.size(), 2U);
  }

  it("refuses removing a binding while a collapsed crossing depends on it") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(sibling_group_fixture())));
    const auto original = doc.snapshot();
    check_true(static_cast<bool>(
        doc.set_group_collapsed("left-group", true)));
    const auto collapsed = doc.snapshot();
    auto status = doc.remove_group_boundary_port(
        "left-group", "left-group-out");
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::InvalidInput);
    check_equal(doc.snapshot().revision, collapsed.revision);
    check_equal(doc.snapshot().routes.size(), collapsed.routes.size());
    check_equal(doc.undo_count(), 1U);
    check_true(route_points_identical(
        doc.snapshot().routes.front(), collapsed.routes.front()));

    check_true(static_cast<bool>(doc.undo()));
    status = doc.remove_group_boundary_port(
        "left-group", "left-group-out");
    check_true(static_cast<bool>(status));
    check_equal(group_by_id(doc, "left-group")->proxy_ports.size(), 0U);
    const auto revision = doc.snapshot().revision;
    status = doc.set_group_collapsed("left-group", true);
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::InvalidInput);
    check_equal(doc.snapshot().revision, revision);
    check_true(static_cast<bool>(doc.undo()));
    check_equal(group_by_id(doc, "left-group")->proxy_ports.size(), 1U);
    check_equal(doc.snapshot().routes.size(), original.routes.size());
  }

  it("rejects a wrong original PortId, wrong measured side, rename and duplicate IDs") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(sibling_group_fixture())));
    const auto original = doc.snapshot();
    auto status = doc.upsert_group_boundary_port(
        "left-group", {"wrong", "outside-in", gl::Side::East, 180.0, 50.0});
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::InvalidInput);
    status = doc.upsert_group_boundary_port(
        "left-group", {"left-group-out", "left-out", gl::Side::West, 180.0, 50.0});
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::InvalidGeometry);
    status = doc.upsert_group_boundary_port(
        "left-group", {"renamed", "left-out", gl::Side::East, 180.0, 50.0});
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::InvalidInput);
    status = doc.set_group_boundary_ports(
        "left-group",
        {{"dup", "left-out", gl::Side::East, 180.0, 50.0},
         {"dup", "left-out", gl::Side::East, 180.0, 58.0}});
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::InvalidInput);
    status = doc.set_group_boundary_ports("missing", {});
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::MissingGroup);
    status = doc.remove_group_boundary_port("left-group", "unknown");
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::InvalidInput);
    check_equal(doc.snapshot().revision, original.revision);
    check_equal(doc.undo_count(), 0U);
    for (std::size_t i = 0; i < original.routes.size(); ++i)
      check_true(route_points_identical(
          doc.snapshot().routes[i], original.routes[i]));

    check_true(static_cast<bool>(doc.begin_move("left")));
    status = doc.upsert_group_boundary_port(
        "left-group", {"left-group-out", "left-out",
                        gl::Side::East, 180.0, 60.0});
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::Busy);
    doc.cancel_move();
  }

  it("uses real Ctrl+Alt port-to-group-border capture and preserves PortIds") {
    auto data = example();
    charts::ui::GraphEditGroup group;
    group.id = "pack";
    group.x = 40.0; group.y = 24.0;
    group.width = 170.0; group.height = 130.0;
    group.member_node_ids = {"alpha"};
    // Crossing output has NO inferred group port at mount.
    data.groups.push_back(group);
    auto doc = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(doc->initialize(std::move(data))));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(registry, doc)));
    const auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"GraphBoundaryAuthor\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    check_true(static_cast<bool>(gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry)));
    auto *root = box.get_by_id("root");
    auto *graph = box.get_by_id("graph");
    check_not_null(root); check_not_null(graph);
    if (!root || !graph) return;
    root->set_layout_bounds(0, 0, 832, 180);
    graph->set_layout_bounds(0, 0, 832, 180);
    box.update();
    check_equal(graph->child_count(), 5U);
    const auto baseline_owned = box.owned_element_count();
    const auto baseline_revision = doc->snapshot().revision;

    // Click the group header: missing b-out-style crossing mapping keeps
    // it expanded and selected. This is a rejected, history-free collapse.
    auto header_down = gUIkits::Event::mouse_down(60, 30);
    auto header_up = gUIkits::Event::mouse_up(60, 30);
    box.dispatch_event(header_down);
    box.dispatch_event(header_up);
    check_true(header_up.handled);
    check_equal(doc->snapshot().revision, baseline_revision);
    check_false(group_by_id(*doc, "pack")->collapsed);
    check_equal(doc->undo_count(), 0U);

    const int mods = static_cast<int>(gUIkits::KeyMod::Control) |
                     static_cast<int>(gUIkits::KeyMod::Alt);
    auto start = gUIkits::Event::mouse_down(180, 72);
    start.mods = mods;
    box.dispatch_event(start);
    check_true(start.handled);
    check(box.capturing_element() == graph);
    auto move = gUIkits::Event::mouse_move(210, 72);
    move.mods = mods;
    box.dispatch_event(move);
    auto release = gUIkits::Event::mouse_up(210, 72);
    release.mods = mods;
    box.dispatch_event(release);
    check_true(release.handled);
    check_null(box.capturing_element());
    const auto *edited = group_by_id(*doc, "pack");
    check_not_null(edited);
    if (!edited) return;
    check_equal(edited->proxy_ports.size(), 1U);
    check_equal(edited->proxy_ports[0].original_port_id, "source");
    check(edited->proxy_ports[0].side == gl::Side::East);
    check_equal(edited->proxy_ports[0].local_x, 170.0);
    check_equal(edited->proxy_ports[0].local_y, 48.0);
    check_equal(doc->undo_count(), 1U);
    check_equal(doc->snapshot().edges[0].source_port, "source");
    box.update();
    check_equal(graph->child_count(), 6U);
    check_equal(box.owned_element_count(), baseline_owned + 1U);

    // Rejected interior release must not silently guess the nearest side.
    const auto bound_revision = doc->snapshot().revision;
    start = gUIkits::Event::mouse_down(180, 72);
    start.mods = mods;
    box.dispatch_event(start);
    release = gUIkits::Event::mouse_up(150, 72);
    release.mods = mods;
    box.dispatch_event(release);
    check_equal(doc->snapshot().revision, bound_revision);
    check_equal(group_by_id(*doc, "pack")->proxy_ports[0].local_x, 170.0);

    header_down = gUIkits::Event::mouse_down(60, 30);
    header_up = gUIkits::Event::mouse_up(60, 30);
    box.dispatch_event(header_down);
    box.dispatch_event(header_up);
    check_true(group_by_id(*doc, "pack")->collapsed);
    GraphEditSnapshot visible;
    check_true(static_cast<bool>(doc->visible_snapshot(visible)));
    check_equal(visible.edges.size(), 1U);
    check_equal(visible.edges[0].source_port,
                group_by_id(*doc, "pack")->proxy_ports[0].id);
    check_equal(doc->snapshot().edges[0].source_port, "source");
    check_within(doc->snapshot().routes[0].points.front().x, 210.0, 1e-6);
    check_true(static_cast<bool>(doc->undo())); // Expand.
    check_true(static_cast<bool>(doc->undo())); // Remove measured binding.
    check_equal(group_by_id(*doc, "pack")->proxy_ports.size(), 0U);
    box.update();
    check_equal(graph->child_count(), 5U);
    check_true(static_cast<bool>(doc->redo()));
    check_equal(group_by_id(*doc, "pack")->proxy_ports.size(), 1U);
  }
}

spec("GraphCanvas M2i measured multi-selection group authoring") {
  it("groups two original leaves as one native Undo transaction") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(example())));
    const auto baseline = doc.snapshot();
    check_equal(baseline.groups.size(), 0U);
    check_equal(baseline.nodes.size(), 2U);
    check_equal(baseline.edges.size(), 1U);
    const auto grouped = doc.group_nodes("my-group", {"beta", "alpha"});
    check_true(static_cast<bool>(grouped));
    if (!grouped) return;
    check_equal(doc.undo_count(), 1U);
    check_equal(doc.snapshot().revision, baseline.revision + 1);
    check_equal(doc.snapshot().groups.size(), 1U);
    const auto *group = group_by_id(doc, "my-group");
    check_not_null(group);
    if (!group) return;
    check_equal(group->x, 39.0);
    check_equal(group->y, 20.0);
    check_equal(group->width, 537.0);
    check_equal(group->height, 104.0);
    check_equal(group->parent_group_id, "");
    check_false(group->collapsed);
    check_equal(group->member_node_ids.size(), 2U);
    check_equal(group->member_node_ids[0], "alpha");
    check_equal(group->member_node_ids[1], "beta");
    check_equal(group->proxy_ports.size(), 0U); // No inferred boundary ports
    check_equal(doc.snapshot().nodes.size(), baseline.nodes.size());
    check_equal(doc.snapshot().ports.size(), baseline.ports.size());
    check_equal(doc.snapshot().edges.size(), baseline.edges.size());
    check_equal(doc.snapshot().routes.size(), baseline.routes.size());
    check_equal(doc.snapshot().edges.front().source_port, "source");
    check_equal(node_by_id(doc, "alpha")->x, 55.0);
    check_equal(node_by_id(doc, "beta")->x, 440.0);
    check_true(route_points_identical(
        doc.snapshot().routes[0], baseline.routes[0]));

    // The original edge is internal, so this particular measured group can
    // collapse safely even with zero boundary bindings. Original IDs remain.
    check_true(static_cast<bool>(doc.set_group_collapsed("my-group", true)));
    GraphEditSnapshot visible;
    check_true(static_cast<bool>(doc.visible_snapshot(visible)));
    check_equal(visible.nodes.size(), 1U);
    check_equal(visible.edges.size(), 0U);
    check_equal(doc.snapshot().edges.size(), 1U);
    check_true(static_cast<bool>(doc.undo()));
    check_false(group_by_id(doc, "my-group")->collapsed);
    check_true(static_cast<bool>(doc.undo()));
    check_equal(doc.snapshot().groups.size(), 0U);
    check_equal(doc.snapshot().routes.size(), baseline.routes.size());
    check_true(route_points_identical(
        doc.snapshot().routes[0], baseline.routes[0]));
    check_equal(doc.undo_count(), 0U);
    check_true(static_cast<bool>(doc.redo()));
    check_equal(doc.snapshot().groups.size(), 1U);
    check_equal(group_by_id(doc, "my-group")->member_node_ids.size(), 2U);
    check_true(static_cast<bool>(doc.redo()));
    check_true(group_by_id(doc, "my-group")->collapsed);
  }

  it("creates a nested group from directly owned leaves without moving geometry") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(nested_group_fixture())));
    const auto original = doc.snapshot();
    const auto grouped = doc.group_nodes("pair", {"b", "a"}, 8.0);
    check_true(static_cast<bool>(grouped));
    if (!grouped) return;
    const auto *pair = group_by_id(doc, "pair");
    check_not_null(pair);
    if (!pair) return;
    check_equal(pair->parent_group_id, "inner");
    check_equal(pair->x, 2.0);
    check_equal(pair->y, 17.0);
    check_equal(pair->width, 154.0);
    check_equal(pair->height, 52.0);
    check_equal(group_by_id(doc, "inner")->member_node_ids.size(), 0U);
    check_equal(group_by_id(doc, "inner")->proxy_ports.size(), 1U);
    check_equal(group_by_id(doc, "inner")->proxy_ports[0].original_port_id, "b-out");
    charts::ui::GraphEditNode world;
    check_true(static_cast<bool>(doc.group_world_rect("pair", world)));
    check_equal(world.x, 72.0);
    check_equal(world.y, 87.0);
    check_equal(node_by_id(doc, "a")->x, 80.0);
    check_equal(node_by_id(doc, "b")->x, 170.0);
    check_equal(doc.snapshot().routes.size(), original.routes.size());
    for (std::size_t i = 0; i < original.routes.size(); ++i)
      check_true(route_points_identical(
          doc.snapshot().routes[i], original.routes[i]));
    // bc crosses the new group boundary. A collapse WITHOUT authored
    // measured b-out boundary MUST fail rather than guessing a port.
    const auto rejected = doc.set_group_collapsed("pair", true);
    check_false(static_cast<bool>(rejected));
    check(rejected.error == GraphEditError::InvalidInput);
    check_equal(doc.undo_count(), 1U);
    check_equal(doc.snapshot().revision, original.revision + 1);
    check_false(group_by_id(doc, "pair")->collapsed);
    check_true(static_cast<bool>(doc.undo()));
    check_null(group_by_id(doc, "pair"));
    check_equal(group_by_id(doc, "inner")->member_node_ids.size(), 2U);
    check_equal(doc.snapshot().routes.size(), original.routes.size());
  }

  it("rejects mixed original parent ownership, duplicate selection and overflow") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(nested_group_fixture())));
    const auto baseline = doc.snapshot();
    auto status = doc.group_nodes("mixed", {"a", "c"});
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::InvalidInput);
    status = doc.group_nodes("duplicates", {"a", "a"});
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::InvalidInput);
    status = doc.group_nodes("missing", {"a", "phantom"});
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::MissingNode);
    status = doc.group_nodes("single", {"a"});
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::InvalidInput);
    status = doc.group_nodes("bad", {"a", "b"}, -1.0);
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::InvalidGeometry);
    status = doc.group_nodes("bad", {"a", "b"},
                             std::numeric_limits<double>::infinity());
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::InvalidGeometry);
    check_equal(doc.snapshot().revision, baseline.revision);
    check_equal(doc.snapshot().groups.size(), baseline.groups.size());
    check_equal(doc.undo_count(), 0U);
    for (std::size_t i = 0; i < baseline.routes.size(); ++i)
      check_true(route_points_identical(
          doc.snapshot().routes[i], baseline.routes[i]));

    check_true(static_cast<bool>(doc.begin_move("a")));
    status = doc.group_nodes("busy", {"a", "b"});
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::Busy);
    doc.cancel_move();
    check_true(static_cast<bool>(doc.set_group_collapsed("inner", true)));
    const auto revision = doc.snapshot().revision;
    status = doc.group_nodes("hidden", {"a", "b"});
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::InvalidInput);
    check_equal(doc.snapshot().revision, revision);
  }

  it("uses true Shift-click on two mounted original nodes and Ctrl+G / Ungroup") {
    auto doc = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(doc->initialize(example())));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(registry, doc)));
    auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"GraphMultiSelect\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    check_true(static_cast<bool>(gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry)));
    auto *root = box.get_by_id("root");
    auto *graph = box.get_by_id("graph");
    check_not_null(root); check_not_null(graph);
    if (!root || !graph) return;
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    box.update();
    const auto baseline_owned = box.owned_element_count();
    const auto baseline_revision = doc->snapshot().revision;
    gUIkits::Element *stable_alpha = nullptr;
    for (auto *raw : graph->children()) {
      auto *part = static_cast<gUIkits::Element *>(raw);
      const auto *name = part->attribute("part");
      if (name && *name == "node:alpha") stable_alpha = part;
    }
    check_not_null(stable_alpha);
    if (!stable_alpha) return;

    auto down = gUIkits::Event::mouse_down(85, 56);
    auto up = gUIkits::Event::mouse_up(85, 56);
    box.dispatch_event(down);
    box.dispatch_event(up);
    check_true(up.handled);
    auto shifted = gUIkits::Event::mouse_down(480, 56);
    shifted.mods = static_cast<int>(gUIkits::KeyMod::Shift);
    auto shift_up = gUIkits::Event::mouse_up(480, 56);
    shift_up.mods = shifted.mods;
    box.dispatch_event(shifted);
    box.dispatch_event(shift_up); // Release the real Box active-pointer lease.
    box.update();
    check_true(shifted.handled);
    check_null(box.capturing_element());
    check_equal(*stable_alpha->attribute("data-selected"), "true");
    check_equal(doc->snapshot().revision, baseline_revision);
    auto *beta_part = static_cast<gUIkits::Element *>(graph->children()[1]);
    check_equal(*beta_part->attribute("data-selected"), "true");

    auto create = gUIkits::Event::key_down(
        gUIkits::KeyCode::G, static_cast<int>(gUIkits::KeyMod::Control));
    box.dispatch_event(create);
    check_true(create.handled);
    box.update();
    check_equal(doc->snapshot().groups.size(), 1U);
    check_equal(doc->undo_count(), 1U);
    check_equal(doc->snapshot().nodes.size(), 2U);
    check_equal(doc->snapshot().edges.size(), 1U);
    check_equal(graph->child_count(), 5U);
    check_equal(box.owned_element_count(), baseline_owned + 1U);
    check(stable_alpha->parent_elem() == graph);
    check_equal(*stable_alpha->attribute("data-selected"), "false");
    const auto group_id = doc->snapshot().groups[0].id;
    check_equal(group_id, "selection-" + std::to_string(baseline_revision));
    check_equal(doc->snapshot().groups[0].member_node_ids.size(), 2U);
    check_equal(doc->snapshot().groups[0].proxy_ports.size(), 0U);

    auto ungroup = gUIkits::Event::key_down(
        gUIkits::KeyCode::G,
        static_cast<int>(gUIkits::KeyMod::Control) |
        static_cast<int>(gUIkits::KeyMod::Shift));
    box.dispatch_event(ungroup);
    check_true(ungroup.handled);
    box.update();
    check_equal(doc->snapshot().groups.size(), 0U);
    check_equal(doc->undo_count(), 2U);
    check_equal(graph->child_count(), 4U);
    check_equal(box.owned_element_count(), baseline_owned);
    check(stable_alpha->parent_elem() == graph);

    auto undo = gUIkits::Event::key_down(
        gUIkits::KeyCode::Z, static_cast<int>(gUIkits::KeyMod::Control));
    box.dispatch_event(undo);
    box.update();
    check_true(undo.handled);
    check_equal(doc->snapshot().groups.size(), 1U);
    check_equal(graph->child_count(), 5U);
    auto redo = gUIkits::Event::key_down(
        gUIkits::KeyCode::Y, static_cast<int>(gUIkits::KeyMod::Control));
    box.dispatch_event(redo);
    box.update();
    check_true(redo.handled);
    check_equal(doc->snapshot().groups.size(), 0U);
    check_equal(graph->child_count(), 4U);
    check(stable_alpha->parent_elem() == graph);
  }
}

spec("GraphCanvas M2h nested Ungroup preserves world transforms and history") {
  it("reparents a middle group to its grandparent without moving a leaf") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(nested_group_fixture())));
    const auto original = doc.snapshot();
    charts::ui::GraphEditNode inner_before;
    check_true(static_cast<bool>(doc.group_world_rect("inner", inner_before)));
    check_equal(inner_before.x, 70.0);
    check_equal(inner_before.y, 70.0);
    check_equal(doc.undo_count(), 0U);

    check_true(static_cast<bool>(doc.remove_group("middle")));
    check_equal(doc.snapshot().revision, original.revision + 1);
    check_equal(doc.undo_count(), 1U);
    check_equal(doc.snapshot().groups.size(), 2U);
    check_null(group_by_id(doc, "middle"));
    const auto *inner = group_by_id(doc, "inner");
    const auto *outer = group_by_id(doc, "outer");
    check_not_null(inner); check_not_null(outer);
    if (!inner || !outer) return;
    check_equal(inner->parent_group_id, "outer");
    check_equal(inner->x, 50.0);
    check_equal(inner->y, 50.0);
    check_equal(outer->x, 20.0);
    check_equal(outer->member_node_ids[0], "c");
    charts::ui::GraphEditNode after;
    check_true(static_cast<bool>(doc.group_world_rect("inner", after)));
    check_equal(after.x, inner_before.x);
    check_equal(after.y, inner_before.y);
    check_equal(node_by_id(doc, "a")->x, 80.0);
    check_equal(node_by_id(doc, "c")->x, 340.0);
    check_equal(doc.snapshot().nodes.size(), original.nodes.size());
    check_equal(doc.snapshot().ports.size(), original.ports.size());
    check_equal(doc.snapshot().edges.size(), original.edges.size());
    check_equal(doc.snapshot().routes.size(), original.routes.size());
    for (std::size_t i = 0; i < original.routes.size(); ++i)
      check_true(route_points_identical(
          doc.snapshot().routes[i], original.routes[i]));

    std::string json;
    check_true(static_cast<bool>(doc.save_json(json)));
    GraphEditDocument imported;
    check_true(static_cast<bool>(imported.load_json(json)));
    check_null(group_by_id(imported, "middle"));
    check_equal(group_by_id(imported, "inner")->parent_group_id, "outer");
    check_equal(group_by_id(imported, "inner")->x, 50.0);
    check_equal(imported.snapshot().routes.size(), original.routes.size());
    check_true(static_cast<bool>(doc.undo()));
    check_equal(doc.snapshot().groups.size(), 3U);
    check_equal(group_by_id(doc, "inner")->parent_group_id, "middle");
    check_equal(group_by_id(doc, "inner")->x, 20.0);
    for (std::size_t i = 0; i < original.routes.size(); ++i)
      check_true(route_points_identical(
          doc.snapshot().routes[i], original.routes[i]));
    check_true(static_cast<bool>(doc.redo()));
    check_equal(group_by_id(doc, "inner")->parent_group_id, "outer");
    check_equal(group_by_id(doc, "inner")->x, 50.0);
    check_equal(doc.undo_count(), 1U);
  }

  it("transfers original leaf ownership upward, preserving parent boundary contracts") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(nested_group_fixture())));
    const auto original = doc.snapshot();
    check_true(static_cast<bool>(doc.remove_group("inner")));
    check_equal(doc.snapshot().groups.size(), 2U);
    check_null(group_by_id(doc, "inner"));
    const auto *middle = group_by_id(doc, "middle");
    check_not_null(middle);
    if (!middle) return;
    check_equal(middle->member_node_ids.size(), 2U);
    check_equal(middle->member_node_ids[0], "a");
    check_equal(middle->member_node_ids[1], "b");
    check_equal(middle->proxy_ports.size(), 1U);
    check_equal(middle->proxy_ports[0].original_port_id, "b-out");
    check_equal(doc.snapshot().edges.size(), 3U);
    check_equal(doc.snapshot().ports.size(), 6U);
    check_equal(doc.snapshot().routes.size(), 3U);
    check_equal(node_by_id(doc, "b")->x, 170.0);
    check_true(static_cast<bool>(
        doc.set_group_collapsed("middle", true)));
    GraphEditSnapshot view;
    check_true(static_cast<bool>(doc.visible_snapshot(view)));
    check_equal(view.edges.size(), 2U);
    check_equal(view.edges[0].source_port, "middle-out");
    check_true(static_cast<bool>(doc.undo())); // Middle expansion.
    check_true(static_cast<bool>(doc.undo())); // Restore inner GroupId.
    check_equal(doc.snapshot().groups.size(), 3U);
    check_equal(group_by_id(doc, "inner")->member_node_ids.size(), 2U);
    check_equal(group_by_id(doc, "middle")->member_node_ids.size(), 0U);
    for (std::size_t i = 0; i < original.routes.size(); ++i)
      check_true(route_points_identical(
          doc.snapshot().routes[i], original.routes[i]));
  }

  it("promotes surviving children to root in world coordinates") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(nested_group_fixture())));
    check_true(static_cast<bool>(
        doc.set_group_collapsed("middle", true)));
    check_true(static_cast<bool>(
        doc.set_group_collapsed("outer", true)));
    const auto before = doc.snapshot();
    check_equal(before.routes.size(), 1U);
    check_true(static_cast<bool>(doc.remove_group("outer")));
    check_equal(doc.snapshot().groups.size(), 2U);
    check_null(group_by_id(doc, "outer"));
    const auto *middle = group_by_id(doc, "middle");
    check_not_null(middle);
    if (!middle) return;
    check_equal(middle->parent_group_id, "");
    check_equal(middle->x, 50.0);
    check_equal(middle->y, 50.0);
    check_equal(group_by_id(doc, "inner")->parent_group_id, "middle");
    check_equal(group_by_id(doc, "inner")->x, 20.0);
    check_equal(doc.snapshot().nodes.size(), 4U);
    check_equal(doc.snapshot().ports.size(), 6U);
    check_equal(doc.snapshot().edges.size(), 3U);
    check_equal(doc.snapshot().routes.size(), 2U);
    check_equal(node_by_id(doc, "c")->x, 340.0);
    GraphEditSnapshot view;
    check_true(static_cast<bool>(doc.visible_snapshot(view)));
    check_equal(view.edges.size(), 2U);
    check_equal(view.edges[0].source_port, "middle-out");
    charts::ui::GraphEditNode middle_world;
    check_true(static_cast<bool>(
        doc.group_world_rect("middle", middle_world)));
    check_equal(middle_world.x, 50.0);
    check_equal(middle_world.y, 50.0);
    check_true(static_cast<bool>(doc.undo()));
    check_equal(doc.snapshot().groups.size(), 3U);
    check_true(group_by_id(doc, "outer")->collapsed);
    check_equal(doc.snapshot().routes.size(), before.routes.size());
    check_true(route_points_identical(
        doc.snapshot().routes[0], before.routes[0]));
    check_true(static_cast<bool>(doc.redo()));
    check_equal(group_by_id(doc, "middle")->parent_group_id, "");
  }

  it("rejects ungroup if a newly exposed collapsed descendant lacks a boundary") {
    auto data = nested_group_fixture();
    for (auto &group : data.groups) {
      if (group.id == "outer") group.collapsed = true;
      if (group.id == "middle") {
        group.collapsed = true;
        group.proxy_ports.clear();
      }
    }
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(std::move(data))));
    const auto original = doc.snapshot();
    check_equal(original.routes.size(), 1U);
    std::string encoded;
    check_true(static_cast<bool>(doc.save_json(encoded)));
    const auto bad = doc.remove_group("outer");
    check_false(static_cast<bool>(bad));
    check(bad.error == GraphEditError::InvalidInput);
    check_equal(doc.snapshot().revision, original.revision);
    check_equal(doc.snapshot().groups.size(), original.groups.size());
    check_equal(group_by_id(doc, "middle")->parent_group_id, "outer");
    check_equal(group_by_id(doc, "middle")->x, 30.0);
    check_equal(doc.snapshot().routes.size(), 1U);
    check_true(route_points_identical(
        doc.snapshot().routes[0], original.routes[0]));
    check_equal(doc.undo_count(), 0U);
    std::string after;
    check_true(static_cast<bool>(doc.save_json(after)));
    check_equal(after, encoded);
  }

  it("refuses a live gesture and stale worker while leaving history atomic") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(nested_group_fixture())));
    check_true(static_cast<bool>(doc.begin_group_move("inner")));
    const auto revision = doc.snapshot().revision;
    auto status = doc.remove_group("middle");
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::Busy);
    check_equal(doc.snapshot().revision, revision);
    check_equal(doc.undo_count(), 0U);
    doc.cancel_move();

    charts::ui::GraphRouteWorker worker;
    check_true(static_cast<bool>(worker.submit_move(
        doc, "c", 12.0, 0.0, 201)));
    check_true(static_cast<bool>(doc.remove_group("middle")));
    const auto new_revision = doc.snapshot().revision;
    worker.wait();
    auto result = worker.poll();
    check_true(static_cast<bool>(result));
    if (!result) return;
    const auto rejected = doc.accept_prepared_move(
        std::move(*result), 201);
    check_false(static_cast<bool>(rejected));
    check(rejected.error == GraphEditError::Conflict);
    check_equal(doc.snapshot().revision, new_revision);
    check_equal(doc.undo_count(), 1U);
    status = doc.remove_group("missing");
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::MissingGroup);
    check_equal(doc.snapshot().revision, new_revision);
  }

  it("physically retires only the removed group semantic leaves in the one Box") {
    auto document = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(document->initialize(nested_group_fixture())));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(registry, document)));
    const auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"NestedUngroup\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    check_true(static_cast<bool>(gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry)));
    auto *root = box.get_by_id("root");
    auto *graph = box.get_by_id("graph");
    check_not_null(root); check_not_null(graph);
    if (!root || !graph) return;
    root->set_layout_bounds(0, 0, 900, 300);
    graph->set_layout_bounds(0, 0, 900, 300);
    box.update();
    const auto base_count = box.owned_element_count();
    check_equal(graph->child_count(), 16U);
    const auto part_by_key = [&](std::string_view id) -> gUIkits::Element * {
      for (auto *raw : graph->children()) {
        auto *part = static_cast<gUIkits::Element *>(raw);
        const auto *name = part->attribute("part");
        if (name && *name == id) return part;
      }
      return nullptr;
    };
    auto *inner_part = part_by_key("node:group@inner");
    auto *middle_part = part_by_key("node:group@middle");
    check_not_null(inner_part); check_not_null(middle_part);
    if (!inner_part || !middle_part) return;

    check_true(static_cast<bool>(document->remove_group("middle")));
    box.update();
    check(box.last_widget_part_error() == gUIkits::BoxWidgetPartError::None);
    check_equal(box.owned_element_count(), base_count - 2U);
    check_equal(graph->child_count(), 14U);
    check_null(part_by_key("node:group@middle"));
    check_null(part_by_key("port:middle-out"));
    check(part_by_key("node:group@inner") == inner_part);
    check_equal(group_by_id(*document, "inner")->parent_group_id, "outer");

    check_true(static_cast<bool>(document->undo()));
    box.update();
    check_equal(box.owned_element_count(), base_count);
    check_equal(graph->child_count(), 16U);
    check(part_by_key("node:group@inner") == inner_part);
    auto *restored_middle = part_by_key("node:group@middle");
    check_not_null(restored_middle);
    if (!restored_middle) return;

    // A focused leaf is borrowed even after the logical GroupId disappears.
    box.set_focus(restored_middle);
    check_true(static_cast<bool>(document->remove_group("middle")));
    box.update();
    check(box.last_widget_part_error() ==
          gUIkits::BoxWidgetPartError::BorrowedPart);
    check_equal(box.owned_element_count(), base_count);
    check(box.focused_element() == restored_middle);
    box.set_focus(nullptr);
    box.update();
    check(box.last_widget_part_error() == gUIkits::BoxWidgetPartError::None);
    check_equal(box.owned_element_count(), base_count - 2U);
    check_equal(graph->child_count(), 14U);
    check(part_by_key("node:group@inner") == inner_part);
  }
}

spec("GraphCanvas M2g keyboard node deletion through one Box owner") {
  it("handles real Delete/Backspace and Ctrl-Z/Y with stable surviving parts") {
    auto doc = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(doc->initialize(example())));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(registry, doc)));
    const auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"GraphKeyboardDelete\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    check_true(static_cast<bool>(gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry)));
    auto *root = box.get_by_id("root");
    auto *graph = box.get_by_id("graph");
    check_not_null(root);
    check_not_null(graph);
    if (!root || !graph) return;
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    box.update();
    check_equal(graph->child_count(), 4U);
    const auto baseline = box.owned_element_count();
    const auto revision = doc->snapshot().revision;
    gUIkits::Element *stable_beta = nullptr;
    for (auto *raw : graph->children()) {
      auto *part = static_cast<gUIkits::Element *>(raw);
      const auto *key = part->attribute("part");
      if (key && *key == "node:beta") stable_beta = part;
    }
    check_not_null(stable_beta);
    if (!stable_beta) return;
    check_true(graph->attribute("aria-keyshortcuts") &&
               graph->attribute("aria-keyshortcuts")->find("Delete") !=
                   std::string::npos);

    auto down = gUIkits::Event::mouse_down(85, 56);
    auto up = gUIkits::Event::mouse_up(85, 56);
    box.dispatch_event(down);
    box.dispatch_event(up);
    check_true(up.handled);
    check_null(box.capturing_element());
    auto remove = gUIkits::Event::key_down(gUIkits::KeyCode::Delete);
    box.dispatch_event(remove);
    check_true(remove.handled);
    box.update();
    check_equal(doc->snapshot().revision, revision + 1);
    check_equal(doc->snapshot().nodes.size(), 1U);
    check_equal(doc->snapshot().ports.size(), 1U);
    check_equal(doc->snapshot().edges.size(), 0U);
    check_equal(doc->snapshot().routes.size(), 0U);
    check_equal(doc->undo_count(), 1U);
    check_equal(graph->child_count(), 2U);
    check_equal(box.owned_element_count(), baseline - 2U);
    check(stable_beta->parent_elem() == graph);

    auto undo = gUIkits::Event::key_down(
        gUIkits::KeyCode::Z, static_cast<int>(gUIkits::KeyMod::Control));
    box.dispatch_event(undo);
    check_true(undo.handled);
    box.update();
    check_equal(doc->snapshot().nodes.size(), 2U);
    check_equal(doc->snapshot().ports.size(), 2U);
    check_equal(doc->snapshot().edges.size(), 1U);
    check_equal(doc->snapshot().routes.size(), 1U);
    check_equal(graph->child_count(), 4U);
    check_equal(box.owned_element_count(), baseline);
    check(stable_beta->parent_elem() == graph);

    auto redo = gUIkits::Event::key_down(
        gUIkits::KeyCode::Y, static_cast<int>(gUIkits::KeyMod::Control));
    box.dispatch_event(redo);
    box.update();
    check_true(redo.handled);
    check_equal(doc->snapshot().nodes.size(), 1U);
    check_equal(graph->child_count(), 2U);
    check_true(static_cast<bool>(doc->undo()));
    box.update();
    down = gUIkits::Event::mouse_down(85, 56);
    up = gUIkits::Event::mouse_up(85, 56);
    box.dispatch_event(down);
    box.dispatch_event(up);
    auto backspace = gUIkits::Event::key_down(gUIkits::KeyCode::Backspace);
    box.dispatch_event(backspace);
    box.update();
    check_true(backspace.handled);
    check_equal(doc->snapshot().nodes.size(), 1U);
    check_equal(graph->child_count(), 2U);
    check(stable_beta->parent_elem() == graph);
    check(box.last_widget_part_error() ==
          gUIkits::BoxWidgetPartError::None);
  }

  it("preserves a locked selected node when Delete is rejected") {
    auto source = example(false);
    for (auto &node : source.nodes)
      if (node.id == "alpha") node.locked = true;
    auto doc = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(doc->initialize(std::move(source))));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(registry, doc)));
    const auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"GraphLockedDelete\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    check_true(static_cast<bool>(gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry)));
    auto *root = box.get_by_id("root");
    auto *graph = box.get_by_id("graph");
    if (!root || !graph) return;
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    box.update();
    const auto revision = doc->snapshot().revision;
    auto down = gUIkits::Event::mouse_down(85, 56);
    auto up = gUIkits::Event::mouse_up(85, 56);
    box.dispatch_event(down);
    box.dispatch_event(up);
    auto remove = gUIkits::Event::key_down(gUIkits::KeyCode::Delete);
    box.dispatch_event(remove);
    check_true(remove.handled);
    check_equal(doc->snapshot().revision, revision);
    check_equal(doc->snapshot().nodes.size(), 2U);
    check_equal(doc->snapshot().ports.size(), 2U);
    check_equal(doc->undo_count(), 0U);
    check_equal(graph->child_count(), 4U);
  }
}

spec("GraphCanvas M2f in-place topology edits and history") {
  it("adds one node with measured ports atomically and prunes connected ports") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(example(false))));
    const auto baseline = doc.snapshot();
    const charts::ui::GraphEditNode gamma{"gamma", 740.0, 36.0, 80.0, 72.0, false};
    const std::vector<charts::ui::GraphEditPort> gamma_ports = {
        {"gamma-in", "gamma", gl::Side::West, 0.0, 36.0, false},
        {"gamma-out", "gamma", gl::Side::East, 80.0, 36.0, true}};
    check_true(static_cast<bool>(doc.add_node(gamma, gamma_ports)));
    check_equal(doc.snapshot().nodes.size(), 3U);
    check_equal(doc.snapshot().ports.size(), 4U);
    check_equal(doc.undo_count(), 1U); // node + both ports, ONE transaction
    check_equal(doc.snapshot().revision, baseline.revision + 1);

    check_true(static_cast<bool>(doc.add_port(
        {"beta-out", "beta", gl::Side::East, 120.0, 36.0, true})));
    check_true(static_cast<bool>(
        doc.connect("beta-out", "gamma-in", "bridge")));
    check_equal(doc.snapshot().edges.size(), 1U);
    check_equal(doc.snapshot().routes.size(), 1U);
    const auto original_route = doc.snapshot().routes.front();

    check_true(static_cast<bool>(doc.remove_port("gamma-in")));
    check_equal(doc.snapshot().edges.size(), 0U);
    check_equal(doc.snapshot().routes.size(), 0U);
    check_equal(doc.snapshot().ports.size(), 4U);
    check_equal(doc.undo_count(), 4U);
    check_true(static_cast<bool>(doc.undo()));
    check_equal(doc.snapshot().ports.size(), 5U);
    check_equal(doc.snapshot().edges.size(), 1U);
    check_true(route_points_identical(
        doc.snapshot().routes.front(), original_route));
    check_true(static_cast<bool>(doc.redo()));
    check_equal(doc.snapshot().edges.size(), 0U);

    check_true(static_cast<bool>(doc.undo()));
    check_true(static_cast<bool>(doc.undo()));
    check_true(static_cast<bool>(doc.undo()));
    check_true(static_cast<bool>(doc.undo()));
    check_equal(doc.snapshot().nodes.size(), baseline.nodes.size());
    check_equal(doc.snapshot().ports.size(), baseline.ports.size());
    check_equal(doc.snapshot().edges.size(), baseline.edges.size());
    check_equal(doc.undo_count(), 0U);
  }

  it("cascades node deletion through a collapsed group proxy with one Undo") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(example(false))));
    check_true(static_cast<bool>(doc.add_node(
        {"gamma", 740.0, 36.0, 80.0, 72.0, false},
        {{"gamma-out", "gamma", gl::Side::East, 80.0, 36.0, true}})));
    charts::ui::GraphEditGroup group;
    group.id = "pack";
    group.x = 710.0; group.y = 20.0;
    group.width = 160.0; group.height = 110.0;
    group.member_node_ids = {"gamma"};
    group.proxy_ports.push_back(
        {"pack-out", "gamma-out", gl::Side::East, 160.0, 52.0});
    check_true(static_cast<bool>(doc.add_group(group)));
    check_true(static_cast<bool>(doc.set_group_collapsed("pack", true)));
    GraphEditSnapshot prior = doc.snapshot();
    const auto before = doc.undo_count();
    check_equal(prior.nodes.size(), 3U);
    check_equal(prior.groups.front().proxy_ports.size(), 1U);
    check_true(static_cast<bool>(doc.remove_node("gamma")));
    check_equal(doc.undo_count(), before + 1U);
    check_equal(doc.snapshot().nodes.size(), 2U);
    check_equal(doc.snapshot().ports.size(), 2U);
    check_equal(doc.snapshot().groups.size(), 1U);
    check_equal(doc.snapshot().groups.front().id, "pack");
    check_true(doc.snapshot().groups.front().collapsed);
    check_equal(doc.snapshot().groups.front().member_node_ids.size(), 0U);
    check_equal(doc.snapshot().groups.front().proxy_ports.size(), 0U);
    GraphEditSnapshot visible;
    check_true(static_cast<bool>(doc.visible_snapshot(visible)));
    check_equal(visible.nodes.size(), 3U); // two originals + empty proxy
    check_equal(visible.ports.size(), 2U);

    check_true(static_cast<bool>(doc.undo()));
    check_equal(doc.snapshot().nodes.size(), 3U);
    check_equal(doc.snapshot().ports.size(), 3U);
    check_equal(doc.snapshot().groups.front().proxy_ports.size(), 1U);
    check_equal(doc.snapshot().groups.front().member_node_ids[0], "gamma");
    check_true(static_cast<bool>(doc.redo()));
    check_equal(doc.snapshot().nodes.size(), 2U);
  }

  it("rejects duplicate IDs, unknown ports and locked edits with no publication") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(example(false))));
    const auto baseline = doc.snapshot();
    auto bad = doc.add_node(
        {"alpha", 710.0, 36.0, 80.0, 72.0, false});
    check_false(static_cast<bool>(bad));
    check(bad.error == GraphEditError::InvalidInput);
    bad = doc.add_node(
        {"gamma", 710.0, 36.0, 80.0, 72.0, false},
        {{"gamma-in", "beta", gl::Side::West, 0.0, 36.0, false}});
    check_false(static_cast<bool>(bad));
    check(bad.error == GraphEditError::InvalidInput);
    bad = doc.add_port({"orphan", "missing", gl::Side::East, 0.0, 0.0, true});
    check_false(static_cast<bool>(bad));
    check(bad.error == GraphEditError::MissingNode);
    bad = doc.remove_node("missing");
    check_false(static_cast<bool>(bad));
    check(bad.error == GraphEditError::MissingNode);
    bad = doc.remove_port("missing");
    check_false(static_cast<bool>(bad));
    check(bad.error == GraphEditError::InvalidInput);
    check_equal(doc.snapshot().revision, baseline.revision);
    check_equal(doc.undo_count(), 0U);
    check_equal(doc.snapshot().nodes.size(), 2U);

    check_true(static_cast<bool>(doc.begin_move("alpha")));
    bad = doc.add_node({"gamma", 700.0, 36.0, 80.0, 72.0, false});
    check_false(static_cast<bool>(bad));
    check(bad.error == GraphEditError::Busy);
    bad = doc.remove_node("beta");
    check_false(static_cast<bool>(bad));
    check(bad.error == GraphEditError::Busy);
    doc.cancel_move();
    auto locked = example(false);
    for (auto &node : locked.nodes)
      if (node.id == "beta") node.locked = true;
    check_true(static_cast<bool>(doc.initialize(std::move(locked))));
    bad = doc.add_port({"beta-out", "beta", gl::Side::East, 120.0, 36.0, true});
    check_false(static_cast<bool>(bad));
    check(bad.error == GraphEditError::LockedNode);
    bad = doc.remove_node("beta");
    check_false(static_cast<bool>(bad));
    check(bad.error == GraphEditError::LockedNode);
  }

  it("refuses old async routing after one live topology transaction") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(example(false))));
    charts::ui::GraphRouteWorker worker;
    check_true(static_cast<bool>(worker.submit_move(
        doc, "alpha", 24.0, 10.0, 101)));
    check_true(static_cast<bool>(doc.add_node(
        {"gamma", 740.0, 36.0, 80.0, 72.0, false},
        {{"gamma-in", "gamma", gl::Side::West, 0.0, 36.0, false}})));
    const auto revision = doc.snapshot().revision;
    worker.wait();
    auto result = worker.poll();
    check_true(static_cast<bool>(result));
    if (!result) return;
    const auto rejected = doc.accept_prepared_move(std::move(*result), 101);
    check_false(static_cast<bool>(rejected));
    check(rejected.error == GraphEditError::Conflict);
    check_equal(doc.snapshot().revision, revision);
    check_equal(node_by_id(doc, "alpha")->x, 55.0);
    check_equal(doc.undo_count(), 1U);
  }

  it("materializes live Node/Port semantic leaves without import history reset") {
    auto doc = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(doc->initialize(example(false))));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(registry, doc)));
    auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"GraphTopologyLive\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    check_true(static_cast<bool>(gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry)));
    auto *graph = box.get_by_id("graph");
    if (!graph) return;
    box.update();
    const auto baseline = box.owned_element_count();
    auto *stable = static_cast<gUIkits::Element *>(graph->children()[0]);
    check_true(static_cast<bool>(doc->add_node(
        {"gamma", 740.0, 36.0, 80.0, 72.0, false},
        {{"gamma-in", "gamma", gl::Side::West, 0.0, 36.0, false}})));
    box.update();
    check_equal(box.owned_element_count(), baseline + 2U);
    check_equal(graph->child_count(), 6U);
    check(graph->children()[0] == stable);
    check_equal(doc->undo_count(), 1U);
    check_true(static_cast<bool>(doc->undo()));
    box.update();
    check_equal(box.owned_element_count(), baseline);
    check_equal(graph->child_count(), 4U);
    check(graph->children()[0] == stable);
    check_true(static_cast<bool>(doc->redo()));
    box.update();
    check_equal(box.owned_element_count(), baseline + 2U);
    check_equal(doc->undo_count(), 1U);
    check(box.last_widget_part_error() == gUIkits::BoxWidgetPartError::None);
  }
}

spec("GraphCanvas M2e dynamic Box-owned semantic leaf reconciliation") {
  it("adds and physically retires graph nodes and ports with stable siblings") {
    auto document = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(document->initialize(example(false))));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(registry, document)));
    auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"GraphSemanticDynamic\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    check_true(static_cast<bool>(gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry)));
    auto *graph = box.get_by_id("graph");
    auto *root = box.get_by_id("root");
    if (!graph || !root) return;
    root->set_layout_bounds(0, 0, 900, 220);
    graph->set_layout_bounds(0, 0, 900, 220);
    box.update();
    check_equal(graph->child_count(), 4U);
    const auto old_count = box.owned_element_count();
    gUIkits::Element *stable_alpha = nullptr;
    for (auto *child : graph->children()) {
      auto *part = static_cast<gUIkits::Element *>(child);
      if (part->attribute("part") &&
          *part->attribute("part") == "node:alpha")
        stable_alpha = part;
    }
    check_not_null(stable_alpha);
    if (!stable_alpha) return;

    std::string initial;
    check_true(static_cast<bool>(document->save_json(initial)));
    auto extra_snapshot = document->snapshot();
    extra_snapshot.nodes.push_back({"gamma", 740.0, 38.0, 80.0, 64.0, false});
    extra_snapshot.ports.push_back(
        {"gamma-output", "gamma", gl::Side::East, 80.0, 32.0, true});
    GraphEditDocument extra_doc;
    check_true(static_cast<bool>(extra_doc.initialize(std::move(extra_snapshot))));
    std::string extra_bytes;
    check_true(static_cast<bool>(extra_doc.save_json(extra_bytes)));

    for (int pass = 0; pass < 12; ++pass) {
      check_true(static_cast<bool>(document->load_json(extra_bytes)));
      box.update(); // calls owner-safe reconciliation BEFORE layout.
      check(box.last_widget_part_error() == gUIkits::BoxWidgetPartError::None);
      check_equal(graph->child_count(), 6U);
      check_equal(box.owned_element_count(), old_count + 2U);
      check_true(stable_alpha->parent_elem() == graph);
      auto parts = box.query_selector_all("#graph > graph-node");
      check_equal(parts.size(), 3U);
      gUIkits::Element *dynamic = nullptr;
      for (auto *child : graph->children()) {
        auto *part = static_cast<gUIkits::Element *>(child);
        if (part->attribute("part") &&
            *part->attribute("part") == "node:gamma") dynamic = part;
      }
      check_not_null(dynamic);
      if (dynamic) {
        check_equal(*dynamic->attribute("data-node-id"), "gamma");
        check_equal(*dynamic->attribute("aria-hidden"), "false");
      }
      check_true(static_cast<bool>(document->load_json(initial)));
      box.update();
      check(box.last_widget_part_error() == gUIkits::BoxWidgetPartError::None);
      check_equal(graph->child_count(), 4U);
      check_equal(box.owned_element_count(), old_count);
      check_true(stable_alpha->parent_elem() == graph);
      check_equal(box.query_selector_all("#graph > graph-node").size(), 2U);
    }
  }

  it("refuses borrowed part retirement, then reclaims only after focus exits") {
    auto document = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(document->initialize(example(false))));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(registry, document)));
    const auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"GraphSemanticLease\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    check_true(static_cast<bool>(gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry)));
    auto *graph = box.get_by_id("graph");
    if (!graph) return;
    box.update();
    const auto baseline = box.owned_element_count();
    std::string original;
    check_true(static_cast<bool>(document->save_json(original)));
    auto extra_snapshot = document->snapshot();
    extra_snapshot.nodes.push_back({"gamma", 740.0, 38.0, 80.0, 64.0, false});
    GraphEditDocument extra_doc;
    check_true(static_cast<bool>(extra_doc.initialize(std::move(extra_snapshot))));
    std::string extra_bytes;
    check_true(static_cast<bool>(extra_doc.save_json(extra_bytes)));
    check_true(static_cast<bool>(document->load_json(extra_bytes)));
    box.update();
    gUIkits::Element *gamma = nullptr;
    for (auto *raw : graph->children()) {
      auto *part = static_cast<gUIkits::Element *>(raw);
      if (part->attribute("part") &&
          *part->attribute("part") == "node:gamma") gamma = part;
    }
    check_not_null(gamma);
    if (!gamma) return;
    box.set_focus(gamma);
    check_true(static_cast<bool>(document->load_json(original)));
    box.update();
    check(box.last_widget_part_error() ==
          gUIkits::BoxWidgetPartError::BorrowedPart);
    check_equal(box.owned_element_count(), baseline + 1U);
    check(gamma->parent_elem() == graph);
    check(box.focused_element() == gamma);

    box.set_focus(nullptr);
    box.update();
    check(box.last_widget_part_error() ==
          gUIkits::BoxWidgetPartError::None);
    check_equal(box.owned_element_count(), baseline);
    check_equal(graph->child_count(), 4U);
    check_null(box.focused_element());
    check_true(box.get_by_id("graph") == graph);
  }

  it("defers deleting a semantic node while its GraphCanvas host has pointer capture") {
    auto document = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(document->initialize(example(false))));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(registry, document)));
    const auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"GraphCaptureRetirement\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    check_true(static_cast<bool>(gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry)));
    auto *root = box.get_by_id("root");
    auto *graph = box.get_by_id("graph");
    check_not_null(root);
    check_not_null(graph);
    if (!root || !graph) return;
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    box.update();
    const auto baseline = box.owned_element_count();
    gUIkits::Element *stable_beta = nullptr;
    for (auto *raw : graph->children()) {
      auto *part = static_cast<gUIkits::Element *>(raw);
      const auto *key = part->attribute("part");
      if (key && *key == "node:beta") stable_beta = part;
    }
    check_not_null(stable_beta);
    if (!stable_beta) return;

    // An armed, subthreshold node gesture owns host capture. Even though
    // the original graph can be atomically replaced, its semantic parts
    // cannot be freed until that Widget interaction has retired.
    auto down = gUIkits::Event::mouse_down(85, 56);
    box.dispatch_event(down);
    check_true(down.handled);
    check(box.capturing_element() == graph);
    std::string original;
    check_true(static_cast<bool>(document->save_json(original)));
    GraphEditSnapshot only_beta_snap;
    for (const auto &node : document->snapshot().nodes)
      if (node.id == "beta") only_beta_snap.nodes.push_back(node);
    for (const auto &port : document->snapshot().ports)
      if (port.id == "sink") only_beta_snap.ports.push_back(port);
    GraphEditDocument trimmed_doc;
    check_true(static_cast<bool>(trimmed_doc.initialize(std::move(only_beta_snap))));
    std::string trimmed_bytes;
    check_true(static_cast<bool>(trimmed_doc.save_json(trimmed_bytes)));
    check_true(static_cast<bool>(document->load_json(trimmed_bytes)));
    box.update();
    check(box.last_widget_part_error() ==
          gUIkits::BoxWidgetPartError::BorrowedPart);
    check_equal(graph->child_count(), 4U);
    check_equal(box.owned_element_count(), baseline);
    check(box.capturing_element() == graph);

    auto up = gUIkits::Event::mouse_up(85, 56);
    box.dispatch_event(up);
    check_true(up.handled);
    check_null(box.capturing_element());
    box.update();
    check(box.last_widget_part_error() ==
          gUIkits::BoxWidgetPartError::None);
    check_equal(graph->child_count(), 2U);
    check_equal(box.owned_element_count(), baseline - 2U);
    check(stable_beta->parent_elem() == graph);
    check_equal(*stable_beta->attribute("data-node-id"), "beta");
  }

  it("keeps two linked canvas instances independent during group insertion") {
    auto document = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(document->initialize(example(false))));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(registry, document)));
    auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"GraphSemanticTwins\"><main id=\"root\">"
        "<graph id=\"left\" /><graph id=\"right\" />"
        "</main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    check_true(static_cast<bool>(gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry)));
    auto *left = box.get_by_id("left");
    auto *right = box.get_by_id("right");
    if (!left || !right) return;
    box.update();
    const auto baseline = box.owned_element_count();
    check_equal(left->child_count(), 4U);
    check_equal(right->child_count(), 4U);
    charts::ui::GraphEditGroup group;
    group.id = "pack";
    group.x = 40; group.y = 24; group.width = 170; group.height = 130;
    group.member_node_ids = {"alpha"};
    group.proxy_ports.push_back(
        {"pack-out", "source", gl::Side::East, 170, 48});
    check_true(static_cast<bool>(document->add_group(group)));
    box.update();
    check_equal(left->child_count(), 6U);
    check_equal(right->child_count(), 6U);
    check_equal(box.owned_element_count(), baseline + 4U);
    check(left->child_at(4) != right->child_at(4));
    check_true(static_cast<bool>(document->remove_group("pack")));
    box.update();
    check_equal(left->child_count(), 4U);
    check_equal(right->child_count(), 4U);
    check_equal(box.owned_element_count(), baseline);
  }
}

spec("GraphCanvas M2d sibling crossing and canonical logical persistence") {
  it("routes sibling boundary ports without losing original node or edge IDs") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(sibling_group_fixture())));
    const auto baseline = doc.snapshot();
    check_equal(baseline.routes.size(), 2U);
    check_equal(baseline.edges[0].source_port, "left-out");
    check_equal(baseline.edges[1].source_port, "right-out");

    check_true(static_cast<bool>(doc.set_group_collapsed("left-group", true)));
    GraphEditSnapshot left_view;
    check_true(static_cast<bool>(doc.visible_snapshot(left_view)));
    check_equal(left_view.nodes.size(), 3U); // proxy-left + right + outside
    check_equal(left_view.edges[0].source_port, "left-group-out");
    check_equal(left_view.edges[0].target_port, "right-in");
    check_within(doc.snapshot().routes[0].points.front().x, 220.0, 1e-6);
    check_equal(doc.snapshot().edges[0].source_port, "left-out");

    check_true(static_cast<bool>(doc.set_group_collapsed("right-group", true)));
    GraphEditSnapshot siblings;
    check_true(static_cast<bool>(doc.visible_snapshot(siblings)));
    check_equal(siblings.nodes.size(), 3U);
    check_equal(siblings.edges.size(), 2U);
    check_equal(siblings.edges[0].source_port, "left-group-out");
    check_equal(siblings.edges[0].target_port, "right-group-in");
    check_equal(siblings.edges[1].source_port, "right-group-out");
    check_equal(siblings.edges[1].target_port, "outside-in");
    check_within(doc.snapshot().routes[0].points.front().x, 220.0, 1e-6);
    check_within(doc.snapshot().routes[0].points.back().x, 340.0, 1e-6);
    check_within(doc.snapshot().routes[1].points.front().x, 500.0, 1e-6);
    check_equal(doc.snapshot().edges[0].source_port, "left-out");
    check_equal(doc.snapshot().edges[0].target_port, "right-in");

    check_true(static_cast<bool>(doc.set_group_collapsed("root", true)));
    GraphEditSnapshot root_view;
    check_true(static_cast<bool>(doc.visible_snapshot(root_view)));
    check_equal(root_view.nodes.size(), 2U);
    check_equal(root_view.edges.size(), 1U);
    check_equal(root_view.edges[0].id, "right-outside");
    check_equal(root_view.edges[0].source_port, "root-out");
    check_equal(root_view.edges[0].target_port, "outside-in");
    check_within(doc.snapshot().routes[0].points.front().x, 700.0, 1e-6);
    check_equal(doc.snapshot().edges.size(), 2U);
    check_equal(doc.snapshot().ports.size(), 4U);

    check_true(static_cast<bool>(doc.undo())); // show both sibling proxies
    check_equal(doc.snapshot().routes.size(), 2U);
    check_true(static_cast<bool>(doc.undo())); // show right original node
    check_true(static_cast<bool>(doc.undo())); // original full logical view
    for (std::size_t i = 0; i < baseline.routes.size(); ++i)
      check_true(route_points_identical(
          doc.snapshot().routes[i], baseline.routes[i]));
    check_true(static_cast<bool>(doc.redo()));
    check_true(static_cast<bool>(doc.redo()));
    check_true(static_cast<bool>(doc.redo()));
    check_equal(doc.snapshot().routes.size(), 1U);
  }

  it("serializes a nested collapsed graph and validates a real file roundtrip") {
    auto input = nested_group_fixture();
    GraphEditDocument first;
    check_true(static_cast<bool>(first.initialize(std::move(input))));
    check_true(static_cast<bool>(first.set_group_collapsed("inner", true)));
    check_true(static_cast<bool>(first.set_group_collapsed("middle", true)));
    const auto original = first.snapshot();
    std::string encoded = "unchanged on failure";
    check_true(static_cast<bool>(first.save_json(encoded)));
    check_true(encoded.size() > 100U);
    check_true(encoded.find("stun.graphcanvas.logical") != std::string::npos);
    check_true(encoded.find("parent") != std::string::npos);
    check_true(encoded.find("geometry_revision") == std::string::npos);
    check_true(encoded.find("routes") == std::string::npos);

    const auto file = std::filesystem::temp_directory_path() /
        ("stun-graphcanvas-m2d-" +
         std::to_string(std::chrono::steady_clock::now()
             .time_since_epoch().count()) + ".json");
    {
      std::ofstream output(file, std::ios::binary | std::ios::trunc);
      check_true(output.is_open());
      if (!output) return;
      output.write(encoded.data(), static_cast<std::streamsize>(encoded.size()));
      check_true(output.good());
    }
    std::string file_bytes;
    {
      std::ifstream input_file(file, std::ios::binary);
      check_true(input_file.is_open());
      if (!input_file) {
        std::filesystem::remove(file);
        return;
      }
      file_bytes.assign(std::istreambuf_iterator<char>(input_file),
                        std::istreambuf_iterator<char>());
    }
    check_true(std::filesystem::remove(file));
    check_equal(file_bytes, encoded);

    GraphEditDocument restored;
    check_true(static_cast<bool>(restored.load_json(file_bytes)));
    check_equal(restored.snapshot().groups.size(), original.groups.size());
    check_equal(restored.snapshot().nodes.size(), original.nodes.size());
    check_equal(restored.snapshot().ports.size(), original.ports.size());
    check_equal(restored.snapshot().edges.size(), original.edges.size());
    check_equal(restored.snapshot().routes.size(), original.routes.size());
    check_true(group_by_id(restored, "inner")->collapsed);
    check_true(group_by_id(restored, "middle")->collapsed);
    check_equal(group_by_id(restored, "inner")->parent_group_id, "middle");
    check_equal(group_by_id(restored, "middle")->parent_group_id, "outer");
    check_equal(group_by_id(restored, "inner")->x, 20.0);
    check_equal(node_by_id(restored, "a")->x, 80.0);
    for (std::size_t i = 0; i < original.routes.size(); ++i)
      check_true(route_points_identical(
          restored.snapshot().routes[i], original.routes[i]));
    check_equal(restored.undo_count(), 0U); // history is runtime-only
    check_equal(restored.redo_count(), 0U);
    std::string encoded_again;
    check_true(static_cast<bool>(restored.save_json(encoded_again)));
    check_equal(encoded_again, encoded);
    check_true(static_cast<bool>(restored.set_group_collapsed("outer", true)));
    check_true(static_cast<bool>(restored.undo()));
    check_equal(restored.snapshot().routes.size(), original.routes.size());
  }

  it("rejects unknown schema, bad references and oversized input atomically") {
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(sibling_group_fixture())));
    const auto before = doc.snapshot();
    std::string valid;
    check_true(static_cast<bool>(doc.save_json(valid)));
    std::string unchanged = valid;
    auto corrupt = valid;
    const auto version_at = corrupt.find("\"version\":1");
    check_true(version_at != std::string::npos);
    if (version_at == std::string::npos) return;
    corrupt.replace(version_at, 11, "\"version\":9");
    auto failed = doc.load_json(corrupt);
    check_false(static_cast<bool>(failed));
    check(failed.error == GraphEditError::InvalidInput);
    check_equal(doc.snapshot().revision, before.revision);
    check_equal(doc.undo_count(), 0U);

    corrupt = valid;
    corrupt.replace(version_at, 11, "\"version\":4294967297");
    failed = doc.load_json(corrupt);
    check(failed.error == GraphEditError::InvalidInput);
    check_equal(doc.snapshot().revision, before.revision);

    corrupt = valid;
    const auto ref_at = corrupt.find("\"node\":\"left\"");
    check_true(ref_at != std::string::npos);
    if (ref_at == std::string::npos) return;
    corrupt.replace(ref_at, 13, "\"node\":\"ghost\"");
    failed = doc.load_json(corrupt);
    check_false(static_cast<bool>(failed));
    check_equal(doc.snapshot().revision, before.revision);
    check_equal(doc.snapshot().edges.size(), before.edges.size());
    check_true(route_points_identical(
        doc.snapshot().routes[0], before.routes[0]));

    failed = doc.load_json(std::string(1024U * 1024U + 1U, 'x'));
    check_false(static_cast<bool>(failed));
    check(failed.error == GraphEditError::CapacityExceeded);
    check_equal(doc.snapshot().revision, before.revision);
    check_equal(doc.undo_count(), 0U);
    check_equal(unchanged, valid);

    // On successful replacement the new revision is monotone even if old
    // workers complete late. History is cleared only after validation.
    check_true(static_cast<bool>(doc.load_json(valid)));
    check_equal(doc.snapshot().revision, before.revision + 1);
    check_equal(doc.undo_count(), 0U);
    check_equal(doc.snapshot().groups.size(), before.groups.size());
  }
}

spec("GraphCanvas M2b compound group move and real Box gestures") {
  it("moves expanded group and every original member as ONE atomic snapshot") {
    auto data = example();
    charts::ui::GraphEditGroup group;
    group.id = "pack";
    group.x = 40.0; group.y = 24.0;
    group.width = 170.0; group.height = 130.0;
    group.member_node_ids = {"alpha"};
    group.proxy_ports.push_back(
        {"pack-out", "source", gl::Side::East, 170.0, 48.0});
    data.groups.push_back(group);
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(std::move(data))));
    const auto baseline = doc.snapshot();
    check_equal(doc.undo_count(), 0U);

    check_true(static_cast<bool>(doc.begin_group_move("pack")));
    check_true(static_cast<bool>(doc.preview_move(30.0, 16.0)));
    double nx = 0.0, ny = 0.0;
    check_true(doc.preview_position("alpha", nx, ny));
    check_equal(nx, 85.0);
    check_equal(ny, 52.0);
    check_true(doc.preview_position("group@pack", nx, ny));
    check_equal(nx, 70.0);
    check_equal(ny, 40.0);
    check_equal(node_by_id(doc, "alpha")->x, 55.0);
    check_equal(doc.snapshot().groups[0].x, 40.0);
    check_equal(doc.snapshot().revision, baseline.revision);
    check_equal(doc.undo_count(), 0U);

    check_true(static_cast<bool>(doc.commit_move()));
    check_equal(doc.snapshot().revision, baseline.revision + 1);
    check_equal(doc.snapshot().groups[0].id, "pack");
    check_equal(doc.snapshot().groups[0].x, 70.0);
    check_equal(doc.snapshot().groups[0].y, 40.0);
    check_equal(node_by_id(doc, "alpha")->x, 85.0);
    check_equal(node_by_id(doc, "alpha")->y, 52.0);
    check_equal(node_by_id(doc, "beta")->x, 440.0);
    check_equal(doc.snapshot().edges[0].source_port, "source");
    check_equal(doc.snapshot().ports[0].id, "sink");
    check_equal(doc.snapshot().routes.size(), 1U);
    check_equal(doc.undo_count(), 1U);
    check_true(static_cast<bool>(doc.undo()));
    check_equal(doc.snapshot().groups[0].x, 40.0);
    check_equal(node_by_id(doc, "alpha")->x, 55.0);
    check_true(route_points_identical(
        doc.snapshot().routes.front(), baseline.routes.front()));
    check_true(static_cast<bool>(doc.redo()));
    check_equal(node_by_id(doc, "alpha")->x, 85.0);
    check_equal(doc.snapshot().groups[0].x, 70.0);
  }

  it("moves a collapsed proxy together with hidden children, not external nodes") {
    auto data = example();
    charts::ui::GraphEditGroup group;
    group.id = "pack";
    group.x = 40.0; group.y = 24.0;
    group.width = 170.0; group.height = 130.0;
    group.collapsed = true;
    group.member_node_ids = {"alpha"};
    group.proxy_ports.push_back(
        {"pack-out", "source", gl::Side::East, 170.0, 48.0});
    data.groups.push_back(group);
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(std::move(data))));
    const auto original = doc.snapshot();
    check_within(doc.snapshot().routes[0].points[0].x, 210.0, 0.0001);
    check_true(static_cast<bool>(doc.begin_group_move("pack")));
    check_true(static_cast<bool>(doc.preview_move(24.0, 12.0)));
    double x = 0.0, y = 0.0;
    check_true(doc.preview_position("group@pack", x, y));
    check_equal(x, 64.0); check_equal(y, 36.0);
    check_true(doc.preview_position("alpha", x, y));
    check_equal(x, 79.0); check_equal(y, 48.0);
    check_true(static_cast<bool>(doc.commit_move()));
    check_equal(doc.snapshot().groups[0].x, 64.0);
    check_true(doc.snapshot().groups[0].collapsed);
    check_equal(node_by_id(doc, "alpha")->x, 79.0);
    check_equal(node_by_id(doc, "beta")->x, 440.0);
    check_within(doc.snapshot().routes[0].points.front().x, 234.0, 0.0001);
    GraphEditSnapshot visible;
    check_true(static_cast<bool>(doc.visible_snapshot(visible)));
    check_equal(visible.edges.size(), 1U);
    check_equal(visible.edges[0].source_port, "pack-out");
    check_equal(doc.snapshot().edges[0].source_port, "source");
    check_true(static_cast<bool>(doc.undo()));
    check_equal(doc.snapshot().groups[0].x, original.groups[0].x);
    check_equal(node_by_id(doc, "alpha")->x, 55.0);
    check_true(route_points_identical(
        doc.snapshot().routes[0], original.routes[0]));
    check_true(static_cast<bool>(doc.redo()));
    check_equal(doc.snapshot().groups[0].x, 64.0);
  }

  it("rejects invalid compound geometry without touching routes or history") {
    auto data = example();
    charts::ui::GraphEditGroup group;
    group.id = "pack";
    group.x = 40.0; group.y = 24.0;
    group.width = 170.0; group.height = 130.0;
    group.collapsed = true;
    group.member_node_ids = {"alpha"};
    group.proxy_ports.push_back(
        {"pack-out", "source", gl::Side::East, 170.0, 48.0});
    data.groups.push_back(group);
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(std::move(data))));
    const auto original = doc.snapshot();
    check_true(static_cast<bool>(doc.begin_group_move("pack")));
    check_true(static_cast<bool>(doc.preview_move(280.0, 0.0)));
    const auto rejected = doc.commit_move(); // proxy overlaps beta
    check_false(static_cast<bool>(rejected));
    check(rejected.error == GraphEditError::InvalidGeometry);
    check_equal(doc.snapshot().revision, original.revision);
    check_equal(doc.snapshot().groups[0].x, 40.0);
    check_equal(node_by_id(doc, "alpha")->x, 55.0);
    check_equal(doc.undo_count(), 0U);
    check_true(route_points_identical(
        doc.snapshot().routes.front(), original.routes.front()));

    check_true(static_cast<bool>(doc.begin_group_move("pack")));
    check_true(static_cast<bool>(doc.preview_move(0.0, 0.0)));
    check_true(static_cast<bool>(doc.commit_move()));
    check_equal(doc.snapshot().revision, original.revision);
    check_equal(doc.undo_count(), 0U);

    const auto missing = doc.begin_group_move("missing");
    check_false(static_cast<bool>(missing));
    check(missing.error == GraphEditError::MissingGroup);
    check_false(doc.has_preview());
  }

  it("rejects moving any group that contains a locked original member") {
    auto data = example();
    for (auto &node : data.nodes)
      if (node.id == "alpha") node.locked = true;
    charts::ui::GraphEditGroup group;
    group.id = "pack";
    group.x = 40.0; group.y = 24.0;
    group.width = 170.0; group.height = 130.0;
    group.member_node_ids = {"alpha"};
    group.proxy_ports.push_back(
        {"pack-out", "source", gl::Side::East, 170.0, 48.0});
    data.groups.push_back(group);
    GraphEditDocument doc;
    check_true(static_cast<bool>(doc.initialize(std::move(data))));
    const auto status = doc.begin_group_move("pack");
    check_false(static_cast<bool>(status));
    check(status.error == GraphEditError::LockedNode);
    check_false(doc.has_preview());
    check_equal(doc.undo_count(), 0U);
  }

  it("uses existing Box capture to distinguish header click from compound drag") {
    auto data = example();
    charts::ui::GraphEditGroup group;
    group.id = "pack";
    group.x = 40.0; group.y = 24.0;
    group.width = 170.0; group.height = 130.0;
    group.member_node_ids = {"alpha"};
    group.proxy_ports.push_back(
        {"pack-out", "source", gl::Side::East, 170.0, 48.0});
    data.groups.push_back(group);
    auto doc = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(doc->initialize(std::move(data))));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(registry, doc)));
    auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"GroupMove\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    const auto installed = gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry);
    check_true(static_cast<bool>(installed));
    if (!installed) return;
    auto *root = box.get_by_id("root");
    auto *graph = box.get_by_id("graph");
    check_not_null(root); check_not_null(graph);
    if (!root || !graph) return;
    root->set_layout_bounds(0, 0, 832, 210);
    graph->set_layout_bounds(0, 0, 832, 210);
    const auto before = doc->snapshot().revision;

    auto down = gUIkits::Event::mouse_down(60, 30);
    box.dispatch_event(down);
    check_true(down.handled);
    check(box.capturing_element() == graph);
    auto micro = gUIkits::Event::mouse_move(62, 30);
    box.dispatch_event(micro);
    check_false(doc->has_preview());
    auto up = gUIkits::Event::mouse_up(62, 30);
    box.dispatch_event(up);
    check_true(up.handled);
    check_null(box.capturing_element());
    check_true(doc->snapshot().groups[0].collapsed);
    check_equal(doc->snapshot().revision, before + 1);

    // The collapsed proxy is now the interactive target. A drag must not
    // automatically expand it, and it must not touch the external beta node.
    auto down2 = gUIkits::Event::mouse_down(80, 90);
    auto move2 = gUIkits::Event::mouse_move(112, 106);
    auto up2 = gUIkits::Event::mouse_up(112, 106);
    box.dispatch_event(down2);
    box.dispatch_event(move2);
    check_true(doc->has_preview());
    double px = 0.0, py = 0.0;
    check_true(doc->preview_position("alpha", px, py));
    check_equal(px, 87.0);
    check_equal(py, 52.0);
    check_equal(doc->snapshot().revision, before + 1);
    box.dispatch_event(up2);
    check_true(up2.handled);
    check_null(box.capturing_element());
    check_false(doc->has_preview());
    check_equal(doc->snapshot().revision, before + 2);
    check_true(doc->snapshot().groups[0].collapsed);
    check_equal(doc->snapshot().groups[0].x, 72.0);
    check_equal(node_by_id(*doc, "alpha")->x, 87.0);
    check_equal(node_by_id(*doc, "beta")->x, 440.0);

    // A subthreshold click on that same proxy now expands, preserving the
    // exact original NodeId/PortId/EdgeId and one history step per gesture.
    auto down3 = gUIkits::Event::mouse_down(100, 110);
    auto up3 = gUIkits::Event::mouse_up(100, 110);
    box.dispatch_event(down3);
    box.dispatch_event(up3);
    check_true(up3.handled);
    check_false(doc->snapshot().groups[0].collapsed);
    check_equal(doc->snapshot().revision, before + 3);
    check_equal(doc->undo_count(), 3U);
    check_true(static_cast<bool>(doc->undo()));
    check_true(doc->snapshot().groups[0].collapsed);
    check_true(static_cast<bool>(doc->undo()));
    check_equal(doc->snapshot().groups[0].x, 40.0);
    check_equal(node_by_id(*doc, "alpha")->x, 55.0);
  }
}

spec("GraphCanvas M1a uses conservative bounded incremental orthogonal routing") {
  it("reroutes an UNRELATED path when a moved obstacle sweeps its clearance envelope") {
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(swept_obstacle_graph())));
    const auto baseline = model.snapshot();
    check_equal(baseline.routes.size(), 2U);
    check_equal(model.last_route_update().rerouted, 2U);
    check_true(model.last_route_update().full_rebuild);
    const auto *old_top = route_by_id(baseline, "top-route");
    const auto *old_bottom = route_by_id(baseline, "lower-route");
    check_not_null(old_top);
    check_not_null(old_bottom);
    if (!old_top || !old_bottom) return;

    check_true(static_cast<bool>(model.begin_move("blocker")));
    check_true(static_cast<bool>(model.preview_move(0, -180)));
    check_equal(model.snapshot().revision, baseline.revision);
    check_true(static_cast<bool>(model.commit_move()));
    check_equal(model.snapshot().revision, baseline.revision + 1);
    const auto *new_top = route_by_id(model.snapshot(), "top-route");
    const auto *new_bottom = route_by_id(model.snapshot(), "lower-route");
    check_not_null(new_top);
    check_not_null(new_bottom);
    if (!new_top || !new_bottom) return;
    check_false(route_points_identical(*old_top, *new_top));
    check_true(route_points_identical(*old_bottom, *new_bottom));
    const auto committed_top = *new_top; // not a dangling snapshot pointer after Undo
    check_equal(node_by_id(model, "top-left")->x, 30.0);
    check_equal(node_by_id(model, "lower-right")->y, 340.0);
    const auto &stats = model.last_route_update();
    check_equal(stats.committed_revision, model.snapshot().revision);
    check_equal(stats.total_routes, 2U);
    check_equal(stats.rerouted, 1U);
    check_equal(stats.reused, 1U);
    check_equal(stats.incident_invalidated, 0U);
    check_equal(stats.obstacle_invalidated, 1U);
    check_false(stats.full_rebuild);
    check_equal(stats.index_queries, 1U);
    check_true(stats.indexed_segments >= 2U);
    check_true(stats.segment_candidates <= stats.indexed_segments);

    // Independent whole-graph routing from scratch is a reference for the
    // genuinely dirty path, while the unrelated lower path is byte-for-byte
    // preserved. No smaller obstacle layout was used by the partial search.
    GraphEditDocument full;
    auto replay = model.snapshot();
    replay.routes.clear();
    check_true(static_cast<bool>(full.initialize(std::move(replay))));
    const auto *expected_top = route_by_id(full.snapshot(), "top-route");
    check_not_null(expected_top);
    if (expected_top) check_true(route_points_identical(*expected_top, *new_top));

    check_true(static_cast<bool>(model.undo()));
    const auto *undone = route_by_id(model.snapshot(), "top-route");
    check_not_null(undone);
    if (undone) check_true(route_points_identical(*old_top, *undone));
    check_equal(node_by_id(model, "blocker")->y, 210.0);
    check_equal(model.last_route_update().rerouted, 0U);
    check_true(static_cast<bool>(model.redo()));
    const auto *redone = route_by_id(model.snapshot(), "top-route");
    check_not_null(redone);
    if (redone) check_true(route_points_identical(committed_top, *redone));
    check_equal(node_by_id(model, "blocker")->y, 30.0);
    check_equal(model.snapshot().document_revision, model.snapshot().revision);
    check_equal(model.snapshot().geometry_revision, model.snapshot().revision);
  }

  it("uses a sorted segment index to exclude far-away route intervals") {
    GraphEditDocument model;
    auto graph = swept_obstacle_graph();
    graph.nodes.push_back({"far-start", 1800, 340, 100, 80, false});
    graph.nodes.push_back({"far-end", 2200, 340, 100, 80, false});
    graph.ports.push_back({"far-out", "far-start", gl::Side::East, 100, 40, true});
    graph.ports.push_back({"far-in", "far-end", gl::Side::West, 0, 40, false});
    graph.edges.push_back({"far-route", "far-out", "far-in"});
    check_true(static_cast<bool>(model.initialize(std::move(graph))));
    const auto old = model.snapshot();
    const auto *far_before = route_by_id(old, "far-route");
    check_not_null(far_before);
    if (!far_before) return;
    check_true(model.last_route_update().indexed_segments >= 3U);

    check_true(static_cast<bool>(model.begin_move("blocker")));
    check_true(static_cast<bool>(model.preview_move(0, -180)));
    check_true(static_cast<bool>(model.commit_move()));
    const auto &stats = model.last_route_update();
    check_false(stats.full_rebuild);
    check_equal(stats.index_queries, 1U);
    check_equal(stats.obstacle_invalidated, 1U);
    check_equal(stats.rerouted, 1U);
    check_equal(stats.reused, 2U);
    check_true(stats.segment_candidates < stats.indexed_segments);
    const auto *far_after = route_by_id(model.snapshot(), "far-route");
    check_not_null(far_after);
    if (far_after) check_true(route_points_identical(*far_before, *far_after));

    // Undo restores the indexed old revision. A subsequent NEW move must
    // query that revision's index, rather than stale segments from Redo.
    check_true(static_cast<bool>(model.undo()));
    check_equal(model.last_route_update().indexed_segments,
                model.snapshot().routes[0].points.size() - 1 +
                model.snapshot().routes[1].points.size() - 1 +
                model.snapshot().routes[2].points.size() - 1);
    check_true(static_cast<bool>(model.begin_move("blocker")));
    check_true(static_cast<bool>(model.preview_move(0, -180)));
    check_true(static_cast<bool>(model.commit_move()));
    check_equal(model.last_route_update().rerouted, 1U);
    check_equal(model.last_route_update().reused, 2U);
  }

  it("keeps routing budgets for 100, 500 and 1000 node documents") {
    GraphEditDocument model;
    GraphEditSnapshot data;
    for (int i = 0; i < 100; ++i) {
      data.nodes.push_back({"scale-" + std::to_string(i),
                            static_cast<double>(i) * 110.0,
                            10.0, 72.0, 38.0, false});
    }
    check_true(static_cast<bool>(model.initialize(data)));
    check_equal(model.snapshot().nodes.size(), 100U);
    check_equal(model.last_route_update().indexed_segments, 0U);
    for (const int count : {500, 1000}) {
      data.nodes.clear();
      for (int i = 0; i < count; ++i)
        data.nodes.push_back({"scale-" + std::to_string(i),
                              static_cast<double>(i) * 110.0,
                              10.0, 72.0, 38.0, false});
      const auto status = model.initialize(data);
      check_false(static_cast<bool>(status));
      check(status.error == GraphEditError::CapacityExceeded);
      check_equal(model.snapshot().nodes.size(), 100U);
      check_equal(model.snapshot().revision, std::uint64_t{1});
    }
  }

  it("reroutes only the newly CONNECTED edge while keeping old paths intact") {
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(swept_obstacle_graph(false))));
    const auto old = model.snapshot();
    check_equal(old.routes.size(), 1U);
    check_true(static_cast<bool>(
        model.connect("lower-out", "lower-in", "lower-route")));
    const auto *before = route_by_id(old, "top-route");
    const auto *after = route_by_id(model.snapshot(), "top-route");
    check_not_null(before);
    check_not_null(after);
    if (before && after) check_true(route_points_identical(*before, *after));
    check_equal(model.last_route_update().rerouted, 1U);
    check_equal(model.last_route_update().reused, 1U);
    check_equal(model.last_route_update().incident_invalidated, 1U);
    check_equal(model.last_route_update().obstacle_invalidated, 0U);
    check_false(model.last_route_update().full_rebuild);
  }

  it("keeps revision, route cache and history unchanged after rejected geometry") {
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(swept_obstacle_graph())));
    const auto before = model.snapshot();
    const auto stats = model.last_route_update();
    check_true(static_cast<bool>(model.begin_move("blocker")));
    check_true(static_cast<bool>(model.preview_move(-270, -180)));
    const auto rejected = model.commit_move(); // overlaps top-left
    check_false(static_cast<bool>(rejected));
    check(rejected.error == GraphEditError::InvalidGeometry);
    check_equal(model.snapshot().revision, before.revision);
    check_equal(model.snapshot().routes.size(), before.routes.size());
    check_equal(model.undo_count(), 0U);
    check_equal(model.last_route_update().committed_revision,
                stats.committed_revision);
    check_equal(model.last_route_update().rerouted, stats.rerouted);
    for (const auto &route : before.routes) {
      const auto *unchanged = route_by_id(model.snapshot(), route.edge_id);
      check_not_null(unchanged);
      if (unchanged) check_true(route_points_identical(route, *unchanged));
    }
  }

  it("invalidates incident edges but never moves a different node") {
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(example())));
    check_true(static_cast<bool>(model.begin_move("alpha")));
    check_true(static_cast<bool>(model.preview_move(32, 14)));
    check_true(static_cast<bool>(model.commit_move()));
    check_equal(model.last_route_update().rerouted, 1U);
    check_equal(model.last_route_update().reused, 0U);
    check_equal(model.last_route_update().incident_invalidated, 1U);
    check_equal(model.last_route_update().obstacle_invalidated, 0U);
    check_equal(node_by_id(model, "beta")->x, 440.0);
    check_false(model.last_route_update().full_rebuild);
  }
}

spec("GraphCanvas M1b real routing scale and frame-budget evidence") {
  it("measures the actual 100-node / 49-edge native commit, not a mock layout") {
    GraphEditSnapshot source;
    for (int i = 0; i < 49; ++i) {
      const auto label = std::to_string(i);
      const double y = static_cast<double>(i) * 70.0;
      source.nodes.push_back({"s-" + label, 20.0, y, 80.0, 36.0, false});
      source.nodes.push_back({"t-" + label, 400.0, y, 80.0, 36.0, false});
      source.ports.push_back({"o-" + label, "s-" + label,
                              gl::Side::East, 80.0, 18.0, true});
      source.ports.push_back({"i-" + label, "t-" + label,
                              gl::Side::West, 0.0, 18.0, false});
      source.edges.push_back({"e-" + label, "o-" + label, "i-" + label});
    }
    const double affected_row = 25.0 * 70.0;
    // Existing blocker is clear of route #25 and its neighbor #26.
    // Moving it 44 world units upward blocks route #25 only.
    source.nodes.push_back({"blocker", 230.0, affected_row + 38.0,
                             40.0, 24.0, false});
    source.nodes.push_back({"parked", 1200.0, 4000.0, 40.0, 24.0, false});
    GraphEditDocument model;
    const auto setup_start = std::chrono::steady_clock::now();
    check_true(static_cast<bool>(model.initialize(std::move(source))));
    const auto setup_us = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - setup_start).count();
    check_equal(model.snapshot().nodes.size(), 100U);
    check_equal(model.snapshot().routes.size(), 49U);
    check_true(model.last_route_update().indexed_segments >= 49U);

    std::vector<std::int64_t> samples_us;
    samples_us.reserve(8);
    std::size_t biggest_candidates = 0;
    std::size_t biggest_reroute = 0;
    std::size_t total_y_axis_queries = 0;
    for (int repetition = 0; repetition < 8; ++repetition) {
      const double delta = (repetition % 2 == 0) ? -44.0 : 44.0;
      const auto began = std::chrono::steady_clock::now();
      check_true(static_cast<bool>(model.begin_move("blocker")));
      check_true(static_cast<bool>(model.preview_move(0.0, delta)));
      check_true(static_cast<bool>(model.commit_move()));
      const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
          std::chrono::steady_clock::now() - began).count();
      samples_us.push_back(elapsed);
      const auto &stats = model.last_route_update();
      check_equal(stats.total_routes, 49U);
      check_equal(stats.index_queries, 1U);
      check_equal(stats.rerouted + stats.reused, 49U);
      check_true(stats.rerouted < 49U);
      // All 49 horizontal routes overlap the same X interval. A correct
      // x-index may enumerate every segment, before exact Y filtering.
      // Do not invent an x-pruning ratio where the fixture cannot yield one.
      check_true(stats.segment_candidates < stats.queried_segments);
      check_equal(stats.y_axis_queries, 1U);
      total_y_axis_queries += stats.y_axis_queries;
      biggest_candidates = std::max(biggest_candidates, stats.segment_candidates);
      biggest_reroute = std::max(biggest_reroute, stats.rerouted);
    }

    std::sort(samples_us.begin(), samples_us.end());
    const auto p50 = samples_us[3];
    const auto p95 = samples_us[7];
    check_true(p50 >= 0 && p95 >= p50);
    check_equal(model.snapshot().revision, std::uint64_t{9});
    check_equal(node_by_id(model, "blocker")->y, affected_row + 38.0);
    check_equal(total_y_axis_queries, 8U);
    // Measured on the actual CI host: report, never assert a fabricated
    // platform-independent latency SLA or invent 500/1000-node performance.
    std::cout << "GRAPH_CANVAS_M1B_MEASURE"
              << " nodes=100 routes=49"
              << " samples=8"
              << " initial_full_routing_us=" << setup_us
              << " edit_commit_p50_us=" << p50
              << " edit_commit_p95_us=" << p95
              << " max_dirty_routes=" << biggest_reroute
              << " max_index_candidates=" << biggest_candidates
              << " y_axis_queries=" << total_y_axis_queries
              << " queried_segments=" << model.last_route_update().queried_segments
              << " indexed_segments=" << model.last_route_update().indexed_segments
              << std::endl;
  }
}

spec("GraphCanvas M1b immutable native graph worker and revision gate") {
  it("prepares on a separate thread and publishes only through its owner") {
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(swept_obstacle_graph())));
    const auto baseline = model.snapshot();
    charts::ui::GraphRouteWorker worker;
    check_true(static_cast<bool>(worker.submit_move(
        model, "blocker", 0.0, -180.0, 17)));
    check_true(worker.pending());
    worker.wait();
    auto ready = worker.poll();
    check_true(static_cast<bool>(ready));
    if (!ready) return;
    check_true(static_cast<bool>(ready->status()));
    check_equal(ready->baseline_revision(), baseline.revision);
    check_true(static_cast<bool>(
        model.accept_prepared_move(std::move(*ready), 17)));
    check_equal(model.snapshot().revision, baseline.revision + 1);
    check_equal(model.snapshot().document_revision, baseline.document_revision + 1);
    check_equal(model.snapshot().geometry_revision, baseline.geometry_revision + 1);
    check_equal(node_by_id(model, "blocker")->y, 30.0);
    check_equal(model.last_route_update().rerouted, 1U);
    check_equal(model.last_route_update().reused, 1U);
    check_true(model.last_route_update().index_queries >= 1U);
    check_equal(model.undo_count(), 1U);
    check_false(worker.pending());
    check_true(static_cast<bool>(model.undo()));
    check_equal(node_by_id(model, "blocker")->y, 210.0);
    check_true(static_cast<bool>(model.redo()));
    check_equal(node_by_id(model, "blocker")->y, 30.0);
  }

  it("rejects a result from another document with matching revisions") {
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(example())));
    GraphEditDocument other;
    check_true(static_cast<bool>(other.initialize(example())));
    GraphEditDocument copy = model;
    constexpr std::uint64_t mount = 17;
    charts::ui::GraphRouteWorker worker;
    check_true(static_cast<bool>(worker.submit_move(model, "alpha", 32.0, 14.0, mount)));
    worker.wait();
    auto ready = worker.poll();
    check_true(static_cast<bool>(ready));
    if (!ready) return;
    check_true(static_cast<bool>(ready->status()));
    for (auto *target : {&other, &copy}) {
      check_equal(target->snapshot().revision, model.snapshot().revision);
      const auto rejected = target->accept_prepared_move(std::move(*ready), mount);
      check(rejected.error == GraphEditError::Conflict);
      if (rejected) return;
      check_equal(node_by_id(*target, "alpha")->x, 55.0);
      check_equal(target->undo_count(), 0U);
    }
    check_true(static_cast<bool>(model.accept_prepared_move(std::move(*ready), mount)));
    check_equal(node_by_id(model, "alpha")->x, 87.0);
  }

  it("rejects a completed but STALE result after another owner commit") {
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(example())));
    charts::ui::GraphRouteWorker worker;
    check_true(static_cast<bool>(
        worker.submit_move(model, "alpha", 32.0, 14.0, 22)));
    // A synchronous native edit wins, regardless of which thread finished.
    check_true(static_cast<bool>(model.begin_move("alpha")));
    check_true(static_cast<bool>(model.preview_move(20.0, 0.0)));
    check_true(static_cast<bool>(model.commit_move()));
    const auto version = model.snapshot().revision;
    worker.wait();
    auto stale = worker.poll();
    check_true(static_cast<bool>(stale));
    if (!stale) return;
    check_true(static_cast<bool>(stale->status()));
    const auto rejected = model.accept_prepared_move(std::move(*stale), 22);
    check_false(static_cast<bool>(rejected));
    check(rejected.error == GraphEditError::Conflict);
    check_equal(node_by_id(model, "alpha")->x, 75.0);
    check_equal(model.snapshot().revision, version);
    check_equal(model.undo_count(), 1U);
    check_equal(model.last_route_update().committed_revision, version);
  }

  it("rejects canceled work even when A* completed before cancellation") {
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(example())));
    charts::ui::GraphRouteWorker worker;
    check_true(static_cast<bool>(
        worker.submit_move(model, "alpha", 32.0, 14.0, 23)));
    worker.wait();
    worker.cancel(); // Explicit cancellation wins even over completed A*.
    auto canceled = worker.poll();
    check_true(static_cast<bool>(canceled));
    if (!canceled) return;
    check_false(static_cast<bool>(canceled->status()));
    check(canceled->status().error == GraphEditError::Conflict);
    const auto rejected = model.accept_prepared_move(std::move(*canceled), 23);
    check_false(static_cast<bool>(rejected));
    check_equal(model.snapshot().revision, std::uint64_t{1});
    check_equal(node_by_id(model, "alpha")->x, 55.0);
    check_equal(model.undo_count(), 0U);
  }

  it("revokes a completed handoff if canceled after poll") {
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(example())));
    charts::ui::GraphRouteWorker worker;
    check_true(static_cast<bool>(
        worker.submit_move(model, "alpha", 32.0, 14.0, 28)));
    worker.wait();
    auto result = worker.poll();
    check_true(static_cast<bool>(result));
    if (!result) return;
    check_true(static_cast<bool>(result->status()));
    worker.cancel(); // Future consumed, but its result retains the token.
    const auto rejected = model.accept_prepared_move(std::move(*result), 28);
    check_false(static_cast<bool>(rejected));
    check(rejected.error == GraphEditError::Conflict);
    check_equal(model.snapshot().revision, std::uint64_t{1});
    check_equal(model.undo_count(), 0U);
  }

  it("superseding a polled result invalidates its publication token") {
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(example())));
    charts::ui::GraphRouteWorker worker;
    check_true(static_cast<bool>(
        worker.submit_move(model, "alpha", 32.0, 14.0, 35)));
    worker.wait();
    auto old_result = worker.poll();
    check_true(static_cast<bool>(old_result));
    if (!old_result) return;
    check_true(static_cast<bool>(old_result->status()));
    check_true(static_cast<bool>(
        worker.submit_move(model, "alpha", 24.0, 12.0, 35)));
    const auto rejected = model.accept_prepared_move(
        std::move(*old_result), 35);
    check_false(static_cast<bool>(rejected));
    check(rejected.error == GraphEditError::Conflict);
    worker.wait();
    auto current = worker.poll();
    check_true(static_cast<bool>(current));
    if (!current) return;
    check_true(static_cast<bool>(current->status()));
    check_true(static_cast<bool>(
        model.accept_prepared_move(std::move(*current), 35)));
    check_equal(node_by_id(model, "alpha")->x, 79.0);
    check_equal(model.snapshot().revision, std::uint64_t{2});
    check_equal(model.undo_count(), 1U);
  }

  it("rejects an old widget mount token without touching committed geometry") {
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(example())));
    charts::ui::GraphRouteWorker worker;
    check_true(static_cast<bool>(
        worker.submit_move(model, "alpha", 32.0, 14.0, 31)));
    worker.wait();
    auto ready = worker.poll();
    check_true(static_cast<bool>(ready));
    if (!ready) return;
    check_true(static_cast<bool>(ready->status()));
    const auto rejected = model.accept_prepared_move(std::move(*ready), 32);
    check_false(static_cast<bool>(rejected));
    check(rejected.error == GraphEditError::Conflict);
    check_equal(model.snapshot().revision, std::uint64_t{1});
    check_equal(node_by_id(model, "alpha")->x, 55.0);
  }

  it("prevents document replacement ABA by increasing revision at initialize") {
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(example())));
    charts::ui::GraphRouteWorker worker;
    check_true(static_cast<bool>(
        worker.submit_move(model, "alpha", 32.0, 14.0, 40)));
    auto new_document = example(false);
    check_true(static_cast<bool>(model.initialize(std::move(new_document))));
    check_equal(model.snapshot().revision, std::uint64_t{2});
    worker.wait();
    auto old = worker.poll();
    check_true(static_cast<bool>(old));
    if (!old) return;
    check_true(static_cast<bool>(old->status()));
    const auto rejected = model.accept_prepared_move(std::move(*old), 40);
    check_false(static_cast<bool>(rejected));
    check(rejected.error == GraphEditError::Conflict);
    check_equal(model.snapshot().edges.size(), 0U);
    check_equal(model.snapshot().revision, std::uint64_t{2});
  }

  it("joins a canceled worker before its owner releases the input snapshot") {
    GraphEditDocument model;
    check_true(static_cast<bool>(model.initialize(example())));
    {
      charts::ui::GraphRouteWorker worker;
      check_true(static_cast<bool>(
          worker.submit_move(model, "alpha", 32.0, 14.0, 91)));
      worker.cancel();
      // Destructor does not detach a task that could outlive its snapshots.
    }
    check_equal(model.snapshot().revision, std::uint64_t{1});
    check_false(model.has_preview());
    check_equal(model.undo_count(), 0U);
    check_true(static_cast<bool>(model.begin_move("alpha")));
    model.cancel_move();
  }
}

spec("GraphCanvas M1c optional mounted async owner-frame causality") {
  it("keeps MouseUp uncommitted, then applies the exact result on the Box frame") {
    auto model = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(model->initialize(example())));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(
            registry, model, charts::ui::GraphCanvasRoutingMode::AsyncCommit)));
    auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"GraphAsync\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    auto mounted = gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry);
    check_true(static_cast<bool>(mounted));
    if (!mounted) return;
    auto *root = box.get_by_id("root");
    auto *graph = box.get_by_id("graph");
    check_not_null(root);
    check_not_null(graph);
    if (!root || !graph) return;
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    check_equal(*graph->attribute("data-routing"), "idle");
    const auto old_revision = model->snapshot().revision;
    auto down = gUIkits::Event::mouse_down(85, 56);
    auto move = gUIkits::Event::mouse_move(117, 70);
    auto up = gUIkits::Event::mouse_up(117, 70);
    box.dispatch_event(down);
    box.dispatch_event(move);
    check_true(model->has_preview());
    box.dispatch_event(up);
    check_true(up.handled);
    check_null(box.capturing_element());
    check_false(model->has_preview());
    check_equal(model->snapshot().revision, old_revision);
    check_equal(node_by_id(*model, "alpha")->x, 55.0);
    check_equal(*graph->attribute("data-routing"), "pending");

    // Real Box owner-thread frames, not calls directly into the graph worker.
    for (int i = 0; i < 256 && model->snapshot().revision == old_revision; ++i) {
      box.update_time(1.0f);
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    check_equal(model->snapshot().revision, old_revision + 1);
    check_equal(node_by_id(*model, "alpha")->x, 87.0);
    check_equal(model->snapshot().routes.size(), 1U);
    check_equal(model->undo_count(), 1U);
    check_equal(*graph->attribute("data-routing"), "committed");
    gUIkits::RenderCommandList commands(gUIkits::graphics::RendererCapabilities{});
    auto *native = dynamic_cast<gUIkits::NativeCanvasWidget *>(graph->widget);
    check_not_null(native);
    if (native) {
      native->emit_render_commands(*graph, commands);
      check_true(commands.commands().size() > 6U);
    }

    // The next edit may be canceled while the background A* is running.
    auto down2 = gUIkits::Event::mouse_down(110, 70);
    auto move2 = gUIkits::Event::mouse_move(135, 85);
    auto up2 = gUIkits::Event::mouse_up(135, 85);
    box.dispatch_event(down2);
    box.dispatch_event(move2);
    box.dispatch_event(up2);
    check_true(up2.handled);
    check_equal(model->snapshot().revision, old_revision + 1);
    auto escape = gUIkits::Event::key_down(gUIkits::KeyCode::Escape);
    box.dispatch_event(escape);
    check_true(escape.handled);
    check_equal(*graph->attribute("data-routing"), "canceled");
    // New gestures are accepted only after a frame drains the canceled job.
    for (int i = 0; i < 256 && !box.capturing_element(); ++i) {
      box.update_time(1.0f);
      auto restart = gUIkits::Event::mouse_down(110, 70);
      box.dispatch_event(restart);
      if (!box.capturing_element())
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    check_true(box.capturing_element() == graph);
    auto release = gUIkits::Event::mouse_up(110, 70);
    box.dispatch_event(release);
    check_null(box.capturing_element());
    check_equal(*graph->attribute("data-routing"), "canceled");
    check_equal(model->snapshot().revision, old_revision + 1);
    check_equal(node_by_id(*model, "alpha")->x, 87.0);
    check_equal(model->undo_count(), 1U);
  }

  it("retiring a mounted pending async Widget joins without publishing") {
    auto model = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(model->initialize(example())));
    const auto baseline = model->snapshot();
    {
      auto registry = gUIkits::components::standard_registry();
      check_false(static_cast<bool>(
          charts::ui::register_graph_canvas_widget(
              registry, model, charts::ui::GraphCanvasRoutingMode::AsyncCommit)));
      const auto compiled = gUIkits::compile_ui_xml(
          "<ui name=\"GraphAsyncRetire\"><main id=\"root\">"
          "<graph id=\"graph\" /></main></ui>");
      check_true(static_cast<bool>(compiled));
      if (!compiled) return;
      gUIkits::Box box(nullptr);
      check_true(static_cast<bool>(gUIkits::UiDocumentInstantiator::instantiate(
          box, *compiled.program, registry)));
      auto *root = box.get_by_id("root");
      auto *graph = box.get_by_id("graph");
      if (!root || !graph) return;
      root->set_layout_bounds(0, 0, 832, 160);
      graph->set_layout_bounds(0, 0, 832, 160);
      auto down = gUIkits::Event::mouse_down(85, 56);
      auto move = gUIkits::Event::mouse_move(117, 70);
      auto up = gUIkits::Event::mouse_up(117, 70);
      box.dispatch_event(down);
      box.dispatch_event(move);
      box.dispatch_event(up);
      check_equal(*graph->attribute("data-routing"), "pending");
      // The only owner here is the mounted Widget. No Box->update_time frame
      // has accepted a result, even if the A* future already completed.
    }
    check_equal(model->snapshot().revision, baseline.revision);
    check_equal(node_by_id(*model, "alpha")->x, 55.0);
    check_equal(model->snapshot().routes.size(), baseline.routes.size());
    check_equal(model->undo_count(), 0U);
  }
}

spec("GraphCanvas M0 uses real gUIkits Box-owned XML and EventDispatcher") {
  it("captures off-node moves, cancels Escape/focus loss, connects and paints") {
    auto model = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(model->initialize(example(false))));
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(registry, model)));
    auto compiled = gUIkits::compile_ui_xml(
      "<ui name=\"GraphCanvas\"><main id=\"root\">"
      "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    const auto installed = gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry);
    check_true(static_cast<bool>(installed));
    if (!installed) return;

    auto *root = box.get_by_id("root");
    auto *graph = box.get_by_id("graph");
    check_not_null(root);
    check_not_null(graph);
    if (!root || !graph) return;
    root->set_layout_bounds(0, 0, 832, 160);
    graph->set_layout_bounds(0, 0, 832, 160);
    auto *native = dynamic_cast<gUIkits::NativeCanvasWidget *>(graph->widget);
    check_not_null(native);
    if (!native) return;

    // The same Box owns real semantic Elements, not an invisible private
    // graph scene. These can be found with ordinary CSS/selectors.
    auto semantic_nodes = box.query_selector_all("#graph > graph-node");
    auto semantic_ports = box.query_selector_all("#graph > graph-port");
    check_equal(semantic_nodes.size(), 2U);
    check_equal(semantic_ports.size(), 2U);
    check_equal(graph->child_count(), 4U);
    check_equal(*graph->attribute("role"), "region");
    gUIkits::Element *node_alpha = nullptr;
    gUIkits::Element *port_source = nullptr;
    for (auto *child : graph->children()) {
      auto *part = static_cast<gUIkits::Element *>(child);
      const auto *name = part->attribute("part");
      if (name && *name == "node:alpha") node_alpha = part;
      if (name && *name == "port:source") port_source = part;
    }
    check_not_null(node_alpha);
    check_not_null(port_source);
    if (!node_alpha || !port_source) return;
    check_equal(*node_alpha->attribute("data-node-id"), "alpha");
    check_equal(*node_alpha->attribute("aria-hidden"), "false");
    check_equal(*node_alpha->attribute("aria-current"), "false");
    check_equal(*port_source->attribute("data-direction"), "output");
    check_equal(*port_source->attribute("aria-hidden"), "false");
    check_true(native->paints_part_box("node:alpha"));
    check_true(native->paints_part_box("port:source"));
    check_false(native->paints_part_box("other"));
    const auto *stable_semantic_node = node_alpha;

    // An ordinary click and sub-threshold drift never create a preview,
    // route recomputation, or Undo transaction.
    const auto click_revision = model->snapshot().revision;
    auto click_down = gUIkits::Event::mouse_down(85, 56);
    box.dispatch_event(click_down);
    check_true(click_down.handled);
    check(box.capturing_element() == graph);
    auto micro_move = gUIkits::Event::mouse_move(87, 57);
    box.dispatch_event(micro_move);
    check_true(micro_move.handled);
    check_false(model->has_preview());
    check_equal(*node_alpha->attribute("aria-current"), "true");
    auto click_up = gUIkits::Event::mouse_up(87, 57);
    box.dispatch_event(click_up);
    check_true(click_up.handled);
    check_null(box.capturing_element());
    check_equal(model->snapshot().revision, click_revision);
    check_equal(model->undo_count(), 0U);

    auto down = gUIkits::Event::mouse_down(85, 56);
    box.dispatch_event(down);
    check_false(model->has_preview());
    check_true(down.handled);
    check(box.capturing_element() == graph);
    auto move = gUIkits::Event::mouse_move(117, 70);
    box.dispatch_event(move);
    check_true(move.handled);
    check_true(model->has_preview());
    check_equal(node_by_id(*model, "alpha")->x, 55.0);
    check_equal(node_alpha->x(), 87.0F); // semantic part follows PREVIEW only
    check_equal(port_source->x(), 205.0F); // moved port center = 212
    auto up = gUIkits::Event::mouse_up(117, 70);
    box.dispatch_event(up);
    check_true(up.handled);
    check_null(box.capturing_element());
    check_false(model->has_preview());
    check_equal(node_by_id(*model, "alpha")->x, 87.0);

    auto cancel_down = gUIkits::Event::mouse_down(110, 70);
    box.dispatch_event(cancel_down);
    check_false(model->has_preview());
    auto cancel_move = gUIkits::Event::mouse_move(130, 90);
    box.dispatch_event(cancel_move);
    check_true(model->has_preview());
    auto esc = gUIkits::Event::key_down(gUIkits::KeyCode::Escape);
    box.dispatch_event(esc);
    check_true(esc.handled);
    check_false(model->has_preview());
    check_null(box.capturing_element());
    check_equal(node_by_id(*model, "alpha")->x, 87.0);

    auto blur_down = gUIkits::Event::mouse_down(110, 70);
    box.dispatch_event(blur_down);
    check_false(model->has_preview());
    auto blur_move = gUIkits::Event::mouse_move(135, 80);
    box.dispatch_event(blur_move);
    check_true(model->has_preview());
    box.set_focus(nullptr);
    check_false(model->has_preview());
    check_null(box.capturing_element());

    // The real measured ports now lie at alpha (212, 86) and beta (440, 72).
    auto connect_down = gUIkits::Event::mouse_down(212, 86);
    box.dispatch_event(connect_down);
    check_true(connect_down.handled);
    check(box.capturing_element() == graph);
    auto connect_move = gUIkits::Event::mouse_move(440, 72);
    box.dispatch_event(connect_move);
    auto connect_up = gUIkits::Event::mouse_up(440, 72);
    box.dispatch_event(connect_up);
    check_true(connect_up.handled);
    check_null(box.capturing_element());
    check_equal(model->snapshot().edges.size(), 1U);
    check_equal(model->snapshot().routes.size(), 1U);
    check(node_alpha == stable_semantic_node);
    // Keyboard editing uses the same document transaction / router path.
    auto key_right = gUIkits::Event::key_down(gUIkits::KeyCode::Right);
    box.dispatch_event(key_right);
    check_true(key_right.handled);
    check_equal(node_by_id(*model, "alpha")->x, 95.0);
    check_equal(node_alpha->x(), 95.0F);
    auto undo_key = gUIkits::Event::key_down(
        gUIkits::KeyCode::Z, static_cast<int>(gUIkits::KeyMod::Control));
    box.dispatch_event(undo_key);
    check_true(undo_key.handled);
    check_equal(node_by_id(*model, "alpha")->x, 87.0);
    auto redo_key = gUIkits::Event::key_down(
        gUIkits::KeyCode::Y, static_cast<int>(gUIkits::KeyMod::Control));
    box.dispatch_event(redo_key);
    check_true(redo_key.handled);
    check_equal(node_by_id(*model, "alpha")->x, 95.0);

    gUIkits::RenderCommandList render(gUIkits::graphics::RendererCapabilities{});
    native->emit_render_commands(*graph, render);
    check_true(render.commands().size() > 6);
  }

  it("isolates two mounted native GraphCanvas models and capture owners") {
    auto first = std::make_shared<GraphEditDocument>();
    auto second = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(first->initialize(example(false))));
    check_true(static_cast<bool>(second->initialize(example(false))));
    auto registry_a = gUIkits::components::standard_registry();
    auto registry_b = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(charts::ui::register_graph_canvas_widget(
        registry_a, first)));
    check_false(static_cast<bool>(charts::ui::register_graph_canvas_widget(
        registry_b, second)));
    const auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"TwoGraphs\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box_a(nullptr), box_b(nullptr);
    check_true(static_cast<bool>(gUIkits::UiDocumentInstantiator::instantiate(
        box_a, *compiled.program, registry_a)));
    check_true(static_cast<bool>(gUIkits::UiDocumentInstantiator::instantiate(
        box_b, *compiled.program, registry_b)));
    auto *a = box_a.get_by_id("graph"), *b = box_b.get_by_id("graph");
    check_not_null(a);
    check_not_null(b);
    if (!a || !b) return;
    for (auto *elem : {a, b}) elem->set_layout_bounds(0, 0, 832, 160);
    box_a.get_by_id("root")->set_layout_bounds(0, 0, 832, 160);
    box_b.get_by_id("root")->set_layout_bounds(0, 0, 832, 160);

    auto down_a = gUIkits::Event::mouse_down(85, 56);
    box_a.dispatch_event(down_a);
    auto move_a = gUIkits::Event::mouse_move(117, 70);
    box_a.dispatch_event(move_a);
    check_true(first->has_preview());
    check_false(second->has_preview());
    check(box_a.capturing_element() == a);
    check_null(box_b.capturing_element());

    auto down_b = gUIkits::Event::mouse_down(85, 56);
    box_b.dispatch_event(down_b);
    auto move_b = gUIkits::Event::mouse_move(105, 64);
    box_b.dispatch_event(move_b);
    check_true(second->has_preview());
    check(box_b.capturing_element() == b);
    check_equal(first->snapshot().revision, std::uint64_t{1});
    check_equal(second->snapshot().revision, std::uint64_t{1});

    auto esc_a = gUIkits::Event::key_down(gUIkits::KeyCode::Escape);
    box_a.dispatch_event(esc_a);
    check_true(esc_a.handled);
    check_false(first->has_preview());
    check_true(second->has_preview());
    check_null(box_a.capturing_element());
    check(box_b.capturing_element() == b);

    auto up_b = gUIkits::Event::mouse_up(105, 64);
    box_b.dispatch_event(up_b);
    check_true(up_b.handled);
    check_false(second->has_preview());
    check_null(box_b.capturing_element());
    check_equal(node_by_id(*first, "alpha")->x, 55.0);
    check_equal(node_by_id(*second, "alpha")->x, 75.0);
    check_equal(first->undo_count(), 0U);
    check_equal(second->undo_count(), 1U);
  }

  it("retires an in-progress edit when the Box owning its Widget is destroyed") {
    auto document = std::make_shared<GraphEditDocument>();
    check_true(static_cast<bool>(document->initialize(example(false))));
    const auto committed = document->snapshot();
    {
      auto registry = gUIkits::components::standard_registry();
      check_false(static_cast<bool>(
          charts::ui::register_graph_canvas_widget(registry, document)));
      auto compiled = gUIkits::compile_ui_xml(
          "<ui name=\"GraphRetirement\"><main id=\"root\">"
          "<graph id=\"graph\" /></main></ui>");
      check_true(static_cast<bool>(compiled));
      if (!compiled) return;
      gUIkits::Box box(nullptr);
      const auto result = gUIkits::UiDocumentInstantiator::instantiate(
          box, *compiled.program, registry);
      check_true(static_cast<bool>(result));
      if (!result) return;
      box.get_by_id("root")->set_layout_bounds(0, 0, 832, 160);
      box.get_by_id("graph")->set_layout_bounds(0, 0, 832, 160);
      auto down = gUIkits::Event::mouse_down(85, 56);
      auto drag = gUIkits::Event::mouse_move(117, 70);
      box.dispatch_event(down);
      box.dispatch_event(drag);
      check_true(document->has_preview());
      check(box.capturing_element() == box.get_by_id("graph"));
    }
    check_false(document->has_preview());
    check_equal(document->snapshot().revision, committed.revision);
    check_equal(node_by_id(*document, "alpha")->x, 55.0);
    check_equal(document->undo_count(), 0U);
    // A fresh mount may edit the SAME authoritative document after retirement.
    check_true(static_cast<bool>(document->begin_move("alpha")));
    document->cancel_move();
  }

  it("rejects over-budget semantic parts before publishing a mounted graph") {
    auto document = std::make_shared<GraphEditDocument>();
    auto source = example(false);
    // gLayout accepts measured ports independently, but Box's existing
    // subtree borrower inspector caps each Widget at 1024 owned parts.
    for (int i = 0; i < 1023; ++i) {
      source.ports.push_back({"extra-" + std::to_string(i),
                               "alpha", gl::Side::East, 125.0, 36.0, true});
    }
    check_true(static_cast<bool>(document->initialize(std::move(source))));
    check_true(document->snapshot().nodes.size() +
               document->snapshot().ports.size() > 1024U);
    auto registry = gUIkits::components::standard_registry();
    check_false(static_cast<bool>(
        charts::ui::register_graph_canvas_widget(registry, document)));
    auto compiled = gUIkits::compile_ui_xml(
        "<ui name=\"OverCapacity\"><main id=\"root\">"
        "<graph id=\"graph\" /></main></ui>");
    check_true(static_cast<bool>(compiled));
    if (!compiled) return;
    gUIkits::Box box(nullptr);
    const auto build = gUIkits::UiDocumentInstantiator::instantiate(
        box, *compiled.program, registry);
    check_false(static_cast<bool>(build));
    check(build.error.code == gUIkits::UiDocumentErrorCode::BuildFailed);
    check_null(box.root());
    check_null(box.get_by_id("graph"));
    check_equal(document->snapshot().revision, std::uint64_t{1});
  }
}
