#include <gUIkits/render_command.h>
#include <graphics/render_value_validation.h>
#include <gUIkits/renderer.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace gUIkits {

using gUIkits::graphics::operator*;

namespace {

template <typename... T>
struct Overloaded : T... {
  using T::operator()...;
};

template <typename... T>
Overloaded(T...) -> Overloaded<T...>;

bool has_visible_solid_alpha(const Paint& paint) {
  return paint.type != Paint::Type::Solid || paint.color.a > 0.0f;
}

bool is_visible_paint(const Paint& paint) {
  return paint.type != Paint::Type::None && has_visible_solid_alpha(paint);
}

bool is_visible_stroke(const Paint& paint, float width) {
  return width > 0.0f && is_visible_paint(paint);
}

bool nearly_zero(float value) {
  return std::fabs(value) <= 0.001f;
}

bool nearly_equal(float lhs, float rhs) {
  return std::fabs(lhs - rhs) <= 0.001f;
}

// Replay accepts raw commands through append(). Use the same visibility rules
// as the recording helpers once the complete snapshot has been validated.
bool is_empty_draw(const RenderCommand& command) {
  return std::visit(Overloaded{
      [](const FillPathCommand& c) {
        return c.d.empty() || !is_visible_paint(c.paint);
      },
      [](const StrokePathCommand& c) {
        return c.d.empty() || !is_visible_stroke(c.paint, c.width);
      },
      [](const DrawRectCommand& c) {
        return c.width <= 0.0f || c.height <= 0.0f ||
               (!is_visible_paint(c.fill) && !is_visible_stroke(c.stroke, c.stroke_width));
      },
      [](const DrawLineCommand& c) {
        return !is_visible_stroke(c.paint, c.width) ||
               (nearly_zero(c.x2 - c.x1) && nearly_zero(c.y2 - c.y1));
      },
      [](const DrawCircleCommand& c) {
        return c.radius <= 0.0f ||
               (!is_visible_paint(c.fill) && !is_visible_stroke(c.stroke, c.stroke_width));
      },
      [](const DrawEllipseCommand& c) {
        return c.radius_x <= 0.0f || c.radius_y <= 0.0f ||
               (!is_visible_paint(c.fill) && !is_visible_stroke(c.stroke, c.stroke_width));
      },
      [](const DrawTextCommand& c) {
        return c.text.empty() || c.size <= 0.0f || c.color.a <= 0.0f;
      },
      [](const DrawImageCommand& c) {
        return c.src.empty() || c.width <= 0.0f || c.height <= 0.0f;
      },
      [](const DrawSvgCommand& c) {
        return c.src.empty() || c.width <= 0.0f || c.height <= 0.0f;
      },
      [](const DrawSvgDataCommand& c) {
        return c.data.empty() || c.width <= 0.0f || c.height <= 0.0f;
      },
      [](const auto&) { return false; }
  }, command);
}

bool transforms_equal(const Transform& lhs, const Transform& rhs) {
  for (int i = 0; i < 9; ++i) {
    if (lhs.data[i] != rhs.data[i]) {
      return false;
    }
  }
  return true;
}

void hash_bytes(uint64_t& hash, const void* data, size_t size) {
  const auto* bytes = static_cast<const unsigned char*>(data);
  for (size_t i = 0; i < size; ++i) {
    hash ^= static_cast<uint64_t>(bytes[i]);
    hash *= 1099511628211ull;
  }
}

void hash_u64(uint64_t& hash, uint64_t value) {
  hash_bytes(hash, &value, sizeof(value));
}

void hash_bool(uint64_t& hash, bool value) {
  hash_u64(hash, value ? 1ull : 0ull);
}

void hash_float(uint64_t& hash, float value) {
  if (value == 0.0f) {
    value = 0.0f;
  }
  uint32_t bits = 0;
  std::memcpy(&bits, &value, sizeof(bits));
  hash_u64(hash, bits);
}

void hash_string(uint64_t& hash, const std::string& value) {
  hash_u64(hash, static_cast<uint64_t>(value.size()));
  if (!value.empty()) {
    hash_bytes(hash, value.data(), value.size());
  }
}

void hash_color(uint64_t& hash, const Color& color) {
  hash_float(hash, color.r);
  hash_float(hash, color.g);
  hash_float(hash, color.b);
  hash_float(hash, color.a);
}

void hash_transform(uint64_t& hash, const Transform& transform) {
  for (float value : transform.data) {
    hash_float(hash, value);
  }
}

void hash_color_stop(uint64_t& hash, const gUIkits::graphics::ColorStop& stop) {
  hash_float(hash, stop.offset);
  hash_color(hash, stop.color);
}

void hash_linear_gradient(uint64_t& hash, const gUIkits::graphics::LinearGradient& gradient) {
  hash_float(hash, gradient.x1);
  hash_float(hash, gradient.y1);
  hash_float(hash, gradient.x2);
  hash_float(hash, gradient.y2);
  hash_u64(hash, static_cast<uint64_t>(gradient.stops.size()));
  for (const auto& stop : gradient.stops) {
    hash_color_stop(hash, stop);
  }
}

void hash_radial_gradient(uint64_t& hash, const gUIkits::graphics::RadialGradient& gradient) {
  hash_float(hash, gradient.cx);
  hash_float(hash, gradient.cy);
  hash_float(hash, gradient.radius);
  hash_float(hash, gradient.fx);
  hash_float(hash, gradient.fy);
  hash_u64(hash, static_cast<uint64_t>(gradient.stops.size()));
  for (const auto& stop : gradient.stops) {
    hash_color_stop(hash, stop);
  }
}

void hash_paint(uint64_t& hash, const Paint& paint) {
  hash_u64(hash, static_cast<uint64_t>(paint.type));
  hash_color(hash, paint.color);
  hash_linear_gradient(hash, paint.linear);
  hash_radial_gradient(hash, paint.radial);
}

void hash_shadow(uint64_t& hash, const gUIkits::graphics::Shadow& shadow) {
  hash_float(hash, shadow.offset_x);
  hash_float(hash, shadow.offset_y);
  hash_float(hash, shadow.blur);
  hash_float(hash, shadow.spread);
  hash_color(hash, shadow.color);
  hash_bool(hash, shadow.inset);
}

void hash_blur(uint64_t& hash, const gUIkits::graphics::BlurFilter& blur) {
  hash_float(hash, blur.radius);
}

Transform transform_with_offset(const Transform& transform, float x, float y) {
  Transform out = transform;
  if (gUIkits::graphics::is_translation_only(transform)) {
    out.data[2] = gUIkits::graphics::tx(transform) + x;
    out.data[5] = gUIkits::graphics::ty(transform) + y;
    return out;
  }
  const gUIkits::graphics::Vec2 world_pos = transform * gUIkits::graphics::Vec2{x, y};
  out.data[2] = world_pos.x;
  out.data[5] = world_pos.y;
  return out;
}

void apply_translate(Transform& transform, float x, float y) {
  transform.data[2] += x;
  transform.data[5] += y;
}

void apply_rotate(Transform& transform, float degrees) {
  if (degrees == 0.0f) {
    return;
  }
  const float radians = degrees * (3.14159265f / 180.0f);
  const float c = std::cos(radians);
  const float s = std::sin(radians);
  const float m00 = transform.data[0];
  const float m01 = transform.data[1];
  const float m10 = transform.data[3];
  const float m11 = transform.data[4];
  transform.data[0] = m00 * c + m01 * s;
  transform.data[1] = -m00 * s + m01 * c;
  transform.data[3] = m10 * c + m11 * s;
  transform.data[4] = -m10 * s + m11 * c;
}

void apply_scale(Transform& transform, float x, float y) {
  transform.data[0] *= x;
  transform.data[1] *= y;
  transform.data[3] *= x;
  transform.data[4] *= y;
}

std::string line_path(float x1, float y1, float x2, float y2) {
  return "M " + std::to_string(x1) + " " + std::to_string(y1) + " L " +
         std::to_string(x2) + " " + std::to_string(y2);
}

struct RetainedReplayState {
  struct SavedState {
    Transform transform{};
    float alpha = 1.0f;
    uint64_t state_signature = 0;
  };

  Transform transform{};
  float alpha = 1.0f;
  uint64_t state_signature = 0;
  std::vector<SavedState> stack;
};

struct RetainedPlanEntry {
  uint64_t content_signature = 0;
  Transform transform{};
  bool cacheable = false;
};

void hash_state_signature(uint64_t& hash,
                          const RetainedReplayState& state) {
  hash_u64(hash, state.state_signature);
  hash_float(hash, state.alpha);
}

uint64_t retained_content_seed(size_t command_index,
                               const RetainedReplayState& state) {
  uint64_t hash = 14695981039346656037ull;
  hash_u64(hash, static_cast<uint64_t>(command_index));
  hash_state_signature(hash, state);
  return hash;
}

void update_state_signature(uint64_t& state_signature, uint64_t value) {
  hash_u64(state_signature, value);
}

void apply_state_for_plan(const RenderCommand& command,
                          RetainedReplayState& state) {
  std::visit(
      Overloaded{
          [&](const BeginFrameCommand&) {
            state.transform = Transform{};
            state.alpha = 1.0f;
            state.state_signature = 0;
            state.stack.clear();
          },
          [&](const EndFrameCommand&) {},
          [&](const ClearCommand&) {},
          [&](const SaveCommand&) {
            state.stack.push_back(
                {state.transform, state.alpha, state.state_signature});
          },
          [&](const RestoreCommand&) {
            if (state.stack.empty()) {
              return;
            }
            const auto saved = state.stack.back();
            state.stack.pop_back();
            state.transform = saved.transform;
            state.alpha = saved.alpha;
            state.state_signature = saved.state_signature;
          },
          [&](const SetTransformCommand& cmd) { state.transform = cmd.transform; },
          [&](const TranslateCommand& cmd) {
            apply_translate(state.transform, cmd.x, cmd.y);
          },
          [&](const RotateCommand& cmd) {
            apply_rotate(state.transform, cmd.degrees);
          },
          [&](const ScaleCommand& cmd) {
            apply_scale(state.transform, cmd.x, cmd.y);
          },
          [&](const SetGlobalAlphaCommand& cmd) {
            const float base_alpha =
                state.stack.empty() ? 1.0f : state.stack.back().alpha;
            state.alpha = base_alpha * cmd.alpha;
          },
          [&](const SetShadowCommand& cmd) {
            update_state_signature(state.state_signature, 1);
            hash_shadow(state.state_signature, cmd.shadow);
          },
          [&](const ClearShadowCommand&) {
            update_state_signature(state.state_signature, 2);
          },
          [&](const SetBlurCommand& cmd) {
            update_state_signature(state.state_signature, 3);
            hash_blur(state.state_signature, cmd.blur);
          },
          [&](const ClearBlurCommand&) {
            update_state_signature(state.state_signature, 4);
          },
          [&](const ClipRectCommand& cmd) {
            update_state_signature(state.state_signature, 5);
            hash_float(state.state_signature, cmd.x);
            hash_float(state.state_signature, cmd.y);
            hash_float(state.state_signature, cmd.width);
            hash_float(state.state_signature, cmd.height);
            hash_float(state.state_signature, cmd.radius);
            hash_bool(state.state_signature, cmd.continuous);
            hash_transform(state.state_signature, state.transform);
          },
          [&](const ResetClipCommand&) {
            update_state_signature(state.state_signature, 6);
          },
          [&](const auto&) {},
      },
      command);
}

std::vector<RetainedPlanEntry>
build_retained_plan(const std::vector<RenderCommand>& commands, uint64_t font_revision) {
  std::vector<RetainedPlanEntry> plan(commands.size());
  RetainedReplayState state;
  for (size_t i = 0; i < commands.size(); ++i) {
    const auto& command = commands[i];
    if (is_empty_draw(command)) continue;
    std::visit(
        Overloaded{
            [&](const FillPathCommand& cmd) {
              auto hash = retained_content_seed(i, state);
              hash_string(hash, cmd.d);
              hash_paint(hash, cmd.paint);
              plan[i] = {hash, state.transform, true};
            },
            [&](const StrokePathCommand& cmd) {
              auto hash = retained_content_seed(i, state);
              hash_string(hash, cmd.d);
              hash_paint(hash, cmd.paint);
              hash_float(hash, cmd.width);
              plan[i] = {hash, state.transform, true};
            },
            [&](const DrawRectCommand& cmd) {
              auto hash = retained_content_seed(i, state);
              hash_float(hash, cmd.x);
              hash_float(hash, cmd.y);
              hash_float(hash, cmd.width);
              hash_float(hash, cmd.height);
              hash_float(hash, cmd.radius);
              hash_paint(hash, cmd.fill);
              hash_paint(hash, cmd.stroke);
              hash_float(hash, cmd.stroke_width);
              plan[i] = {hash, state.transform, true};
            },
            [&](const DrawLineCommand& cmd) {
              auto hash = retained_content_seed(i, state);
              hash_float(hash, cmd.x1);
              hash_float(hash, cmd.y1);
              hash_float(hash, cmd.x2);
              hash_float(hash, cmd.y2);
              hash_paint(hash, cmd.paint);
              hash_float(hash, cmd.width);
              plan[i] = {hash, state.transform, true};
            },
            [&](const DrawCircleCommand& cmd) {
              auto hash = retained_content_seed(i, state);
              hash_float(hash, cmd.cx);
              hash_float(hash, cmd.cy);
              hash_float(hash, cmd.radius);
              hash_paint(hash, cmd.fill);
              hash_paint(hash, cmd.stroke);
              hash_float(hash, cmd.stroke_width);
              plan[i] = {hash, state.transform, true};
            },
            [&](const DrawEllipseCommand& cmd) {
              auto hash = retained_content_seed(i, state);
              hash_float(hash, cmd.cx);
              hash_float(hash, cmd.cy);
              hash_float(hash, cmd.radius_x);
              hash_float(hash, cmd.radius_y);
              hash_paint(hash, cmd.fill);
              hash_paint(hash, cmd.stroke);
              hash_float(hash, cmd.stroke_width);
              plan[i] = {hash, state.transform, true};
            },
            [&](const DrawTextCommand& cmd) {
              auto hash = retained_content_seed(i, state);
              // A font alias can change while the recorded UTF-8 stays
              // identical. Retain the surrounding shapes across such edits.
              hash_u64(hash, font_revision);
              hash_string(hash, cmd.text);
              hash_string(hash, cmd.font);
              hash_float(hash, cmd.size);
              hash_bool(hash, cmd.bold);
              hash_color(hash, cmd.color);
              plan[i] = {hash, transform_with_offset(state.transform, cmd.x, cmd.y), true};
            },
            [&](const DrawImageCommand& cmd) {
              auto hash = retained_content_seed(i, state);
              hash_string(hash, cmd.src);
              hash_float(hash, cmd.width);
              hash_float(hash, cmd.height);
              plan[i] = {hash, transform_with_offset(state.transform, cmd.x, cmd.y), true};
            },
            [&](const DrawSvgCommand& cmd) {
              auto hash = retained_content_seed(i, state);
              hash_string(hash, cmd.src);
              hash_float(hash, cmd.width);
              hash_float(hash, cmd.height);
              plan[i] = {hash, transform_with_offset(state.transform, cmd.x, cmd.y), true};
            },
            [&](const DrawSvgDataCommand& cmd) {
              auto hash = retained_content_seed(i, state);
              hash_string(hash, cmd.data);
              hash_float(hash, cmd.width);
              hash_float(hash, cmd.height);
              plan[i] = {hash, transform_with_offset(state.transform, cmd.x, cmd.y), true};
            },
            [&](const auto&) {},
        },
        command);
    apply_state_for_plan(command, state);
  }
  return plan;
}

} // namespace

RenderCommandList::RenderCommandList(
    const gUIkits::graphics::RendererCapabilities& capabilities)
    : capabilities_(capabilities) {}

RenderCommandList::RenderCommandList(
    const gUIkits::graphics::RendererCapabilities& capabilities,
    const Transform& transform_prefix)
    : capabilities_(capabilities),
      base_transform_prefix_(transform_prefix),
      transform_prefix_(transform_prefix) {}

void RenderCommandList::add(RenderCommand command) {
  commands_.push_back(std::move(command));
}

void RenderCommandList::begin_frame(const RenderViewport& viewport) {
  add(BeginFrameCommand{viewport});
}

void RenderCommandList::end_frame() {
  add(EndFrameCommand{});
}

void RenderCommandList::clear(const Color& color) {
  add(ClearCommand{color});
}

void RenderCommandList::save() {
  add(SaveCommand{});
}

void RenderCommandList::restore() {
  add(RestoreCommand{});
}

void RenderCommandList::set_transform(const Transform& transform) {
  add(SetTransformCommand{transform_prefix_ * transform});
}

void RenderCommandList::translate(float x, float y) {
  if (nearly_zero(x) && nearly_zero(y)) {
    return;
  }
  add(TranslateCommand{x, y});
}

void RenderCommandList::rotate(float degrees) {
  if (nearly_zero(degrees)) {
    return;
  }
  add(RotateCommand{degrees});
}

void RenderCommandList::scale(float x, float y) {
  if (nearly_equal(x, 1.0f) && nearly_equal(y, 1.0f)) {
    return;
  }
  add(ScaleCommand{x, y});
}

void RenderCommandList::set_global_alpha(float alpha) {
  add(SetGlobalAlphaCommand{alpha});
}

void RenderCommandList::begin_layer(float opacity, bool gaussian5, float logical_blur_radius) {
  if (!std::isfinite(logical_blur_radius) || logical_blur_radius < 0.0f ||
      logical_blur_radius > 8.0f || (gaussian5 && logical_blur_radius != 0.0f))
    throw std::invalid_argument("invalid or conflicting isolated blur radius");
  if (logical_blur_radius != 0.0f && !capabilities_.variable_gaussian_layers)
    throw std::logic_error("variable group blur is not admitted by this renderer");
  if (gaussian5 && !capabilities_.gaussian_layers)
    throw std::logic_error("Gaussian5 layer is not admitted by this renderer");
  if (!capabilities_.isolated_layers || capabilities_.retained_mode)
    throw std::logic_error("isolated layer is not admitted by this renderer");
  if (!std::isfinite(opacity) || opacity < 0.0f || opacity > 1.0f)
    throw std::invalid_argument("isolated layer opacity must be finite and normalized");
  add(BeginLayerCommand{opacity, gaussian5, logical_blur_radius});
}

void RenderCommandList::end_layer() {
  if (!capabilities_.isolated_layers || capabilities_.retained_mode)
    throw std::logic_error("isolated layer is not admitted by this renderer");
  add(EndLayerCommand{});
}

bool RenderCommandList::has_layers() const {
  return std::any_of(commands_.begin(), commands_.end(), [](const auto& command) {
    return std::holds_alternative<BeginLayerCommand>(command) ||
           std::holds_alternative<EndLayerCommand>(command);
  });
}

namespace {

// Bounded source proof uses real recorded paints, never layout boxes.
// Text and path contribute the actual renderer-owned immutable paint
// proof at this command index. Unproven content chooses full before
// admission. Clips never shrink source support.
template <typename PreparePaint>
std::optional<gUIkits::graphics::LocalLayerSource> single_filter_source(
    const std::vector<RenderCommand>& commands, PreparePaint&& prepare_paint,
    std::vector<std::pair<std::size_t,gUIkits::graphics::LocalPaintProof>>& prepared) {
  struct State {
    Transform transform;
    float alpha = 1.0f;
    std::optional<gUIkits::graphics::Shadow> shadow;
    std::optional<gUIkits::graphics::BlurFilter> blur;
  };
  State state;
  std::vector<State> saves;
  bool inside = false;
  std::optional<gUIkits::graphics::LocalLayerSource> source;
  for (std::size_t index=0; index<commands.size(); ++index) {
    const auto& command = commands[index];
    if (std::holds_alternative<BeginLayerCommand>(command)) {
      inside = true;
      saves.push_back(state);
    } else if (std::holds_alternative<EndLayerCommand>(command)) {
      inside = false;
      state = saves.back();
      saves.pop_back();
    } else if (std::holds_alternative<SaveCommand>(command)) {
      saves.push_back(state);
    } else if (std::holds_alternative<RestoreCommand>(command)) {
      state = saves.back();
      saves.pop_back();
    } else if (const auto* t = std::get_if<SetTransformCommand>(&command)) {
      state.transform = t->transform;
    } else if (const auto* t = std::get_if<TranslateCommand>(&command)) {
      state.transform = state.transform * gUIkits::graphics::make_translation(t->x,t->y);
    } else if (const auto* t = std::get_if<RotateCommand>(&command)) {
      state.transform = state.transform * gUIkits::graphics::create_transform(0,0,t->degrees,1,1);
    } else if (const auto* t = std::get_if<ScaleCommand>(&command)) {
      state.transform = state.transform * gUIkits::graphics::make_scale(t->x,t->y);
    } else if (const auto* effect=std::get_if<SetShadowCommand>(&command)) {
      state.shadow=effect->shadow;
    } else if (std::holds_alternative<ClearShadowCommand>(command)) {
      state.shadow.reset();
    } else if (const auto* effect=std::get_if<SetBlurCommand>(&command)) {
      state.blur=effect->blur;
    } else if (std::holds_alternative<ClearBlurCommand>(command)) {
      state.blur.reset();
    } else if (const auto* alpha = std::get_if<SetGlobalAlphaCommand>(&command)) {
      if (!std::isfinite(alpha->alpha))
        throw std::invalid_argument("Local layer alpha must be finite");
      // Same inherited save/layer alpha base as the immediate renderer.
      const float base = saves.empty() ? 1.0f : saves.back().alpha;
      state.alpha = (std::max)(0.0f,(std::min)(1.0f,base*alpha->alpha));
    } else if (!inside || is_empty_draw(command) ||
               std::holds_alternative<ClipRectCommand>(command) ||
               std::holds_alternative<ResetClipCommand>(command)) {
      // Alpha/clip cannot expand support. Root draws do not enter capture.
    } else {
      const auto& m = state.transform.data;
      if (m[6] != 0.0f || m[7] != 0.0f || m[8] != 1.0f ||
          !std::all_of(m,m+9,[](float v){return std::isfinite(v);}))
        return std::nullopt;
      auto proof=prepare_paint(command,state.transform,state.alpha,state.shadow,state.blur);
      if (!proof || !proof->replay) return std::nullopt;
      const auto edges=proof->source;
      prepared.emplace_back(index,std::move(*proof));
      // One common validation and union for all admitted paint sources.
      // The adapter also bounds physical projection and outward rounding.
      for (const float value : {edges.left, edges.top, edges.right, edges.bottom}) {
        if (!std::isfinite(value) || std::fabs(value) > 65536.0f)
          return std::nullopt;
      }
      if (!(edges.left < edges.right && edges.top < edges.bottom))
        return std::nullopt;
      if (!source) source = edges;
      else {
        source->left = (std::min)(source->left, edges.left);
        source->top = (std::min)(source->top, edges.top);
        source->right = (std::max)(source->right, edges.right);
        source->bottom = (std::max)(source->bottom, edges.bottom);
      }
    }
  }
  return source;
}

} // namespace

std::optional<gUIkits::graphics::LocalLayerSelection> RenderCommandList::validate_layers(Renderer& renderer) const {
  return prepare_layers(renderer).selection;
}

RenderCommandList::LayerReplayPlan RenderCommandList::prepare_layers(Renderer& renderer) const {
  if (!has_layers()) return {};
  const auto caps = renderer.capabilities();
  if (!caps.isolated_layers || caps.retained_mode)
    throw std::logic_error("isolated layer is not admitted by the replay renderer");
  if (!std::holds_alternative<BeginFrameCommand>(commands_.front()) ||
      !std::holds_alternative<EndFrameCommand>(commands_.back()))
    throw std::logic_error("isolated layers require a complete immediate frame");

  std::size_t saves = 0, count = 0, peak_depth = 0, filters = 0, variable_filters = 0;
  float max_logical_blur = 0.0f;
  const BeginLayerCommand* only_layer = nullptr;
  std::vector<std::size_t> floors;
  for (std::size_t i = 1; i + 1 < commands_.size(); ++i) {
    const auto& command = commands_[i];
    if (std::holds_alternative<BeginFrameCommand>(command) ||
        std::holds_alternative<EndFrameCommand>(command))
      throw std::logic_error("multiple frame boundaries in isolated layer plan");
    if (const auto* layer = std::get_if<BeginLayerCommand>(&command)) {
      if (!std::isfinite(layer->opacity) || layer->opacity < 0.0f || layer->opacity > 1.0f)
        throw std::invalid_argument("invalid isolated layer opacity snapshot");
      if (layer->gaussian5) {
        if (!caps.gaussian_layers)
          throw std::logic_error("Gaussian5 layer is not admitted by the replay renderer");
        ++filters;
      }
      const float radius = layer->logical_blur_radius;
      if (!std::isfinite(radius) || radius < 0.0f || radius > 8.0f ||
          (layer->gaussian5 && radius != 0.0f))
        throw std::invalid_argument("invalid isolated blur snapshot");
      if (radius != 0.0f) {
        if (!caps.variable_gaussian_layers)
          throw std::logic_error("variable group blur is not admitted by the replay renderer");
        ++variable_filters;
        max_logical_blur = (std::max)(max_logical_blur, radius);
      }
      floors.push_back(saves);
      only_layer = layer;
      ++count;
      peak_depth = (std::max)(peak_depth, floors.size());
    } else if (std::holds_alternative<EndLayerCommand>(command)) {
      if (floors.empty() || saves != floors.back())
        throw std::logic_error("unbalanced isolated layer or child save scope");
      floors.pop_back();
    } else if (std::holds_alternative<SaveCommand>(command)) {
      ++saves;
    } else if (std::holds_alternative<RestoreCommand>(command)) {
      if (saves == 0 || (!floors.empty() && saves == floors.back()))
        throw std::logic_error("restore crosses isolated layer boundary");
      --saves;
    } else if (std::holds_alternative<ClearCommand>(command) && !floors.empty()) {
      throw std::logic_error("root clear inside isolated layer");
    }
  }
  if (!floors.empty() || saves != 0)
    throw std::logic_error("unbalanced isolated layer frame");
  const auto& viewport = std::get<BeginFrameCommand>(commands_.front()).viewport;
  if (caps.local_gaussian_layers && count == 1 && peak_depth == 1 &&
      (filters == 1 || variable_filters == 1)) {
    LayerReplayPlan plan;
    std::size_t remaining_quads=renderer.local_path_quad_budget();
    const auto prepare = [&](const RenderCommand& command,const gUIkits::graphics::Transform& transform,
                             float alpha,const std::optional<gUIkits::graphics::Shadow>& shadow,
                             const std::optional<gUIkits::graphics::BlurFilter>& blur)
                             -> std::optional<gUIkits::graphics::LocalPaintProof> {
      if (const auto* text = std::get_if<DrawTextCommand>(&command))
        return renderer.prepare_local_text(text->text,text->x,text->y,text->font,
            text->size,text->bold,transform,text->color,alpha,
            shadow.value_or(gUIkits::graphics::Shadow{}),blur.value_or(gUIkits::graphics::BlurFilter{}));
      if (const auto* image=std::get_if<DrawImageCommand>(&command))
        return renderer.prepare_local_image(image->src,image->x,image->y,image->width,
            image->height,image->tint,transform,alpha,
            shadow.value_or(gUIkits::graphics::Shadow{}),blur.value_or(gUIkits::graphics::BlurFilter{}));
      if (shadow || blur) return std::nullopt;
      if (const auto* fill=std::get_if<FillPathCommand>(&command))
        return renderer.prepare_local_path(fill->d,fill->paint,0.0f,transform,
                                           alpha,remaining_quads);
      if (const auto* stroke=std::get_if<StrokePathCommand>(&command))
        return renderer.prepare_local_path(stroke->d,stroke->paint,stroke->width,transform,
                                           alpha,remaining_quads);
      if (const auto* rect=std::get_if<DrawRectCommand>(&command))
        return renderer.prepare_local_rect(rect->x,rect->y,rect->width,rect->height,
                                           rect->radius,rect->fill,rect->stroke,rect->stroke_width,
                                           transform,alpha,remaining_quads);
      if (const auto* circle=std::get_if<DrawCircleCommand>(&command))
        return renderer.prepare_local_round_shape(circle->cx,circle->cy,circle->radius,
                                                  std::nullopt,circle->fill,circle->stroke,
                                                  circle->stroke_width,transform,alpha,remaining_quads);
      if (const auto* ellipse=std::get_if<DrawEllipseCommand>(&command))
        return renderer.prepare_local_round_shape(ellipse->cx,ellipse->cy,ellipse->radius_x,
                                                  ellipse->radius_y,ellipse->fill,ellipse->stroke,
                                                  ellipse->stroke_width,transform,alpha,remaining_quads);
      if (const auto* line=std::get_if<DrawLineCommand>(&command))
        return renderer.prepare_local_line(line->x1,line->y1,line->x2,line->y2,line->paint,
                                           line->width,transform,alpha,remaining_quads);
      return std::nullopt;
    };
    if (const auto source = single_filter_source(commands_,prepare,plan.prepared)) {
      plan.selection = renderer.select_local_gaussian_layer(
          viewport.width, viewport.height, viewport.pixel_ratio, only_layer->opacity,
          only_layer->gaussian5, only_layer->logical_blur_radius, *source);
      if (plan.selection) return plan;
    }
  }
  renderer.validate_layer_plan(viewport.width, viewport.height, viewport.pixel_ratio,
                               peak_depth, count, filters, variable_filters, max_logical_blur);
  return {};
}

void RenderCommandList::set_shadow(const gUIkits::graphics::Shadow& shadow) {
  add(SetShadowCommand{shadow});
}

void RenderCommandList::clear_shadow() {
  add(ClearShadowCommand{});
}

void RenderCommandList::set_blur(const gUIkits::graphics::BlurFilter& blur) {
  add(SetBlurCommand{blur});
}

void RenderCommandList::clear_blur() {
  add(ClearBlurCommand{});
}

void RenderCommandList::clip_rect(float x, float y, float width, float height) {
  add(ClipRectCommand{x, y, width, height});
}

void RenderCommandList::clip_rounded_rect(float x, float y, float width,
                                          float height, float radius, bool continuous) {
  add(ClipRectCommand{x, y, width, height, radius, continuous});
}

void RenderCommandList::reset_clip() {
  add(ResetClipCommand{});
}

void RenderCommandList::push_transform_prefix(const Transform& transform) {
  transform_prefix_stack_.push_back(transform_prefix_);
  transform_prefix_ = transform_prefix_ * transform;
}

void RenderCommandList::pop_transform_prefix() {
  transform_prefix_ = transform_prefix_stack_.back();
  transform_prefix_stack_.pop_back();
}

void RenderCommandList::fill_path(std::string d, const Paint& paint) {
  if (d.empty() || !is_visible_paint(paint)) {
    return;
  }
  add(FillPathCommand{std::move(d), paint});
}

void RenderCommandList::stroke_path(std::string d, const Paint& paint,
                                    float width) {
  if (d.empty() || !is_visible_stroke(paint, width)) {
    return;
  }
  add(StrokePathCommand{std::move(d), paint, width});
}

void RenderCommandList::draw_rect(float x, float y, float width, float height,
                                  float radius, const Paint& fill,
                                  const Paint& stroke, float stroke_width) {
  if (width <= 0.0f || height <= 0.0f ||
      (!is_visible_paint(fill) && !is_visible_stroke(stroke, stroke_width))) {
    return;
  }
  add(DrawRectCommand{x, y, width, height, radius, fill, stroke, stroke_width});
}

void RenderCommandList::draw_line(float x1, float y1, float x2, float y2,
                                  const Paint& paint, float width) {
  if (!is_visible_stroke(paint, width) ||
      (std::fabs(x2 - x1) <= 0.001f && std::fabs(y2 - y1) <= 0.001f)) {
    return;
  }
  add(DrawLineCommand{x1, y1, x2, y2, paint, width});
}

void RenderCommandList::draw_circle(float cx, float cy, float radius,
                                    const Paint& fill, const Paint& stroke,
                                    float stroke_width) {
  if (radius <= 0.0f ||
      (!is_visible_paint(fill) && !is_visible_stroke(stroke, stroke_width))) {
    return;
  }
  add(DrawCircleCommand{cx, cy, radius, fill, stroke, stroke_width});
}

void RenderCommandList::draw_ellipse(float cx, float cy, float radius_x,
                                     float radius_y, const Paint& fill,
                                     const Paint& stroke,
                                     float stroke_width) {
  if (radius_x <= 0.0f || radius_y <= 0.0f ||
      (!is_visible_paint(fill) && !is_visible_stroke(stroke, stroke_width))) {
    return;
  }
  add(DrawEllipseCommand{cx, cy, radius_x, radius_y, fill, stroke,
                         stroke_width});
}

void RenderCommandList::draw_text(std::string text, float x, float y,
                                  std::string font, float size, bool bold,
                                  const Color& color) {
  if (text.empty() || size <= 0.0f || color.a <= 0.0f) {
    return;
  }
  add(DrawTextCommand{std::move(text), x, y, std::move(font), size, bold,
                      color});
}

void RenderCommandList::draw_image(std::string src, float x, float y,
                                   float width, float height) {
  if (src.empty() || width <= 0.0f || height <= 0.0f) {
    return;
  }
  add(DrawImageCommand{std::move(src), x, y, width, height});
}

void RenderCommandList::draw_image_tinted(std::string src, float x, float y,
                                           float width, float height,
                                           const Color& multiplier) {
  if (!capabilities_.raster_images || !capabilities_.image_tint ||
      capabilities_.retained_mode) {
    throw std::logic_error("raster image tint is not admitted by this renderer");
  }
  if (!gUIkits::graphics::valid_image_tint(multiplier)) {
    throw std::invalid_argument("image tint multiplier must be finite normalized RGBA");
  }
  if (src.empty() || width <= 0.0f || height <= 0.0f) return;
  add(DrawImageCommand{std::move(src), x, y, width, height, multiplier});
}

void RenderCommandList::validate_backend_commands(
    const gUIkits::graphics::RendererCapabilities& caps) const {
  validate_shadow_and_blur(caps);
  validate_image_tints(caps);
  if (caps.path_drawing && caps.raster_images && caps.svg_images &&
      caps.rotation && caps.scaling && caps.rounded_clip) {
    return;
  }
  for (const auto& command : commands_) {
    const auto* transform = std::get_if<SetTransformCommand>(&command);
    if (const auto* clip = std::get_if<ClipRectCommand>(&command);
        clip && clip->radius > 0 && !caps.rounded_clip)
      throw std::logic_error("rounded clipping is not supported by the replay renderer");
    if (transform && !caps.rotation && !caps.scaling) {
      const auto& matrix = transform->transform.data;
      if (matrix[0] != 1.0f || matrix[1] != 0.0f ||
          matrix[3] != 0.0f || matrix[4] != 1.0f) {
        throw std::logic_error("renderer supports only translation in this transform domain");
      }
    }
    const auto* rotation = std::get_if<RotateCommand>(&command);
    if (rotation && rotation->degrees != 0.0f && !caps.rotation) {
      throw std::logic_error("rotation is not supported by the replay renderer");
    }
    const auto* scale = std::get_if<ScaleCommand>(&command);
    if (scale && (scale->x != 1.0f || scale->y != 1.0f) && !caps.scaling) {
      throw std::logic_error("scaling is not supported by the replay renderer");
    }
    if (!caps.path_drawing &&
        (std::holds_alternative<FillPathCommand>(command) ||
         std::holds_alternative<StrokePathCommand>(command)) &&
        !is_empty_draw(command)) {
      throw std::logic_error("path drawing is not supported by the replay renderer");
    }
    if (!caps.raster_images && std::holds_alternative<DrawImageCommand>(command) &&
        !is_empty_draw(command)) {
      throw std::logic_error("raster images are not supported by the replay renderer");
    }
    if (!caps.svg_images &&
        (std::holds_alternative<DrawSvgCommand>(command) ||
         std::holds_alternative<DrawSvgDataCommand>(command)) &&
        !is_empty_draw(command)) {
      throw std::logic_error("SVG images are not supported by the replay renderer");
    }
  }
}

void RenderCommandList::validate_shadow_and_blur(
    const gUIkits::graphics::RendererCapabilities& caps) const {
  for (const auto& command : commands_) {
    if (const auto* shadow = std::get_if<SetShadowCommand>(&command)) {
      if (!gUIkits::graphics::render_values::valid_shadow(shadow->shadow)) {
        throw std::invalid_argument("render shadow values must be finite with non-negative blur");
      }
      if (!caps.shadow && !shadow->shadow.is_none() && shadow->shadow.color.a > 0.0f) {
        throw std::logic_error("shadow is not admitted by the replay renderer");
      }
    } else if (const auto* blur = std::get_if<SetBlurCommand>(&command)) {
      if (!gUIkits::graphics::render_values::valid_blur(blur->blur)) {
        throw std::invalid_argument("render blur radius must be finite and non-negative");
      }
      if (!caps.blur && !blur->blur.is_none()) {
        throw std::logic_error("blur is not admitted by the replay renderer");
      }
    }
  }
}

void RenderCommandList::validate_image_tints(
    const gUIkits::graphics::RendererCapabilities& capabilities) const {
  if (std::none_of(commands_.begin(), commands_.end(), [](const auto& command) {
        const auto* image = std::get_if<DrawImageCommand>(&command);
        return image && image->tint.has_value();
      })) return;
  if (!capabilities.raster_images || !capabilities.image_tint ||
      capabilities.retained_mode) {
    throw std::logic_error("raster image tint is not admitted by this renderer");
  }
  struct EffectState { bool shadow = false; bool blur = false; };
  EffectState state;
  std::vector<EffectState> stack;
  for (const auto& command : commands_) {
    std::visit(Overloaded{
      [&](const BeginFrameCommand&) { state = {}; stack.clear(); },
      [&](const BeginLayerCommand&) { stack.push_back(state); },
      [&](const EndLayerCommand&) {
        if (stack.empty()) throw std::logic_error("unbalanced effect layer end");
        state = stack.back();
        stack.pop_back();
      },
      [&](const SaveCommand&) { stack.push_back(state); },
      [&](const RestoreCommand&) {
        if (stack.empty()) throw std::logic_error("unbalanced effect command restore");
        state = stack.back();
        stack.pop_back();
      },
      [&](const SetShadowCommand& cmd) {
        state.shadow = !cmd.shadow.is_none() && cmd.shadow.color.a > 0.0f;
      },
      [&](const ClearShadowCommand&) { state.shadow = false; },
      [&](const SetBlurCommand& cmd) { state.blur = !cmd.blur.is_none(); },
      [&](const ClearBlurCommand&) { state.blur = false; },
      [&](const DrawImageCommand& cmd) {
        if (!cmd.tint) return;
        if (!gUIkits::graphics::valid_image_tint(*cmd.tint)) {
          throw std::invalid_argument("invalid raster image tint snapshot");
        }
        if (state.shadow || state.blur) {
          throw std::logic_error("image tint with sampled shadow or blur requires an effect graph");
        }
      },
      [&](const auto&) {}
    }, command);
  }
}

void RenderCommandList::draw_svg(std::string src, float x, float y, float width,
                                 float height) {
  if (src.empty() || width <= 0.0f || height <= 0.0f) {
    return;
  }
  add(DrawSvgCommand{std::move(src), x, y, width, height});
}

void RenderCommandList::draw_svg_data(std::string data, float x, float y,
                                      float width, float height) {
  if (data.empty() || width <= 0.0f || height <= 0.0f) {
    return;
  }
  add(DrawSvgDataCommand{std::move(data), x, y, width, height});
}

void RenderCommandList::replay(Renderer& renderer) const {
  replay(renderer, {});
}

void RenderCommandList::replay(Renderer& renderer,
                               const RenderValidationLimits& limits) const {
  validate_snapshot(RenderValidationScope::Commands, limits);
  const auto caps = renderer.capabilities();
  validate_backend_commands(caps);
  const auto plan = prepare_layers(renderer);
  const auto& local_layer = plan.selection;
  std::size_t prepared_cursor = 0;
  for (std::size_t index=0; index<commands_.size(); ++index) {
    if (prepared_cursor<plan.prepared.size() && plan.prepared[prepared_cursor].first==index) {
      renderer.replay_local_paint(plan.prepared[prepared_cursor++].second);
      continue;
    }
    const auto& command = commands_[index];
    if (is_empty_draw(command)) continue;
    std::visit(
        Overloaded{
            [&](const BeginFrameCommand& cmd) {
              renderer.begin_frame(cmd.viewport.width, cmd.viewport.height,
                                   cmd.viewport.pixel_ratio);
            },
            [&](const EndFrameCommand&) { renderer.end_frame(); },
            [&](const BeginLayerCommand& cmd) {
              if (local_layer)
                renderer.begin_local_gaussian_layer(cmd.opacity, cmd.gaussian5,
                                                    cmd.logical_blur_radius, *local_layer);
              else if (cmd.logical_blur_radius != 0.0f)
                renderer.begin_gaussian_layer(cmd.opacity, cmd.logical_blur_radius);
              else if (cmd.gaussian5) renderer.begin_gaussian_layer(cmd.opacity);
              else renderer.begin_layer(cmd.opacity);
            },
            [&](const EndLayerCommand&) { renderer.end_layer(); },
            [&](const ClearCommand& cmd) { renderer.clear(cmd.color); },
            [&](const SaveCommand&) { renderer.save(); },
            [&](const RestoreCommand&) { renderer.restore(); },
            [&](const SetTransformCommand& cmd) {
              renderer.set_transform(cmd.transform);
            },
            [&](const TranslateCommand& cmd) {
              renderer.translate(cmd.x, cmd.y);
            },
            [&](const RotateCommand& cmd) { renderer.rotate(cmd.degrees); },
            [&](const ScaleCommand& cmd) { renderer.scale(cmd.x, cmd.y); },
            [&](const SetGlobalAlphaCommand& cmd) {
              renderer.set_global_alpha(cmd.alpha);
            },
            [&](const SetShadowCommand& cmd) { renderer.set_shadow(cmd.shadow); },
            [&](const ClearShadowCommand&) { renderer.clear_shadow(); },
            [&](const SetBlurCommand& cmd) { renderer.set_blur(cmd.blur); },
            [&](const ClearBlurCommand&) { renderer.clear_blur(); },
            [&](const ClipRectCommand& cmd) {
              if (cmd.radius > 0)
                renderer.clip_rounded_rect(cmd.x, cmd.y, cmd.width, cmd.height, cmd.radius, cmd.continuous);
              else
                renderer.clip_rect(cmd.x, cmd.y, cmd.width, cmd.height);
            },
            [&](const ResetClipCommand&) { renderer.reset_clip(); },
            [&](const FillPathCommand& cmd) {
              renderer.fill_path(cmd.d, cmd.paint);
            },
            [&](const StrokePathCommand& cmd) {
              renderer.stroke_path(cmd.d, cmd.paint, cmd.width);
            },
            [&](const DrawRectCommand& cmd) {
              renderer.draw_rect(cmd.x, cmd.y, cmd.width, cmd.height,
                                 cmd.radius, cmd.fill, cmd.stroke,
                                 cmd.stroke_width);
            },
            [&](const DrawLineCommand& cmd) {
              renderer.draw_line(cmd.x1, cmd.y1, cmd.x2, cmd.y2, cmd.paint,
                                 cmd.width);
            },
            [&](const DrawCircleCommand& cmd) {
              renderer.draw_circle(cmd.cx, cmd.cy, cmd.radius, cmd.fill,
                                   cmd.stroke, cmd.stroke_width);
            },
            [&](const DrawEllipseCommand& cmd) {
              renderer.draw_ellipse(cmd.cx, cmd.cy, cmd.radius_x, cmd.radius_y,
                                    cmd.fill, cmd.stroke, cmd.stroke_width);
            },
            [&](const DrawTextCommand& cmd) {
              renderer.draw_text(cmd.text, cmd.x, cmd.y, cmd.font, cmd.size,
                                 cmd.bold, cmd.color);
            },
            [&](const DrawImageCommand& cmd) {
              if (cmd.tint) {
                renderer.draw_image_tinted(cmd.src, cmd.x, cmd.y, cmd.width,
                                           cmd.height, *cmd.tint);
              } else {
                renderer.draw_image(cmd.src, cmd.x, cmd.y, cmd.width, cmd.height);
              }
            },
            [&](const DrawSvgCommand& cmd) {
              renderer.draw_svg(cmd.src, cmd.x, cmd.y, cmd.width, cmd.height);
            },
            [&](const DrawSvgDataCommand& cmd) {
              renderer.draw_svg_data(cmd.data, cmd.x, cmd.y, cmd.width,
                                     cmd.height);
            },
        },
        command);
  }
}

void RenderCommandCache::clear(Renderer& renderer) {
  for (const auto& entry : entries_) {
    if (entry.retained && entry.handle) {
      renderer.remove_cached(entry.handle);
    }
  }
  entries_.clear();
  pending_entries_.clear();
}

void RenderCommandList::replay_retained(Renderer& renderer,
                                        RenderCommandCache& cache) const {
  replay_retained(renderer, cache, {});
}

void RenderCommandList::replay_retained(Renderer& renderer,
                                        RenderCommandCache& cache,
                                        const RenderValidationLimits& limits) const {
  validate_snapshot(RenderValidationScope::Commands, limits);
  if (has_layers())
    throw std::logic_error("retained replay does not support isolated layers");
  auto caps = renderer.capabilities();
  caps.retained_mode = true;
  validate_backend_commands(caps);
  renderer.set_retained_mode(true);
  if (!renderer.supports_retained_mode()) {
    renderer.set_retained_mode(false);
    replay(renderer, limits);
    return;
  }

  const auto plan = build_retained_plan(commands_,renderer.font_revision_);
  const size_t previous_size = cache.entries_.size();
  const size_t common_size = std::min(previous_size, plan.size());
  const bool stable_slots = previous_size == plan.size();
  std::vector<bool> rebuild_slots(plan.size(), false);
  size_t rebuild_from = plan.size();

  if (stable_slots) {
    for (size_t i = 0; i < plan.size(); ++i) {
      const auto& planned = plan[i];
      const auto& cached = cache.entries_[i];
      const bool same_content =
          planned.cacheable == cached.retained &&
          (!planned.cacheable ||
           planned.content_signature == cached.content_signature);
      rebuild_slots[i] = planned.cacheable && (!same_content || !cached.handle);
      if (!planned.cacheable && cached.retained && cached.handle) {
        renderer.remove_cached(cached.handle);
      }
    }
  } else {
    for (size_t i = 0; i < common_size; ++i) {
      const auto& planned = plan[i];
      const auto& cached = cache.entries_[i];
      if (planned.cacheable != cached.retained) {
        rebuild_from = i;
        break;
      }
      if (planned.cacheable &&
          planned.content_signature != cached.content_signature) {
        rebuild_from = i;
        break;
      }
    }
    if (rebuild_from == plan.size() && previous_size != plan.size()) {
      rebuild_from = common_size;
    }
    for (size_t i = rebuild_from; i < previous_size; ++i) {
      const auto& entry = cache.entries_[i];
      if (entry.retained && entry.handle) {
        renderer.remove_cached(entry.handle);
      }
    }
  }
  cache.pending_entries_.assign(plan.size(), RenderCommandCache::Entry{});
  const auto can_reuse = [&](size_t index) {
    if (stable_slots) {
      return index < cache.entries_.size() && !rebuild_slots[index] &&
             cache.entries_[index].handle;
    }
    return index < rebuild_from && index < cache.entries_.size() &&
           cache.entries_[index].handle;
  };
  const auto prepare_rebuild = [&](size_t index) {
    if (!stable_slots || index >= cache.entries_.size()) {
      return;
    }
    const auto& cached = cache.entries_[index];
    if (cached.retained && cached.handle) {
      renderer.remove_cached(cached.handle);
    }
    gUIkits::graphics::PaintHandle anchor = nullptr;
    for (size_t next = index + 1; next < cache.entries_.size(); ++next) {
      const auto& entry = cache.entries_[next];
      if (plan[next].cacheable && entry.retained && entry.handle) {
        anchor = entry.handle;
        break;
      }
    }
    renderer.set_retained_insertion_anchor(anchor);
  };

  RetainedReplayState state;
  for (size_t i = 0; i < commands_.size(); ++i) {
    const auto& command = commands_[i];
    if (is_empty_draw(command)) continue;
    const auto& planned = plan[i];

    std::visit(
        Overloaded{
            [&](const BeginFrameCommand& cmd) {
              renderer.begin_frame(cmd.viewport.width, cmd.viewport.height,
                                   cmd.viewport.pixel_ratio);
              state.transform = Transform{};
              state.alpha = 1.0f;
              state.state_signature = 0;
              state.stack.clear();
            },
            [&](const EndFrameCommand&) { renderer.end_frame(); },
            [&](const BeginLayerCommand&) {
              throw std::logic_error("isolated layer in retained replay");
            },
            [&](const EndLayerCommand&) {
              throw std::logic_error("isolated layer in retained replay");
            },
            [&](const ClearCommand& cmd) { renderer.clear(cmd.color); },
            [&](const SaveCommand&) {
              renderer.save();
              state.stack.push_back(
                  {state.transform, state.alpha, state.state_signature});
            },
            [&](const RestoreCommand&) {
              renderer.restore();
              if (state.stack.empty()) {
                return;
              }
              const auto saved = state.stack.back();
              state.stack.pop_back();
              state.transform = saved.transform;
              state.alpha = saved.alpha;
              state.state_signature = saved.state_signature;
            },
            [&](const SetTransformCommand& cmd) {
              renderer.set_transform(cmd.transform);
              state.transform = cmd.transform;
            },
            [&](const TranslateCommand& cmd) {
              renderer.translate(cmd.x, cmd.y);
              apply_translate(state.transform, cmd.x, cmd.y);
            },
            [&](const RotateCommand& cmd) {
              renderer.rotate(cmd.degrees);
              apply_rotate(state.transform, cmd.degrees);
            },
            [&](const ScaleCommand& cmd) {
              renderer.scale(cmd.x, cmd.y);
              apply_scale(state.transform, cmd.x, cmd.y);
            },
            [&](const SetGlobalAlphaCommand& cmd) {
              renderer.set_global_alpha(cmd.alpha);
              const float base_alpha =
                  state.stack.empty() ? 1.0f : state.stack.back().alpha;
              state.alpha = base_alpha * cmd.alpha;
            },
            [&](const SetShadowCommand& cmd) {
              renderer.set_shadow(cmd.shadow);
              update_state_signature(state.state_signature, 1);
              hash_shadow(state.state_signature, cmd.shadow);
            },
            [&](const ClearShadowCommand&) {
              renderer.clear_shadow();
              update_state_signature(state.state_signature, 2);
            },
            [&](const SetBlurCommand& cmd) {
              renderer.set_blur(cmd.blur);
              update_state_signature(state.state_signature, 3);
              hash_blur(state.state_signature, cmd.blur);
            },
            [&](const ClearBlurCommand&) {
              renderer.clear_blur();
              update_state_signature(state.state_signature, 4);
            },
            [&](const ClipRectCommand& cmd) {
              if (cmd.radius > 0)
                renderer.clip_rounded_rect(cmd.x, cmd.y, cmd.width, cmd.height, cmd.radius, cmd.continuous);
              else
                renderer.clip_rect(cmd.x, cmd.y, cmd.width, cmd.height);
              update_state_signature(state.state_signature, 5);
              hash_float(state.state_signature, cmd.x);
              hash_float(state.state_signature, cmd.y);
              hash_float(state.state_signature, cmd.width);
              hash_float(state.state_signature, cmd.height);
              hash_float(state.state_signature, cmd.radius);
              hash_bool(state.state_signature, cmd.continuous);
              hash_transform(state.state_signature, state.transform);
            },
            [&](const ResetClipCommand&) {
              renderer.reset_clip();
              update_state_signature(state.state_signature, 6);
            },
            [&](const FillPathCommand& cmd) {
              auto& entry = cache.pending_entries_[i];
              entry.content_signature = planned.content_signature;
              entry.transform = planned.transform;
              entry.retained = true;
              if (can_reuse(i)) {
                entry.handle = cache.entries_[i].handle;
                if (!transforms_equal(cache.entries_[i].transform, planned.transform)) {
                  renderer.update_transform(entry.handle, planned.transform);
                }
              } else {
                prepare_rebuild(i);
                entry.handle = renderer.push_path(cmd.d, cmd.paint,
                                                  Paint::none(), 0.0f,
                                                  planned.transform,
                                                  state.alpha);
              }
            },
            [&](const StrokePathCommand& cmd) {
              auto& entry = cache.pending_entries_[i];
              entry.content_signature = planned.content_signature;
              entry.transform = planned.transform;
              entry.retained = true;
              if (can_reuse(i)) {
                entry.handle = cache.entries_[i].handle;
                if (!transforms_equal(cache.entries_[i].transform, planned.transform)) {
                  renderer.update_transform(entry.handle, planned.transform);
                }
              } else {
                prepare_rebuild(i);
                entry.handle = renderer.push_path(cmd.d, Paint::none(),
                                                  cmd.paint, cmd.width,
                                                  planned.transform,
                                                  state.alpha);
              }
            },
            [&](const DrawRectCommand& cmd) {
              auto& entry = cache.pending_entries_[i];
              entry.content_signature = planned.content_signature;
              entry.transform = planned.transform;
              entry.retained = true;
              if (can_reuse(i)) {
                entry.handle = cache.entries_[i].handle;
                if (!transforms_equal(cache.entries_[i].transform, planned.transform)) {
                  renderer.update_transform(entry.handle, planned.transform);
                }
              } else {
                prepare_rebuild(i);
                entry.handle = renderer.push_rect(
                    cmd.x, cmd.y, cmd.width, cmd.height, cmd.radius, cmd.fill,
                    cmd.stroke, cmd.stroke_width, planned.transform,
                    state.alpha);
              }
            },
            [&](const DrawLineCommand& cmd) {
              auto& entry = cache.pending_entries_[i];
              entry.content_signature = planned.content_signature;
              entry.transform = planned.transform;
              entry.retained = true;
              if (can_reuse(i)) {
                entry.handle = cache.entries_[i].handle;
                if (!transforms_equal(cache.entries_[i].transform, planned.transform)) {
                  renderer.update_transform(entry.handle, planned.transform);
                }
              } else {
                prepare_rebuild(i);
                entry.handle = renderer.push_path(
                    line_path(cmd.x1, cmd.y1, cmd.x2, cmd.y2), Paint::none(),
                    cmd.paint, cmd.width, planned.transform, state.alpha);
              }
            },
            [&](const DrawCircleCommand& cmd) {
              auto& entry = cache.pending_entries_[i];
              entry.content_signature = planned.content_signature;
              entry.transform = planned.transform;
              entry.retained = true;
              if (can_reuse(i)) {
                entry.handle = cache.entries_[i].handle;
                if (!transforms_equal(cache.entries_[i].transform, planned.transform)) {
                  renderer.update_transform(entry.handle, planned.transform);
                }
              } else {
                prepare_rebuild(i);
                entry.handle = renderer.push_circle(
                    cmd.cx, cmd.cy, cmd.radius, cmd.fill, cmd.stroke,
                    cmd.stroke_width, planned.transform, state.alpha);
              }
            },
            [&](const DrawEllipseCommand& cmd) {
              auto& entry = cache.pending_entries_[i];
              entry.content_signature = planned.content_signature;
              entry.transform = planned.transform;
              entry.retained = true;
              if (can_reuse(i)) {
                entry.handle = cache.entries_[i].handle;
                if (!transforms_equal(cache.entries_[i].transform, planned.transform)) {
                  renderer.update_transform(entry.handle, planned.transform);
                }
              } else {
                prepare_rebuild(i);
                entry.handle = renderer.push_ellipse(
                    cmd.cx, cmd.cy, cmd.radius_x, cmd.radius_y, cmd.fill,
                    cmd.stroke, cmd.stroke_width, planned.transform,
                    state.alpha);
              }
            },
            [&](const DrawTextCommand& cmd) {
              auto& entry = cache.pending_entries_[i];
              entry.content_signature = planned.content_signature;
              entry.transform = planned.transform;
              entry.retained = true;
              if (can_reuse(i)) {
                entry.handle = cache.entries_[i].handle;
                if (!transforms_equal(cache.entries_[i].transform, planned.transform)) {
                  renderer.update_transform(entry.handle, planned.transform);
                }
              } else {
                prepare_rebuild(i);
                entry.handle = renderer.push_text(
                    cmd.text, cmd.font, cmd.size, cmd.bold, cmd.color,
                    planned.transform, state.alpha);
              }
            },
            [&](const DrawImageCommand& cmd) {
              auto& entry = cache.pending_entries_[i];
              entry.content_signature = planned.content_signature;
              entry.transform = planned.transform;
              entry.retained = true;
              if (can_reuse(i)) {
                entry.handle = cache.entries_[i].handle;
                if (!transforms_equal(cache.entries_[i].transform, planned.transform)) {
                  renderer.update_transform(entry.handle, planned.transform);
                }
              } else {
                prepare_rebuild(i);
                entry.handle = renderer.push_image(
                    cmd.src, cmd.width, cmd.height, planned.transform,
                    state.alpha);
              }
            },
            [&](const DrawSvgCommand& cmd) {
              auto& entry = cache.pending_entries_[i];
              entry.content_signature = planned.content_signature;
              entry.transform = planned.transform;
              entry.retained = true;
              if (can_reuse(i)) {
                entry.handle = cache.entries_[i].handle;
                if (!transforms_equal(cache.entries_[i].transform, planned.transform)) {
                  renderer.update_transform(entry.handle, planned.transform);
                }
              } else {
                prepare_rebuild(i);
                entry.handle = renderer.push_svg(
                    cmd.src, cmd.width, cmd.height, planned.transform,
                    state.alpha);
              }
            },
            [&](const DrawSvgDataCommand& cmd) {
              auto& entry = cache.pending_entries_[i];
              entry.content_signature = planned.content_signature;
              entry.transform = planned.transform;
              entry.retained = true;
              if (can_reuse(i)) {
                entry.handle = cache.entries_[i].handle;
                if (!transforms_equal(cache.entries_[i].transform, planned.transform)) {
                  renderer.update_transform(entry.handle, planned.transform);
                }
              } else {
                prepare_rebuild(i);
                entry.handle = renderer.push_svg_data(
                    cmd.data, cmd.width, cmd.height, planned.transform,
                    state.alpha);
              }
            },
        },
        command);
  }

  cache.entries_.swap(cache.pending_entries_);
  cache.pending_entries_.clear();
  renderer.set_retained_mode(false);
}

uint64_t RenderCommandList::signature() const {
  uint64_t hash = 14695981039346656037ull;
  hash_u64(hash, static_cast<uint64_t>(commands_.size()));
  for (const auto& command : commands_) {
    hash_u64(hash, static_cast<uint64_t>(command.index()));
    std::visit(
        Overloaded{
            [&](const BeginFrameCommand& cmd) {
              hash_float(hash, cmd.viewport.width);
              hash_float(hash, cmd.viewport.height);
              hash_float(hash, cmd.viewport.pixel_ratio);
            },
            [&](const EndFrameCommand&) {},
            [&](const BeginLayerCommand& layer) {
              hash_float(hash, layer.opacity);
              hash_float(hash, layer.gaussian5 ? 1.0f : 0.0f);
              hash_float(hash, layer.logical_blur_radius);
            },
            [&](const EndLayerCommand&) {},
            [&](const ClearCommand& cmd) { hash_color(hash, cmd.color); },
            [&](const SaveCommand&) {},
            [&](const RestoreCommand&) {},
            [&](const SetTransformCommand& cmd) {
              hash_transform(hash, cmd.transform);
            },
            [&](const TranslateCommand& cmd) {
              hash_float(hash, cmd.x);
              hash_float(hash, cmd.y);
            },
            [&](const RotateCommand& cmd) { hash_float(hash, cmd.degrees); },
            [&](const ScaleCommand& cmd) {
              hash_float(hash, cmd.x);
              hash_float(hash, cmd.y);
            },
            [&](const SetGlobalAlphaCommand& cmd) {
              hash_float(hash, cmd.alpha);
            },
            [&](const SetShadowCommand& cmd) { hash_shadow(hash, cmd.shadow); },
            [&](const ClearShadowCommand&) {},
            [&](const SetBlurCommand& cmd) { hash_blur(hash, cmd.blur); },
            [&](const ClearBlurCommand&) {},
            [&](const ClipRectCommand& cmd) {
              hash_float(hash, cmd.x);
              hash_float(hash, cmd.y);
              hash_float(hash, cmd.width);
              hash_float(hash, cmd.height);
              hash_float(hash, cmd.radius);
              hash_bool(hash, cmd.continuous);
            },
            [&](const ResetClipCommand&) {},
            [&](const FillPathCommand& cmd) {
              hash_string(hash, cmd.d);
              hash_paint(hash, cmd.paint);
            },
            [&](const StrokePathCommand& cmd) {
              hash_string(hash, cmd.d);
              hash_paint(hash, cmd.paint);
              hash_float(hash, cmd.width);
            },
            [&](const DrawRectCommand& cmd) {
              hash_float(hash, cmd.x);
              hash_float(hash, cmd.y);
              hash_float(hash, cmd.width);
              hash_float(hash, cmd.height);
              hash_float(hash, cmd.radius);
              hash_paint(hash, cmd.fill);
              hash_paint(hash, cmd.stroke);
              hash_float(hash, cmd.stroke_width);
            },
            [&](const DrawLineCommand& cmd) {
              hash_float(hash, cmd.x1);
              hash_float(hash, cmd.y1);
              hash_float(hash, cmd.x2);
              hash_float(hash, cmd.y2);
              hash_paint(hash, cmd.paint);
              hash_float(hash, cmd.width);
            },
            [&](const DrawCircleCommand& cmd) {
              hash_float(hash, cmd.cx);
              hash_float(hash, cmd.cy);
              hash_float(hash, cmd.radius);
              hash_paint(hash, cmd.fill);
              hash_paint(hash, cmd.stroke);
              hash_float(hash, cmd.stroke_width);
            },
            [&](const DrawEllipseCommand& cmd) {
              hash_float(hash, cmd.cx);
              hash_float(hash, cmd.cy);
              hash_float(hash, cmd.radius_x);
              hash_float(hash, cmd.radius_y);
              hash_paint(hash, cmd.fill);
              hash_paint(hash, cmd.stroke);
              hash_float(hash, cmd.stroke_width);
            },
            [&](const DrawTextCommand& cmd) {
              hash_string(hash, cmd.text);
              hash_float(hash, cmd.x);
              hash_float(hash, cmd.y);
              hash_string(hash, cmd.font);
              hash_float(hash, cmd.size);
              hash_bool(hash, cmd.bold);
              hash_color(hash, cmd.color);
            },
            [&](const DrawImageCommand& cmd) {
              hash_string(hash, cmd.src);
              hash_float(hash, cmd.x);
              hash_float(hash, cmd.y);
              hash_float(hash, cmd.width);
              hash_float(hash, cmd.height);
              hash_bool(hash, cmd.tint.has_value());
              if (cmd.tint) hash_color(hash, *cmd.tint);
            },
            [&](const DrawSvgCommand& cmd) {
              hash_string(hash, cmd.src);
              hash_float(hash, cmd.x);
              hash_float(hash, cmd.y);
              hash_float(hash, cmd.width);
              hash_float(hash, cmd.height);
            },
            [&](const DrawSvgDataCommand& cmd) {
              hash_string(hash, cmd.data);
              hash_float(hash, cmd.x);
              hash_float(hash, cmd.y);
              hash_float(hash, cmd.width);
              hash_float(hash, cmd.height);
            },
        },
        command);
  }
  return hash;
}

void RenderCommandList::reset() {
  commands_.clear();
  transform_prefix_stack_.clear();
  transform_prefix_ = base_transform_prefix_;
}

void RenderCommandList::reserve(size_t capacity) {
  commands_.reserve(capacity);
}

void RenderCommandList::append(const RenderCommandList& other) {
  append(other.commands());
}

void RenderCommandList::append(const std::vector<RenderCommand>& commands) {
  commands_.reserve(commands_.size() + commands.size());
  commands_.insert(commands_.end(), commands.begin(), commands.end());
}

void RenderCommandList::append_with_transform_prefix(
    const std::vector<RenderCommand>& commands) {
  commands_.reserve(commands_.size() + commands.size());
  for (const auto& command : commands) {
    if (const auto* transform = std::get_if<SetTransformCommand>(&command)) {
      set_transform(transform->transform);
    } else {
      add(command);
    }
  }
}

} // namespace gUIkits
