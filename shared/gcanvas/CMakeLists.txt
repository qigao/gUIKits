cmake_minimum_required(VERSION 3.20)

project(gCanvas VERSION 0.8.0 LANGUAGES C CXX)

include(CMakePackageConfigHelpers)
include(GNUInstallDirs)

if(PROJECT_IS_TOP_LEVEL)
  set(GCANVAS_STANDALONE ON)
  # Capture the actual configured compiler, including toolchain-local values
  # that CMake need not serialize into CMakeCache.txt. No compiler probe.
  file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/gcanvas-sdk-build.txt"
    CONTENT "version=${PROJECT_VERSION}\ncxx_compiler=${CMAKE_CXX_COMPILER}\ncxx_compiler_id=${CMAKE_CXX_COMPILER_ID}\ncxx_compiler_version=${CMAKE_CXX_COMPILER_VERSION}\n")
else()
  set(GCANVAS_STANDALONE OFF)
endif()

if(ANDROID)
  set(_GCANVAS_BUILD_OPENGL_DEFAULT OFF)
  set(_GCANVAS_BUILD_GLES_DEFAULT ON)
  set(_GCANVAS_BUILD_ANDROID_EGL_DEFAULT ON)
  set(_GCANVAS_BUILD_VULKAN_DEFAULT OFF)
  set(_GCANVAS_BUILD_SVG_DEFAULT OFF)
  set(_GCANVAS_BUILD_WINDOW_DEFAULT OFF)
else()
  set(_GCANVAS_BUILD_OPENGL_DEFAULT ON)
  set(_GCANVAS_BUILD_GLES_DEFAULT OFF)
  set(_GCANVAS_BUILD_ANDROID_EGL_DEFAULT OFF)
  set(_GCANVAS_BUILD_VULKAN_DEFAULT ON)
  set(_GCANVAS_BUILD_SVG_DEFAULT ON)
  set(_GCANVAS_BUILD_WINDOW_DEFAULT ON)
endif()

option(GCANVAS_BUILD_OPENGL "Build the OpenGL canvas backend" ${_GCANVAS_BUILD_OPENGL_DEFAULT})
option(GCANVAS_BUILD_GLES "Build the OpenGL ES 3 canvas backend" ${_GCANVAS_BUILD_GLES_DEFAULT})
option(GCANVAS_BUILD_ANDROID_EGL "Build the Android EGL presentation adapter" ${_GCANVAS_BUILD_ANDROID_EGL_DEFAULT})
option(GCANVAS_BUILD_VULKAN "Build the Vulkan canvas backend" ${_GCANVAS_BUILD_VULKAN_DEFAULT})
option(GCANVAS_BUILD_SVG "Build the optional PlutoSVG resource adapter" ${_GCANVAS_BUILD_SVG_DEFAULT})
option(GCANVAS_BUILD_WINDOW "Build the optional GLFW presentation helper" ${_GCANVAS_BUILD_WINDOW_DEFAULT})

unset(_GCANVAS_BUILD_OPENGL_DEFAULT)
unset(_GCANVAS_BUILD_GLES_DEFAULT)
unset(_GCANVAS_BUILD_ANDROID_EGL_DEFAULT)
unset(_GCANVAS_BUILD_VULKAN_DEFAULT)
unset(_GCANVAS_BUILD_SVG_DEFAULT)
unset(_GCANVAS_BUILD_WINDOW_DEFAULT)
option(GCANVAS_BUILD_FONT_DISCOVERY "Build the desktop native installed-font service" OFF)
option(GCANVAS_BUILD_TESTS "Build gCanvas contract tests" ${GCANVAS_STANDALONE})
option(GCANVAS_BUILD_GPU_TESTS "Run real-window GPU pixel tests" ${GCANVAS_STANDALONE})
set(_GCANVAS_BUILD_EXAMPLES_DEFAULT OFF)
if(GCANVAS_STANDALONE AND GCANVAS_BUILD_WINDOW)
  set(_GCANVAS_BUILD_EXAMPLES_DEFAULT ON)
endif()
option(GCANVAS_BUILD_EXAMPLES "Build gCanvas example applications"
       ${_GCANVAS_BUILD_EXAMPLES_DEFAULT})
unset(_GCANVAS_BUILD_EXAMPLES_DEFAULT)
option(GCANVAS_ENABLE_VULKAN_VALIDATION
  "Require the Khronos Vulkan validation layer and debug messenger" OFF)
option(GCANVAS_BUILD_SHADER_MODEL
  "Build the optional CMeta shader asset model" OFF)
option(GCANVAS_BUILD_SHADER_RUNTIME
  "Enable Context-owned image Shader/Material resources" OFF)
option(GCANVAS_BUILD_SHADER_COMPILER
  "Build the native offline gcanvas-shaderc asset compiler" OFF)
option(GCANVAS_BUILD_SHADER_TESTS
  "Test the production shader model and offline asset compiler" OFF)

if(GCANVAS_BUILD_SHADER_COMPILER AND NOT GCANVAS_BUILD_SHADER_MODEL)
  message(FATAL_ERROR "GCANVAS_BUILD_SHADER_COMPILER requires GCANVAS_BUILD_SHADER_MODEL")
endif()
if(GCANVAS_BUILD_SHADER_RUNTIME AND NOT GCANVAS_BUILD_SHADER_MODEL)
  message(FATAL_ERROR "GCANVAS_BUILD_SHADER_RUNTIME requires GCANVAS_BUILD_SHADER_MODEL")
endif()
if(GCANVAS_BUILD_SHADER_TESTS AND NOT GCANVAS_BUILD_SHADER_COMPILER)
  message(FATAL_ERROR "GCANVAS_BUILD_SHADER_TESTS requires GCANVAS_BUILD_SHADER_COMPILER")
endif()
if(GCANVAS_BUILD_SHADER_COMPILER AND CMAKE_CROSSCOMPILING)
  message(FATAL_ERROR
    "Build gcanvas-shaderc in a native host build and provide its generated assets to the cross build")
endif()

if(GCANVAS_BUILD_WINDOW AND NOT (GCANVAS_BUILD_OPENGL OR GCANVAS_BUILD_VULKAN))
  message(FATAL_ERROR "GCANVAS_BUILD_WINDOW requires at least one renderer backend")
endif()
if(GCANVAS_BUILD_EXAMPLES AND NOT GCANVAS_BUILD_WINDOW)
  message(FATAL_ERROR "GCANVAS_BUILD_EXAMPLES requires GCANVAS_BUILD_WINDOW")
endif()

find_package(ZLIB MODULE REQUIRED)
find_package(Freetype REQUIRED)
find_path(STB_INCLUDE_DIRS "stb_image.h" REQUIRED)

if(GCANVAS_BUILD_FONT_DISCOVERY)
  add_subdirectory(font_discovery)
endif()

add_library(gcanvas_core STATIC
  src/color.cpp
  src/context.cpp
  src/font.cpp
  src/image.cpp
  src/path.cpp
  src/path_tessellator.cpp
  src/vec2.cpp)
add_library(gCanvas::Core ALIAS gcanvas_core)

target_compile_features(gcanvas_core PUBLIC cxx_std_17)
target_include_directories(gcanvas_core
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
  PRIVATE
    ${STB_INCLUDE_DIRS})
target_link_libraries(gcanvas_core PRIVATE Freetype::Freetype)
set_target_properties(gcanvas_core PROPERTIES
  EXPORT_NAME Core
  OUTPUT_NAME gcanvas_core
  POSITION_INDEPENDENT_CODE ON)
if(GCANVAS_BUILD_SHADER_RUNTIME)
  target_compile_definitions(gcanvas_core PUBLIC GCANVAS_ENABLE_SHADER_RUNTIME=1)
endif()

if(GCANVAS_BUILD_SHADER_MODEL)
  find_package(CMeta CONFIG REQUIRED)
  find_package(nlohmann_json CONFIG REQUIRED)
  add_library(gcanvas_shader_model STATIC src/shader_model.cpp)
  add_library(gCanvas::ShaderModel ALIAS gcanvas_shader_model)
  target_compile_features(gcanvas_shader_model PUBLIC cxx_std_17)
  target_include_directories(gcanvas_shader_model PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
  target_link_libraries(gcanvas_shader_model
    PUBLIC CMeta::CMeta
    PRIVATE $<BUILD_INTERFACE:nlohmann_json::nlohmann_json>)
  set_target_properties(gcanvas_shader_model PROPERTIES
    EXPORT_NAME ShaderModel
    OUTPUT_NAME gcanvas_shader_model
    POSITION_INDEPENDENT_CODE ON)
endif()

if(GCANVAS_BUILD_SHADER_RUNTIME)
  find_path(PICOSHA2_INCLUDE_DIR picosha2.h REQUIRED)
  add_library(gcanvas_shader_runtime STATIC src/shader_runtime.cpp src/shader_builtins.cpp)
  add_library(gCanvas::ShaderRuntime ALIAS gcanvas_shader_runtime)
  target_compile_features(gcanvas_shader_runtime PUBLIC cxx_std_17)
  target_include_directories(gcanvas_shader_runtime PRIVATE "${PICOSHA2_INCLUDE_DIR}")
  target_link_libraries(gcanvas_shader_runtime
    PUBLIC gCanvas::Core gCanvas::ShaderModel
    PRIVATE $<BUILD_INTERFACE:nlohmann_json::nlohmann_json>)
  set_target_properties(gcanvas_shader_runtime PROPERTIES
    EXPORT_NAME ShaderRuntime OUTPUT_NAME gcanvas_shader_runtime POSITION_INDEPENDENT_CODE ON)
endif()

if(GCANVAS_BUILD_SHADER_COMPILER)
  add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../../tools/gcanvas-shaderc"
    "${CMAKE_CURRENT_BINARY_DIR}/shaderc")
endif()

if(GCANVAS_BUILD_SHADER_TESTS)
  enable_testing()
  add_executable(gcanvas_shader_model_test
    tests/shader_model_test.cpp tests/shader_model_other_tu.cpp)
  target_link_libraries(gcanvas_shader_model_test PRIVATE gCanvas::ShaderModel)
  if(GCANVAS_BUILD_SHADER_RUNTIME)
    target_sources(gcanvas_shader_model_test PRIVATE tests/shader_runtime_test.cpp)
    target_link_libraries(gcanvas_shader_model_test PRIVATE gCanvas::ShaderRuntime nlohmann_json::nlohmann_json)
    target_include_directories(gcanvas_shader_model_test PRIVATE
      "${CMAKE_CURRENT_SOURCE_DIR}/src" "${PICOSHA2_INCLUDE_DIR}")
  endif()
  target_include_directories(gcanvas_shader_model_test PRIVATE
    "${GCANVAS_COLOR_MATRIX_ASSET_DIR}")
  target_compile_definitions(gcanvas_shader_model_test PRIVATE
    GCANVAS_SHADER_TEST_ASSET_DIR="${GCANVAS_COLOR_MATRIX_ASSET_DIR}")
  add_dependencies(gcanvas_shader_model_test gcanvas_shader_assets)
  add_test(NAME gcanvas_shader_model COMMAND gcanvas_shader_model_test)
  set_tests_properties(gcanvas_shader_model PROPERTIES
    TIMEOUT 30 LABELS "shader;native")
endif()

if(GCANVAS_BUILD_SVG)
  find_package(plutosvg CONFIG REQUIRED)
  add_library(gcanvas_svg STATIC src/svg.cpp)
  add_library(gCanvas::Svg ALIAS gcanvas_svg)
  target_compile_features(gcanvas_svg PUBLIC cxx_std_17)
  target_include_directories(gcanvas_svg
    PUBLIC
      $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
      $<INSTALL_INTERFACE:include>)
  target_link_libraries(gcanvas_svg
    PUBLIC gCanvas::Core
    PRIVATE plutosvg::plutosvg)
  set_target_properties(gcanvas_svg PROPERTIES
    EXPORT_NAME Svg
    OUTPUT_NAME gcanvas_svg
    POSITION_INDEPENDENT_CODE ON)
endif()

if(GCANVAS_BUILD_OPENGL)
  find_package(glad CONFIG REQUIRED)
  add_library(gcanvas_opengl STATIC
    src/backends/gl/context_impl_gl.cpp
    src/backends/gl/font_impl_gl.cpp
    src/backends/gl/image_impl_gl.cpp
    src/backends/opengl/context_opengl.cpp
    src/backends/opengl/desktop_gl_runtime.cpp)
  add_library(gCanvas::OpenGL ALIAS gcanvas_opengl)

  target_compile_features(gcanvas_opengl PUBLIC cxx_std_17)
  target_compile_definitions(gcanvas_opengl PRIVATE GCANVAS_GL_DESKTOP=1)
  target_include_directories(gcanvas_opengl
    PUBLIC
      $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
      $<INSTALL_INTERFACE:include>
    PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/src
      ${CMAKE_CURRENT_SOURCE_DIR}/src/backends/gl
      ${CMAKE_CURRENT_SOURCE_DIR}/src/backends/opengl
      ${STB_INCLUDE_DIRS})
  target_link_libraries(gcanvas_opengl
    PUBLIC gCanvas::Core
    PRIVATE Freetype::Freetype glad::glad)
  if(GCANVAS_BUILD_SHADER_RUNTIME)
    target_link_libraries(gcanvas_opengl PUBLIC gCanvas::ShaderRuntime)
  endif()
  set_target_properties(gcanvas_opengl PROPERTIES
    EXPORT_NAME OpenGL
    OUTPUT_NAME gcanvas_opengl
    POSITION_INDEPENDENT_CODE ON)
endif()

if(GCANVAS_BUILD_GLES)
  if(ANDROID)
    set(_GCANVAS_GLES_LINK_LIBRARY GLESv3)
  else()
    find_library(_GCANVAS_GLES_LIBRARY_PATH NAMES GLESv3 GLESv2 REQUIRED)
    if(_GCANVAS_GLES_LIBRARY_PATH MATCHES "GLESv3")
      set(_GCANVAS_GLES_LINK_LIBRARY GLESv3)
    else()
      set(_GCANVAS_GLES_LINK_LIBRARY GLESv2)
    endif()
  endif()
  add_library(gcanvas_opengles STATIC
    src/backends/gl/context_impl_gl.cpp
    src/backends/gl/font_impl_gl.cpp
    src/backends/gl/image_impl_gl.cpp
    src/backends/opengles/context_opengles.cpp
    src/backends/opengles/gles_runtime.cpp
    src/backends/opengles/gles_shader_source.cpp)
  add_library(gCanvas::OpenGLES ALIAS gcanvas_opengles)

  target_compile_features(gcanvas_opengles PUBLIC cxx_std_17)
  target_compile_definitions(gcanvas_opengles PRIVATE GCANVAS_GL_GLES=1)
  target_include_directories(gcanvas_opengles
    PUBLIC
      $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
      $<INSTALL_INTERFACE:include>
    PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/src
      ${CMAKE_CURRENT_SOURCE_DIR}/src/backends/gl
      ${CMAKE_CURRENT_SOURCE_DIR}/src/backends/opengles
      ${STB_INCLUDE_DIRS})
  target_link_libraries(gcanvas_opengles
    PUBLIC gCanvas::Core
    PRIVATE Freetype::Freetype ${_GCANVAS_GLES_LINK_LIBRARY})
  if(GCANVAS_BUILD_SHADER_RUNTIME)
    target_link_libraries(gcanvas_opengles PUBLIC gCanvas::ShaderRuntime)
  endif()
  set_target_properties(gcanvas_opengles PROPERTIES
    EXPORT_NAME OpenGLES
    OUTPUT_NAME gcanvas_opengles
    POSITION_INDEPENDENT_CODE ON)
endif()

if(GCANVAS_BUILD_ANDROID_EGL)
  if(NOT ANDROID)
    message(FATAL_ERROR "GCANVAS_BUILD_ANDROID_EGL is only supported for Android targets")
  endif()

  add_library(gcanvas_android_egl STATIC
    src/platform/android/egl_host.cpp)
  add_library(gCanvas::AndroidEGL ALIAS gcanvas_android_egl)

  target_compile_features(gcanvas_android_egl PUBLIC cxx_std_17)
  target_include_directories(gcanvas_android_egl
    PUBLIC
      $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
      $<INSTALL_INTERFACE:include>)
  target_link_libraries(gcanvas_android_egl
    PUBLIC gCanvas::OpenGLES
    PRIVATE EGL android)
  set_target_properties(gcanvas_android_egl PROPERTIES
    EXPORT_NAME AndroidEGL
    OUTPUT_NAME gcanvas_android_egl
    POSITION_INDEPENDENT_CODE ON)
endif()

if(GCANVAS_BUILD_VULKAN)
  find_package(VulkanHeaders CONFIG REQUIRED)
  find_package(Vulkan REQUIRED)
  find_package(VulkanMemoryAllocator CONFIG REQUIRED)

  add_library(gcanvas_vulkan STATIC
    src/backends/vulkan/context_impl_vulkan.cpp
    src/backends/vulkan/font_impl_vulkan.cpp
    src/backends/vulkan/image_impl_vulkan.cpp
    src/backends/vulkan/vertex.cpp
    src/backends/vulkan/vma.cpp
    src/backends/vulkan/vulkan_shared_info.cpp
    src/backends/vulkan/vulkan_utils.cpp)
  add_library(gCanvas::Vulkan ALIAS gcanvas_vulkan)
  if(GCANVAS_BUILD_SHADER_RUNTIME)
    target_sources(gcanvas_vulkan PRIVATE src/backends/vulkan/material_renderer_vulkan.cpp)
    target_link_libraries(gcanvas_vulkan PUBLIC gCanvas::ShaderRuntime)
  endif()

  target_compile_features(gcanvas_vulkan PUBLIC cxx_std_17)
  target_include_directories(gcanvas_vulkan
    PUBLIC
      $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
      $<INSTALL_INTERFACE:include>
    PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/src
      ${CMAKE_CURRENT_SOURCE_DIR}/src/backends/vulkan
      ${STB_INCLUDE_DIRS})
  target_link_libraries(gcanvas_vulkan
    PUBLIC
      gCanvas::Core
      Vulkan::Headers
    PRIVATE
      Freetype::Freetype
      GPUOpen::VulkanMemoryAllocator
      Vulkan::Vulkan)
  if(GCANVAS_ENABLE_VULKAN_VALIDATION)
    target_compile_definitions(gcanvas_vulkan PRIVATE
      GCANVAS_ENABLE_VULKAN_VALIDATION=1)
  endif()
  set_target_properties(gcanvas_vulkan PROPERTIES
    EXPORT_NAME Vulkan
    OUTPUT_NAME gcanvas_vulkan
    POSITION_INDEPENDENT_CODE ON)
endif()

if(GCANVAS_BUILD_WINDOW)
  find_package(glfw3 CONFIG REQUIRED)
  add_library(gcanvas_window STATIC
    src/event.cpp
    src/window_impl.cpp)
  add_library(gCanvas::Window ALIAS gcanvas_window)

  target_compile_features(gcanvas_window PUBLIC cxx_std_17)
  target_include_directories(gcanvas_window
    PUBLIC
      $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
      $<INSTALL_INTERFACE:include>
    PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/src
      ${STB_INCLUDE_DIRS})
  target_link_libraries(gcanvas_window
    PUBLIC gCanvas::Core
    PRIVATE glfw)
  if(WIN32)
    target_sources(gcanvas_window PRIVATE src/ime_win32.cpp)
    target_link_libraries(gcanvas_window PRIVATE user32 imm32 comctl32)
  elseif(APPLE)
    enable_language(OBJCXX)
    target_sources(gcanvas_window PRIVATE src/clipboard_macos.mm src/ime_macos.mm)
    set_target_properties(gcanvas_window PROPERTIES
      OBJCXX_STANDARD 17 OBJCXX_STANDARD_REQUIRED ON)
    target_compile_options(gcanvas_window PRIVATE
      $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
    target_link_libraries(gcanvas_window PRIVATE "-framework AppKit")
  elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(X11 REQUIRED)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GCANVAS_XKBCOMMON REQUIRED IMPORTED_TARGET xkbcommon)
    target_compile_definitions(gcanvas_window PRIVATE GCANVAS_HAS_X11=1)
    target_link_libraries(gcanvas_window PRIVATE X11::X11 PkgConfig::GCANVAS_XKBCOMMON)
  endif()
  if(GCANVAS_BUILD_OPENGL)
    target_link_libraries(gcanvas_window PUBLIC gCanvas::OpenGL)
    target_compile_definitions(gcanvas_window PRIVATE GCANVAS_HAS_OPENGL=1)
  endif()
  if(GCANVAS_BUILD_VULKAN)
    target_link_libraries(gcanvas_window PUBLIC gCanvas::Vulkan)
    target_compile_definitions(gcanvas_window PRIVATE GCANVAS_HAS_VULKAN=1)
  endif()
  set_target_properties(gcanvas_window PROPERTIES
    EXPORT_NAME Window
    OUTPUT_NAME gcanvas_window
    POSITION_INDEPENDENT_CODE ON)
endif()

add_library(gcanvas INTERFACE)
add_library(gCanvas::gCanvas ALIAS gcanvas)
set_target_properties(gcanvas PROPERTIES EXPORT_NAME gCanvas)
target_link_libraries(gcanvas INTERFACE gCanvas::Core)
if(GCANVAS_BUILD_SVG)
  target_link_libraries(gcanvas INTERFACE gCanvas::Svg)
endif()
if(GCANVAS_BUILD_OPENGL)
  target_link_libraries(gcanvas INTERFACE gCanvas::OpenGL)
endif()
if(GCANVAS_BUILD_GLES)
  target_link_libraries(gcanvas INTERFACE gCanvas::OpenGLES)
endif()
if(GCANVAS_BUILD_VULKAN)
  target_link_libraries(gcanvas INTERFACE gCanvas::Vulkan)
endif()
if(GCANVAS_BUILD_ANDROID_EGL)
  target_link_libraries(gcanvas INTERFACE gCanvas::AndroidEGL)
endif()
if(GCANVAS_BUILD_WINDOW)
  target_link_libraries(gcanvas INTERFACE gCanvas::Window)
endif()

if(GCANVAS_BUILD_TESTS)
  enable_testing()
  add_executable(gcanvas_contract_test tests/contract_test.cpp)
  target_link_libraries(gcanvas_contract_test PRIVATE gCanvas::Core)
  add_test(NAME gcanvas_contract COMMAND gcanvas_contract_test)

  add_executable(gcanvas_utf8_test tests/utf8_test.cpp)
  target_compile_features(gcanvas_utf8_test PRIVATE cxx_std_17)
  add_test(NAME gcanvas_utf8 COMMAND gcanvas_utf8_test)

  if(GCANVAS_BUILD_SVG)
    add_executable(gcanvas_svg_test tests/svg_test.cpp)
    target_link_libraries(gcanvas_svg_test PRIVATE gCanvas::Svg)
    add_test(NAME gcanvas_svg COMMAND gcanvas_svg_test)
  endif()

  if(GCANVAS_BUILD_GLES)
    if(ANDROID)
      set(_GCANVAS_EGL_TEST_LIBRARY EGL)
    else()
      find_library(_GCANVAS_EGL_TEST_LIBRARY NAMES EGL REQUIRED)
    endif()
    add_executable(gcanvas_gles_smoke_test tests/gles_smoke_test.cpp)
    target_link_libraries(gcanvas_gles_smoke_test
      PRIVATE gCanvas::OpenGLES ${_GCANVAS_EGL_TEST_LIBRARY})
    add_test(NAME gcanvas_gles_smoke COMMAND gcanvas_gles_smoke_test)
    set_tests_properties(gcanvas_gles_smoke PROPERTIES LABELS "gpu;opengles")
  endif()

  if(GCANVAS_BUILD_WINDOW)
    add_executable(gcanvas_window_listener_test tests/window_listener_test.cpp)
    target_include_directories(
      gcanvas_window_listener_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(gcanvas_window_listener_test PRIVATE gCanvas::Window)
    add_test(NAME gcanvas_window_listener COMMAND gcanvas_window_listener_test)

    add_executable(gcanvas_backend_link_test tests/backend_link_test.cpp)
    target_link_libraries(gcanvas_backend_link_test PRIVATE gCanvas::Window)
    if(GCANVAS_BUILD_OPENGL)
      target_compile_definitions(gcanvas_backend_link_test PRIVATE GCANVAS_TEST_OPENGL=1)
    endif()
    if(GCANVAS_BUILD_VULKAN)
      target_compile_definitions(gcanvas_backend_link_test PRIVATE GCANVAS_TEST_VULKAN=1)
    endif()
    add_test(NAME gcanvas_backend_link COMMAND gcanvas_backend_link_test)

    if(WIN32)
      add_executable(gcanvas_win32_ime_test tests/ime_win32_test.cpp)
      target_include_directories(gcanvas_win32_ime_test PRIVATE src)
      target_link_libraries(gcanvas_win32_ime_test PRIVATE gCanvas::Window)
      add_test(NAME gcanvas_win32_ime COMMAND gcanvas_win32_ime_test)
    endif()

    if(APPLE)
      # Real native pasteboard server, independent of GPU/WindowServer rendering.
      add_executable(gcanvas_macos_clipboard_test tests/clipboard_macos_test.mm)
      target_include_directories(gcanvas_macos_clipboard_test PRIVATE src)
      set_target_properties(gcanvas_macos_clipboard_test PROPERTIES
        OBJCXX_STANDARD 17 OBJCXX_STANDARD_REQUIRED ON)
      target_compile_options(gcanvas_macos_clipboard_test PRIVATE -fobjc-arc)
      target_link_libraries(gcanvas_macos_clipboard_test PRIVATE gCanvas::Window)
      add_test(NAME gcanvas_macos_clipboard COMMAND gcanvas_macos_clipboard_test)

      # Native Cocoa text-input messages on a real GLFW view, no GPU context.
      add_executable(gcanvas_macos_ime_test tests/ime_macos_test.mm)
      target_include_directories(gcanvas_macos_ime_test PRIVATE src)
      set_target_properties(gcanvas_macos_ime_test PROPERTIES
        OBJCXX_STANDARD 17 OBJCXX_STANDARD_REQUIRED ON)
      target_compile_options(gcanvas_macos_ime_test PRIVATE -fobjc-arc)
      target_link_libraries(gcanvas_macos_ime_test PRIVATE gCanvas::Window glfw "-framework AppKit")
      add_test(NAME gcanvas_macos_ime COMMAND gcanvas_macos_ime_test)
    endif()

    if(GCANVAS_BUILD_GPU_TESTS)
      add_executable(gcanvas_gpu_test tests/gpu_smoke_test.cpp)
      target_include_directories(
        gcanvas_gpu_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
      target_link_libraries(gcanvas_gpu_test PRIVATE gCanvas::Window)
      if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_compile_definitions(gcanvas_gpu_test PRIVATE GCANVAS_HAS_X11=1)
        target_link_libraries(gcanvas_gpu_test PRIVATE glfw X11::X11 PkgConfig::GCANVAS_XKBCOMMON)
      endif()
      if(GCANVAS_BUILD_OPENGL)
        target_compile_definitions(gcanvas_gpu_test PRIVATE GCANVAS_TEST_OPENGL=1)
        target_link_libraries(gcanvas_gpu_test PRIVATE glfw glad::glad)
        add_test(NAME gcanvas_gpu_opengl
          COMMAND gcanvas_gpu_test opengl)
        set_tests_properties(gcanvas_gpu_opengl PROPERTIES LABELS "gpu;opengl")
      endif()
      if(GCANVAS_BUILD_VULKAN)
        target_compile_definitions(gcanvas_gpu_test PRIVATE GCANVAS_TEST_VULKAN=1)
        target_link_libraries(gcanvas_gpu_test PRIVATE Vulkan::Vulkan GPUOpen::VulkanMemoryAllocator)
        add_test(NAME gcanvas_gpu_vulkan
          COMMAND gcanvas_gpu_test vulkan)
        set_tests_properties(gcanvas_gpu_vulkan PROPERTIES LABELS "gpu;vulkan")
        if(GCANVAS_ENABLE_VULKAN_VALIDATION)
          set_tests_properties(gcanvas_gpu_vulkan PROPERTIES
            FAIL_REGULAR_EXPRESSION "VULKAN VALIDATION \\[(ERROR|WARNING)\\]")
        endif()
      endif()
    endif()
  endif()
endif()

if(GCANVAS_BUILD_EXAMPLES)
  add_executable(gcanvas_showcase examples/showcase.cpp)
  target_link_libraries(gcanvas_showcase PRIVATE gCanvas::Window)
  if(GCANVAS_BUILD_TESTS)
    if(GCANVAS_BUILD_OPENGL)
      add_test(NAME gcanvas_showcase_opengl COMMAND gcanvas_showcase opengl --smoke)
      set_tests_properties(gcanvas_showcase_opengl PROPERTIES LABELS "app;gpu;opengl")
    endif()
    if(GCANVAS_BUILD_VULKAN)
      add_test(NAME gcanvas_showcase_vulkan COMMAND gcanvas_showcase vulkan --smoke)
      set_tests_properties(gcanvas_showcase_vulkan PROPERTIES LABELS "app;gpu;vulkan")
    endif()
  endif()
endif()

set(_gcanvas_install_targets gcanvas_core gcanvas)
if(GCANVAS_BUILD_SHADER_RUNTIME)
  list(APPEND _gcanvas_install_targets gcanvas_shader_runtime gcanvas_shader_model)
endif()
if(GCANVAS_BUILD_SVG)
  list(APPEND _gcanvas_install_targets gcanvas_svg)
endif()
if(GCANVAS_BUILD_OPENGL)
  list(APPEND _gcanvas_install_targets gcanvas_opengl)
endif()
if(GCANVAS_BUILD_GLES)
  list(APPEND _gcanvas_install_targets gcanvas_opengles)
endif()
if(GCANVAS_BUILD_VULKAN)
  list(APPEND _gcanvas_install_targets gcanvas_vulkan)
endif()
if(GCANVAS_BUILD_ANDROID_EGL)
  list(APPEND _gcanvas_install_targets gcanvas_android_egl)
endif()
if(GCANVAS_BUILD_WINDOW)
  list(APPEND _gcanvas_install_targets gcanvas_window)
endif()

install(TARGETS ${_gcanvas_install_targets}
  EXPORT gCanvasTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
  PATTERN "font_discovery.h" EXCLUDE
  PATTERN "shader_model.hpp" EXCLUDE
  PATTERN "shader.hpp" EXCLUDE
  PATTERN "shader_assets.hpp" EXCLUDE
  PATTERN "generated" EXCLUDE)
if(GCANVAS_BUILD_SHADER_RUNTIME)
  install(FILES include/gcanvas/shader.hpp include/gcanvas/shader_assets.hpp
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/gcanvas)
  install(DIRECTORY include/gcanvas/generated DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/gcanvas)
endif()
if(GCANVAS_BUILD_FONT_DISCOVERY)
  # One independent host-service export; renderer targets do not depend on it.
  install(TARGETS gcanvas_font_discovery
    EXPORT gCanvasFontDiscoveryTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(EXPORT gCanvasFontDiscoveryTargets
    FILE gCanvasFontDiscoveryTargets.cmake
    NAMESPACE gCanvas::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/gCanvas)
  install(FILES include/gcanvas/font_discovery.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/gcanvas)
  install(FILES font_discovery/LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/gCanvas/FontDiscovery)
endif()
install(EXPORT gCanvasTargets
  FILE gCanvasTargets.cmake
  NAMESPACE gCanvas::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/gCanvas)

# Semantic reflection is an explicit package component; Core-only consumers
# must not discover CMeta merely because this installation also built it.
if(GCANVAS_BUILD_SHADER_MODEL)
  install(FILES include/gcanvas/shader_model.hpp
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/gcanvas)
  if(NOT GCANVAS_BUILD_SHADER_RUNTIME)
    install(TARGETS gcanvas_shader_model
      EXPORT gCanvasShaderModelTargets
      ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
      LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
      RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(EXPORT gCanvasShaderModelTargets
      FILE gCanvasShaderModelTargets.cmake
      NAMESPACE gCanvas::
      DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/gCanvas)
  endif()
endif()

set(GCANVAS_CONFIG_FIND_FONTCONFIG "")
if(GCANVAS_BUILD_FONT_DISCOVERY AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(GCANVAS_CONFIG_FIND_FONTCONFIG "find_dependency(Fontconfig)")
endif()
set(GCANVAS_CONFIG_FIND_GLFW "")
if(GCANVAS_BUILD_WINDOW)
  set(GCANVAS_CONFIG_FIND_GLFW "find_dependency(glfw3 CONFIG)")
endif()
set(GCANVAS_CONFIG_FIND_X11 "")
if(GCANVAS_BUILD_WINDOW AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(GCANVAS_CONFIG_FIND_X11
    "find_dependency(X11)\n  find_dependency(PkgConfig)\n  pkg_check_modules(GCANVAS_XKBCOMMON REQUIRED IMPORTED_TARGET xkbcommon)")
endif()
set(GCANVAS_CONFIG_FIND_GLAD "")
if(GCANVAS_BUILD_OPENGL)
  set(GCANVAS_CONFIG_FIND_GLAD "find_dependency(glad CONFIG)")
endif()
set(GCANVAS_CONFIG_FIND_VULKAN "")
if(GCANVAS_BUILD_VULKAN)
  set(GCANVAS_CONFIG_FIND_VULKAN
    "find_dependency(VulkanHeaders CONFIG)\nfind_dependency(Vulkan)\nfind_dependency(VulkanMemoryAllocator CONFIG)")
endif()
set(GCANVAS_CONFIG_FIND_PLUTOSVG "")
if(GCANVAS_BUILD_SVG)
  set(GCANVAS_CONFIG_FIND_PLUTOSVG "find_dependency(plutosvg CONFIG)")
endif()
configure_package_config_file(
  cmake/gCanvasConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/gCanvasConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/gCanvas)
write_basic_package_version_file(
  ${CMAKE_CURRENT_BINARY_DIR}/gCanvasConfigVersion.cmake
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion)
install(FILES
  ${CMAKE_CURRENT_BINARY_DIR}/gCanvasConfig.cmake
  ${CMAKE_CURRENT_BINARY_DIR}/gCanvasConfigVersion.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/gCanvas)
