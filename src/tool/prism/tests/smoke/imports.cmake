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

run_prism(TRUE -i "${import_root}/transform.prism" -I "${import_root}"
  -g cpp -o "${import_root}/transform.generated.h")

file(READ "${import_root}/transform.generated.h" imported_header)

if(NOT imported_header MATCHES "::game::math::Position position" OR
   NOT imported_header MATCHES "position.generated.h" OR
   imported_header MATCHES "struct Position")
  message(FATAL_ERROR "Incorrect imported declaration generation")
endif()


# Validate only reachable modules, during full semantic analysis.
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
  require_diagnostic("duplicate declaration 'game.math.Position'")
  run_prism(FALSE -i "${import_root}/position.prism" -I "${import_root}"
    -j "${jobs}")
  require_diagnostic("duplicate declaration 'game.math.Position'")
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
  require_diagnostic("duplicate declaration 'game.math.Other'")
endforeach()

file(REMOVE "${import_root}/duplicate.prism" "${import_root}/use_duplicate.prism")

run_prism(FALSE -i "${import_root}/transform.prism")
require_diagnostic("unresolved import")

file(WRITE "${import_root}/position.prism"
  "namespace game.math; import game.Transform; struct Position { property Transform transform; }")

foreach(jobs IN ITEMS 1 4)
  run_prism(FALSE -i "${import_root}/transform.prism" -I "${import_root}"
    -j "${jobs}")
  require_diagnostic("circular import")
endforeach()

file(REMOVE_RECURSE "${import_root}")

