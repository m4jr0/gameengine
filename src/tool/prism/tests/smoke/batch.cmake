# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

set(root "${TEST_ROOT}/batch")

file(MAKE_DIRECTORY "${root}/sources" "${root}/single" "${root}/batch")

set(item "${root}/sources/item.prism")
set(inventory "${root}/sources/inventory.prism")
set(manifest "${root}/manifest.tsv")
set(item_output "${root}/batch/item.generated.h")
set(inventory_output "${root}/batch/inventory.generated.h")
set(rows "${item}\t${item_output}\titem.generated.h\n${inventory}\t${inventory_output}\tinventory.generated.h\n")
set(args --batch "${manifest}" -I "${root}/sources" -g cpp)

file(WRITE "${item}" "namespace game; struct Item { property u32 id; }")
file(WRITE "${inventory}" "namespace game; import game.Item; struct Inventory { property Item item; }")
file(WRITE "${manifest}" "${rows}")

# Compare batch output with individual invocations.
foreach(name IN ITEMS item inventory)
  run_prism(TRUE -i "${root}/sources/${name}.prism" -I "${root}/sources"
    -g cpp -o "${root}/single/${name}.generated.h")
endforeach()

run_prism(TRUE ${args} --jobs 4)

foreach(name IN ITEMS item inventory)
  file(SHA256 "${root}/single/${name}.generated.h" expected)
  file(SHA256 "${root}/batch/${name}.generated.h" actual)

  if(NOT actual STREQUAL expected)
    message(FATAL_ERROR "Batch output differs from single output: ${name}")
  endif()
endforeach()

# Each generator can select its own modules and destinations.
set(schemas "${root}/schemas.tsv")
set(schema_output "${root}/batch/item.schema.json")
file(WRITE "${schemas}" "${item}\t${schema_output}\titem.schema.json\r\n")

run_prism(TRUE ${args} -g schema --batch "${schemas}")
run_prism(TRUE -i "${item}" -g schema -o "${root}/single/item.schema.json")

file(SHA256 "${root}/single/item.schema.json" expected)
file(SHA256 "${schema_output}" actual)

if(NOT actual STREQUAL expected)
  message(FATAL_ERROR "Combined batch schema differs from single output")
endif()

run_prism(FALSE ${args} -g schema --batch "${manifest}")
run_prism(FALSE ${args} -g schema -o "${schema_output}")

# Allow for filesystems with coarse timestamp resolution.
file(TIMESTAMP "${item_output}" item_time UTC)
file(TIMESTAMP "${inventory_output}" inventory_time UTC)

execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 2)

file(APPEND "${item}" "\n// Comment-only change.\n")

run_prism(TRUE ${args})

file(TIMESTAMP "${item_output}" current_item_time UTC)
file(TIMESTAMP "${inventory_output}" current_inventory_time UTC)

if(NOT current_item_time STREQUAL item_time OR
    NOT current_inventory_time STREQUAL inventory_time)
  message(FATAL_ERROR "Unchanged batch output was rewritten")
endif()

# Change a shared definition without changing its consumer's generated text.
file(WRITE "${item}" "namespace game; struct Item { property u64 id; }")

run_prism(TRUE ${args})

file(READ "${item_output}" changed_item)
file(TIMESTAMP "${item_output}" current_item_time UTC)
file(TIMESTAMP "${inventory_output}" current_inventory_time UTC)

if(NOT changed_item MATCHES "uint64_t id" OR
    current_item_time STREQUAL item_time OR
    NOT current_inventory_time STREQUAL inventory_time)
  message(FATAL_ERROR "Incorrect shared definition regeneration")
endif()

# Recover a missing output.
file(SHA256 "${inventory_output}" expected)
file(REMOVE "${inventory_output}")

run_prism(TRUE ${args})

file(SHA256 "${inventory_output}" actual)

if(NOT actual STREQUAL expected)
  message(FATAL_ERROR "Recovered output differs")
endif()

# Reject semantic failures before writing any requested output.
file(WRITE "${item}" "namespace game; struct Item { property u32 id; }")
file(WRITE "${inventory}" "namespace game; struct Inventory { property unknown item; }")

run_prism(FALSE ${args})

file(READ "${item_output}" actual_item)

if(NOT actual_item STREQUAL changed_item)
  message(FATAL_ERROR "Semantic failure modified an earlier output")
endif()

file(SHA256 "${inventory_output}" actual)

if(NOT actual STREQUAL expected)
  message(FATAL_ERROR "Semantic failure modified the invalid module output")
endif()

file(WRITE "${inventory}" "namespace game; import game.Item; struct Inventory { property Item item; }")

# Reject malformed manifests and duplicate output paths.
foreach(invalid IN ITEMS "" "missing fields" "${rows}${rows}"
    "\t${item_output}\titem.generated.h"
    "${item}\t\titem.generated.h"
    "${item}\t${item_output}\t"
    "${item}\t${item_output}\titem.generated.h\textra")
  file(WRITE "${manifest}" "${invalid}")
  run_prism(FALSE ${args})
endforeach()

file(WRITE "${manifest}" "${rows}")

run_prism(FALSE ${args} -i "${item}")
run_prism(FALSE ${args} -o "${item_output}")
run_prism(FALSE ${args} --header-path item.generated.h)

# Protect handwritten outputs before generating any requested module.
file(WRITE "${inventory_output}" "// Handwritten\n")

run_prism(FALSE ${args})

require_diagnostic("refusing to overwrite non-generated output")

file(READ "${item_output}" actual_item)
file(READ "${inventory_output}" actual_inventory)

if(NOT actual_item STREQUAL changed_item OR
    NOT actual_inventory STREQUAL "// Handwritten\n")
  message(FATAL_ERROR "Ownership failure modified an output")
endif()

file(REMOVE_RECURSE "${root}")
