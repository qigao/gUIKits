#include "tinytest.hpp"
#include <flexinfographic.h>

using namespace flex::modules::infographic;

suite("Infographic public API") {
  it("parses labels and descriptions with numeric punctuation") {
    FlexInfographic flex;

    std::string infographic_text = R"(
infographic list-grid-badge-card
data
  title Key Metrics
  desc Annual performance overview
  items
    - label Total Revenue
      desc 12.8M YoY +23.5%
    - label New Customers
      desc 3280 YoY +45%
    - label Satisfaction
      desc 94.6% Industry leading
)";

    auto result = flex.parse(infographic_text);

    check(result.success && result.infographic);
    check(result.infographic->template_type == TemplateType::ListGridBadgeCard);
    check(result.infographic->category == TemplateCategory::List);
    check(result.infographic->get_title() == "Key Metrics");
    check(result.infographic->get_desc() == "Annual performance overview");

    check(result.infographic->items.size() == 3);

    const auto &first_item = result.infographic->items[0];
    check(first_item->label == "Total Revenue");
    check(first_item->desc.has_value());
    check(first_item->desc == "12.8M YoY + 23.5%");
  }

  it("validates nested SWOT data") {
    FlexInfographic flex;

    std::string swot_text = R"(
infographic compare-swot
data
  title Strategic Analysis
  items
    - label Strengths
      children
        - label Strong R&D
        - label Complete supply chain
    - label Weaknesses
      children
        - label Limited brand awareness
        - label High costs
    - label Opportunities
      children
        - label Digital transformation
        - label Emerging markets
    - label Threats
      children
        - label Intense competition
        - label Market changes
)";

    auto result = flex.parse(swot_text);
    check(result.success && result.infographic);
    check(result.infographic->template_type == TemplateType::CompareSwot);
    check(result.infographic->validate());
  }

  it("parses all inline palette entries") {
    FlexInfographic flex;

    std::string themed_text = R"(
infographic list-grid-badge-card
data
  title Themed Infographic
  items
    - label Item 1
      desc Description 1
    - label Item 2
      desc Description 2
theme
  palette #3b82f6 #8b5cf6 #f97316
)";

    auto result = flex.parse(themed_text);
    check(result.success && result.infographic);

    const auto &theme = result.infographic->get_theme();
    check(theme.palette.size() == 3);
    check(theme.palette[0] == "#3b82f6");
    check(theme.palette[1] == "#8b5cf6");
    check(theme.palette[2] == "#f97316");
  }

  it("evaluates arithmetic and clamp expressions") {
    FlexInfographic flex;

    std::string text = R"(
infographic list-grid-badge-card
data
  items
    - label Calculated
      value 10 + 5 * 2
    - label Clamped
      value clamp(120 / 2, 0, 50)
)";

    auto result = flex.parse(text);
    check(result.success && result.infographic);
    check(result.infographic->items.size() == 2);
    check(result.infographic->items[0]->value.value_or(0) == 20);
    check(result.infographic->items[1]->value.value_or(0) == 50);
  }

  it("emits a complete dashboard SVG") {
    FlexInfographic flex;

    std::string simple_text = R"(
infographic list-grid-badge-card
data
  title Test Dashboard
  items
    - label Metric 1
      desc Value 1
    - label Metric 2
      desc Value 2
)";

    std::string svg = flex.infographic_to_svg(simple_text);

    check(!svg.empty());
    check(svg.find("<svg") != std::string::npos);
    check(svg.find("</svg>") != std::string::npos);
    check(svg.find("Test Dashboard") != std::string::npos);
    check(svg.find("Metric 1") != std::string::npos);
    check(svg.find("Metric 2") != std::string::npos);
  }

  it("parses KPI and timeline helper output") {
    auto kpi_text = create_kpi_dashboard(
        {{"Revenue", "12.8M | +23%"}, {"Users", "45K | +15%"}, {"Satisfaction", "94.6% | +2%"}});

    FlexInfographic flex;
    auto result = flex.parse(kpi_text);
    check(result.success && result.infographic);
    check(result.infographic->items.size() == 3);

    auto timeline_text = create_timeline({{"Q1 2024", "Planning phase"},
                                          {"Q2 2024", "Development"},
                                          {"Q3 2024", "Testing"},
                                          {"Q4 2024", "Launch"}});

    result = flex.parse(timeline_text);
    check(result.success && result.infographic);
    check(result.infographic->template_type == TemplateType::SequenceTimelineSimple);
  }

  it("lists and resolves built-in templates") {
    auto templates = FlexInfographic::get_available_templates();
    check(!templates.empty());
    check(templates.size() == static_cast<std::size_t>(TemplateType::CustomComposed));

    auto list_templates = FlexInfographic::get_templates_by_category(TemplateCategory::List);
    check(!list_templates.empty());

    auto chart_templates = FlexInfographic::get_templates_by_category(TemplateCategory::Chart);
    check(!chart_templates.empty());

    check(FlexInfographic::validate_template_name("list-grid-badge-card"));
    check(!FlexInfographic::validate_template_name("invalid-template-name"));

    std::string desc = FlexInfographic::get_template_description(TemplateType::ListGridBadgeCard);
    check(!desc.empty());
    check(desc.find("KPI") != std::string::npos);
  }

  it("reports malformed input and unknown templates") {
    FlexInfographic flex;

    std::string invalid_text = "invalid syntax here";
    auto result = flex.parse(invalid_text);
    check(!result.success);
    check(result.has_error());

    result = flex.parse("");
    check(!result.success);

    std::string invalid_template = R"(
infographic invalid-template-name
data
  items
    - label Test
)";

    result = flex.parse(invalid_template);
    check(!result.success);
    check(result.get_error().find("Unknown infographic template") != std::string::npos);
  }

  it("preserves KPI labels in generated SVG") {
    FlexInfographic flex;

    std::string dashboard_text = create_kpi_dashboard({{"Total Revenue", "12.8M | +23.5%"},
                                                       {"New Customers", "3,280 | +45%"},
                                                       {"Satisfaction", "94.6% | Industry leading"},
                                                       {"Market Share", "18.5% | Rank #2"}});

    std::string svg = flex.infographic_to_svg(dashboard_text);
    check(!svg.empty());
    check(svg.find("<svg") != std::string::npos);
    check(svg.find("Total Revenue") != std::string::npos);
    check(svg.find("</svg>") != std::string::npos);
  }

  it("reports item counts for comparisons, quadrants and ordinary lists") {
    auto model = create_infographic(TemplateType::CompareBinaryHorizontalSimpleFold);
    const auto requirements = FlexInfographic::get_template_requirements(model->template_type);
    check(requirements.find("2 root items") != std::string::npos);
    model->add_item(DataItem::create("A"));
    check(!model->validate());
    model->add_item(DataItem::create("B"));
    check(model->get_validation_error().empty());
    model = create_infographic(TemplateType::QuadrantQuarterCircular);
    check(FlexInfographic::get_template_requirements(model->template_type).find("4 items") !=
          std::string::npos);
    check(!model->validate());
    model = create_infographic(TemplateType::ListGridBadgeCard);
    model->add_item(DataItem::create("Only"));
    check(model->validate());
    model->items.push_back(nullptr);
    check(!model->validate());
    check(!model->get_validation_error().empty());
  }
}
