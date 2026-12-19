#pragma once

#include <string>
#include <string_view>
#include <cstdint>
#include <vector>
#include <memory>
#include <unordered_map>
#include <optional>

namespace flex::modules::infographic {

// Template categories - unified enum instead of string matching
enum class TemplateCategory {
    List,
    Sequence, 
    Compare,
    Hierarchy,
    Chart,
    Quadrant,
    Relation,
    Geographic,  // 地理类：地图、区域数据等
    Flowchart,   // 流程图类：决策树、业务流程等
    Process      // 过程类：步骤指导、教程等
};

// Template type - specific template within category
enum class TemplateType {
    // List templates
    ListGridBadgeCard,
    ListGridCandyCardLite,
    ListGridRibbonCard,
    ListRowHorizontalIconArrow,
    ListRowSimpleIllus,
    ListSectorPlainText,
    ListColumnDoneList,
    ListColumnVerticalIconArrow,
    ListColumnSimpleVerticalArrow,
    ListZigzagDownCompactCard,
    ListZigzagDownSimple,
    ListZigzagUpCompactCard,
    ListZigzagUpSimple,
    
    // Sequence templates
    SequenceTimelineSimple,
    SequenceTimelineRoundedRectNode,
    SequenceTimelineSimpleIllus,
    SequenceRoadmapVerticalSimple,
    SequenceRoadmapVerticalPlainText,
    SequenceFilterMeshSimple,
    SequenceFunnelSimple,
    SequenceSnakeStepsSimple,
    SequenceSnakeStepsCompactCard,
    SequenceSnakeStepsUnderlineText,
    SequenceStairsFrontCompactCard,
    SequenceStairsFrontPillBadge,
    SequenceAscendingSteps,
    SequenceAscendingStairs3dUnderlineText,
    SequenceCircularSimple,
    SequencePyramidSimple,
    SequenceMountainUnderlineText,
    SequenceCylinders3dSimple,
    SequenceZigzagStepsUnderlineText,
    SequenceZigzagPucks3dSimple,
    SequenceHorizontalZigzagUnderlineText,
    SequenceHorizontalZigzagSimpleIllus,
    SequenceColorSnakeStepsHorizontalIconLine,
    
    // Compare templates
    CompareBinaryHorizontalUnderlineTextVs,
    CompareBinaryHorizontalSimpleFold,
    CompareBinaryHorizontalBadgeCardArrow,
    CompareHierarchyLeftRightCircleNodePillBadge,
    CompareSwot,
    
    // Hierarchy templates
    HierarchyTreeTechStyleCapsuleItem,
    HierarchyTreeCurvedLineRoundedRectNode,
    HierarchyTreeTechStyleBadgeCard,
    HierarchyStructure,
    
    // Chart templates
    ChartPiePlainText,
    ChartPieCompactCard,
    ChartPieDonutPlainText,
    ChartPieDonutPillBadge,
    ChartBarPlainText,
    ChartColumnSimple,
    ChartLinePlainText,
    ChartWordcloud,
    
    // Quadrant templates
    QuadrantQuarterSimpleCard,
    QuadrantQuarterCircular,
    QuadrantSimpleIllus,
    
    // Relation templates
    RelationCircleIconBadge,
    RelationCircleCircularProgress,
    
    // Geographic templates
    GeographicMapRegional,
    GeographicMapCountry,
    GeographicMapWorld,
    GeographicDataByRegion,
    
    // Flowchart templates
    FlowchartDecisionTree,
    FlowchartBusinessProcess,
    FlowchartSystemFlow,
    FlowchartUserJourney,
    
    // Process templates
    ProcessStepByStep,
    ProcessHowToGuide,
    ProcessWorkflow,
    ProcessTutorial,

    // Dynamic orthogonal composition sentinel (appended last to preserve ABI order)
    CustomComposed
};

// Layout type - determines which layout algorithm to use
enum class LayoutType : uint8_t {
    Grid,       // Grid of cards
    Row,        // Horizontal row
    Column,     // Vertical column
    Zigzag,     // Alternating left-right
    Timeline,   // Horizontal timeline
    Funnel,     // Funnel/pyramid shape
    Circular,   // Circular arrangement
    Tree,       // Hierarchical tree
    Quadrant,   // 4-quadrant (SWOT style)
    Pie,        // Pie chart
    Bar,        // Bar chart
    // Extended primitives eliminating information loss across all 70 templates
    Sector,
    Roadmap,
    Snake,
    Stairs,
    Pyramid,
    BinaryVs,
    BilateralTree,
    Line,
    Wordcloud,
    GeoMap,
    FlowGraph
};

// Five-dimensional orthogonal template descriptor replacing 70 hard-coded branches.
enum class FlowOrientation : uint8_t { Auto = 0, Horizontal, Vertical, Upward, Downward, LeftRight };
enum class NodeChrome : uint8_t {
    PlainText = 0, UnderlineText, SimpleCard, BadgeCard, CompactCard,
    CandyCardLite, RibbonCard, SimpleFold, RoundedRectNode, CircleNode, CapsuleItem
};
enum class AccentWidget : uint8_t {
    None = 0, Icon, PillBadge, Illus, DoneCheck, VsEmblem, CircularProgress, Cylinders, Pucks
};
enum class ConnectorStyle : uint8_t { None = 0, StraightLine, IconLine, Arrow, IconArrow, CurvedLine };
enum class ElevationStyle : uint8_t { Flat = 0, TechOutline, Folded, Pseudo3D };

struct TemplateDescriptor {
    TemplateCategory category = TemplateCategory::List;
    LayoutType layout = LayoutType::Grid;
    FlowOrientation orientation = FlowOrientation::Auto;
    NodeChrome chrome = NodeChrome::SimpleCard;
    AccentWidget accent = AccentWidget::None;
    ConnectorStyle connector = ConnectorStyle::None;
    ElevationStyle elevation = ElevationStyle::Flat;
    bool is_donut = false;
};

struct ResolvedTemplate {
    TemplateType type = TemplateType::CustomComposed;
    TemplateDescriptor descriptor{};
};

// Theme configuration
struct Theme {
    std::vector<std::string> palette;
    std::optional<std::string> preset; // "dark", "hand-drawn"
    std::optional<std::string> stylize; // "rough", "pattern", "linear-gradient", "radial-gradient"
    std::unordered_map<std::string, std::string> custom_properties;
    
    static Theme default_theme();
    static Theme dark();
    static Theme hand_drawn();
};

// Data item - unified structure for all templates
struct DataItem {
    std::string label;
    std::optional<std::string> desc;
    std::optional<double> value;
    std::optional<std::string> icon;
    std::optional<std::string> illus;
    std::optional<std::string> time;
    std::optional<bool> done;
    std::vector<std::unique_ptr<DataItem>> children;
    std::unordered_map<std::string, std::string> properties;
    
    // Convenience methods
    void set_prop(const std::string& key, const std::string& value);
    std::string get_prop(const std::string& key, const std::string& default_value = "") const;
    
    // Factory methods
    static std::unique_ptr<DataItem> create(const std::string& label);
    static std::unique_ptr<DataItem> create_with_value(const std::string& label, double value);
    static std::unique_ptr<DataItem> create_with_desc(const std::string& label, const std::string& desc);
};

// Main infographic structure - unified for all templates
class UnifiedInfographic {
public:
    TemplateType template_type = TemplateType::ListGridBadgeCard;
    TemplateCategory category = TemplateCategory::List;
    TemplateDescriptor descriptor{};
    
    std::optional<std::string> title;
    std::optional<std::string> desc;
    std::vector<std::unique_ptr<DataItem>> items;
    Theme theme;
    std::unordered_map<std::string, std::string> properties;
    
    // Convenience methods
    void set_prop(const std::string& key, const std::string& value);
    std::string get_prop(const std::string& key, const std::string& default_value = "") const;
    
    void set_title(const std::string& title);
    void set_desc(const std::string& desc);
    void set_theme(const Theme& theme);
    
    std::string get_title() const;
    std::string get_desc() const;
    const Theme& get_theme() const;
    
    // Template validation
    bool validate() const;
    std::string get_validation_error() const;
    
    // Item management
    void add_item(std::unique_ptr<DataItem> item);
    DataItem* find_item(const std::string& label);
    const DataItem* find_item(const std::string& label) const;
    
    size_t item_count() const { return items.size(); }
    bool empty() const { return items.empty(); }
};

// Template utilities
std::optional<ResolvedTemplate> try_resolve_template(std::string_view template_name) noexcept;
TemplateDescriptor get_template_descriptor(TemplateType type) noexcept;
// Canonical kebab-case name from the descriptor registry ("" for unknown/sentinel types).
std::string canonical_template_name(TemplateType type) noexcept;

TemplateType string_to_template_type(const std::string& template_name);
std::string template_type_to_string(TemplateType type);
TemplateCategory get_template_category(TemplateType type);
LayoutType get_layout_type(TemplateType type);

// Factory function
std::unique_ptr<UnifiedInfographic> create_infographic(TemplateType type);

} // namespace flex::modules::infographic