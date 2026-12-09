# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

cmake_minimum_required(VERSION 3.21)
file(MAKE_DIRECTORY "${TEST_ROOT}")
set(valid "${TEST_ROOT}/valid.prism")
set(invalid "${TEST_ROOT}/invalid.prism")
file(WRITE "${valid}" "struct Valid { property f32 value; }")
file(WRITE "${invalid}" "struct Invalid { property unknown value; }")

function(run_prism expect_success)
  execute_process(COMMAND "${PRISMC}" ${ARGN}
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors)
  if(expect_success AND NOT status STREQUAL "0")
    message(FATAL_ERROR "prismc failed: ${status}\n${output}\n${errors}")
  endif()
  if(NOT expect_success AND status STREQUAL "0")
    message(FATAL_ERROR "prismc unexpectedly succeeded: ${ARGN}")
  endif()
endfunction()

run_prism(TRUE --help)
run_prism(TRUE -h)
run_prism(TRUE --input "${valid}")
run_prism(FALSE)
run_prism(FALSE -i "${valid}" --unknown)
run_prism(TRUE -i "${valid}")
run_prism(FALSE -i "${invalid}")
run_prism(FALSE --unknown)
run_prism(FALSE -i)
run_prism(FALSE -i "${TEST_ROOT}/missing.prism")
file(REMOVE_RECURSE "${TEST_ROOT}")
