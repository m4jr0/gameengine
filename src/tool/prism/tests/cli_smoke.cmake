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

set(generated "${TEST_ROOT}/generated.h")

run_prism(TRUE -i "${valid}" --generator cpp --output "${generated}"
  --header-path "test/generated.h")

file(READ "${generated}" generated_text)

if(NOT generated_text MATCHES "#ifndef TEST_GENERATED_H_")
  message(FATAL_ERROR "Missing path-based include guard")
endif()

if(NOT generated_text MATCHES "float value")
  message(FATAL_ERROR "Missing generated property")
endif()

run_prism(FALSE -i "${valid}" --generator cpp)
run_prism(FALSE -i "${valid}" --output "${generated}")
run_prism(FALSE -i "${valid}" --generator unknown --output "${generated}")
run_prism(FALSE -i "${valid}" --generator cpp --output "${valid}")
run_prism(FALSE -i "${invalid}" --generator cpp --output "${generated}")

file(REMOVE_RECURSE "${TEST_ROOT}")

# Verify cross-file imports without duplicating declarations.
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/prism-import-test")
set(import_root "${CMAKE_CURRENT_BINARY_DIR}/prism-import-test")
file(WRITE "${import_root}/position.prism"
  "namespace game.math; struct Position { property f32 x; }")
file(WRITE "${import_root}/transform.prism"
  "namespace game; import game.math.Position; struct Transform { property Position position; }")
run_prism(TRUE -i "${import_root}/transform.prism" -I "${import_root}"
  -g cpp -o "${import_root}/transform.generated.h")
file(READ "${import_root}/transform.generated.h" imported_header)
if(NOT imported_header MATCHES "::game::math::Position position" OR
   NOT imported_header MATCHES "position.generated.h" OR
   imported_header MATCHES "struct Position")
  message(FATAL_ERROR "Incorrect imported declaration generation")
endif()
run_prism(FALSE -i "${import_root}/transform.prism")
file(WRITE "${import_root}/position.prism"
  "namespace game.math; import game.Transform; struct Position { property Transform transform; }")
run_prism(FALSE -i "${import_root}/transform.prism" -I "${import_root}")
file(REMOVE_RECURSE "${import_root}")
