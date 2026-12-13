# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

set(native_root "${TEST_ROOT}/native")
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
