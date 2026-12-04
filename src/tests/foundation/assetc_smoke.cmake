# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

cmake_minimum_required(VERSION 3.21)

function(run_assetc expect_success)
  execute_process(
    COMMAND "${ASSETC}" ${ARGN}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors
    TIMEOUT 60
  )
  if(expect_success AND NOT result STREQUAL "0")
    message(FATAL_ERROR "assetc failed (${result}):\n${output}\n${errors}")
  elseif(NOT expect_success AND NOT result STREQUAL "1")
    message(FATAL_ERROR "Expected assetc to exit with 1; got ${result}:\n${output}\n${errors}")
  endif()
endfunction()

file(MAKE_DIRECTORY "${TEST_ROOT}")
string(RANDOM LENGTH 12 ALPHABET "0123456789abcdef" test_id)
set(test_dir "${TEST_ROOT}/run-${test_id}")
set(assets "${test_dir}/input assets")
set(resources "${test_dir}/resources")
set(metadata "${test_dir}/asset metadata")
set(asset_args --assets "${assets}" --resources "${resources}" --metadata "${metadata}")

file(MAKE_DIRECTORY "${assets}/shaders")
file(WRITE "${assets}/shaders/smoke.vk.vert" [=[
#version 450
void main() { gl_Position = vec4(0.0); }
]=])

run_assetc(TRUE ${asset_args})
file(GLOB compiled "${resources}/*")
list(LENGTH compiled resource_count)
if(NOT resource_count EQUAL 1)
  message(FATAL_ERROR "Expected one compiled shader module, got ${resource_count}")
endif()
set(shader_meta "${metadata}/shaders/smoke.vk.vert.meta")
file(READ "${shader_meta}" original_metadata)
file(GLOB_RECURSE source_metadata "${assets}/*.meta")
if(source_metadata)
  message(FATAL_ERROR "Generated metadata leaked into assets: ${source_metadata}")
endif()

run_assetc(TRUE ${asset_args})
file(READ "${shader_meta}" refreshed_metadata)
if(NOT original_metadata STREQUAL refreshed_metadata)
  message(FATAL_ERROR "Unchanged asset was exported again")
endif()

file(REMOVE "${compiled}")
run_assetc(TRUE ${asset_args})
if(NOT EXISTS "${compiled}")
  message(FATAL_ERROR "Missing resource was not regenerated")
endif()

run_assetc(FALSE --assets "${assets}" --resources "${assets}/invalid-output")
file(WRITE "${assets}/shaders/bad.cshader" "not JSON")
run_assetc(FALSE ${asset_args})
file(REMOVE_RECURSE "${test_dir}")
