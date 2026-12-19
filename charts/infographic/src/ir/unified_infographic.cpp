#include <ir/unified_infographic.h>
#include <algorithm>

namespace flex::modules::infographic {

// Theme implementations
Theme Theme::default_theme() {
    Theme theme;
    theme.palette = {"#3b82f6", "#8b5cf6", "#f97316", "#ef4444", "#10b981", "#f59e0b"};
    return theme;
}

Theme Theme::dark() {
    Theme theme;
    theme.preset = "dark";
    theme.palette = {"#60a5fa", "#a78bfa", "#fb923c", "#f87171", "#34d399", "#fbbf24"};
    return theme;
}

Theme Theme::hand_drawn() {
    Theme theme;
    theme.preset = "hand-drawn";
    theme.stylize = "rough";
    theme.palette = {"#61DDAA", "#F6BD16", "#F08BB4", "#7B68EE", "#FF6B6B", "#4ECDC4"};
    return theme;
}

// DataItem implementations
void DataItem::set_prop(const std::string& key, const std::string& value) {
    properties[key] = value;
}

std::string DataItem::get_prop(const std::string& key, const std::string& default_value) const {
    auto it = properties.find(key);
    return it != properties.end() ? it->second : default_value;
}

std::unique_ptr<DataItem> DataItem::create(const std::string& label) {
    auto item = std::make_unique<DataItem>();
    item->label = label;
    return item;
}

std::unique_ptr<DataItem> DataItem::create_with_value(const std::string& label, double value) {
    auto item = create(label);
    item->value = value;
    return item;
}

std::unique_ptr<DataItem> DataItem::create_with_desc(const std::string& label, const std::string& desc) {
    auto item = create(label);
    item->desc = desc;
    return item;
}

// UnifiedInfographic implementations
void UnifiedInfographic::set_prop(const std::string& key, const std::string& value) {
    properties[key] = value;
}

std::string UnifiedInfographic::get_prop(const std::string& key, const std::string& default_value) const {
    auto it = properties.find(key);
    return it != properties.end() ? it->second : default_value;
}

void UnifiedInfographic::set_title(const std::string& title) {
    this->title = title;
}

void UnifiedInfographic::set_desc(const std::string& desc) {
    this->desc = desc;
}

void UnifiedInfographic::set_theme(const Theme& theme) {
    this->theme = theme;
}

std::string UnifiedInfographic::get_title() const {
    return title.value_or("");
}

std::string UnifiedInfographic::get_desc() const {
    return desc.value_or("");
}

const Theme& UnifiedInfographic::get_theme() const {
    return theme;
}

void UnifiedInfographic::add_item(std::unique_ptr<DataItem> item) {
    items.push_back(std::move(item));
}

DataItem* UnifiedInfographic::find_item(const std::string& label) {
    auto it = std::find_if(items.begin(), items.end(),
        [&label](const std::unique_ptr<DataItem>& item) {
            return item && item->label == label;
        });
    return it != items.end() ? it->get() : nullptr;
}

const DataItem* UnifiedInfographic::find_item(const std::string& label) const {
    auto it = std::find_if(items.begin(), items.end(),
        [&label](const std::unique_ptr<DataItem>& item) {
            return item && item->label == label;
        });
    return it != items.end() ? it->get() : nullptr;
}

bool UnifiedInfographic::validate() const {
    return get_validation_error().empty();
}

std::string UnifiedInfographic::get_validation_error() const {
    if (std::any_of(items.begin(), items.end(), [](const auto& item) { return !item; }))
        return "Infographic contains a null item";

    switch (template_type) {
        case TemplateType::CompareSwot:
            if (items.size() != 4) return "SWOT template requires exactly 4 items";
            for (const char* label : {"Strengths", "Weaknesses", "Opportunities", "Threats"}) {
                if (!find_item(label))
                    return "SWOT requires Strengths, Weaknesses, Opportunities and Threats";
            }
            break;
        case TemplateType::CompareBinaryHorizontalUnderlineTextVs:
        case TemplateType::CompareBinaryHorizontalSimpleFold:
        case TemplateType::CompareBinaryHorizontalBadgeCardArrow:
        case TemplateType::CompareHierarchyLeftRightCircleNodePillBadge:
            if (items.size() != 2) return "Compare templates require exactly 2 root items";
            break;
        case TemplateType::QuadrantQuarterSimpleCard:
        case TemplateType::QuadrantQuarterCircular:
        case TemplateType::QuadrantSimpleIllus:
            if (items.size() != 4) return "Quadrant templates require exactly 4 items";
            break;
        default:
            if (items.empty()) return "Template requires at least 1 item";
            if (items.size() > 8) return "Template supports maximum 8 items for visual clarity";
            break;
    }
    return {};
}

std::unique_ptr<UnifiedInfographic> create_infographic(TemplateType type) {
    auto infographic = std::make_unique<UnifiedInfographic>();
    infographic->template_type = type;
    infographic->descriptor = get_template_descriptor(type);
    infographic->category = infographic->descriptor.category;
    infographic->theme = Theme::default_theme();
    
    return infographic;
}

} // namespace flex::modules::infographic
