#pragma once

#include <charts/ui/plot_scene.h>
#include <expression/expr.h>
#include <gUIkits/tree/component.h>
#include <gUIkits/tree/image.h>
#include <gUIkits/tree/shape.h>
#include <gUIkits/tree/svg.h>
#include <gUIkits/tree/text.h>

// Existing chart and infographic APIs live in the flex namespace. Their
// drawing types come from the shared scene library.
namespace flex {
using charts::ui::PlotScene;
using gUIkits::expression::Expr;
using gUIkits::graphics::Bounds;
using gUIkits::graphics::Color;
using gUIkits::graphics::ColorStop;
using gUIkits::graphics::LinearGradient;
using gUIkits::graphics::Paint;
using gUIkits::graphics::PaintHandle;
using gUIkits::graphics::RadialGradient;
using gUIkits::graphics::Renderer;
using gUIkits::graphics::RendererCapabilities;
using gUIkits::graphics::Shadow;
using gUIkits::graphics::Symbol;
using gUIkits::graphics::Transform;
using gUIkits::graphics::Vec2;
using gUIkits::graphics::make_translation;
using gUIkits::layout::AlignItems;
using gUIkits::layout::AlignSelf;
using gUIkits::layout::Anchor;
using gUIkits::layout::FlexDirection;
using gUIkits::layout::JustifyContent;
using gUIkits::layout::LayoutMode;
using gUIkits::layout::PositionMode;
using gUIkits::tree::ArenaAllocator;
using gUIkits::tree::ComponentRegistry;
using gUIkits::tree::FontWeight;
using gUIkits::tree::Group;
using gUIkits::tree::Image;
using gUIkits::tree::ImageFit;
using gUIkits::tree::Node;
using gUIkits::tree::NodeType;
using gUIkits::tree::PointerEvent;
using gUIkits::tree::Props;
using gUIkits::tree::Shape;
using gUIkits::tree::Svg;
using gUIkits::tree::Text;
using gUIkits::tree::TextAlign;
using gUIkits::tree::create_component_instance;
using gUIkits::tree::get_prop_bool;
using gUIkits::tree::get_prop_float;
using gUIkits::tree::get_prop_string;
using gUIkits::tree::register_component;
} // namespace flex
