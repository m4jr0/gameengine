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

  if (expect_success AND NOT result STREQUAL "0")
    message(FATAL_ERROR "assetc failed (${result}):\n${output}\n${errors}")
  elseif (NOT expect_success AND NOT result STREQUAL "1")
    message(FATAL_ERROR "expected assetc to exit with 1, got ${result}:\n${output}\n${errors}")
  endif ()

endfunction()

run_assetc(TRUE --help)
run_assetc(TRUE -h)
run_assetc(FALSE --unknown)
run_assetc(FALSE --assets)
run_assetc(FALSE --resources)
run_assetc(FALSE --force=true)
run_assetc(FALSE --force --force)
run_assetc(FALSE --assets=)
run_assetc(FALSE -a)
run_assetc(FALSE -hf)
run_assetc(FALSE -f=yes)
run_assetc(FALSE -f --force)

file(MAKE_DIRECTORY "${TEST_ROOT}")
string(RANDOM LENGTH 12 ALPHABET "0123456789abcdef" test_id)

set(test_dir "${TEST_ROOT}/run-${test_id}")
set(assets "${test_dir}/input assets")
set(resources "${test_dir}/resources")
set(metadata "${test_dir}/asset metadata")
set(asset_args --assets "${assets}" --resources "${resources}" --metadata "${metadata}")

file(MAKE_DIRECTORY "${assets}/shaders")
file(WRITE "${assets}/shaders/smoke.vk.vert" [=[
#version 460
void main() { gl_Position = vec4(0.0); }
]=])

run_assetc(TRUE ${asset_args})

file(GLOB compiled "${resources}/*")
list(LENGTH compiled resource_count)

if (NOT resource_count EQUAL 1)
  message(FATAL_ERROR "expected one compiled shader module, got ${resource_count}")
endif ()

set(shader_meta "${metadata}/shaders/smoke.vk.vert.meta")
file(READ "${shader_meta}" original_metadata)
file(GLOB_RECURSE source_metadata "${assets}/*.meta")

if (source_metadata)
  message(FATAL_ERROR "generated metadata leaked into assets: ${source_metadata}")
endif ()

run_assetc(TRUE ${asset_args})

file(READ "${shader_meta}" refreshed_metadata)

if (NOT original_metadata STREQUAL refreshed_metadata)
  message(FATAL_ERROR "unchanged asset was exported again")
endif ()

file(REMOVE "${compiled}")

run_assetc(TRUE ${asset_args})

if (NOT EXISTS "${compiled}")
  message(FATAL_ERROR "missing resource was not regenerated")
endif ()

run_assetc(FALSE --assets "${assets}" --resources "${assets}/invalid-output")

run_assetc(FALSE --assets "${assets}"
    --resources "${assets}/shaders/../invalid-output")

run_assetc(FALSE --assets "${assets}" --resources "${resources}"
    --metadata "${resources}/nested")

run_assetc(FALSE --assets "${assets}" --resources "${resources}/nested"
    --metadata "${resources}")

if (EXISTS "${assets}/invalid-output" OR EXISTS "${resources}/nested")
  message(FATAL_ERROR "created an output directory before validating its path")
endif ()

file(WRITE "${assets}/shaders/bad.cshader" "not JSON")

run_assetc(FALSE ${asset_args})

file(REMOVE_RECURSE "${test_dir}")
