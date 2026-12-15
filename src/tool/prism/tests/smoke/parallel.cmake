# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

# Verify cross-file imports without duplicating declarations.
file(MAKE_DIRECTORY "${TEST_ROOT}/imports")
set(import_root "${TEST_ROOT}/imports")

file(WRITE "${import_root}/position.prism"
  "namespace game.math; struct Position { property f32 x; }")

file(WRITE "${import_root}/transform.prism"
  "namespace game; import game.math.Position; struct Transform { property Position position; }")

foreach(i RANGE 0 31)
  file(WRITE "${import_root}/module_${i}.prism"
    "namespace game; struct Module${i} { property u32 id; }")
endforeach()

run_prism(TRUE -i "${import_root}/transform.prism" -I "${import_root}"
  -j 1 -g cpp -o "${import_root}/transform.generated.h"
  --header-path "transform.generated.h")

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

file(REMOVE_RECURSE "${import_root}")
