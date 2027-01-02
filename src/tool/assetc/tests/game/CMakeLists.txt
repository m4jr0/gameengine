# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

# Consume only the public game-tool API. The same directory can be added
# by a parent project after add_subdirectory(comet).
set(test_dir "${CMAKE_CURRENT_BINARY_DIR}/cook-$<CONFIG>")
comet_add_asset_compiler(
  TARGET comet_test_game_assetc
  SOURCES main.cc
  PRISM_DIR types
  BINDINGS game.toml
  IMPORT_DIRS imports
  SCHEMA_DIR "${test_dir}/input assets/schemas"
  SCHEMA_IMPORTS imports/rank.prism
)

add_test(NAME comet_game_assetc
  COMMAND "${CMAKE_COMMAND}"
    "-DTOOL=$<TARGET_FILE:comet_test_game_assetc>"
    "-DROOT=${test_dir}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cook.cmake"
)
