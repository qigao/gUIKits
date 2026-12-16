#pragma once

#include <ir/unified_infographic.h>
#include <layout/layout_engine.h>

#include <charts/ui/scene_types.h>

#include <memory>
#include <string>

namespace flex {
}

namespace flex::modules::infographic {

// Render context passed to all layout renderers
struct LayoutRenderContext {
    ArenaAllocator& arena;
    Group* root;
    float width;
    float height;
    PlotScene* instance;
    const LayoutResult* layout = nullptr;
};

// Base class for layout renderers
class LayoutRenderer {
public:
    virtual ~LayoutRenderer() = default;
    virtual void render(const UnifiedInfographic& info, LayoutRenderContext& ctx) = 0;
};

// Factory for creating layout renderers
class LayoutRendererFactory {
public:
    static std::unique_ptr<LayoutRenderer> create(LayoutType type);
    static std::unique_ptr<LayoutRenderer> create(TemplateType type);
};

// Concrete renderers
class GridLayoutRenderer : public LayoutRenderer {
public:
    void render(const UnifiedInfographic& info, LayoutRenderContext& ctx) override;
};

class TimelineLayoutRenderer : public LayoutRenderer {
public:
    void render(const UnifiedInfographic& info, LayoutRenderContext& ctx) override;
};

class FunnelLayoutRenderer : public LayoutRenderer {
public:
    void render(const UnifiedInfographic& info, LayoutRenderContext& ctx) override;
};

class PieLayoutRenderer : public LayoutRenderer {
public:
    void render(const UnifiedInfographic& info, LayoutRenderContext& ctx) override;
};

class DonutLayoutRenderer : public LayoutRenderer {
public:
    void render(const UnifiedInfographic& info, LayoutRenderContext& ctx) override;
};

class BarLayoutRenderer : public LayoutRenderer {
public:
    void render(const UnifiedInfographic& info, LayoutRenderContext& ctx) override;
};

class SwotLayoutRenderer : public LayoutRenderer {
public:
    void render(const UnifiedInfographic& info, LayoutRenderContext& ctx) override;
};

class VsCompareLayoutRenderer : public LayoutRenderer {
public:
    void render(const UnifiedInfographic& info, LayoutRenderContext& ctx) override;
};

class TreeLayoutRenderer : public LayoutRenderer {
public:
    void render(const UnifiedInfographic& info, LayoutRenderContext& ctx) override;
};

class ZigzagLayoutRenderer : public LayoutRenderer {
public:
    void render(const UnifiedInfographic& info, LayoutRenderContext& ctx) override;
};

class CircularLayoutRenderer : public LayoutRenderer {
public:
    void render(const UnifiedInfographic& info, LayoutRenderContext& ctx) override;
};

class RoadmapLayoutRenderer : public LayoutRenderer {
public:
    void render(const UnifiedInfographic& info, LayoutRenderContext& ctx) override;
};

} // namespace flex::modules::infographic
