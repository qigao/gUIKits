add_library(flexUI_controller STATIC application.cpp application_command.cpp
                                      application_completion.cpp
                                      application_service_requests.cpp
                                      application_service_dispatcher.cpp
                                      application_host_bridge.cpp controller.cpp
                                      mutation.cpp box_mutation_host.cpp)
add_library(FlexUI::Controller ALIAS flexUI_controller)

target_link_libraries(flexUI_controller PUBLIC FlexUI::Core FlexUI::Services
                                        PRIVATE Salts::Core)
target_include_directories(
  flexUI_controller
  PUBLIC $<BUILD_INTERFACE:${FLEXUI_INCLUDE_DIR}>
         $<INSTALL_INTERFACE:include>)
set_target_properties(flexUI_controller PROPERTIES FOLDER "flexUI/controller")

install(TARGETS flexUI_controller DESTINATION lib)

if(FLEXUI_ENABLE_TOAD)
  find_package(Toad CONFIG REQUIRED HINTS "${TOAD_ROOT}" "$ENV{TOAD_ROOT}")

  # Compile controller_toad.cpp against the actual installed API/ABI.
  # No CMake header inspection, package sniffing or replacement provider.

  add_library(flexUI_controller_toad STATIC
              application_toad.cpp controller_toad.cpp)
  add_library(FlexUI::ControllerToad ALIAS flexUI_controller_toad)
  target_link_libraries(
    flexUI_controller_toad
    PUBLIC FlexUI::Controller
    PRIVATE Toad::Script)
  target_include_directories(
    flexUI_controller_toad
    PUBLIC $<BUILD_INTERFACE:${FLEXUI_INCLUDE_DIR}>
           $<INSTALL_INTERFACE:include>)
  set_target_properties(
    flexUI_controller_toad PROPERTIES FOLDER "flexUI/controller")

  if(WIN32)
    add_custom_command(
      TARGET flexUI_controller_toad POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
              $<TARGET_FILE:Toad::Script>
              $<TARGET_FILE_DIR:flexUI_controller_toad>)
  endif()

  install(TARGETS flexUI_controller_toad DESTINATION lib)
endif()
