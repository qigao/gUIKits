#include "gcanvas/context.hpp"
#include "gcanvas/path.hpp"
#include "gcanvas/window.hpp"
#include "../src/layer_effect_plan.hpp"

#include <cmath>
#include <type_traits>
#include <utility>

template <typename T, typename = void>
struct has_destroy : std::false_type
{
};

template <typename T>
struct has_destroy<T, std::void_t<decltype(std::declval<T&>().destroy())>> : std::true_type
{
};

static_assert(std::is_abstract_v<gcanvas::Context>);
static_assert(std::has_virtual_destructor_v<gcanvas::Context>);
static_assert(!std::is_copy_constructible_v<gcanvas::Context>);
static_assert(!std::is_copy_assignable_v<gcanvas::Context>);
static_assert(std::is_destructible_v<gcanvas::Image>);
static_assert(std::is_destructible_v<gcanvas::Font>);
static_assert(!has_destroy<gcanvas::Context>::value);
static_assert(!has_destroy<gcanvas::Image>::value);
static_assert(!has_destroy<gcanvas::Font>::value);
static_assert(!has_destroy<gcanvas::Window>::value);
static_assert(
    std::is_same_v<decltype(gcanvas::Window::create(std::declval<gcanvas::WindowConfig>())),
                   std::unique_ptr<gcanvas::Window>>);
static_assert(std::is_same_v<decltype(std::declval<gcanvas::Window&>().subscribe_focus_listener(
                                 std::declval<std::function<void(gcanvas::focus_event)>>())),
                             gcanvas::WindowListenerSubscription>);
static_assert(std::is_same_v<decltype(std::declval<gcanvas::Window&>().subscribe_close_listener(
                                 std::declval<std::function<void(gcanvas::close_event)>>())),
                             gcanvas::WindowListenerSubscription>);
static_assert(!std::is_copy_constructible_v<gcanvas::WindowListenerSubscription>);
static_assert(std::is_nothrow_move_constructible_v<gcanvas::WindowListenerSubscription>);
static_assert(std::is_same_v<
              decltype(std::declval<const gcanvas::Window&>().supports_pointer_capture()), bool>);
static_assert(
    std::is_same_v<decltype(std::declval<const gcanvas::Window&>().has_pointer_capture()), bool>);
static_assert(std::is_same_v<decltype(std::declval<gcanvas::Window&>().get_content_scale()),
                             gcanvas::vec2>);
static_assert(std::is_same_v<
              decltype(std::declval<gcanvas::Context&>().measure_text(
                  std::declval<const std::string&>())),
              gcanvas::vec2>);
static_assert(std::is_same_v<
              decltype(std::declval<gcanvas::Context&>().measure_text(
                  std::declval<const std::string&>(), std::declval<gcanvas::Font&>(), 16)),
              gcanvas::vec2>);

namespace {

bool verify_layer_effect_plan()
{
    using namespace gcanvas::detail;
    LayerEffectPlan plan{};
    LayerEffectCost cost{};
    if (!validate_layer_effect_plan(plan, cost) || cost.work_units != 1U ||
        cost.scratch_targets != 0U || cost.halo_x != 0U || cost.halo_y != 0U)
        return false;
    if (!append_layer_filter(plan, LayerFilterAbi::Gaussian5) ||
        !validate_layer_effect_plan(plan, cost) || cost.work_units != 3U ||
        cost.scratch_targets != 1U || cost.halo_x != 2U || cost.halo_y != 2U)
        return false;
    if (!append_layer_filter(plan, LayerFilterAbi::Gaussian17) ||
        !validate_layer_effect_plan(plan, cost) || cost.work_units != 39U ||
        cost.scratch_targets != 1U || cost.halo_x != 10U || cost.halo_y != 10U)
        return false;
    LayerEffectPlan variable{};
    if (!append_layer_filter(variable, LayerFilterAbi::Gaussian17) ||
        !validate_layer_effect_plan(variable, cost) || cost.work_units != 37U ||
        cost.halo_x != 8U || cost.halo_y != 8U)
        return false;

    // Fail without publishing new costs for uninitialized input, attachment
    // feedback, odd terminal state, wrong ABI/axis/slot, or excessive count.
    const LayerEffectCost sentinel{123U, 456U, 789U, 321U};
    const auto reject = [&](const LayerEffectPlan& invalid) {
        auto unchanged = sentinel;
        return !validate_layer_effect_plan(invalid, unchanged) &&
            unchanged.work_units == sentinel.work_units &&
            unchanged.scratch_targets == sentinel.scratch_targets &&
            unchanged.halo_x == sentinel.halo_x && unchanged.halo_y == sentinel.halo_y;
    };
    auto invalid = plan;
    invalid.passes[0].input = LayerAttachment::Scratch;
    if (!reject(invalid)) return false;
    invalid = plan;
    invalid.passes[0].output = LayerAttachment::Layer;
    if (!reject(invalid)) return false;
    invalid = plan;
    invalid.pass_count = 3U;
    if (!reject(invalid)) return false;
    invalid = plan;
    invalid.passes[1].axis = LayerAxis::Horizontal;
    if (!reject(invalid)) return false;
    invalid = plan;
    invalid.passes[1].abi = LayerFilterAbi::Gaussian17;
    if (!reject(invalid)) return false;
    invalid = plan;
    invalid.passes[2].parameter_slot = 0U;
    if (!reject(invalid)) return false;
    invalid = plan;
    invalid.passes[2].abi = static_cast<LayerFilterAbi>(255U);
    if (!reject(invalid)) return false;
    invalid = plan;
    invalid.pass_count = kMaxLayerFragmentPasses + 2U;
    if (!reject(invalid)) return false;

    if (!append_layer_filter(plan, LayerFilterAbi::Gaussian5) ||
        !append_layer_filter(plan, LayerFilterAbi::Gaussian17) ||
        !validate_layer_effect_plan(plan, cost) ||
        plan.pass_count != kMaxLayerFragmentPasses || cost.work_units != 77U ||
        cost.halo_x != 20U || cost.halo_y != 20U ||
        append_layer_filter(plan, LayerFilterAbi::Gaussian17) ||
        plan.pass_count != kMaxLayerFragmentPasses ||
        !validate_layer_effect_plan(plan, cost) || cost.work_units != 77U)
        return false;
    return !append_layer_filter(variable, static_cast<LayerFilterAbi>(255U)) &&
           variable.pass_count == 2U;
}

} // namespace

int main()
{
    if (!verify_layer_effect_plan())
        return 8;
    gcanvas::WindowConfig config{};
    gcanvas::ResourceLimits limits{};
    if (config.backend != gcanvas::Backend::OpenGL)
    {
        return 1;
    }
    if (gcanvas::Backend::OpenGL == gcanvas::Backend::OpenGLES ||
        gcanvas::Backend::OpenGL == gcanvas::Backend::Vulkan ||
        gcanvas::Backend::OpenGLES == gcanvas::Backend::Vulkan)
    {
        return 2;
    }
    if (limits.max_images != 256 || limits.max_fonts != 32 || limits.max_path_surfaces != 16 ||
        limits.max_path_surface_pixels != 4096U * 4096U || limits.max_path_mesh_quads != 262144U ||
        limits.path_paint_texture_size != 256U || limits.max_clip_vertices != 64U ||
        limits.max_shadow_samples != 25U || limits.max_blur_samples != 25U ||
        limits.max_blur_commands != 65536U)
    {
        return 3;
    }
    const gcanvas::Path path =
        gcanvas::Path::from_svg("M1 2 L3 4 h5 v6 q1 2 3 4 c1 2 3 4 5 6 a4 3 30 0 1 10 8 z");
    if (path.empty() || path.commands().size() < 8U)
    {
        return 4;
    }
    const gcanvas::Transform transform = gcanvas::Transform::translation(4.0f, 5.0f) *
                                         gcanvas::Transform::rotation(0.5f) *
                                         gcanvas::Transform::scaling(2.0f, 3.0f);
    gcanvas::Transform inverse;
    if (!transform.invert(inverse))
    {
        return 5;
    }
    float x = 0.0f, y = 0.0f, restored_x = 0.0f, restored_y = 0.0f;
    transform.map(7.0f, 9.0f, x, y);
    inverse.map(x, y, restored_x, restored_y);
    if (std::fabs(restored_x - 7.0f) > 0.001f || std::fabs(restored_y - 9.0f) > 0.001f)
    {
        return 6;
    }
    const auto gradient = gcanvas::Paint::linear_gradient(
        0.0f, 0.0f, 10.0f, 0.0f,
        {{1.0f, gcanvas::color(0, 0, 255)}, {0.0f, gcanvas::color(255, 0, 0)}});
    if (gradient.stops().front().offset != 0.0f || gradient.stops().back().offset != 1.0f)
    {
        return 7;
    }
    return 0;
}
