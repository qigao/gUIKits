cmake_minimum_required(VERSION 3.20...3.31)
project(StunXmlRuntimeQualification LANGUAGES C CXX)
include(CTest)
get_filename_component(STUN_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
find_package(SaltsBase CONFIG REQUIRED PATHS "$ENV{SALTS_BASE_ROOT}" NO_DEFAULT_PATH)
find_package(CMeta CONFIG REQUIRED PATHS "$ENV{CMETA_ROOT}" NO_DEFAULT_PATH)
find_package(SaltsUtils CONFIG REQUIRED PATHS "$ENV{SALTS_UTILS_ROOT}" NO_DEFAULT_PATH)
find_package(Threads REQUIRED)
find_program(RE2C_EXECUTABLE re2c REQUIRED)
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}")
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(ENABLE_SANITIZER_ADDRESS ON CACHE BOOL "Qualify production runtime")
set(ENABLE_SANITIZER_UNDEFINED ON CACHE BOOL "Qualify production runtime")
include("${STUN_ROOT}/cmake/Sanitizers.cmake")

# The same production targets and complete source lists used by the application.
# The desktop runtime profile enables the real OpenGL Window and renderer.
# Other optional backends and unrelated module test graphs stay disabled.
set(BUILD_TESTING OFF)
set(CMAKE_SKIP_INSTALL_RULES ON)
set(BUILD_SHARED_LIBS OFF)
set(NANOGUI_BUILD_EXAMPLES OFF)
set(FLEXUI_ENABLE_PLUGINS ON)
option(FLEXUI_ENABLE_TOAD "Qualify the published Toad controller runtime" OFF)
option(STUN_RUNTIME_DESKTOP "Run actual OpenGL WindowHost and renderer regressions" OFF)
foreach(option IN ITEMS GCANVAS_BUILD_OPENGL GCANVAS_BUILD_SVG GCANVAS_BUILD_WINDOW
    FLEX_BUILD_RENDER_ENGINE_GCANVAS)
  set(${option} ${STUN_RUNTIME_DESKTOP} CACHE BOOL "Desktop runtime selection" FORCE)
endforeach()
foreach(option IN ITEMS GCANVAS_BUILD_GLES
    GCANVAS_BUILD_ANDROID_EGL GCANVAS_BUILD_VULKAN
    GCANVAS_BUILD_TESTS GCANVAS_BUILD_EXAMPLES
    FLEX_BUILD_RENDER_ENGINE_NANOVG
    FLEX_BUILD_BACKEND_OPENGL FLEX_BUILD_BACKEND_VULKAN FLEX_BUILD_BACKEND_D2D
    FLEX_BUILD_BINARY FLEX_BUILD_TOOLS)
  set(${option} OFF CACHE BOOL "Not part of headless XML qualification" FORCE)
endforeach()
set(FLEX_BUILD_BACKEND_TUI ON CACHE BOOL "Headless real Tango renderer integration" FORCE)
# The existing native CI profiles opt into the production offline compiler;
# sanitizer/runtime-only profiles keep their compiler-free dependency graph.
if(GCANVAS_BUILD_SHADER_TESTS)
  set(GCANVAS_BUILD_SHADER_MODEL ON)
  set(GCANVAS_BUILD_SHADER_COMPILER ON)
endif()
# These production modules still use repository-root include paths.
include_directories("${STUN_ROOT}/vendor/tinyfsm" "${STUN_ROOT}/vendor/mir"
  "${STUN_ROOT}/vendor/miniblas" "${STUN_ROOT}/tools/tree-sitter/plugins")
add_executable(stun_xml_lemon "${STUN_ROOT}/tools/lemon/lemon.c")
set(LEMON_EXECUTABLE "$<TARGET_FILE:stun_xml_lemon>")
set(LEMON_DEPENDS stun_xml_lemon)
set(LEMPAR "${STUN_ROOT}/tools/lemon/lempar.c")
add_subdirectory("${STUN_ROOT}/vendor/mir" mir)
add_subdirectory("${STUN_ROOT}/vendor/miniblas" miniblas)
add_subdirectory("${STUN_ROOT}/shared/gcanvas" gcanvas)
add_subdirectory("${STUN_ROOT}/shared/markdown" markdown)
add_subdirectory("${STUN_ROOT}/tango" tango)
add_subdirectory("${STUN_ROOT}/flex" flex)
add_subdirectory("${STUN_ROOT}/flexUI" flexUI)
target_link_libraries(flexUI PRIVATE Stun::UICore)
# Link the SAME native graph placement and route algorithms used by the
# production DotGraphRenderer; configure these targets while BUILD_TESTING
# is OFF to avoid unrelated GraphLayout test duplication in this focused gate.
add_subdirectory("${STUN_ROOT}/shared/layout" graphlayout)

set(BUILD_TESTING ON)
add_custom_target(stun_xml_runtime_qualification)
if(GCANVAS_BUILD_SHADER_TESTS)
  add_dependencies(stun_xml_runtime_qualification
    gcanvas_shader_model_test gcanvas_shader_assets)
endif()
# Qualify the real C11 forwarding ABI and Tango projection with the same
# installed SDK as MarkdownWidget, without enabling unrelated module suites.
add_subdirectory("${STUN_ROOT}/shared/markdown/tests" markdown-consumer-tests)
add_dependencies(stun_xml_runtime_qualification
  stun_ui_core_test stun_markdown_adapter_test stun_markdown_tango_candidate_test)
foreach(test IN ITEMS test_ui_content_models test_ui_xml_admission test_ui_xml
    test_ui_document test_widget_registry test_desktop_application
    test_script_controller test_application_service_requests
    test_service_registry test_application_completion
    test_application_service_dispatcher test_box_mutation_host)
  add_executable(${test} "${STUN_ROOT}/flexUI/tests/${test}.cpp")
  target_link_libraries(${test} PRIVATE FlexUI::Controller Salts::TinyTest)
  add_test(NAME ${test} COMMAND ${test})
  set_tests_properties(${test} PROPERTIES TIMEOUT 120)
  add_dependencies(stun_xml_runtime_qualification ${test})
endforeach()
# Exercise the existing real key normalization test in the same runtime suite,
# rather than adding a separate native input workflow or synthetic consumer.
add_executable(test_gcanvas_input "${STUN_ROOT}/flexUI/tests/test_gcanvas_input.cpp")
target_link_libraries(test_gcanvas_input PRIVATE FlexUI::GCanvasInput Salts::TinyTest)
add_test(NAME test_gcanvas_input COMMAND test_gcanvas_input)
set_tests_properties(test_gcanvas_input PROPERTIES TIMEOUT 120)
add_dependencies(stun_xml_runtime_qualification test_gcanvas_input)

# Run the existing application-level routing suite against real widgets.
add_executable(test_gcanvas_application_input "${STUN_ROOT}/flexUI/tests/test_gcanvas_application_input.cpp")
target_link_libraries(test_gcanvas_application_input PRIVATE FlexUI::GCanvasApplicationInput Salts::TinyTest)
target_include_directories(test_gcanvas_application_input PRIVATE "${STUN_ROOT}/shared/gcanvas/src")
add_test(NAME test_gcanvas_application_input COMMAND test_gcanvas_application_input)
set_tests_properties(test_gcanvas_application_input PROPERTIES TIMEOUT 120)
add_dependencies(stun_xml_runtime_qualification test_gcanvas_application_input)

if(STUN_RUNTIME_DESKTOP)
  add_executable(test_gcanvas_window_host
    "${STUN_ROOT}/flexUI/tests/test_gcanvas_window_host.cpp")
  target_link_libraries(test_gcanvas_window_host PRIVATE
    FlexUI::GCanvasWindowHost Salts::TinyTest)
  add_executable(test_gcanvas_renderer
    "${STUN_ROOT}/flex/tests/test_gcanvas_renderer.cpp")
  target_link_libraries(test_gcanvas_renderer PRIVATE
    flex_render_engine_gcanvas Salts::TinyTest)
  foreach(test IN ITEMS test_gcanvas_window_host test_gcanvas_renderer)
    add_test(NAME ${test} COMMAND ${test})
    set_tests_properties(${test} PROPERTIES TIMEOUT 120)
    add_dependencies(stun_xml_runtime_qualification ${test})
  endforeach()
endif()

# Execute the existing production binding suite in the same focused graph.
# BUILD_TESTING was disabled when the full FlexUI module was added above.
add_executable(test_binding_runtime
  "${STUN_ROOT}/flexUI/tests/test_binding_runtime.cpp")
target_link_libraries(test_binding_runtime PRIVATE flexUI Salts::TinyTest)
add_test(NAME test_binding_runtime COMMAND test_binding_runtime)
set_tests_properties(test_binding_runtime PROPERTIES TIMEOUT 120)
add_dependencies(stun_xml_runtime_qualification test_binding_runtime)
# Use the actual independent compiler and the production Core bridge, not
# duplicate test implementations or package-consumer qualification.
add_executable(test_tailwind_native
  "${STUN_ROOT}/flexUI/tests/test_tailwind_native.cpp")
target_link_libraries(test_tailwind_native PRIVATE FlexUI::TailwindNative Salts::TinyTest)
add_executable(test_tailwind_native_style
  "${STUN_ROOT}/flexUI/tests/test_tailwind_native_style.cpp")
target_link_libraries(test_tailwind_native_style PRIVATE flexUI Salts::TinyTest)
add_executable(test_tailwindcss_module
  "${STUN_ROOT}/flexUI/tests/test_tailwindcss_module.cpp")
target_link_libraries(test_tailwindcss_module PRIVATE FlexUI::TailwindCSS Salts::TinyTest)
foreach(test IN ITEMS test_tailwind_native test_tailwind_native_style test_tailwindcss_module)
  add_test(NAME ${test} COMMAND ${test})
  set_tests_properties(${test} PROPERTIES TIMEOUT 120)
  add_dependencies(stun_xml_runtime_qualification ${test})
endforeach()
if(FLEXUI_ENABLE_TOAD)
  foreach(test IN ITEMS test_toad_controller test_toad_application
      test_desktop_editor_controller)
    add_executable(${test} "${STUN_ROOT}/flexUI/tests/${test}.cpp")
    target_link_libraries(${test} PRIVATE FlexUI::ControllerToad Salts::TinyTest)
    add_test(NAME ${test} COMMAND ${test})
    set_tests_properties(${test} PROPERTIES TIMEOUT 120)
    add_dependencies(stun_xml_runtime_qualification ${test})
  endforeach()
  target_link_libraries(test_desktop_editor_controller PRIVATE Salts::Core)
  target_compile_definitions(test_desktop_editor_controller PRIVATE
    FLEXUI_EDITOR_CONTROLLER_PATH="${STUN_ROOT}/flexUI/examples/desktop_editor/editor.toad")
  if(WIN32)
    get_filename_component(_flexui_compiler_runtime_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set_property(TEST test_toad_controller test_toad_application
      test_desktop_editor_controller PROPERTY ENVIRONMENT_MODIFICATION
      "PATH=path_list_prepend:${_flexui_compiler_runtime_dir}")
  endif()
endif()
# Exercise the actual PluginHost/DSO service boundary and worker lifecycle.
# Linux ASan/UBSan includes leak detection in the same native run.
include("${STUN_ROOT}/flexUI/tests/plugin-native-targets.cmake")
flexui_add_native_plugin_tests()
foreach(test IN ITEMS test_plugin_host test_plugin_manifest test_plugin_create_unwind)
  set_tests_properties(${test} PROPERTIES TIMEOUT 120)
  add_dependencies(stun_xml_runtime_qualification ${test})
endforeach()

# Exercise the real private service queue against published FlexUI providers.
target_include_directories(test_application_service_requests PRIVATE
    "${STUN_ROOT}/flexUI/modules/controller")

# Reuse the production ChartFrame XML/component adapter and its real
# TinyTest/snapshot suite in the installed-SDK ASan/UBSan and LSan gate.
# Avoid a chart-specific implementation or mock Box in qualification.
add_subdirectory("${STUN_ROOT}/charts/ui" chart_ui)
add_dependencies(stun_xml_runtime_qualification chart_ui_test)

# Production DOT parser (re2c + lemon), GraphLayout-backed renderer, source
# facade and native XML snapshot builder are linked in this exact same target.
# This is an end-to-end source→AST→layout→UiDocument→Widget acceptance, not
# a new parser, mock box, duplicate algorithm or standalone fake renderer.
add_subdirectory("${STUN_ROOT}/charts/dotgraph" dotgraph)
add_dependencies(stun_xml_runtime_qualification dotgraph_parser_test)


# The snapshot→XML widget test now links the production flex_dotgraph_adapter.
# It directly exercises typed geometry, real widget rendering and rollback;
# DotGraphParserTest separately exercises the entire DOT text/parser/layout
# path through that SAME adapter and its registered CSS/semantic Elements.
add_executable(test_dotgraph_ui_xml
    "${STUN_ROOT}/charts/dotgraph/tests/test_dotgraph_ui_xml.cpp")
target_link_libraries(test_dotgraph_ui_xml PRIVATE
    flex_dotgraph_adapter chart_ui flex Salts::TinyTest)
add_test(NAME DotGraphXmlTest COMMAND test_dotgraph_ui_xml)
set_tests_properties(DotGraphXmlTest PROPERTIES TIMEOUT 120)
add_dependencies(stun_xml_runtime_qualification test_dotgraph_ui_xml)

# The MarkdownWidget streaming consumer contract must run in the focused
# headless production-runtime gate; parser conformance alone does not exercise
# the FlexUI projection/lifecycle path.
add_executable(test_markdown_widget "${STUN_ROOT}/flexUI/tests/test_markdown_widget.cpp")
target_link_libraries(test_markdown_widget PRIVATE flexUI Salts::TinyTest)
add_test(NAME test_markdown_widget COMMAND test_markdown_widget)
set_tests_properties(test_markdown_widget PROPERTIES TIMEOUT 120)
add_dependencies(stun_xml_runtime_qualification test_markdown_widget)

# The same installed-SDK gate executes a real Tango mailbox, FlexUI Markdown
# projection, and the actual Flex→Tango cell renderer with no host terminal.
add_executable(test_flexui_tango_stream
  "${STUN_ROOT}/flexUI/tests/test_flexui_tango_stream.cpp")
target_link_libraries(test_flexui_tango_stream PRIVATE
  flexUI flex_backend_tui tango Salts::TinyTest Threads::Threads)
# Deliberately test the existing private platform wait entry, not a new
# public or duplicated event-loop abstraction. The installed C core remains
# independent of FlexUI/GUI/C++.
target_include_directories(test_flexui_tango_stream PRIVATE
  "${STUN_ROOT}/tango/src")
add_test(NAME test_flexui_tango_stream COMMAND test_flexui_tango_stream)
set_tests_properties(test_flexui_tango_stream PROPERTIES TIMEOUT 120)
add_dependencies(stun_xml_runtime_qualification test_flexui_tango_stream)
