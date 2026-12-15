# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

file(MAKE_DIRECTORY "${TEST_ROOT}/ownership")

set(root "${TEST_ROOT}/ownership")

file(WRITE "${root}/item.prism" "namespace game; struct Item { property u32 id; }")

file(WRITE "${root}/inventory.prism"
  "namespace game; import game.Item; struct Inventory { property Item item; }")

set(output "${root}/inventory.generated.h")
set(args -i "${root}/inventory.prism" -I "${root}" -g cpp -o "${output}")

# Regenerate an existing output and switch dependency header policies.
run_prism(TRUE ${args})

file(READ "${output}" generated)

string(FIND "${generated}" "#include \"item.generated.h\"" found)

if(found EQUAL -1)
  message(FATAL_ERROR "Missing generated dependency header")
endif()

run_prism(TRUE ${args})

file(READ "${output}" regenerated)

if(NOT generated STREQUAL regenerated)
  message(FATAL_ERROR "Regeneration changed identical output")
endif()

run_prism(TRUE ${args} --public-headers)

file(READ "${output}" public_output)
string(FIND "${public_output}" "#include \"item.h\"" found)

if(found EQUAL -1)
  message(FATAL_ERROR "Missing public dependency header")
endif()

# Preserve handwritten files, even when their names resemble generated output.
set(handwritten "// Handwritten implementation\n")

file(WRITE "${output}" "${handwritten}")

run_prism(FALSE ${args})

require_diagnostic("refusing to overwrite non-generated output")

file(READ "${output}" current)

if(NOT current STREQUAL handwritten)
  message(FATAL_ERROR "Handwritten output was overwritten")
endif()

# Reject aliases even when the target contains a valid generation marker.
file(WRITE "${output}" "${generated}")

foreach(link_type IN ITEMS HARD SYMBOLIC)
  set(alias "${root}/alias.generated.h")

  if(link_type STREQUAL "SYMBOLIC")
    file(CREATE_LINK "${output}" "${alias}" SYMBOLIC RESULT link_status)
  else()
    file(CREATE_LINK "${output}" "${alias}" RESULT link_status)
  endif()

  if(link_status STREQUAL "0")
    run_prism(FALSE -i "${root}/inventory.prism" -I "${root}"
      -g cpp -o "${alias}")

    require_diagnostic("refusing to overwrite non-generated output")

    file(READ "${output}" current)

    if(NOT current STREQUAL generated)
      message(FATAL_ERROR "Aliased output was overwritten")
    endif()
  endif()

  file(REMOVE "${alias}")
endforeach()

file(REMOVE_RECURSE "${root}")
