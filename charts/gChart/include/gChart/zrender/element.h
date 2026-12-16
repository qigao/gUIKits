#pragma once

#include "gChart/zrender/types.h"

#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gChart::zr {

enum class ElementType {
    Group,
    Rect,
    Circle,
    Ellipse,
    Sector,
    Ring,
    Arc,
    Line,
    Polyline,
    Polygon,
    BezierCurve,
    Path,
    Text,
    Image,
    RasterSurface
};

class Group;

class Element {
public:
    virtual ~Element() = default;

    virtual ElementType type() const = 0;
    virtual bool isGroup() const { return false; }

    std::string id;
    std::string name;

    // Transformable properties (mirrors ZRender Transformable)
    float x = 0.0f;
    float y = 0.0f;
    float scaleX = 1.0f;
    float scaleY = 1.0f;
    float rotation = 0.0f; // radians
    float originX = 0.0f;
    float originY = 0.0f;

    // Rendering & interaction flags
    bool silent = false;
    bool invisible = false;
    bool ignore = false;
    bool zbufBacked = false;
    int zlevel = 0;
    int z = 0;
    int z2 = 0;
    float groupOpacity = 1.0f;

    std::optional<BoundingRect> clipRect;
    Group* parent = nullptr;

    // ECharts semantic metadata
    ECData ecData;

    // State overrides: "emphasis", "blur", "select"
    std::map<std::string, StyleOverride> states;
    std::vector<std::string> currentStates;

    void setState(const std::string& stateName, const StyleOverride& ov) {
        states[stateName] = ov;
    }

    void useStates(std::vector<std::string> next) {
        currentStates = std::move(next);
    }

    void addState(const std::string& stateName) {
        if (std::find(currentStates.begin(), currentStates.end(), stateName) == currentStates.end()) {
            currentStates.push_back(stateName);
        }
    }

    void removeState(const std::string& stateName) {
        currentStates.erase(
            std::remove(currentStates.begin(), currentStates.end(), stateName),
            currentStates.end());
    }

    void clearStates() { currentStates.clear(); }

    Matrix2D getLocalTransform() const {
        float sx = scaleX;
        float sy = scaleY;
        for (const auto& st : currentStates) {
            auto it = states.find(st);
            if (it != states.end()) {
                if (it->second.scaleX) sx *= *it->second.scaleX;
                if (it->second.scaleY) sy *= *it->second.scaleY;
            }
        }
        // T(x, y) * T(ox, oy) * R(rot) * S(sx, sy) * T(-ox, -oy)
        const float cosR = std::cos(rotation);
        const float sinR = std::sin(rotation);
        Matrix2D m;
        m.a = cosR * sx;
        m.b = sinR * sx;
        m.c = -sinR * sy;
        m.d = cosR * sy;
        m.e = x + originX - (m.a * originX + m.c * originY);
        m.f = y + originY - (m.b * originX + m.d * originY);
        return m;
    }

    Matrix2D getWorldTransform() const;
    float getWorldOpacity() const;
    std::optional<BoundingRect> getWorldClipRect() const;

    virtual BoundingRect getBoundingRect() const = 0;
    virtual bool containLocal(float /*lx*/, float /*ly*/) const { return false; }

    bool contain(float wx, float wy) const {
        if (ignore || invisible) return false;
        if (const auto clip = getWorldClipRect(); clip && !clip->contain(wx, wy)) {
            return false;
        }
        const Matrix2D inv = getWorldTransform().inverted();
        const Vec2 local = inv.apply(wx, wy);
        return containLocal(local.x, local.y);
    }
};

class Displayable : public Element {
public:
    Style style;

    Style resolvedStyle() const {
        Style out = style;
        for (const auto& st : currentStates) {
            auto it = states.find(st);
            if (it == states.end()) continue;
            const auto& ov = it->second;
            if (ov.fill) out.fill = *ov.fill;
            if (ov.stroke) out.stroke = *ov.stroke;
            if (ov.lineWidth) out.lineWidth = *ov.lineWidth;
            if (ov.opacity) out.opacity *= *ov.opacity;
            if (ov.shadowBlur) out.shadowBlur = *ov.shadowBlur;
            if (ov.shadowColor) out.shadowColor = *ov.shadowColor;
        }
        return out;
    }
};

class Group : public Element {
public:
    ElementType type() const override { return ElementType::Group; }
    bool isGroup() const override { return true; }

    template <typename T, typename... Args>
    T* addNew(Args&&... args) {
        auto ptr = std::make_shared<T>(std::forward<Args>(args)...);
        T* raw = ptr.get();
        add(std::move(ptr));
        return raw;
    }

    void add(std::shared_ptr<Element> child) {
        if (!child) return;
        child->parent = this;
        children_.push_back(std::move(child));
    }

    void removeAll() {
        for (auto& ch : children_) {
            if (ch) ch->parent = nullptr;
        }
        children_.clear();
    }

    const std::vector<std::shared_ptr<Element>>& children() const { return children_; }
    std::size_t childCount() const { return children_.size(); }

    void eachChild(const std::function<void(Element&, std::size_t)>& cb) {
        for (std::size_t i = 0; i < children_.size(); ++i) {
            if (children_[i]) cb(*children_[i], i);
        }
    }

    BoundingRect getBoundingRect() const override {
        BoundingRect bounds;
        for (const auto& ch : children_) {
            if (!ch || ch->ignore) continue;
            const auto r = ch->getLocalTransform().transformRect(ch->getBoundingRect());
            bounds.unionWith(r);
        }
        return bounds;
    }

private:
    std::vector<std::shared_ptr<Element>> children_;
};

inline Matrix2D Element::getWorldTransform() const {
    if (!parent) return getLocalTransform();
    return parent->getWorldTransform() * getLocalTransform();
}

inline float Element::getWorldOpacity() const {
    float op = groupOpacity;
    if (parent) op *= parent->getWorldOpacity();
    return op;
}

inline std::optional<BoundingRect> Element::getWorldClipRect() const {
    std::optional<BoundingRect> result;
    if (parent) {
        result = parent->getWorldClipRect();
    }
    if (clipRect) {
        const auto world = getWorldTransform().transformRect(*clipRect);
        if (!result) {
            result = world;
        } else {
            const float x0 = (std::max)(result->x, world.x);
            const float y0 = (std::max)(result->y, world.y);
            const float x1 = (std::min)(result->right(), world.right());
            const float y1 = (std::min)(result->bottom(), world.bottom());
            result = BoundingRect{x0, y0, (std::max)(0.0f, x1 - x0), (std::max)(0.0f, y1 - y0)};
        }
    }
    return result;
}

} // namespace gChart::zr
