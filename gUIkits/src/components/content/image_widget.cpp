/*
 * gUIkits - ImageWidget Implementation
 */

#include <gUIkits/detail/motion_access.h>
#include <gUIkits/components/image_widget.h>
#include <gUIkits/computed_style.h>
#include <gUIkits/core/box.h>
#include <gUIkits/detail/image_tint.h>
#include <stdexcept>
#include <gUIkits/core/element.h>
#include <gUIkits/event.h>
#include <gUIkits/render_command.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <vector>

namespace gUIkits {

namespace {

bool is_svg_source(const std::string& src) noexcept {
  if (src.size() < 4) return false;
  const size_t suffix_pos = src.size() - 4;
  const char c0 = static_cast<char>(std::tolower(static_cast<unsigned char>(src[suffix_pos + 0])));
  const char c1 = static_cast<char>(std::tolower(static_cast<unsigned char>(src[suffix_pos + 1])));
  const char c2 = static_cast<char>(std::tolower(static_cast<unsigned char>(src[suffix_pos + 2])));
  const char c3 = static_cast<char>(std::tolower(static_cast<unsigned char>(src[suffix_pos + 3])));
  return c0 == '.' && c1 == 's' && c2 == 'v' && c3 == 'g';
}

float resolve_object_position_axis(const ObjectPositionAxis& axis,
                                   float free_space) {
  const float offset =
      axis.offset_is_percent ? free_space * axis.offset / 100.0f : axis.offset;
  if (axis.edge == ObjectPositionEdge::Start) {
    return axis.has_offset ? offset : 0.0f;
  }
  if (axis.edge == ObjectPositionEdge::End) {
    return axis.has_offset ? free_space - offset : free_space;
  }
  return axis.has_offset ? free_space * 0.5f + offset : free_space * 0.5f;
}

std::pair<float, float> resolve_object_position(const ObjectPosition& position,
                                                float free_x, float free_y) {
  return {
      resolve_object_position_axis(position.x, free_x),
      resolve_object_position_axis(position.y, free_y),
  };
}

} // namespace

ImageWidget::ImageWidget(const std::string& src) : src_(src) {
  // Image loading is deferred to RenderCommandList replay.
  // The backend renderer handles caching internally.
  if (!src_.empty()) {
    loaded_ = true;
  }
}

bool ImageWidget::has_raster_source() const noexcept {
  return !src_.empty() && !is_svg_source(src_);
}

void ImageWidget::set_src(const std::string& src) {
  if (src_ != src) {
    src_ = src;
    loaded_ = !src.empty();
    error_ = false;
    natural_width_ = 0;
    natural_height_ = 0;
    dirty_ = true;
  }
}

void ImageWidget::emit_render_commands(const Element& elem, RenderCommandList& commands) {
  const auto& caps = commands.capabilities();
  if (elem.native_paint_program() &&
      (!has_raster_source() || !caps.raster_images ||
       !caps.image_tint || caps.retained_mode)) {
    throw std::logic_error("admitted native-paint target/source changed: " + elem.element_id_text());
  }
  if (src_.empty()) return;

  const auto* style = &elem.computed_style();

  const bool svg_source = is_svg_source(src_);
  Color multiplier{1.0f, 1.0f, 1.0f, 1.0f};
  if (style) {
    auto* box = elem.owner_box_;
    if (!detail::resolve_image_tint(*style,
          box ? &gUIkits::detail::MotionAccess::transitions(*box) : nullptr,
          box ? &gUIkits::detail::MotionAccess::animations(*box) : nullptr,
          reinterpret_cast<std::uintptr_t>(&elem), box ? box->time() : 0.0f,
          multiplier)) {
      throw std::invalid_argument("invalid ImageWidget tint parameter: " + elem.element_id_text());
    }
  }
  const bool tinted = multiplier.r != 1.0f || multiplier.g != 1.0f ||
                      multiplier.b != 1.0f || multiplier.a != 1.0f;
  if (tinted && (svg_source || !caps.raster_images ||
                 !caps.image_tint || caps.retained_mode)) {
    throw std::logic_error("ImageWidget tint is not supported for this source/backend: " + elem.element_id_text());
  }
  if (svg_source) {
    if (caps.svg_images) {
      commands.draw_svg(src_, 0.0f, 0.0f, elem.width(), elem.height());
    }
  } else if (!caps.raster_images) {
    const Color border_color = style ? style->border_color : Color{0.4f, 0.4f, 0.4f, 1.0f};
    Color fill_color = style ? style->background_color : Color{0.9f, 0.9f, 0.9f, 1.0f};
    if (fill_color.a <= 0.0f) {
      fill_color = Color{0.9f, 0.9f, 0.9f, 1.0f};
    }
    commands.draw_rect(0.0f, 0.0f, elem.width(), elem.height(), 0.0f,
                       Paint::solid(fill_color), Paint::solid(border_color),
                       1.0f);
  } else {
    // Get object-fit mode
    ObjectFit fit = style ? style->object_fit : ObjectFit::Contain;
    const ObjectPosition position = style ? style->object_position : ObjectPosition{};

    float elem_w = elem.width();
    float elem_h = elem.height();

    // For now, use element dimensions as image dimensions
    // RenderCommandList replay delegates actual loading and sizing to the backend.
    float draw_x = 0, draw_y = 0;
    float draw_w = elem_w, draw_h = elem_h;

    if (fit == ObjectFit::ScaleDown && natural_width_ > 0 && natural_height_ > 0) {
      fit = (natural_width_ > elem_w || natural_height_ > elem_h)
                ? ObjectFit::Contain
                : ObjectFit::None;
    }

    if (natural_width_ > 0 && natural_height_ > 0 &&
        (fit == ObjectFit::Contain || fit == ObjectFit::Cover)) {
      const float image_ratio = natural_width_ / natural_height_;
      const float box_ratio = elem_h > 0.0f ? elem_w / elem_h : image_ratio;
      const bool fit_by_width =
          fit == ObjectFit::Contain ? image_ratio > box_ratio : image_ratio < box_ratio;
      if (fit_by_width) {
        draw_w = elem_w;
        draw_h = draw_w / image_ratio;
      } else {
        draw_h = elem_h;
        draw_w = draw_h * image_ratio;
      }
      const auto offsets =
          resolve_object_position(position, elem_w - draw_w, elem_h - draw_h);
      draw_x = offsets.first;
      draw_y = offsets.second;
    } else if (fit == ObjectFit::Fill) {
      // Stretch to fill - use element dimensions directly
      draw_w = elem_w;
      draw_h = elem_h;
    } else if (fit == ObjectFit::Cover) {
      // Scale to cover, may crop - for now just fill
      draw_w = elem_w;
      draw_h = elem_h;
    } else if (fit == ObjectFit::None) {
      // No scaling, center - use natural dimensions if known
      if (natural_width_ > 0 && natural_height_ > 0) {
        draw_w = natural_width_;
        draw_h = natural_height_;
        const auto offsets =
            resolve_object_position(position, elem_w - draw_w, elem_h - draw_h);
        draw_x = offsets.first;
        draw_y = offsets.second;
      }
    } else {
      // contain (default) - fit within bounds maintaining aspect ratio
      // Without knowing natural dimensions, just fill the element
      draw_w = elem_w;
      draw_h = elem_h;
    }

    if (tinted) {
      commands.draw_image_tinted(src_, draw_x, draw_y, draw_w, draw_h, multiplier);
    } else {
      commands.draw_image(src_, draw_x, draw_y, draw_w, draw_h);
    }
  }

}

bool ImageWidget::handle_event(const Event& event, Element& elem) {
  return false;  // Images don't handle events by default
}

void ImageWidget::update(float delta_ms, Element& elem) {
  // No animation by default
}

} // namespace gUIkits
