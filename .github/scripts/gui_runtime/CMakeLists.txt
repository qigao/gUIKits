cmake_minimum_required(VERSION 3.20...3.31)
project(StunVisibleGuiQualification LANGUAGES C CXX)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
get_filename_component(STUN_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

# Build the ACTUAL production C++ GUI, not a fake widget or software-only
# alternative renderer. Use the same installed Salts and Toad SDKs
# required by production. The editor uses OpenGL; image-material qualification
# also runs the existing real-window Vulkan backend and pixel tests.
find_package(SaltsBase CONFIG REQUIRED PATHS "$ENV{SALTS_BASE_ROOT}" NO_DEFAULT_PATH)
find_package(CMeta CONFIG REQUIRED PATHS "$ENV{CMETA_ROOT}" NO_DEFAULT_PATH)
find_package(SaltsUtils CONFIG REQUIRED PATHS "$ENV{SALTS_UTILS_ROOT}" NO_DEFAULT_PATH)
find_package(Threads REQUIRED)
find_program(RE2C_EXECUTABLE re2c REQUIRED)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(CTest) # register real Stun MarkdownWidget + C11 adapter acceptance
set(BUILD_SHARED_LIBS OFF)
set(NANOGUI_BUILD_EXAMPLES ON)
set(NANOGUI_BUILD_GLFW ON)
set(NANOGUI_USE_SDL3 OFF)
set(NANOGUI_BUILD_SHARED OFF)
set(FLEXUI_ENABLE_PLUGINS ON)
set(FLEXUI_ENABLE_TOAD ON)
set(TOAD_ROOT "$ENV{TOAD_ROOT}")
set(GCANVAS_BUILD_OPENGL ON)
set(GCANVAS_BUILD_GLES OFF)
set(GCANVAS_BUILD_ANDROID_EGL OFF)
set(GCANVAS_BUILD_VULKAN OFF)
set(GCANVAS_BUILD_SVG ON)
set(GCANVAS_BUILD_WINDOW ON)
set(GCANVAS_BUILD_GPU_TESTS OFF)
set(GCANVAS_BUILD_TESTS OFF)
set(GCANVAS_BUILD_EXAMPLES OFF)
if(GCANVAS_BUILD_SHADER_TESTS)
  set(GCANVAS_BUILD_SHADER_MODEL ON)
  set(GCANVAS_BUILD_SHADER_COMPILER ON)
endif()
if(GCANVAS_BUILD_SHADER_RUNTIME)
  set(GCANVAS_BUILD_SHADER_MODEL ON)
  set(GCANVAS_BUILD_VULKAN ON)
  set(GCANVAS_BUILD_GPU_TESTS ON)
  set(GCANVAS_BUILD_TESTS ON)
  set(FLEX_BUILD_GCANVAS_GPU_TESTS ON)
endif()
set(FLEX_BUILD_RENDER_ENGINE_GCANVAS ON)
set(FLEX_BUILD_BACKEND_TUI OFF)
set(FLEX_BUILD_BACKEND_OPENGL ON)
set(FLEX_BUILD_BACKEND_VULKAN OFF)
set(FLEX_BUILD_BACKEND_D2D OFF)
set(FLEX_BUILD_BINARY OFF)
set(FLEX_BUILD_TOOLS OFF)

# Original production targets/source lists from the same Stun source HEAD.
include_directories(
    "${STUN_ROOT}/vendor/tinyfsm"
    "${STUN_ROOT}/vendor/mir"
    "${STUN_ROOT}/vendor/miniblas"
    "${STUN_ROOT}/tools/tree-sitter/plugins")
add_executable(stun_gui_lemon "${STUN_ROOT}/tools/lemon/lemon.c")
set(LEMON_EXECUTABLE "$<TARGET_FILE:stun_gui_lemon>")
set(LEMON_DEPENDS stun_gui_lemon)
set(LEMPAR "${STUN_ROOT}/tools/lemon/lempar.c")
add_subdirectory("${STUN_ROOT}/vendor/mir" mir)
add_subdirectory("${STUN_ROOT}/vendor/miniblas" miniblas)
add_subdirectory("${STUN_ROOT}/shared/gcanvas" gcanvas)
add_subdirectory("${STUN_ROOT}/tango" tango)
add_subdirectory("${STUN_ROOT}/shared/markdown" markdown)
add_subdirectory("${STUN_ROOT}/flex" flex)
add_subdirectory("${STUN_ROOT}/flexUI" flexUI)
target_link_libraries(flexUI PRIVATE Stun::UICore)

# The existing native GUI acceptance target already builds both Flex and
# FlexUI. Exercise real RenderCommand replay in that same GPU executable;
# standalone Flex GPU builds remain independent of the UI layer.
if(GCANVAS_BUILD_SHADER_RUNTIME)
  target_link_libraries(test_gcanvas_gpu PRIVATE flexUI)
  target_compile_definitions(test_gcanvas_gpu PRIVATE FLEXUI_MIXED_GPU_TESTS=1)
endif()
