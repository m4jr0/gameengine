# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

set(native_root "${TEST_ROOT}/native")
file(MAKE_DIRECTORY "${native_root}")

file(WRITE "${native_root}/native.prism" "namespace test; extern type Id;")
file(WRITE "${native_root}/use.prism" "import test.Id; struct Value { property Id id; }")
file(WRITE "${native_root}/cpp.toml" [=[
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

[native."test"]
include = "cstdint"

[native."test".types]
Id = "::std::uint64_t"
]=])

run_prism(FALSE -i "${native_root}/use.prism" -I "${native_root}" -g cpp -o "${native_root}/use.generated.h")
run_prism(TRUE -i "${native_root}/use.prism" -I "${native_root}" -g cpp -o "${native_root}/use.generated.h" --bindings "${native_root}/cpp.toml")

file(READ "${native_root}/use.generated.h" native_header)

if(NOT native_header MATCHES "::std::uint64_t id" OR native_header MATCHES "native.generated.h")
  message(FATAL_ERROR "Incorrect native binding")
endif()

file(WRITE "${native_root}/native.prism"
  "namespace test; extern type Id; extern const Id Invalid;")
file(WRITE "${native_root}/use.prism"
  "import test.Id; import test.Invalid; struct Value { property Id id = Invalid; }")

run_prism(FALSE -i "${native_root}/use.prism" -I "${native_root}" -g cpp -o "${native_root}/use.generated.h" --bindings "${native_root}/cpp.toml")

file(WRITE "${native_root}/game.toml" [=[
[native."test".constants]
Invalid = { name = "UINT64_MAX", include = "cstdint" }
]=])

run_prism(TRUE -i "${native_root}/use.prism" -I "${native_root}" -g cpp -o "${native_root}/use.generated.h" --bindings "${native_root}/cpp.toml" --bindings "${native_root}/game.toml")
run_prism(FALSE -i "${native_root}/use.prism" -I "${native_root}" -g cpp -o "${native_root}/use.generated.h" --bindings "${native_root}/cpp.toml" --bindings "${native_root}/game.toml" --bindings "${native_root}/game.toml")
require_diagnostic("invalid C++ binding extension")

file(READ "${native_root}/use.generated.h" native_header)

if(NOT native_header MATCHES "id[{]UINT64_MAX[}]")
  message(FATAL_ERROR "Incorrect native constant binding")
endif()

file(WRITE "${native_root}/use.prism"
  "import test.Invalid; struct Value { property u64 id = Invalid; }")

run_prism(FALSE -i "${native_root}/use.prism" -I "${native_root}")

file(REMOVE_RECURSE "${native_root}")
