# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

################################################################################
#
# Comet sandbox CMake file
#
################################################################################

# The executable and headless scene test use the same game client.
add_library(comet_sandbox_game STATIC
  camera_handler.cc camera_handler.h
  sandbox.cc sandbox.h
  scene_components.cc scene_components.h
  scene_stress.cc scene_stress.h
)
comet_configure_target(comet_sandbox_game)
comet_generate_prism(TARGET comet_sandbox_game PUBLIC_HEADERS
  SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/components")
target_include_directories(comet_sandbox_game PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_precompile_headers(comet_sandbox_game PRIVATE sandbox_pch.h)
target_link_libraries(comet_sandbox_game PUBLIC ${COMET_TARGET})

add_executable(${COMET_SANDBOX_TARGET} main.cc)
comet_configure_target(${COMET_SANDBOX_TARGET})
target_link_libraries(${COMET_SANDBOX_TARGET} PRIVATE comet_sandbox_game)

if(COMET_BUILD_TESTS)
  enable_testing()
  find_package(Catch2 3 CONFIG REQUIRED)
  add_executable(comet_sandbox_scene_tests
    "${PROJECT_SOURCE_DIR}/src/tests/engine/tests_main_engine.cc"
    tests/tests_sandbox_scene.cc
    tests/tests_scene_stress.cc)
  target_compile_definitions(comet_sandbox_scene_tests PRIVATE COMET_TEST_GAME_FRAMES)
  target_include_directories(comet_sandbox_scene_tests PRIVATE "${PROJECT_SOURCE_DIR}/src/tests")
  target_link_libraries(comet_sandbox_scene_tests PRIVATE Catch2::Catch2 comet_sandbox_game)
  # Each case owns one complete game/manager lifetime.
  foreach(scenario IN ITEMS scene content stress)
    add_test(NAME comet_sandbox_${scenario}
      COMMAND "${CMAKE_COMMAND}"
        "-DASSETC=$<TARGET_FILE:${COMET_ASSETC_TARGET}>"
        "-DPRISMC=$<TARGET_FILE:prismc>"
        "-DCLIENT=$<TARGET_FILE:comet_sandbox_scene_tests>"
        "-DASSETS=${PROJECT_SOURCE_DIR}/assets"
        "-DSCENARIO=${scenario}"
        "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/${scenario}-$<CONFIG>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/scene.cmake")
    set_tests_properties(comet_sandbox_${scenario} PROPERTIES TIMEOUT 120)
  endforeach()
endif()

# The disposable preview is opt-in and never linked into the game.
option(COMET_SCENE_PREVIEW "Build the experimental Rust editor's play client" OFF)
if(COMET_SCENE_PREVIEW)
  add_subdirectory("${PROJECT_SOURCE_DIR}/experiments/scene" scene_preview)
endif()
