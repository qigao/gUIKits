#include <ir/unified_infographic.h>
#include <array>
#include <stdexcept>
#include <utility>

namespace flex::modules::infographic {

namespace {

struct BuiltinTemplateEntry {
    TemplateType type;
    std::string_view name;
    TemplateDescriptor desc;
};

// Complete 70-entry static table covering every builtin TemplateType in unified_infographic.h
constexpr BuiltinTemplateEntry kBuiltinRegistry[] = {
    // --- List (13) ---
    {TemplateType::ListGridBadgeCard, "list-grid-badge-card",
     {TemplateCategory::List, LayoutType::Grid, FlowOrientation::Auto, NodeChrome::BadgeCard, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::ListGridCandyCardLite, "list-grid-candy-card-lite",
     {TemplateCategory::List, LayoutType::Grid, FlowOrientation::Auto, NodeChrome::CandyCardLite, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::ListGridRibbonCard, "list-grid-ribbon-card",
     {TemplateCategory::List, LayoutType::Grid, FlowOrientation::Auto, NodeChrome::RibbonCard, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::ListRowHorizontalIconArrow, "list-row-horizontal-icon-arrow",
     {TemplateCategory::List, LayoutType::Row, FlowOrientation::Horizontal, NodeChrome::SimpleCard, AccentWidget::Icon, ConnectorStyle::IconArrow, ElevationStyle::Flat}},
    {TemplateType::ListRowSimpleIllus, "list-row-simple-illus",
     {TemplateCategory::List, LayoutType::Row, FlowOrientation::Horizontal, NodeChrome::SimpleCard, AccentWidget::Illus, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::ListSectorPlainText, "list-sector-plain-text",
     {TemplateCategory::List, LayoutType::Sector, FlowOrientation::Auto, NodeChrome::PlainText, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::ListColumnDoneList, "list-column-done-list",
     {TemplateCategory::List, LayoutType::Column, FlowOrientation::Vertical, NodeChrome::SimpleCard, AccentWidget::DoneCheck, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::ListColumnVerticalIconArrow, "list-column-vertical-icon-arrow",
     {TemplateCategory::List, LayoutType::Column, FlowOrientation::Vertical, NodeChrome::SimpleCard, AccentWidget::Icon, ConnectorStyle::IconArrow, ElevationStyle::Flat}},
    {TemplateType::ListColumnSimpleVerticalArrow, "list-column-simple-vertical-arrow",
     {TemplateCategory::List, LayoutType::Column, FlowOrientation::Vertical, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::Arrow, ElevationStyle::Flat}},
    {TemplateType::ListZigzagDownCompactCard, "list-zigzag-down-compact-card",
     {TemplateCategory::List, LayoutType::Zigzag, FlowOrientation::Downward, NodeChrome::CompactCard, AccentWidget::None, ConnectorStyle::StraightLine, ElevationStyle::Flat}},
    {TemplateType::ListZigzagDownSimple, "list-zigzag-down-simple",
     {TemplateCategory::List, LayoutType::Zigzag, FlowOrientation::Downward, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::StraightLine, ElevationStyle::Flat}},
    {TemplateType::ListZigzagUpCompactCard, "list-zigzag-up-compact-card",
     {TemplateCategory::List, LayoutType::Zigzag, FlowOrientation::Upward, NodeChrome::CompactCard, AccentWidget::None, ConnectorStyle::StraightLine, ElevationStyle::Flat}},
    {TemplateType::ListZigzagUpSimple, "list-zigzag-up-simple",
     {TemplateCategory::List, LayoutType::Zigzag, FlowOrientation::Upward, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::StraightLine, ElevationStyle::Flat}},

    // --- Sequence (23) ---
    {TemplateType::SequenceTimelineSimple, "sequence-timeline-simple",
     {TemplateCategory::Sequence, LayoutType::Timeline, FlowOrientation::Horizontal, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::StraightLine, ElevationStyle::Flat}},
    {TemplateType::SequenceTimelineRoundedRectNode, "sequence-timeline-rounded-rect-node",
     {TemplateCategory::Sequence, LayoutType::Timeline, FlowOrientation::Horizontal, NodeChrome::RoundedRectNode, AccentWidget::None, ConnectorStyle::StraightLine, ElevationStyle::Flat}},
    {TemplateType::SequenceTimelineSimpleIllus, "sequence-timeline-simple-illus",
     {TemplateCategory::Sequence, LayoutType::Timeline, FlowOrientation::Horizontal, NodeChrome::SimpleCard, AccentWidget::Illus, ConnectorStyle::StraightLine, ElevationStyle::Flat}},
    {TemplateType::SequenceRoadmapVerticalSimple, "sequence-roadmap-vertical-simple",
     {TemplateCategory::Sequence, LayoutType::Roadmap, FlowOrientation::Vertical, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::CurvedLine, ElevationStyle::Flat}},
    {TemplateType::SequenceRoadmapVerticalPlainText, "sequence-roadmap-vertical-plain-text",
     {TemplateCategory::Sequence, LayoutType::Roadmap, FlowOrientation::Vertical, NodeChrome::PlainText, AccentWidget::None, ConnectorStyle::CurvedLine, ElevationStyle::Flat}},
    {TemplateType::SequenceFilterMeshSimple, "sequence-filter-mesh-simple",
     {TemplateCategory::Sequence, LayoutType::Funnel, FlowOrientation::Vertical, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::SequenceFunnelSimple, "sequence-funnel-simple",
     {TemplateCategory::Sequence, LayoutType::Funnel, FlowOrientation::Vertical, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::SequenceSnakeStepsSimple, "sequence-snake-steps-simple",
     {TemplateCategory::Sequence, LayoutType::Snake, FlowOrientation::Horizontal, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::Arrow, ElevationStyle::Flat}},
    {TemplateType::SequenceSnakeStepsCompactCard, "sequence-snake-steps-compact-card",
     {TemplateCategory::Sequence, LayoutType::Snake, FlowOrientation::Horizontal, NodeChrome::CompactCard, AccentWidget::None, ConnectorStyle::Arrow, ElevationStyle::Flat}},
    {TemplateType::SequenceSnakeStepsUnderlineText, "sequence-snake-steps-underline-text",
     {TemplateCategory::Sequence, LayoutType::Snake, FlowOrientation::Horizontal, NodeChrome::UnderlineText, AccentWidget::None, ConnectorStyle::Arrow, ElevationStyle::Flat}},
    {TemplateType::SequenceStairsFrontCompactCard, "sequence-stairs-front-compact-card",
     {TemplateCategory::Sequence, LayoutType::Stairs, FlowOrientation::Upward, NodeChrome::CompactCard, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::SequenceStairsFrontPillBadge, "sequence-stairs-front-pill-badge",
     {TemplateCategory::Sequence, LayoutType::Stairs, FlowOrientation::Upward, NodeChrome::SimpleCard, AccentWidget::PillBadge, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::SequenceAscendingSteps, "sequence-ascending-steps",
     {TemplateCategory::Sequence, LayoutType::Stairs, FlowOrientation::Upward, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::Arrow, ElevationStyle::Flat}},
    {TemplateType::SequenceAscendingStairs3dUnderlineText, "sequence-ascending-stairs-3d-underline-text",
     {TemplateCategory::Sequence, LayoutType::Stairs, FlowOrientation::Upward, NodeChrome::UnderlineText, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Pseudo3D}},
    {TemplateType::SequenceCircularSimple, "sequence-circular-simple",
     {TemplateCategory::Sequence, LayoutType::Circular, FlowOrientation::Auto, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::CurvedLine, ElevationStyle::Flat}},
    {TemplateType::SequencePyramidSimple, "sequence-pyramid-simple",
     {TemplateCategory::Sequence, LayoutType::Pyramid, FlowOrientation::Vertical, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::SequenceMountainUnderlineText, "sequence-mountain-underline-text",
     {TemplateCategory::Sequence, LayoutType::Pyramid, FlowOrientation::Upward, NodeChrome::UnderlineText, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::SequenceCylinders3dSimple, "sequence-cylinders-3d-simple",
     {TemplateCategory::Sequence, LayoutType::Column, FlowOrientation::Vertical, NodeChrome::SimpleCard, AccentWidget::Cylinders, ConnectorStyle::None, ElevationStyle::Pseudo3D}},
    {TemplateType::SequenceZigzagStepsUnderlineText, "sequence-zigzag-steps-underline-text",
     {TemplateCategory::Sequence, LayoutType::Zigzag, FlowOrientation::Vertical, NodeChrome::UnderlineText, AccentWidget::None, ConnectorStyle::Arrow, ElevationStyle::Flat}},
    {TemplateType::SequenceZigzagPucks3dSimple, "sequence-zigzag-pucks-3d-simple",
     {TemplateCategory::Sequence, LayoutType::Zigzag, FlowOrientation::Vertical, NodeChrome::SimpleCard, AccentWidget::Pucks, ConnectorStyle::StraightLine, ElevationStyle::Pseudo3D}},
    {TemplateType::SequenceHorizontalZigzagUnderlineText, "sequence-horizontal-zigzag-underline-text",
     {TemplateCategory::Sequence, LayoutType::Zigzag, FlowOrientation::Horizontal, NodeChrome::UnderlineText, AccentWidget::None, ConnectorStyle::StraightLine, ElevationStyle::Flat}},
    {TemplateType::SequenceHorizontalZigzagSimpleIllus, "sequence-horizontal-zigzag-simple-illus",
     {TemplateCategory::Sequence, LayoutType::Zigzag, FlowOrientation::Horizontal, NodeChrome::SimpleCard, AccentWidget::Illus, ConnectorStyle::StraightLine, ElevationStyle::Flat}},
    {TemplateType::SequenceColorSnakeStepsHorizontalIconLine, "sequence-color-snake-steps-horizontal-icon-line",
     {TemplateCategory::Sequence, LayoutType::Snake, FlowOrientation::Horizontal, NodeChrome::SimpleCard, AccentWidget::Icon, ConnectorStyle::IconLine, ElevationStyle::Flat}},

    // --- Compare (5) ---
    {TemplateType::CompareBinaryHorizontalUnderlineTextVs, "compare-binary-horizontal-underline-text-vs",
     {TemplateCategory::Compare, LayoutType::BinaryVs, FlowOrientation::Horizontal, NodeChrome::UnderlineText, AccentWidget::VsEmblem, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::CompareBinaryHorizontalSimpleFold, "compare-binary-horizontal-simple-fold",
     {TemplateCategory::Compare, LayoutType::BinaryVs, FlowOrientation::Horizontal, NodeChrome::SimpleFold, AccentWidget::VsEmblem, ConnectorStyle::None, ElevationStyle::Folded}},
    {TemplateType::CompareBinaryHorizontalBadgeCardArrow, "compare-binary-horizontal-badge-card-arrow",
     {TemplateCategory::Compare, LayoutType::BinaryVs, FlowOrientation::Horizontal, NodeChrome::BadgeCard, AccentWidget::VsEmblem, ConnectorStyle::Arrow, ElevationStyle::Flat}},
    {TemplateType::CompareHierarchyLeftRightCircleNodePillBadge, "compare-hierarchy-left-right-circle-node-pill-badge",
     {TemplateCategory::Compare, LayoutType::BilateralTree, FlowOrientation::LeftRight, NodeChrome::CircleNode, AccentWidget::PillBadge, ConnectorStyle::CurvedLine, ElevationStyle::Flat}},
    {TemplateType::CompareSwot, "compare-swot",
     {TemplateCategory::Compare, LayoutType::Quadrant, FlowOrientation::Auto, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},

    // --- Hierarchy (4) ---
    {TemplateType::HierarchyTreeTechStyleCapsuleItem, "hierarchy-tree-tech-style-capsule-item",
     {TemplateCategory::Hierarchy, LayoutType::Tree, FlowOrientation::Vertical, NodeChrome::CapsuleItem, AccentWidget::None, ConnectorStyle::StraightLine, ElevationStyle::TechOutline}},
    {TemplateType::HierarchyTreeCurvedLineRoundedRectNode, "hierarchy-tree-curved-line-rounded-rect-node",
     {TemplateCategory::Hierarchy, LayoutType::Tree, FlowOrientation::Vertical, NodeChrome::RoundedRectNode, AccentWidget::None, ConnectorStyle::CurvedLine, ElevationStyle::Flat}},
    {TemplateType::HierarchyTreeTechStyleBadgeCard, "hierarchy-tree-tech-style-badge-card",
     {TemplateCategory::Hierarchy, LayoutType::Tree, FlowOrientation::Vertical, NodeChrome::BadgeCard, AccentWidget::None, ConnectorStyle::StraightLine, ElevationStyle::TechOutline}},
    {TemplateType::HierarchyStructure, "hierarchy-structure",
     {TemplateCategory::Hierarchy, LayoutType::Tree, FlowOrientation::Vertical, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::StraightLine, ElevationStyle::Flat}},

    // --- Chart (8) ---
    {TemplateType::ChartPiePlainText, "chart-pie-plain-text",
     {TemplateCategory::Chart, LayoutType::Pie, FlowOrientation::Auto, NodeChrome::PlainText, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat, false}},
    {TemplateType::ChartPieCompactCard, "chart-pie-compact-card",
     {TemplateCategory::Chart, LayoutType::Pie, FlowOrientation::Auto, NodeChrome::CompactCard, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat, false}},
    {TemplateType::ChartPieDonutPlainText, "chart-pie-donut-plain-text",
     {TemplateCategory::Chart, LayoutType::Pie, FlowOrientation::Auto, NodeChrome::PlainText, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat, true}},
    {TemplateType::ChartPieDonutPillBadge, "chart-pie-donut-pill-badge",
     {TemplateCategory::Chart, LayoutType::Pie, FlowOrientation::Auto, NodeChrome::SimpleCard, AccentWidget::PillBadge, ConnectorStyle::None, ElevationStyle::Flat, true}},
    {TemplateType::ChartBarPlainText, "chart-bar-plain-text",
     {TemplateCategory::Chart, LayoutType::Bar, FlowOrientation::Horizontal, NodeChrome::PlainText, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::ChartColumnSimple, "chart-column-simple",
     {TemplateCategory::Chart, LayoutType::Bar, FlowOrientation::Vertical, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::ChartLinePlainText, "chart-line-plain-text",
     {TemplateCategory::Chart, LayoutType::Line, FlowOrientation::Horizontal, NodeChrome::PlainText, AccentWidget::None, ConnectorStyle::StraightLine, ElevationStyle::Flat}},
    {TemplateType::ChartWordcloud, "chart-wordcloud",
     {TemplateCategory::Chart, LayoutType::Wordcloud, FlowOrientation::Auto, NodeChrome::PlainText, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},

    // --- Quadrant (3) ---
    {TemplateType::QuadrantQuarterSimpleCard, "quadrant-quarter-simple-card",
     {TemplateCategory::Quadrant, LayoutType::Quadrant, FlowOrientation::Auto, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::QuadrantQuarterCircular, "quadrant-quarter-circular",
     {TemplateCategory::Quadrant, LayoutType::Quadrant, FlowOrientation::Auto, NodeChrome::CircleNode, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::QuadrantSimpleIllus, "quadrant-simple-illus",
     {TemplateCategory::Quadrant, LayoutType::Quadrant, FlowOrientation::Auto, NodeChrome::SimpleCard, AccentWidget::Illus, ConnectorStyle::None, ElevationStyle::Flat}},

    // --- Relation (2) ---
    {TemplateType::RelationCircleIconBadge, "relation-circle-icon-badge",
     {TemplateCategory::Relation, LayoutType::Circular, FlowOrientation::Auto, NodeChrome::CircleNode, AccentWidget::Icon, ConnectorStyle::CurvedLine, ElevationStyle::Flat}},
    {TemplateType::RelationCircleCircularProgress, "relation-circle-circular-progress",
     {TemplateCategory::Relation, LayoutType::Circular, FlowOrientation::Auto, NodeChrome::CircleNode, AccentWidget::CircularProgress, ConnectorStyle::None, ElevationStyle::Flat}},

    // --- Geographic (4) ---
    {TemplateType::GeographicMapRegional, "geographic-map-regional",
     {TemplateCategory::Geographic, LayoutType::GeoMap, FlowOrientation::Auto, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::GeographicMapCountry, "geographic-map-country",
     {TemplateCategory::Geographic, LayoutType::GeoMap, FlowOrientation::Auto, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::GeographicMapWorld, "geographic-map-world",
     {TemplateCategory::Geographic, LayoutType::GeoMap, FlowOrientation::Auto, NodeChrome::SimpleCard, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},
    {TemplateType::GeographicDataByRegion, "geographic-data-by-region",
     {TemplateCategory::Geographic, LayoutType::GeoMap, FlowOrientation::Auto, NodeChrome::BadgeCard, AccentWidget::None, ConnectorStyle::None, ElevationStyle::Flat}},

    // --- Flowchart (4) ---
    {TemplateType::FlowchartDecisionTree, "flowchart-decision-tree",
     {TemplateCategory::Flowchart, LayoutType::FlowGraph, FlowOrientation::Vertical, NodeChrome::RoundedRectNode, AccentWidget::None, ConnectorStyle::Arrow, ElevationStyle::Flat}},
    {TemplateType::FlowchartBusinessProcess, "flowchart-business-process",
     {TemplateCategory::Flowchart, LayoutType::FlowGraph, FlowOrientation::Vertical, NodeChrome::BadgeCard, AccentWidget::Icon, ConnectorStyle::Arrow, ElevationStyle::Flat}},
    {TemplateType::FlowchartSystemFlow, "flowchart-system-flow",
     {TemplateCategory::Flowchart, LayoutType::FlowGraph, FlowOrientation::Vertical, NodeChrome::RoundedRectNode, AccentWidget::None, ConnectorStyle::Arrow, ElevationStyle::TechOutline}},
    {TemplateType::FlowchartUserJourney, "flowchart-user-journey",
     {TemplateCategory::Flowchart, LayoutType::FlowGraph, FlowOrientation::Horizontal, NodeChrome::SimpleCard, AccentWidget::Icon, ConnectorStyle::CurvedLine, ElevationStyle::Flat}},

    // --- Process (4) ---
    {TemplateType::ProcessStepByStep, "process-step-by-step",
     {TemplateCategory::Process, LayoutType::Column, FlowOrientation::Vertical, NodeChrome::BadgeCard, AccentWidget::Icon, ConnectorStyle::Arrow, ElevationStyle::Flat}},
    {TemplateType::ProcessHowToGuide, "process-how-to-guide",
     {TemplateCategory::Process, LayoutType::Column, FlowOrientation::Vertical, NodeChrome::SimpleCard, AccentWidget::PillBadge, ConnectorStyle::Arrow, ElevationStyle::Flat}},
    {TemplateType::ProcessWorkflow, "process-workflow",
     {TemplateCategory::Process, LayoutType::Row, FlowOrientation::Horizontal, NodeChrome::RoundedRectNode, AccentWidget::Icon, ConnectorStyle::Arrow, ElevationStyle::Flat}},
    {TemplateType::ProcessTutorial, "process-tutorial",
     {TemplateCategory::Process, LayoutType::Zigzag, FlowOrientation::Vertical, NodeChrome::BadgeCard, AccentWidget::Illus, ConnectorStyle::CurvedLine, ElevationStyle::Flat}},
};

static_assert(std::size(kBuiltinRegistry) == static_cast<std::size_t>(TemplateType::CustomComposed),
              "kBuiltinRegistry must cover every builtin TemplateType enumerator");

// Historical spellings remain valid in both syntaxes and in the public string API.
constexpr std::pair<std::string_view, TemplateType> kLegacyNames[] = {
    {"geographic-regional-data", TemplateType::GeographicDataByRegion},
    {"geographic-world-map", TemplateType::GeographicMapWorld},
    {"geographic-location-pins", TemplateType::GeographicMapRegional},
    {"flowchart-process-flow", TemplateType::FlowchartBusinessProcess},
    {"flowchart-org-chart", TemplateType::FlowchartSystemFlow},
};

std::optional<TemplateDescriptor> parse_composed_descriptor(std::string_view raw) noexcept {
    if (raw.empty()) return std::nullopt;

    std::array<std::string_view, 16> segs{};
    std::size_t n = 0;
    std::size_t pos = 0;
    while (pos <= raw.size()) {
        if (n >= segs.size()) return std::nullopt;
        const std::size_t dash = raw.find('-', pos);
        const std::string_view token = (dash == std::string_view::npos)
            ? raw.substr(pos) : raw.substr(pos, dash - pos);
        if (token.empty()) return std::nullopt;
        segs[n++] = token;
        if (dash == std::string_view::npos) break;
        pos = dash + 1;
    }
    if (n < 2) return std::nullopt;

    TemplateDescriptor d{};
    const std::string_view cat = segs[0];
    if      (cat == "list")       { d.category = TemplateCategory::List;       d.layout = LayoutType::Grid; }
    else if (cat == "sequence")   { d.category = TemplateCategory::Sequence;   d.layout = LayoutType::Timeline; }
    else if (cat == "compare")    { d.category = TemplateCategory::Compare;    d.layout = LayoutType::BinaryVs; }
    else if (cat == "hierarchy")  { d.category = TemplateCategory::Hierarchy;  d.layout = LayoutType::Tree; }
    else if (cat == "chart")      { d.category = TemplateCategory::Chart;      d.layout = LayoutType::Bar; }
    else if (cat == "quadrant")   { d.category = TemplateCategory::Quadrant;   d.layout = LayoutType::Quadrant; }
    else if (cat == "relation")   { d.category = TemplateCategory::Relation;   d.layout = LayoutType::Circular; }
    else if (cat == "geographic") { d.category = TemplateCategory::Geographic; d.layout = LayoutType::GeoMap; }
    else if (cat == "flowchart")  { d.category = TemplateCategory::Flowchart;  d.layout = LayoutType::FlowGraph; }
    else if (cat == "process")    { d.category = TemplateCategory::Process;    d.layout = LayoutType::Column; }
    else return std::nullopt;

    for (std::size_t i = 1; i < n; ++i) {
        const std::string_view s = segs[i];
        const std::string_view next = (i + 1 < n) ? segs[i + 1] : std::string_view{};

        if (s == "left" && next == "right")       { d.orientation = FlowOrientation::LeftRight; ++i; continue; }
        if (s == "plain" && next == "text")       { d.chrome = NodeChrome::PlainText; ++i; continue; }
        if (s == "underline" && next == "text")   { d.chrome = NodeChrome::UnderlineText; ++i; continue; }
        if (s == "badge" && next == "card")       { d.chrome = NodeChrome::BadgeCard; ++i; continue; }
        if (s == "compact" && next == "card")     { d.chrome = NodeChrome::CompactCard; ++i; continue; }
        if (s == "ribbon" && next == "card")      { d.chrome = NodeChrome::RibbonCard; ++i; continue; }
        if (s == "simple" && next == "fold")      { d.chrome = NodeChrome::SimpleFold; d.elevation = ElevationStyle::Folded; ++i; continue; }
        if (s == "circle" && next == "node")      { d.chrome = NodeChrome::CircleNode; ++i; continue; }
        if (s == "capsule" && next == "item")     { d.chrome = NodeChrome::CapsuleItem; ++i; continue; }
        if (s == "pill" && next == "badge")       { d.accent = AccentWidget::PillBadge; ++i; continue; }
        if (s == "curved" && next == "line")      { d.connector = ConnectorStyle::CurvedLine; ++i; continue; }
        if (s == "icon" && next == "arrow")       { d.accent = AccentWidget::Icon; d.connector = ConnectorStyle::IconArrow; ++i; continue; }
        if (s == "icon" && next == "line")        { d.accent = AccentWidget::Icon; d.connector = ConnectorStyle::IconLine; ++i; continue; }
        if (s == "tech" && next == "style")       { d.elevation = ElevationStyle::TechOutline; ++i; continue; }

        if      (s == "grid")                      { d.layout = LayoutType::Grid; }
        else if (s == "row")                       { d.layout = LayoutType::Row; }
        else if (s == "column")                    { d.layout = LayoutType::Column; }
        else if (s == "sector")                    { d.layout = LayoutType::Sector; }
        else if (s == "zigzag")                    { d.layout = LayoutType::Zigzag; }
        else if (s == "timeline")                  { d.layout = LayoutType::Timeline; }
        else if (s == "roadmap")                   { d.layout = LayoutType::Roadmap; }
        else if (s == "funnel" || s == "filter")   { d.layout = LayoutType::Funnel; }
        else if (s == "snake")                     { d.layout = LayoutType::Snake; }
        else if (s == "stairs" || s == "ascending"){ d.layout = LayoutType::Stairs; }
        else if (s == "circular" || s == "circle") { d.layout = LayoutType::Circular; }
        else if (s == "pyramid" || s == "mountain"){ d.layout = LayoutType::Pyramid; }
        else if (s == "tree" || s == "structure")  { d.layout = LayoutType::Tree; }
        else if (s == "swot" || s == "quarter")    { d.layout = LayoutType::Quadrant; }
        else if (s == "binary")                    { d.layout = LayoutType::BinaryVs; }
        else if (s == "pie")                       { d.layout = LayoutType::Pie; }
        else if (s == "donut")                     { d.layout = LayoutType::Pie; d.is_donut = true; }
        else if (s == "bar")                       { d.layout = LayoutType::Bar; d.orientation = FlowOrientation::Horizontal; }
        else if (s == "line")                      { d.layout = LayoutType::Line; }
        else if (s == "wordcloud")                 { d.layout = LayoutType::Wordcloud; }
        else if (s == "map")                       { d.layout = LayoutType::GeoMap; }
        else if (s == "horizontal")                { d.orientation = FlowOrientation::Horizontal; }
        else if (s == "vertical")                  { d.orientation = FlowOrientation::Vertical; }
        else if (s == "up")                        { d.orientation = FlowOrientation::Upward; }
        else if (s == "down")                      { d.orientation = FlowOrientation::Downward; }
        else if (s == "card" || s == "simple")     { d.chrome = NodeChrome::SimpleCard; }
        else if (s == "badge")                     { d.chrome = NodeChrome::BadgeCard; }
        else if (s == "icon")                      { d.accent = AccentWidget::Icon; }
        else if (s == "illus")                     { d.accent = AccentWidget::Illus; }
        else if (s == "done")                      { d.accent = AccentWidget::DoneCheck; }
        else if (s == "vs")                        { d.accent = AccentWidget::VsEmblem; }
        else if (s == "arrow")                     { d.connector = ConnectorStyle::Arrow; }
        else if (s == "3d")                        { d.elevation = ElevationStyle::Pseudo3D; }
        else if (s == "steps" || s == "front" || s == "color" || s == "lite") {
            continue;
        } else {
            return std::nullopt;
        }
    }
    return d;
}

} // namespace

std::optional<ResolvedTemplate> try_resolve_template(std::string_view template_name) noexcept {
    for (const BuiltinTemplateEntry& entry : kBuiltinRegistry) {
        if (entry.name == template_name) {
            return ResolvedTemplate{entry.type, entry.desc};
        }
    }
    for (const auto& [name, type] : kLegacyNames) {
        if (name == template_name) return ResolvedTemplate{type, get_template_descriptor(type)};
    }
    if (auto composed = parse_composed_descriptor(template_name)) {
        return ResolvedTemplate{TemplateType::CustomComposed, *composed};
    }
    return std::nullopt;
}

TemplateDescriptor get_template_descriptor(TemplateType type) noexcept {
    const auto idx = static_cast<std::size_t>(type);
    if (idx < std::size(kBuiltinRegistry) && kBuiltinRegistry[idx].type == type) {
        return kBuiltinRegistry[idx].desc;
    }
    for (const BuiltinTemplateEntry& entry : kBuiltinRegistry) {
        if (entry.type == type) return entry.desc;
    }
    return {};
}

std::string canonical_template_name(TemplateType type) noexcept {
    const auto idx = static_cast<std::size_t>(type);
    if (idx < std::size(kBuiltinRegistry) && kBuiltinRegistry[idx].type == type) {
        return std::string(kBuiltinRegistry[idx].name);
    }
    for (const BuiltinTemplateEntry& entry : kBuiltinRegistry) {
        if (entry.type == type) return std::string(entry.name);
    }
    return {};
}

TemplateType string_to_template_type(const std::string& name) {
    const auto resolved = try_resolve_template(name);
    return resolved ? resolved->type : TemplateType::ListGridBadgeCard;
}

std::string template_type_to_string(TemplateType type) {
    for (const auto& [name, alias] : kLegacyNames) {
        if (alias == type) return std::string(name);
    }
    const auto name = canonical_template_name(type);
    return name.empty() ? "list-grid-badge-card" : name;
}

TemplateCategory get_template_category(TemplateType type) {
    return get_template_descriptor(type).category;
}

LayoutType get_layout_type(TemplateType type) {
    return get_template_descriptor(type).layout;
}

} // namespace flex::modules::infographic
