# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

find_package(Catch2 3 CONFIG REQUIRED)

set(FOUNDATION_TESTS_EXECUTABLE_NAME "comet_foundation_tests")
set(FOUNDATION_TESTS_EXECUTABLE_SOURCES
  "${PROJECT_SOURCE_DIR}/src/tests/dummies/dummy_object.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/dummies/dummy_object.h"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/tests_main_foundation.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/job/tests_scheduler_config.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/tests_compression.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/math/tests_numeric_utils.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/math/tests_rotation.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/reflection/tests_reflection.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/type/tests_command_line.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/type/tests_id128.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/type/tests_string_id.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/type/tests_c_string_format.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/type/tests_array.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/type/tests_bitset.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/type/tests_hash_set.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/type/tests_map.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/type/tests_memory_utils.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/type/tests_optional_result.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/type/tests_ring_queue.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/type/tests_tstring.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/type/tests_tuple.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/foundation/core/type/tests_system_allocator.cc"
)

add_executable(${FOUNDATION_TESTS_EXECUTABLE_NAME}
  ${FOUNDATION_TESTS_EXECUTABLE_SOURCES}
)
target_include_directories(${FOUNDATION_TESTS_EXECUTABLE_NAME}
  PRIVATE "${PROJECT_SOURCE_DIR}/src/tests"
          "${PROJECT_SOURCE_DIR}/src"
)
target_link_libraries(${FOUNDATION_TESTS_EXECUTABLE_NAME}
  PRIVATE Catch2::Catch2WithMain ${COMET_CORE_TARGET}
)
add_test(NAME comet_foundation_tests COMMAND ${FOUNDATION_TESTS_EXECUTABLE_NAME})

set(DATA_TESTS_EXECUTABLE_NAME "comet_data_tests")
add_executable(${DATA_TESTS_EXECUTABLE_NAME}
  "${PROJECT_SOURCE_DIR}/src/tests/data/tests_render_resources.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/data/tests_shader_resource.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/data/animation/tests_animation_pose.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/data/scene/tests_scene_document.cc"
  "${PROJECT_SOURCE_DIR}/src/tests/data/scene/tests_scene_resource.cc"
)
target_link_libraries(${DATA_TESTS_EXECUTABLE_NAME}
  PRIVATE Catch2::Catch2WithMain ${COMET_DATA_TARGET}
)
add_test(NAME comet_data_tests COMMAND ${DATA_TESTS_EXECUTABLE_NAME})

if(NOT COMET_BUILD_FOUNDATION_ONLY)
  set(ENGINE_TESTS_EXECUTABLE_NAME "comet_engine_tests")
  add_executable(${ENGINE_TESTS_EXECUTABLE_NAME}
    "${PROJECT_SOURCE_DIR}/src/tests/dummies/dummy_object.cc"
    "${PROJECT_SOURCE_DIR}/src/tests/dummies/dummy_object.h"
    "${PROJECT_SOURCE_DIR}/src/tests/engine/tests_main_engine.cc"
    "${PROJECT_SOURCE_DIR}/src/tests/engine/core/tests_file_system.cc"
    "${PROJECT_SOURCE_DIR}/src/tests/engine/frame/tests_frame_manager.cc"
    "${PROJECT_SOURCE_DIR}/src/tests/engine/entity/tests_components.cc"
    "${PROJECT_SOURCE_DIR}/src/tests/engine/entity/tests_entity.cc"
    "${PROJECT_SOURCE_DIR}/src/tests/engine/entity/tests_entity.h"
    "${PROJECT_SOURCE_DIR}/src/tests/engine/resource/tests_resource_paths.cc"
    "${PROJECT_SOURCE_DIR}/src/tests/engine/scene/tests_scene_instance.cc"
  )
  target_include_directories(${ENGINE_TESTS_EXECUTABLE_NAME}
    PRIVATE "${PROJECT_SOURCE_DIR}/src/tests"
            "${PROJECT_SOURCE_DIR}/src"
  )
  target_precompile_headers(${ENGINE_TESTS_EXECUTABLE_NAME}
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests_pch.h"
  )
  target_link_libraries(${ENGINE_TESTS_EXECUTABLE_NAME}
    PRIVATE Catch2::Catch2 ${COMET_ENGINE_TARGET}
  )
  add_test(NAME comet_engine_tests COMMAND ${ENGINE_TESTS_EXECUTABLE_NAME})
  set_tests_properties(comet_engine_tests PROPERTIES
    WORKING_DIRECTORY "${PROJECT_BINARY_DIR}" TIMEOUT 120)
  # Use the same game declarations for the cooked and native fixtures.
  add_executable(comet_prism_resource_tests
    "${PROJECT_SOURCE_DIR}/src/tests/engine/tests_main_engine.cc"
    "${PROJECT_SOURCE_DIR}/src/tests/engine/resource/tests_prism_resource.cc"
  )
  comet_generate_prism(TARGET comet_prism_resource_tests PUBLIC_HEADERS
    SOURCE_DIR "${PROJECT_SOURCE_DIR}/src/tool/assetc/tests/fixtures/prism"
    IMPORT_DIRS "${PROJECT_SOURCE_DIR}/src/comet/data/include")
  target_include_directories(comet_prism_resource_tests PRIVATE "${PROJECT_SOURCE_DIR}/src/tests")
  target_link_libraries(comet_prism_resource_tests PRIVATE Catch2::Catch2 ${COMET_ENGINE_TARGET})

  # Invoked by the assetc model fixture test after cooking the source models.
  add_executable(comet_model_factory_tests
    "${PROJECT_SOURCE_DIR}/src/tests/engine/tests_main_engine.cc"
    "${PROJECT_SOURCE_DIR}/src/tests/engine/geometry/tests_model_factory.cc"
  )
  target_include_directories(comet_model_factory_tests
    PRIVATE "${PROJECT_SOURCE_DIR}/src/tests"
            "${PROJECT_SOURCE_DIR}/src"
  )
  target_precompile_headers(comet_model_factory_tests
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests_pch.h"
  )
  target_link_libraries(comet_model_factory_tests
    PRIVATE Catch2::Catch2 ${COMET_ENGINE_TARGET}
  )
endif()
