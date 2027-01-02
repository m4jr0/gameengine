# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

cmake_minimum_required(VERSION 3.21)

# Also build as a standalone game with -DCOMET_SOURCE_DIR=/path/to/comet.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(WeaponGame LANGUAGES C CXX)
  set(COMET_BUILD_FOUNDATION_ONLY ON)
  set(COMET_BUILD_TESTS OFF)
  add_subdirectory("${COMET_SOURCE_DIR}" comet EXCLUDE_FROM_ALL)
  enable_testing()
else()
  set(COMET_SOURCE_DIR "${PROJECT_SOURCE_DIR}")
endif()

set(game_types
  BINDINGS game.toml
  IMPORT_DIRS imports
)
set(test_dir "${CMAKE_CURRENT_BINARY_DIR}/cook-$<CONFIG>")
comet_add_asset_compiler(
  TARGET comet_test_game_assetc
  SOURCES main.cc
  PRISM_DIR types
  ${game_types}
  SCHEMA_DIR "schemas/$<CONFIG>"
  SCHEMA_IMPORTS imports/native.prism
    "${COMET_SOURCE_DIR}/src/comet/prism/types/array.prism"
    "${COMET_SOURCE_DIR}/src/comet/prism/types/asset.prism"
    "${COMET_SOURCE_DIR}/src/comet/prism/types/asset_ref.prism"
    "${COMET_SOURCE_DIR}/src/comet/prism/types/tstring.prism"
)
target_include_directories(comet_test_game_assetc PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

# The game consumes its own generated headers without linking the compiler.
add_executable(comet_test_game_reader reader.cc)
target_link_libraries(comet_test_game_reader PRIVATE comet_data)
target_include_directories(comet_test_game_reader PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
comet_generate_prism(TARGET comet_test_game_reader PUBLIC_HEADERS
  SOURCE_DIR types
  ${game_types}
)

# The standalone game does not need to build the stock executable.
if(NOT CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set(stock_tool "-DSTOCK=$<TARGET_FILE:comet_assetc>")
endif()

add_test(NAME comet_game_assetc
  COMMAND "${CMAKE_COMMAND}"
    "-DTOOL=$<TARGET_FILE:comet_test_game_assetc>"
    "-DREADER=$<TARGET_FILE:comet_test_game_reader>"
    "-DSCHEMAS=${CMAKE_CURRENT_BINARY_DIR}/schemas/$<CONFIG>"
    "-DROOT=${test_dir}"
    ${stock_tool}
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cook.cmake"
)
set_tests_properties(comet_game_assetc PROPERTIES TIMEOUT 120)
