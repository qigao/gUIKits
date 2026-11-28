find_package(SaltsBase CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(spirv_cross_core CONFIG REQUIRED)
find_package(spirv_cross_glsl CONFIG REQUIRED)
find_package(SPIRV-Tools CONFIG REQUIRED)
find_path(PICOSHA2_INCLUDE_DIR picosha2.h REQUIRED)
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/NativeToolchain.cmake")
gcanvas_record_native_toolchain("${CMAKE_CURRENT_BINARY_DIR}/build_identity.hpp")

set(GCANVAS_SLANGC_EXECUTABLE "$ENV{GCANVAS_SLANGC_EXECUTABLE}" CACHE FILEPATH
  "Pinned native Slang compiler restored by restore_slang.py")
set(GCANVAS_SHADER_TOOLCHAIN_LOCK "$ENV{GCANVAS_SHADER_TOOLCHAIN_LOCK}" CACHE FILEPATH
  "Verified native shader toolchain lock emitted by restore_slang.py")
foreach(_gcanvas_tool_input IN ITEMS
    GCANVAS_SLANGC_EXECUTABLE GCANVAS_SHADER_TOOLCHAIN_LOCK)
  if(NOT IS_ABSOLUTE "${${_gcanvas_tool_input}}" OR
      NOT EXISTS "${${_gcanvas_tool_input}}" OR
      IS_DIRECTORY "${${_gcanvas_tool_input}}")
    message(FATAL_ERROR
      "${_gcanvas_tool_input} must name an existing absolute file; run tools/gcanvas-shaderc/restore_slang.py")
  endif()
endforeach()

add_library(gcanvas_shader_hash STATIC content_hash.cpp)
target_compile_features(gcanvas_shader_hash PRIVATE cxx_std_17)
target_include_directories(gcanvas_shader_hash PRIVATE "${PICOSHA2_INCLUDE_DIR}")
target_link_libraries(gcanvas_shader_hash PRIVATE Salts::Core)
# Debug CI measured repeated bundle hashing as the offline compiler bottleneck.
# Keep the driver/model debuggable and optimize only this streaming hash unit.
target_compile_options(gcanvas_shader_hash PRIVATE
  "$<$<AND:$<CONFIG:Debug>,$<CXX_COMPILER_ID:Clang,AppleClang>>:-O2>")

add_executable(gcanvas-shaderc main.cpp spirv_backend.cpp native_schema.cpp)
target_compile_features(gcanvas-shaderc PRIVATE cxx_std_17)
target_include_directories(gcanvas-shaderc PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(gcanvas-shaderc PRIVATE
  gCanvas::ShaderModel gcanvas_shader_hash Salts::Core nlohmann_json::nlohmann_json
  spirv-cross-core spirv-cross-glsl SPIRV-Tools-static)

get_filename_component(_gcanvas_material_source
  "${CMAKE_CURRENT_SOURCE_DIR}/../../shared/gcanvas/shaders/materials" ABSOLUTE)
set(GCANVAS_COLOR_MATRIX_ASSET_DIR
  "${CMAKE_BINARY_DIR}/gcanvas-shaders/color_matrix")
set(GCANVAS_COLOR_MATRIX_ASSET_DIR "${GCANVAS_COLOR_MATRIX_ASSET_DIR}" PARENT_SCOPE)
set(_gcanvas_color_matrix_manifest "${GCANVAS_COLOR_MATRIX_ASSET_DIR}/manifest.json")
set(_gcanvas_color_matrix_depfile "${GCANVAS_COLOR_MATRIX_ASSET_DIR}/asset.d")
add_custom_command(
  OUTPUT "${_gcanvas_color_matrix_manifest}"
    "${GCANVAS_COLOR_MATRIX_ASSET_DIR}/parameters.hpp"
  COMMAND gcanvas-shaderc
    --asset "${_gcanvas_material_source}/color_matrix.shader.json"
    --slangc "${GCANVAS_SLANGC_EXECUTABLE}"
    --toolchain-lock "${GCANVAS_SHADER_TOOLCHAIN_LOCK}"
    --output "${GCANVAS_COLOR_MATRIX_ASSET_DIR}"
    --depfile "${_gcanvas_color_matrix_depfile}"
  DEPENDS gcanvas-shaderc
    "${_gcanvas_material_source}/color_matrix.shader.json"
    "${_gcanvas_material_source}/color_matrix.slang"
    "${GCANVAS_SLANGC_EXECUTABLE}"
    "${GCANVAS_SHADER_TOOLCHAIN_LOCK}"
  DEPFILE "${_gcanvas_color_matrix_depfile}"
  COMMENT "Compile the portable color-matrix material asset"
  VERBATIM)
add_custom_target(gcanvas_shader_assets
  DEPENDS "${_gcanvas_color_matrix_manifest}"
    "${GCANVAS_COLOR_MATRIX_ASSET_DIR}/parameters.hpp")

set(_gcanvas_default_image_dir "${CMAKE_BINARY_DIR}/gcanvas-shaders/default_image")
add_custom_command(
  OUTPUT "${_gcanvas_default_image_dir}/manifest.json" "${_gcanvas_default_image_dir}/parameters.hpp"
  COMMAND gcanvas-shaderc
    --asset "${_gcanvas_material_source}/default_image.shader.json"
    --slangc "${GCANVAS_SLANGC_EXECUTABLE}"
    --toolchain-lock "${GCANVAS_SHADER_TOOLCHAIN_LOCK}"
    --output "${_gcanvas_default_image_dir}"
    --depfile "${_gcanvas_default_image_dir}/asset.d"
  DEPENDS gcanvas-shaderc
    "${_gcanvas_material_source}/default_image.shader.json"
    "${_gcanvas_material_source}/default_image.slang"
    "${GCANVAS_SLANGC_EXECUTABLE}" "${GCANVAS_SHADER_TOOLCHAIN_LOCK}"
  DEPFILE "${_gcanvas_default_image_dir}/asset.d"
  COMMENT "Compile the default image material asset"
  VERBATIM)
set(_gcanvas_vertex_source "${_gcanvas_material_source}/../renderer/image_vertex.slang")
set(_gcanvas_vertex_dir "${CMAKE_BINARY_DIR}/gcanvas-shaders/renderer_image")
add_custom_command(
  OUTPUT "${_gcanvas_vertex_dir}/manifest.json"
  COMMAND gcanvas-shaderc
    --renderer-image-vertex "${_gcanvas_vertex_source}"
    --slangc "${GCANVAS_SLANGC_EXECUTABLE}"
    --toolchain-lock "${GCANVAS_SHADER_TOOLCHAIN_LOCK}"
    --output "${_gcanvas_vertex_dir}"
    --depfile "${_gcanvas_vertex_dir}/asset.d"
  DEPENDS gcanvas-shaderc "${_gcanvas_vertex_source}"
    "${GCANVAS_SLANGC_EXECUTABLE}" "${GCANVAS_SHADER_TOOLCHAIN_LOCK}"
  DEPFILE "${_gcanvas_vertex_dir}/asset.d"
  COMMENT "Compile and validate the renderer-owned image vertex ABI"
  VERBATIM)
add_custom_target(gcanvas_image_shader_assets DEPENDS
  "${_gcanvas_default_image_dir}/manifest.json" "${_gcanvas_default_image_dir}/parameters.hpp"
  "${_gcanvas_vertex_dir}/manifest.json")
add_dependencies(gcanvas_shader_assets gcanvas_image_shader_assets)

# One additional offline artifact; no target-device compiler or runtime fallback.
get_filename_component(_gcanvas_filter_source
  "${_gcanvas_material_source}/../filters" ABSOLUTE)
set(GCANVAS_LAYER_FILTER_ASSET_DIR "${CMAKE_BINARY_DIR}/gcanvas-shaders/gaussian5")
set(GCANVAS_LAYER_FILTER_ASSET_DIR "${GCANVAS_LAYER_FILTER_ASSET_DIR}" PARENT_SCOPE)
add_custom_command(
  OUTPUT "${GCANVAS_LAYER_FILTER_ASSET_DIR}/manifest.json"
         "${GCANVAS_LAYER_FILTER_ASSET_DIR}/parameters.hpp"
  COMMAND gcanvas-shaderc
    --asset "${_gcanvas_filter_source}/gaussian5.shader.json"
    --slangc "${GCANVAS_SLANGC_EXECUTABLE}"
    --toolchain-lock "${GCANVAS_SHADER_TOOLCHAIN_LOCK}"
    --output "${GCANVAS_LAYER_FILTER_ASSET_DIR}"
    --depfile "${GCANVAS_LAYER_FILTER_ASSET_DIR}/asset.d"
  DEPENDS gcanvas-shaderc
    "${_gcanvas_filter_source}/gaussian5.shader.json"
    "${_gcanvas_filter_source}/gaussian5.slang"
    "${GCANVAS_SLANGC_EXECUTABLE}" "${GCANVAS_SHADER_TOOLCHAIN_LOCK}"
  DEPFILE "${GCANVAS_LAYER_FILTER_ASSET_DIR}/asset.d"
  COMMENT "Compile the associated-alpha Gaussian layer filter"
  VERBATIM)
add_custom_target(gcanvas_layer_filter_assets DEPENDS
  "${GCANVAS_LAYER_FILTER_ASSET_DIR}/manifest.json"
  "${GCANVAS_LAYER_FILTER_ASSET_DIR}/parameters.hpp")
add_dependencies(gcanvas_shader_assets gcanvas_layer_filter_assets)

# P4h.1: separate offline variable-weight asset. The existing embedded
# Gaussian5 identity and target runtime are unchanged.
set(GCANVAS_GAUSSIAN17_ASSET_DIR "${CMAKE_BINARY_DIR}/gcanvas-shaders/gaussian17")
set(GCANVAS_GAUSSIAN17_ASSET_DIR "${GCANVAS_GAUSSIAN17_ASSET_DIR}" PARENT_SCOPE)
add_custom_command(
  OUTPUT "${GCANVAS_GAUSSIAN17_ASSET_DIR}/manifest.json"
         "${GCANVAS_GAUSSIAN17_ASSET_DIR}/parameters.hpp"
  COMMAND gcanvas-shaderc
    --asset "${_gcanvas_filter_source}/gaussian17.shader.json"
    --slangc "${GCANVAS_SLANGC_EXECUTABLE}"
    --toolchain-lock "${GCANVAS_SHADER_TOOLCHAIN_LOCK}"
    --output "${GCANVAS_GAUSSIAN17_ASSET_DIR}"
    --depfile "${GCANVAS_GAUSSIAN17_ASSET_DIR}/asset.d"
  DEPENDS gcanvas-shaderc
    "${_gcanvas_filter_source}/gaussian17.shader.json"
    "${_gcanvas_filter_source}/gaussian17.slang"
    "${GCANVAS_SLANGC_EXECUTABLE}" "${GCANVAS_SHADER_TOOLCHAIN_LOCK}"
  DEPFILE "${GCANVAS_GAUSSIAN17_ASSET_DIR}/asset.d"
  COMMENT "Compile the bounded variable-weight Gaussian layer filter"
  VERBATIM)
add_custom_target(gcanvas_gaussian17_assets DEPENDS
  "${GCANVAS_GAUSSIAN17_ASSET_DIR}/manifest.json"
  "${GCANVAS_GAUSSIAN17_ASSET_DIR}/parameters.hpp")
add_dependencies(gcanvas_shader_assets gcanvas_gaussian17_assets)

if(GCANVAS_BUILD_SHADER_TESTS)
  find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
  enable_testing()
  add_test(NAME gcanvas_shader_compiler_test
    COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/compiler_test.py"
      --compiler "$<TARGET_FILE:gcanvas-shaderc>"
      --slangc "${GCANVAS_SLANGC_EXECUTABLE}"
      --toolchain-lock "${GCANVAS_SHADER_TOOLCHAIN_LOCK}"
      --asset "${_gcanvas_material_source}/color_matrix.shader.json"
      --renderer-image-vertex "${_gcanvas_vertex_source}"
      --layer-filter "${_gcanvas_filter_source}/gaussian5.shader.json"
      --builtin-assets "${CMAKE_BINARY_DIR}/gcanvas-shaders"
      --gcanvas-root "${_gcanvas_material_source}/../.."
      --work "${CMAKE_BINARY_DIR}/gcanvas-shader-compiler-test")
  set_tests_properties(gcanvas_shader_compiler_test PROPERTIES
    TIMEOUT 180 LABELS "shader;native;compiler")
endif()

install(TARGETS gcanvas-shaderc
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT ShaderCompiler)
install(FILES restore_slang.py
  DESTINATION ${CMAKE_INSTALL_DATADIR}/gcanvas/shaderc COMPONENT ShaderCompiler)
