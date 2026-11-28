#pragma once

#include <gcanvas/shader_model.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gcanvas::shaderc
{

struct CompiledTarget
{
    shader::BindingPlan plan;
    // Vulkan consumes the original, validated SPIR-V words. Its source is empty.
    std::string source;
};

struct CompiledModule
{
    CompiledTarget vulkan;
    CompiledTarget glsl410;
    CompiledTarget essl300;
};

// Accepts the final Slang module emitted with logical row-major matrix layout.
// Validates Vulkan 1.1 / SPIR-V 1.3 and the portable-fragment-v1 contract before
// deriving each target's physical layout and final resource names. Throws
// std::runtime_error with target context on unsupported or inconsistent input.
CompiledModule compile_spirv(const std::vector<std::uint32_t>& words,
                             const shader::Schema& schema,
                             std::string_view image_id,
                             std::string_view sampler_id);

} // namespace gcanvas::shaderc
