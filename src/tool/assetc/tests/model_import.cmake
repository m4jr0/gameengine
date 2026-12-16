# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

cmake_minimum_required(VERSION 3.21)

string(RANDOM LENGTH 12 ALPHABET "0123456789abcdef" test_id)
set(test_dir "${TEST_ROOT}/run-${test_id}")
file(MAKE_DIRECTORY "${test_dir}/assets")
file(COPY "${FIXTURES}/hierarchy.gltf" "${FIXTURES}/rig_without_clips.gltf"
     DESTINATION "${test_dir}/assets")

function(run_checked executable)
  execute_process(
    COMMAND "${executable}" ${ARGN}
    WORKING_DIRECTORY "${test_dir}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors
    TIMEOUT 45
  )
  if(NOT result STREQUAL "0")
    message(FATAL_ERROR "${executable} failed (${result}):\n${output}\n${errors}\n"
                        "Fixtures and outputs retained in ${test_dir}")
  endif()
  message(STATUS "${output}")
endfunction()

run_checked("${ASSETC}" --assets "${test_dir}/assets"
            --resources "${test_dir}/resources"
            --metadata "${test_dir}/metadata")
run_checked("${IMPORT_TEST}")
if(DEFINED FACTORY_TEST AND NOT FACTORY_TEST STREQUAL "")
  run_checked("${FACTORY_TEST}")
endif()
file(REMOVE_RECURSE "${test_dir}")
