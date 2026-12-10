#pragma once

#include <charts/ui/plot_scene.h>
#include <expression/expr.h>
#include <stun/tree/component.h>
#include <stun/tree/image.h>
#include <stun/tree/shape.h>
#include <stun/tree/svg.h>
#include <stun/tree/text.h>

// Existing chart and infographic APIs live in the flex namespace. Their
// drawing types come from the shared scene library.
namespace flex {
using charts::ui::PlotScene;
using stun::expression::Expr;
using stun::graphics::Bounds;
using stun::graphics::Color;
using stun::graphics::ColorStop;
using stun::graphics::LinearGradient;
using stun::graphics::Paint;
using stun::graphics::PaintHandle;
using stun::graphics::RadialGradient;
using stun::graphics::Renderer;
using stun::graphics::RendererCapabilities;
using stun::graphics::Shadow;
using stun::graphics::Symbol;
using stun::graphics::Transform;
using stun::graphics::Vec2;
using stun::graphics::make_translation;
using stun::layout::AlignItems;
using stun::layout::AlignSelf;
using stun::layout::Anchor;
using stun::layout::FlexDirection;
using stun::layout::JustifyContent;
using stun::layout::LayoutMode;
using stun::layout::PositionMode;
using stun::tree::ArenaAllocator;
using stun::tree::ComponentRegistry;
using stun::tree::FontWeight;
using stun::tree::Group;
using stun::tree::Image;
using stun::tree::ImageFit;
using stun::tree::Node;
using stun::tree::NodeType;
using stun::tree::PointerEvent;
using stun::tree::Props;
using stun::tree::Shape;
using stun::tree::Svg;
using stun::tree::Text;
using stun::tree::TextAlign;
using stun::tree::create_component_instance;
using stun::tree::get_prop_bool;
using stun::tree::get_prop_float;
using stun::tree::get_prop_string;
using stun::tree::register_component;
} // namespace flex
