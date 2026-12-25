# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

cmake_minimum_required(VERSION 3.21)
file(REMOVE_RECURSE "${TEST_ROOT}")
set(assets "${TEST_ROOT}/assets")
file(MAKE_DIRECTORY "${assets}/schemas" "${assets}/scenes")

# Keep the shipped schema usable by a standalone cooker on a clean checkout.
set(schema "${assets}/schemas/sandbox.schema.json")
execute_process(COMMAND "${PRISMC}" -g schema
  -i "${CMAKE_CURRENT_LIST_DIR}/../components/sandbox_components.prism"
  -o "${schema}" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files --ignore-eol
  "${schema}" "${ASSETS}/schemas/sandbox.schema.json" COMMAND_ERROR_IS_FATAL ANY)

if(SCENARIO STREQUAL "content")
  # Exercise the actual scene and rigs without cooking unrelated GPU assets.
  file(COPY "${ASSETS}/scenes/sandbox.cscene" DESTINATION "${assets}/scenes")
  file(COPY "${ASSETS}/prefabs" DESTINATION "${assets}")
  file(COPY "${ASSETS}/models" DESTINATION "${assets}" FILES_MATCHING
    PATTERN "*.gltf" PATTERN "*.bin" PATTERN "*.dae")
else()
  # Retain the game's authored camera and environment, without importing models.
  file(READ "${ASSETS}/scenes/sandbox.cscene" scene)
  string(JSON count LENGTH "${scene}" entities)
  math(EXPR last "${count} - 1")
  foreach(i RANGE ${last})
    string(JSON name ERROR_VARIABLE missing GET "${scene}" entities ${i} name)
    if(name STREQUAL "Game Camera")
      string(JSON camera GET "${scene}" entities ${i})
    elseif(name STREQUAL "Environment")
      string(JSON environment GET "${scene}" entities ${i})
    endif()
  endforeach()
  string(JSON scene SET "${scene}" entities "[${camera},${environment}]")
  # Use a non-default wheel speed to distinguish authored input from fallback.
  string(JSON scene SET "${scene}" entities 0 components comet.sandbox.CameraControls mouse_scroll 0.25)
  file(WRITE "${assets}/scenes/sandbox.cscene" "${scene}")

  # These are well-typed Prism values. Only the game knows why they are invalid.
  string(JSON bad SET "${scene}" entities 0 components comet.sandbox.CameraControls mouse_pan -1)
  file(WRITE "${assets}/negative.cscene" "${bad}")
  string(JSON bad SET "${scene}" entities 0 components comet.scene.Camera main false)
  file(WRITE "${assets}/secondary.cscene" "${bad}")
  string(JSON bad SET "${scene}" entities 1 components comet.sandbox.SunOrientation azimuth_offset_degrees 181)
  file(WRITE "${assets}/angle.cscene" "${bad}")
  string(JSON bad SET "${scene}" entities 0 components comet.sandbox.SunOrientation "{}")
  file(WRITE "${assets}/duplicate.cscene" "${bad}")
endif()

execute_process(COMMAND "${ASSETC}" -a "${assets}" -r "${TEST_ROOT}/resources"
  -m "${TEST_ROOT}/metadata" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CLIENT}" "[${SCENARIO}]" WORKING_DIRECTORY "${TEST_ROOT}" COMMAND_ERROR_IS_FATAL ANY)
file(REMOVE_RECURSE "${TEST_ROOT}")
