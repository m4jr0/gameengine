# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

add_executable(comet_scene_preview main.cc)
comet_configure_target(comet_scene_preview)
target_link_libraries(comet_scene_preview PRIVATE comet_sandbox_game)

if(COMET_BUILD_TESTS)
  add_executable(comet_scene_preview_tests
    "${PROJECT_SOURCE_DIR}/src/tests/engine/tests_main_engine.cc"
    preview_tests.cc)
  target_include_directories(comet_scene_preview_tests PRIVATE "${PROJECT_SOURCE_DIR}/src/tests")
  target_link_libraries(comet_scene_preview_tests PRIVATE Catch2::Catch2 comet_sandbox_game)
endif()
