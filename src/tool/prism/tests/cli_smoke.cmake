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
run_prism(TRUE -i "${valid}" -j 1)
run_prism(TRUE -i "${valid}" --jobs 4)
run_prism(FALSE -i "${valid}" -j 0)
run_prism(FALSE -i "${valid}" -j -1)
run_prism(FALSE -i "${valid}" -j abc)
run_prism(FALSE -i "${valid}" -j 2x)
run_prism(FALSE -i "${valid}" -j)
run_prism(FALSE -i "${valid}" -j 1 --jobs 2)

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


# Protect imported sources from direct and aliased output paths.
file(READ "${import_root}/position.prism" original_position)

run_prism(FALSE -i "${import_root}/transform.prism" -I "${import_root}"
  -g cpp -o "${import_root}/position.prism")
run_prism(FALSE -i "${import_root}/transform.prism" -I "${import_root}/."
  -g cpp -o "${import_root}/./position.prism")

foreach(link_type IN ITEMS HARD SYMBOLIC)
  set(alias "${import_root}/alias.generated.h")

  if(link_type STREQUAL "SYMBOLIC")
    file(CREATE_LINK "${import_root}/position.prism" "${alias}" SYMBOLIC RESULT link_status)
  else()
    file(CREATE_LINK "${import_root}/position.prism" "${alias}" RESULT link_status)
  endif()

  if(link_status STREQUAL "0")
    run_prism(FALSE -i "${import_root}/transform.prism" -I "${import_root}"
      -g cpp -o "${alias}")
  endif()

  file(REMOVE "${alias}")
endforeach()

file(READ "${import_root}/position.prism" current_position)

if(NOT original_position STREQUAL current_position)
  message(FATAL_ERROR "Imported source was overwritten")
endif()

# Compare generated output across worker counts using the same include guard.
foreach(jobs IN ITEMS 1 4 16)
  set(parallel_header "${import_root}/parallel.generated.h")

  run_prism(TRUE -i "${import_root}/transform.prism" -I "${import_root}"
    -j "${jobs}" -g cpp -o "${parallel_header}"
    --header-path "transform.generated.h")

  execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files
    "${import_root}/transform.generated.h" "${parallel_header}"
    RESULT_VARIABLE status)

  if(NOT status STREQUAL "0")
    message(FATAL_ERROR "Generated output differs with ${jobs} workers")
  endif()
endforeach()

# Validate only reachable modules, even when retaining their parsed units.
file(WRITE "${import_root}/unused.prism"
  "struct Unused { property unknown value; }")

foreach(jobs IN ITEMS 1 4)
  run_prism(TRUE -i "${import_root}/transform.prism" -I "${import_root}"
    -j "${jobs}")
  run_prism(FALSE -i "${import_root}/unused.prism" -I "${import_root}"
    -j "${jobs}")
endforeach()

file(REMOVE "${import_root}/unused.prism")

# Reject syntax errors in unused modules in declaration-only mode.
foreach(invalid_source IN ITEMS
    "struct Unused { property f32 value }"
    "struct Unused { property f32 value = Vec(1,)\; }"
    "extern type Unused { constructor(f32,)\; }"
    "import game.\; struct Unused {}")
  file(WRITE "${import_root}/unused.prism" "${invalid_source}")

  foreach(jobs IN ITEMS 1 4)
    run_prism(FALSE -i "${import_root}/transform.prism" -I "${import_root}"
      -j "${jobs}")
  endforeach()
endforeach()

file(REMOVE "${import_root}/unused.prism")

# Reject ambiguous declarations regardless of worker count.
file(WRITE "${import_root}/duplicate.prism"
  "namespace game.math; struct Position { property f32 x; }")
foreach(jobs IN ITEMS 1 4)
  run_prism(FALSE -i "${import_root}/transform.prism" -I "${import_root}"
    -j "${jobs}")
endforeach()

file(REMOVE "${import_root}/duplicate.prism")

# Reject duplicate names within a single indexed module as well.
file(WRITE "${import_root}/duplicate.prism"
  "namespace game.math; struct Other { property f32 x; } struct Other { property f32 y; }")
file(WRITE "${import_root}/use_duplicate.prism"
  "import game.math.Other; struct UseDuplicate { property Other value; }")

foreach(jobs IN ITEMS 1 4)
  run_prism(FALSE -i "${import_root}/use_duplicate.prism" -I "${import_root}"
    -j "${jobs}")
endforeach()

file(REMOVE "${import_root}/duplicate.prism" "${import_root}/use_duplicate.prism")

run_prism(FALSE -i "${import_root}/transform.prism")

file(WRITE "${import_root}/position.prism"
  "namespace game.math; import game.Transform; struct Position { property Transform transform; }")

foreach(jobs IN ITEMS 1 4)
  run_prism(FALSE -i "${import_root}/transform.prism" -I "${import_root}"
    -j "${jobs}")
endforeach()

file(REMOVE_RECURSE "${import_root}")

set(native_root "${CMAKE_CURRENT_BINARY_DIR}/prism-native-test")
file(MAKE_DIRECTORY "${native_root}")

file(WRITE "${native_root}/native.prism" "namespace test; extern type Id;")
file(WRITE "${native_root}/use.prism" "import test.Id; struct Value { property Id id; }")
file(WRITE "${native_root}/cpp.bindings" "include <cstdint>\nbool bool\ns8 ::std::int8_t\ns16 ::std::int16_t\ns32 ::std::int32_t\ns64 ::std::int64_t\nu8 ::std::uint8_t\nu16 ::std::uint16_t\nu32 ::std::uint32_t\nu64 ::std::uint64_t\nf32 float\nf64 double\nnative test.Id ::std::uint64_t \"cstdint\"\n")

run_prism(FALSE -i "${native_root}/use.prism" -I "${native_root}" -g cpp -o "${native_root}/use.generated.h")
run_prism(TRUE -i "${native_root}/use.prism" -I "${native_root}" -g cpp -o "${native_root}/use.generated.h" --bindings "${native_root}/cpp.bindings")

file(READ "${native_root}/use.generated.h" native_header)

if(NOT native_header MATCHES "::std::uint64_t id" OR native_header MATCHES "native.generated.h")
  message(FATAL_ERROR "Incorrect native binding")
endif()

file(WRITE "${native_root}/native.prism"
  "namespace test; extern type Id; extern const Id Invalid;")
file(WRITE "${native_root}/use.prism"
  "import test.Id; import test.Invalid; struct Value { property Id id = Invalid; }")

run_prism(FALSE -i "${native_root}/use.prism" -I "${native_root}" -g cpp -o "${native_root}/use.generated.h" --bindings "${native_root}/cpp.bindings")

file(APPEND "${native_root}/cpp.bindings" "constant test.Invalid UINT64_MAX \"cstdint\"\n")

run_prism(TRUE -i "${native_root}/use.prism" -I "${native_root}" -g cpp -o "${native_root}/use.generated.h" --bindings "${native_root}/cpp.bindings")

file(READ "${native_root}/use.generated.h" native_header)

if(NOT native_header MATCHES "id[{]UINT64_MAX[}]")
  message(FATAL_ERROR "Incorrect native constant binding")
endif()

file(WRITE "${native_root}/use.prism"
  "import test.Invalid; struct Value { property u64 id = Invalid; }")

run_prism(FALSE -i "${native_root}/use.prism" -I "${native_root}")

file(REMOVE_RECURSE "${native_root}")
