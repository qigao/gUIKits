#pragma once

#include "layer_effect_plan.hpp"
#include <gcanvas/shader.hpp>
#include <stdexcept>

namespace gcanvas::detail
{

// Use the existing verified ShaderAsset and its target BindingPlan. Only
// the two already-qualified associated-filter semantic ABIs are admitted.
inline void require_layer_filter_abi(const ShaderAsset& asset, shader::Target target,
                                     LayerFilterAbi abi)
{
    const auto& schema = asset.model().schema;
    const auto& plan = asset.plan(target);
    if (!known_layer_filter(abi) || plan.profile != shader::kPortableLayerFilterProfile ||
        plan.block.size != layer_filter_block_bytes(abi))
        throw std::invalid_argument("Layer filter requires an admitted associated asset ABI");

    if (abi == LayerFilterAbi::Gaussian5)
    {
        if (schema.id != "gcanvas.layer.gaussian5.parameters.v1" ||
            schema.field_count != 1U || plan.block.field_count != 1U ||
            schema.fields[0].id != "gcanvas.layer.gaussian5.texel_step" ||
            schema.fields[0].type != shader::ValueType::Float2 ||
            plan.block.fields[0].id != schema.fields[0].id || plan.block.fields[0].offset != 0U)
            throw std::invalid_argument("Gaussian layer requires the associated gaussian5 asset ABI");
        return;
    }

    const std::array<const char*, 4> ids{
        "gcanvas.layer.gaussian17.texel_step", "gcanvas.layer.gaussian17.center_weight",
        "gcanvas.layer.gaussian17.weights_1_4", "gcanvas.layer.gaussian17.weights_5_8"};
    const std::array<shader::ValueType, 4> types{shader::ValueType::Float2,
        shader::ValueType::Float, shader::ValueType::Float4, shader::ValueType::Float4};
    const std::array<std::uint32_t, 4> offsets{0, 8, 16, 32};
    if (schema.id != "gcanvas.layer.gaussian17.parameters.v1" ||
        schema.field_count != ids.size() || plan.block.field_count != ids.size())
        throw std::invalid_argument("Variable Gaussian layer requires the associated gaussian17 asset ABI");
    for (std::size_t i = 0; i < ids.size(); ++i)
        if (schema.fields[i].id != ids[i] || schema.fields[i].type != types[i] ||
            plan.block.fields[i].id != ids[i] || plan.block.fields[i].offset != offsets[i])
            throw std::invalid_argument("Variable Gaussian parameter ABI mismatch");
}

struct AdmittedLayerEffect
{
    LayerEffectPlan plan;
    LayerEffectCost cost;
};

inline AdmittedLayerEffect admit_single_layer_effect(const ShaderAsset& asset,
                                                      shader::Target target,
                                                      LayerFilterAbi abi)
{
    require_layer_filter_abi(asset, target, abi);
    AdmittedLayerEffect result{};
    if (!append_layer_filter(result.plan, abi) ||
        !validate_layer_effect_plan(result.plan, result.cost))
        throw std::logic_error("Internal layer effect plan violates admitted profile");
    return result;
}

} // namespace gcanvas::detail
