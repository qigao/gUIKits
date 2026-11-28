cmake_minimum_required(VERSION 3.22)

project(gcanvas_android_lifecycle_test LANGUAGES C CXX)

include(FetchContent)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
# This APK embeds gCanvas and FreeType from source and never installs them.
# Skip install/export generation so fetched test dependencies do not need to
# participate in gCanvas's installed package export set.
set(CMAKE_SKIP_INSTALL_RULES ON CACHE BOOL "" FORCE)

set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HVF ON CACHE BOOL "" FORCE)
set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)

if(NOT EXISTS "$ENV{GCANVAS_FREETYPE_SOURCE_DIR}/CMakeLists.txt")
  message(FATAL_ERROR "Restore the pinned FreeType source through the Android runtime workflow's curl step")
endif()
FetchContent_Declare(freetype SOURCE_DIR "$ENV{GCANVAS_FREETYPE_SOURCE_DIR}")
FetchContent_MakeAvailable(freetype)

# Published Android SDKs are architecture-specific. The JSON/SHA packages are
# header-only canonical vcpkg exports; no native host library enters this APK.
find_package(CMeta CONFIG REQUIRED PATHS "$ENV{CMETA_ROOT}"
  NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_package(nlohmann_json CONFIG REQUIRED PATHS "$ENV{GCANVAS_SHADER_HEADER_ROOT}"
  NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
set(PICOSHA2_INCLUDE_DIR "$ENV{GCANVAS_SHADER_HEADER_ROOT}/include" CACHE PATH "" FORCE)
if(NOT EXISTS "${PICOSHA2_INCLUDE_DIR}/picosha2.h")
  message(FATAL_ERROR "Restore the pinned shader runtime header packages before configuring the APK")
endif()

list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/cmake")
set(STB_INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/stb" CACHE PATH "" FORCE)

set(GCANVAS_BUILD_OPENGL OFF CACHE BOOL "" FORCE)
set(GCANVAS_BUILD_GLES ON CACHE BOOL "" FORCE)
set(GCANVAS_BUILD_ANDROID_EGL ON CACHE BOOL "" FORCE)
set(GCANVAS_BUILD_VULKAN OFF CACHE BOOL "" FORCE)
set(GCANVAS_BUILD_SVG OFF CACHE BOOL "" FORCE)
set(GCANVAS_BUILD_WINDOW OFF CACHE BOOL "" FORCE)
set(GCANVAS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GCANVAS_BUILD_GPU_TESTS OFF CACHE BOOL "" FORCE)
set(GCANVAS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GCANVAS_BUILD_SHADER_MODEL ON CACHE BOOL "" FORCE)
set(GCANVAS_BUILD_SHADER_RUNTIME ON CACHE BOOL "" FORCE)
set(GCANVAS_BUILD_SHADER_COMPILER OFF CACHE BOOL "" FORCE)

get_filename_component(
  GCANVAS_SOURCE_DIR
  "${CMAKE_CURRENT_LIST_DIR}/../../../../../.."
  ABSOLUTE)
add_subdirectory("${GCANVAS_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/gcanvas")

add_library(gcanvas_android_lifecycle_test SHARED lifecycle_jni.cpp)
target_compile_features(gcanvas_android_lifecycle_test PRIVATE cxx_std_17)
target_link_libraries(gcanvas_android_lifecycle_test
  PRIVATE
    gCanvas::AndroidEGL
    android
    log)
