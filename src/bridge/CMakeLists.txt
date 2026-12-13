# Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
# License GPL-2.0 or later (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).

# The engine as one shared library with a C interface (go_engine.h), which
# the Rune interface (app/) links.

include(${wxWidgets_USE_FILE})

add_library(
  goengine SHARED
  go_engine.cpp
  GOBridge.cpp
  GOBridgeCommands.cpp
  GOBridgeMidi.cpp
  GOBridgeMidiLearn.cpp
  GOBridgePanels.cpp
  GOBridgeSettings.cpp
  GOBridgeStops.cpp
)
target_include_directories(
  goengine
  PRIVATE
    ${CMAKE_SOURCE_DIR}/ext
    ${CMAKE_SOURCE_DIR}/src/grandorgue
    ${CMAKE_SOURCE_DIR}/src/core
    ${CMAKE_BINARY_DIR}/src/core/go_defs.h
)
target_link_libraries(goengine PRIVATE golib)
# Export only the C interface
set_target_properties(
  goengine
  PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    LIBRARY_OUTPUT_DIRECTORY ${LIBDIR}
    BUILD_RPATH "$ORIGIN"
    INSTALL_RPATH "$ORIGIN"
)
target_compile_definitions(goengine PRIVATE GO_ENGINE_BUILD)
install(TARGETS goengine LIBRARY DESTINATION ${LIBINSTDIR})

if (GO_BUILD_TESTING)
  add_executable(go_engine_smoke tests/go_engine_smoke.c)
  target_link_libraries(go_engine_smoke goengine)
  set_target_properties(go_engine_smoke PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${BINDIR})
  # Needs no audio device or MIDI; runs in a scratch HOME so it never touches
  # the user's configuration
  add_test(
    NAME GOEngineSmoke
    COMMAND ${CMAKE_COMMAND} -E env HOME=${CMAKE_BINARY_DIR}/smoke-home
      XDG_CONFIG_HOME=${CMAKE_BINARY_DIR}/smoke-home/.config
      $<TARGET_FILE:go_engine_smoke>)
endif()
