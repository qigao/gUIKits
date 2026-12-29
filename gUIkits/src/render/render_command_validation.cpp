#include <gUIkits/render_command.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <type_traits>

namespace gUIkits {
namespace {

class PayloadBudget {
 public:
  explicit PayloadBudget(const RenderValidationLimits& limits)
      : limits_(limits), remaining_(limits.max_payload_bytes) {}

  bool fits(const RenderCommand& command) {
    return std::visit([this](const auto& value) {
      using T = std::decay_t<decltype(value)>;
      if constexpr (std::is_same_v<T, FillPathCommand> ||
                    std::is_same_v<T, StrokePathCommand>) {
        return string(value.d) && paint(value.paint);
      } else if constexpr (std::is_same_v<T, DrawRectCommand> ||
                           std::is_same_v<T, DrawCircleCommand> ||
                           std::is_same_v<T, DrawEllipseCommand>) {
        return paint(value.fill) && paint(value.stroke);
      } else if constexpr (std::is_same_v<T, DrawLineCommand>) {
        return paint(value.paint);
      } else if constexpr (std::is_same_v<T, DrawTextCommand>) {
        return string(value.text) && string(value.font);
      } else if constexpr (std::is_same_v<T, DrawImageCommand> ||
                           std::is_same_v<T, DrawSvgCommand>) {
        return string(value.src);
      } else if constexpr (std::is_same_v<T, DrawSvgDataCommand>) {
        return string(value.data);
      } else {
        static_assert(std::is_trivially_copyable_v<T>,
                      "Count the stored payload for this render command");
        return true;
      }
    }, command);
  }

 private:
  bool string(const std::string& value) noexcept {
    if (value.size() > limits_.max_string_bytes || value.size() > remaining_) {
      return false;
    }
    remaining_ -= value.size();
    return true;
  }

  bool stops(const std::vector<gUIkits::graphics::ColorStop>& values) noexcept {
    if (values.size() > limits_.max_gradient_stops ||
        values.size() > remaining_ / sizeof(gUIkits::graphics::ColorStop)) {
      return false;
    }
    remaining_ -= values.size() * sizeof(gUIkits::graphics::ColorStop);
    return true;
  }

  bool paint(const Paint& value) noexcept {
    // Both gradient fields own storage, including those on inactive paints.
    return stops(value.linear.stops) && stops(value.radial.stops);
  }

  const RenderValidationLimits& limits_;
  std::size_t remaining_;
};

bool finite_values(std::initializer_list<float> values) noexcept {
  return std::all_of(values.begin(), values.end(),
                     [](float value) { return std::isfinite(value); });
}

bool finite_color(const Color& color) noexcept {
  return finite_values({color.r, color.g, color.b, color.a});
}

bool valid_stops(const std::vector<gUIkits::graphics::ColorStop>& stops) noexcept {
  return std::all_of(stops.begin(), stops.end(), [](const gUIkits::graphics::ColorStop& stop) {
    return std::isfinite(stop.offset) && finite_color(stop.color);
  });
}

bool valid_paint(const Paint& paint) noexcept {
  switch (paint.type) {
    case Paint::Type::None:
      return true;
    case Paint::Type::Solid:
      return finite_color(paint.color);
    case Paint::Type::Linear:
      return finite_values({paint.linear.x1, paint.linear.y1,
                            paint.linear.x2, paint.linear.y2}) &&
             valid_stops(paint.linear.stops);
    case Paint::Type::Radial:
      return paint.radial.radius >= 0.0f &&
             finite_values({paint.radial.cx, paint.radial.cy, paint.radial.fx,
                            paint.radial.fy, paint.radial.radius}) &&
             valid_stops(paint.radial.stops);
  }
  return false;
}

bool valid_rect(float x, float y, float width, float height) noexcept {
  return width >= 0.0f && height >= 0.0f &&
         finite_values({x, y, width, height, x + width, y + height});
}

bool valid_ellipse(float x, float y, float rx, float ry) noexcept {
  return rx >= 0.0f && ry >= 0.0f &&
         finite_values({x, y, rx, ry, x - rx, x + rx, y - ry, y + ry});
}

bool finite_nonnegative(float value) noexcept {
  return std::isfinite(value) && value >= 0.0f;
}

bool valid_values(const RenderCommand& command) noexcept {
  return std::visit([](const auto& value) {
    using T = std::decay_t<decltype(value)>;
    if constexpr (std::is_same_v<T, BeginFrameCommand>) {
      const auto& viewport = value.viewport;
      return viewport.width > 0.0f && viewport.height > 0.0f &&
             viewport.pixel_ratio > 0.0f &&
             finite_values({viewport.width, viewport.height, viewport.pixel_ratio,
                            viewport.width * viewport.pixel_ratio,
                            viewport.height * viewport.pixel_ratio});
    } else if constexpr (std::is_same_v<T, ClearCommand>) {
      return finite_color(value.color);
    } else if constexpr (std::is_same_v<T, SetTransformCommand>) {
      const auto& data = value.transform.data;
      for (const auto component : data) {
        if (!std::isfinite(component)) return false;
      }
      return data[6] == 0.0f && data[7] == 0.0f && data[8] == 1.0f;
    } else if constexpr (std::is_same_v<T, TranslateCommand> ||
                         std::is_same_v<T, ScaleCommand>) {
      return finite_values({value.x, value.y});
    } else if constexpr (std::is_same_v<T, RotateCommand>) {
      return std::isfinite(value.degrees);
    } else if constexpr (std::is_same_v<T, SetGlobalAlphaCommand>) {
      return std::isfinite(value.alpha);
    } else if constexpr (std::is_same_v<T, ClipRectCommand>) {
      return valid_rect(value.x, value.y, value.width, value.height) &&
             finite_nonnegative(value.radius);
    } else if constexpr (std::is_same_v<T, DrawImageCommand> ||
                         std::is_same_v<T, DrawSvgCommand> ||
                         std::is_same_v<T, DrawSvgDataCommand>) {
      return valid_rect(value.x, value.y, value.width, value.height);
    } else if constexpr (std::is_same_v<T, FillPathCommand>) {
      return valid_paint(value.paint);
    } else if constexpr (std::is_same_v<T, StrokePathCommand>) {
      return finite_nonnegative(value.width) && valid_paint(value.paint);
    } else if constexpr (std::is_same_v<T, DrawRectCommand>) {
      return valid_rect(value.x, value.y, value.width, value.height) &&
             finite_nonnegative(value.radius) && finite_nonnegative(value.stroke_width) &&
             valid_paint(value.fill) && valid_paint(value.stroke);
    } else if constexpr (std::is_same_v<T, DrawLineCommand>) {
      return finite_values({value.x1, value.y1, value.x2, value.y2,
                            value.x2 - value.x1, value.y2 - value.y1}) &&
             finite_nonnegative(value.width) && valid_paint(value.paint);
    } else if constexpr (std::is_same_v<T, DrawCircleCommand>) {
      return valid_ellipse(value.cx, value.cy, value.radius, value.radius) &&
             finite_nonnegative(value.stroke_width) && valid_paint(value.fill) &&
             valid_paint(value.stroke);
    } else if constexpr (std::is_same_v<T, DrawEllipseCommand>) {
      return valid_ellipse(value.cx, value.cy, value.radius_x, value.radius_y) &&
             finite_nonnegative(value.stroke_width) && valid_paint(value.fill) &&
             valid_paint(value.stroke);
    } else if constexpr (std::is_same_v<T, DrawTextCommand>) {
      return finite_values({value.x, value.y}) && finite_nonnegative(value.size) &&
             finite_color(value.color);
    } else {
      return true;
    }
  }, command);
}

std::string at_command(const char* message, std::size_t index) {
  return std::string(message) + " at render command " + std::to_string(index);
}

}  // namespace

void RenderCommandList::validate_snapshot(
    RenderValidationScope scope, const RenderValidationLimits& limits) const {
  if (limits.max_commands == 0 || limits.max_payload_bytes == 0 ||
      limits.max_string_bytes == 0 || limits.max_gradient_stops == 0 ||
      limits.max_state_depth == 0) {
    throw std::invalid_argument("render validation limits must be positive");
  }
  if (commands_.size() > limits.max_commands) {
    throw std::length_error("render command count limit exceeded");
  }

  const bool starts_frame =
      !commands_.empty() && std::holds_alternative<BeginFrameCommand>(commands_.front());
  const bool ends_frame =
      !commands_.empty() && std::holds_alternative<EndFrameCommand>(commands_.back());
  if (scope == RenderValidationScope::CompleteFrame && (!starts_frame || !ends_frame)) {
    throw std::logic_error("complete frame requires BeginFrame first and EndFrame last");
  }

  PayloadBudget payload(limits);
  std::size_t saves = 0;
  std::size_t layers = 0;
  for (std::size_t index = 0; index < commands_.size(); ++index) {
    const auto& command = commands_[index];
    if (command.valueless_by_exception()) {
      throw std::invalid_argument(at_command("missing command value", index));
    }
    if ((index != 0 && std::holds_alternative<BeginFrameCommand>(command)) ||
        (index + 1 != commands_.size() && std::holds_alternative<EndFrameCommand>(command))) {
      throw std::logic_error(at_command("unexpected frame boundary", index));
    }
    if (std::holds_alternative<SaveCommand>(command) ||
        std::holds_alternative<BeginLayerCommand>(command)) {
      if (saves + layers == limits.max_state_depth) {
        throw std::length_error(at_command("render state depth limit exceeded", index));
      }
      if (std::holds_alternative<SaveCommand>(command)) ++saves;
      else ++layers;
    } else if (std::holds_alternative<RestoreCommand>(command)) {
      if (saves != 0) --saves;
      else if (starts_frame) {
        throw std::logic_error(at_command("restore requires a saved render state", index));
      }
    } else if (std::holds_alternative<EndLayerCommand>(command)) {
      if (layers == 0) {
        throw std::logic_error(at_command("layer end requires an open layer", index));
      }
      --layers;
    }

    if (!payload.fits(command)) {
      throw std::length_error(at_command("render payload limit exceeded", index));
    }
    if (!valid_values(command)) {
      throw std::invalid_argument(at_command("invalid render command value", index));
    }
  }

  if (layers != 0 || (starts_frame && ends_frame && saves != 0)) {
    throw std::logic_error("render command list ends with unbalanced state");
  }
}

}  // namespace gUIkits
