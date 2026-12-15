# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

function(run_prism expect_success)
  execute_process(COMMAND "${PRISMC}" ${ARGN}
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors
    TIMEOUT 30)

  if(NOT status MATCHES "^[0-9]+$")
    message(FATAL_ERROR "prismc did not exit normally: ${status}\n${errors}")
  endif()

  if(expect_success AND NOT status STREQUAL "0")
    message(FATAL_ERROR "prismc failed: ${status}\n${output}\n${errors}")
  endif()

  if(NOT expect_success AND status STREQUAL "0")
    message(FATAL_ERROR "prismc unexpectedly succeeded: ${ARGN}")
  endif()

  set(prism_errors "${errors}" PARENT_SCOPE)
endfunction()

function(require_diagnostic expected)
  string(FIND "${prism_errors}" "${expected}" found)

  if(found EQUAL -1)
    message(FATAL_ERROR "Missing diagnostic: ${expected}\n${prism_errors}")
  endif()
endfunction()
