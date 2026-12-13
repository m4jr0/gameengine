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

file(REMOVE_RECURSE "${import_root}")
