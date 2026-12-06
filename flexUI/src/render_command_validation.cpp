#include <flexUI/render_command.h>

#include <stdexcept>
#include <string>
#include <type_traits>

namespace flexUI {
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

  bool stops(const std::vector<flex::ColorStop>& values) noexcept {
    if (values.size() > limits_.max_gradient_stops ||
        values.size() > remaining_ / sizeof(flex::ColorStop)) {
      return false;
    }
    remaining_ -= values.size() * sizeof(flex::ColorStop);
    return true;
  }

  bool paint(const Paint& value) noexcept {
    // Both gradient fields own storage, including those on inactive paints.
    return stops(value.linear.stops) && stops(value.radial.stops);
  }

  const RenderValidationLimits& limits_;
  std::size_t remaining_;
};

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
  }

  if (layers != 0 || (starts_frame && ends_frame && saves != 0)) {
    throw std::logic_error("render command list ends with unbalanced state");
  }
}

}  // namespace flexUI
