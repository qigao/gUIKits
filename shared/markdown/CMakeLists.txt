cmake_minimum_required(VERSION 3.20)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(StunUICore LANGUAGES C)
    include(CTest)
    find_package(SaltsBase CONFIG REQUIRED PATHS "$ENV{SALTS_BASE_ROOT}" NO_DEFAULT_PATH)
    find_package(CMeta CONFIG REQUIRED PATHS "$ENV{CMETA_ROOT}" NO_DEFAULT_PATH)
endif()

add_library(stun_ui_core STATIC src/ui_core.c src/markdown_adapter.c)
add_library(Stun::UICore ALIAS stun_ui_core)
target_compile_features(stun_ui_core PUBLIC c_std_11)
target_include_directories(stun_ui_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_link_libraries(stun_ui_core PUBLIC
    CMeta::CMeta Salts::Unicode Salts::MarkdownParser Salts::MarkdownHtml)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
