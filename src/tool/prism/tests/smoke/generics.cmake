# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

set(root "${TEST_ROOT}/generics")

file(MAKE_DIRECTORY "${root}/native" "${root}/game")

file(WRITE "${root}/native/containers.prism"
  "namespace native; extern type Array<T>; extern type Map<K, V>;")

file(WRITE "${root}/game/item.prism"
  "namespace game; struct Item { property u32 id; }")

file(WRITE "${root}/game/inventory.prism" [=[
namespace game;
import native.Array;
import native.Map;
import game.Item;
struct Inventory {
  property Map<u32, Array<Item>> items;
}
]=])

file(WRITE "${root}/cpp.toml" [=[
target = "cpp"

[primitives]
include = "<cstdint>"

[primitives.types]
bool = "bool"
s8 = "::std::int8_t"
s16 = "::std::int16_t"
s32 = "::std::int32_t"
s64 = "::std::int64_t"
u8 = "::std::uint8_t"
u16 = "::std::uint16_t"
u32 = "::std::uint32_t"
u64 = "::std::uint64_t"
f32 = "float"
f64 = "double"

[native."native"]
include = "vector"

[native."native".types]
Array = "::std::vector"
Map = { name = "::std::map", include = "map" }
]=])

set(args -i "${root}/game/inventory.prism" -I "${root}/game"
  -I "${root}/native" -g cpp --bindings "${root}/cpp.toml"
  --header-path inventory.generated.h)

run_prism(TRUE ${args} -j 1 -o "${root}/baseline.h")

file(READ "${root}/baseline.h" baseline)

foreach(expected IN ITEMS
    "#include \"item.generated.h\""
    "#include \"vector\""
    "#include \"map\""
    "::std::map<::std::uint32_t, ::std::vector<::game::Item>> items{}")
  string(FIND "${baseline}" "${expected}" found)

  if(found EQUAL -1)
    message(FATAL_ERROR "Missing generated text: ${expected}")
  endif()
endforeach()

if(baseline MATCHES "containers.generated.h")
  message(FATAL_ERROR "Native generic declarations must not generate dependencies")
endif()

foreach(jobs IN ITEMS 4 16)
  run_prism(TRUE ${args} -j ${jobs} -o "${root}/parallel.h")
  file(READ "${root}/parallel.h" generated)

  if(NOT generated STREQUAL baseline)
    message(FATAL_ERROR "Generic generation differs with ${jobs} jobs")
  endif()
endforeach()

foreach(type IN ITEMS "Array" "Array<u32, f32>" "Array<Array>")
  file(WRITE "${root}/game/inventory.prism"
    "import native.Array; struct Inventory { property ${type} items; }")
  run_prism(FALSE ${args} -j 4 -o "${root}/invalid.h")
  require_diagnostic("incorrect number of type arguments")
endforeach()

file(WRITE "${root}/game/inventory.prism"
  "import native.Array; struct Inventory { property Array<Missing> items; }")

run_prism(FALSE ${args} -j 4 -o "${root}/invalid.h")
require_diagnostic("unknown type")

file(WRITE "${root}/game/inventory.prism"
  "import native.Array; struct Inventory { property Array<u32> items; }")

run_prism(FALSE -i "${root}/game/inventory.prism" -I "${root}/game"
  -I "${root}/native" -g cpp -o "${root}/invalid.h")

require_diagnostic("missing native C++ binding: native.Array")

file(WRITE "${root}/native/duplicate.prism"
  "namespace native; extern type Array<T>;")

run_prism(FALSE ${args} -j 4 -o "${root}/invalid.h")
require_diagnostic("duplicate declaration 'native.Array'")

file(REMOVE_RECURSE "${root}")
