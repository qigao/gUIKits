#pragma once

#include <graphics/types.h>
#include <gUIkits/tree/fwd.h>
#include <variant>

namespace gUIkits::tree {

using graphics::Color;

// ============================================================================
// Pseudo-Class Style System
// ============================================================================

/**
 * PropertyValue - Type-safe value for node properties
 */
struct PropertyValue {
    using Value = std::variant<float, Color, std::string, bool>;
    Value value;

    PropertyValue() : value(0.0f) {}
    PropertyValue(float v) : value(v) {}
    PropertyValue(const Color& c) : value(c) {}
    PropertyValue(const std::string& s) : value(s) {}
    PropertyValue(const char* s) : value(std::string(s)) {}
    PropertyValue(bool b) : value(b) {}

    template<typename T>
    bool is() const { return std::holds_alternative<T>(value); }

    template<typename T>
    T get() const { return std::get<T>(value); }

    template<typename T>
    T get_or(const T& default_val) const {
        return is<T>() ? get<T>() : default_val;
    }
};

/**
 * PropertySetter - Function that applies a property value to a node
 */
struct PropertySetter {
    std::string path;           // e.g., "thumb.fill"
    std::string child_id;       // "thumb"
    std::string prop_name;      // "fill"
    PropertyValue value;

    PropertySetter() = default;
    PropertySetter(const std::string& p, const PropertyValue& v) : path(p), value(v) {
        // Pre-parse the path
        size_t dot_pos = p.find('.');
        if (dot_pos != std::string::npos) {
            child_id = p.substr(0, dot_pos);
            prop_name = p.substr(dot_pos + 1);
        } else {
            prop_name = p;
        }
    }
};

/**
 * PseudoClassStyle - Collection of property setters for a pseudo-class
 * Example: :hover { bg.fill: #00e5ff, scale: 1.05 }
 */
class PseudoClassStyle {
public:
    PseudoClassStyle() = default;

    // Add property setter
    void add_property(const std::string& path, const PropertyValue& value) {
        properties_.emplace_back(path, value);
    }

    // Apply all properties to a node
    void apply_to(Node* node) const;

    const std::vector<PropertySetter>& properties() const { return properties_; }

private:
    std::vector<PropertySetter> properties_;
};

} // namespace gUIkits::tree
