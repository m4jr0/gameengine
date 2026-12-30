# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

file(MAKE_DIRECTORY "${TEST_ROOT}")

set(valid "${TEST_ROOT}/valid.prism")
set(invalid "${TEST_ROOT}/invalid.prism")

file(WRITE "${valid}" "struct Valid { property f32 value; }")
file(WRITE "${invalid}" "struct Invalid { property unknown value; }")

run_prism(TRUE --help)
run_prism(TRUE -h)
run_prism(TRUE --input "${valid}")

run_prism(FALSE)
run_prism(FALSE -i "${valid}" --unknown)
run_prism(FALSE -i "${valid}" --unknown value)
run_prism(FALSE -i "${valid}" --input "${valid}")
run_prism(FALSE -i "${valid}" --help)
run_prism(FALSE --help -i "${valid}")
run_prism(FALSE -i "${valid}" --public-headers --public-headers)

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

# Output options can precede the first -g. Aliases name the same option.
run_prism(TRUE -i "${valid}" -o "${generated}" -g cpp)
run_prism(FALSE -i "${valid}" -g cpp -o "${generated}" --output "${generated}")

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

# A later group cannot reuse a destination or inherit a missing output.
set(first "${TEST_ROOT}/first.generated.h")

run_prism(FALSE -i "${valid}" -g cpp -o "${first}" -g schema)
run_prism(FALSE -i "${valid}" -g cpp -o "${first}" -g schema -o "${first}")
run_prism(FALSE -i "${valid}" -g cpp -o "${first}" -g schema -o "${invalid}")
require_diagnostic("refusing to overwrite non-generated output")

if(EXISTS "${first}")
  message(FATAL_ERROR "Invalid second generator modified the first output")
endif()

# Check count before opening files and byte budget before parsing bindings.
set(many_bindings "")

foreach(i RANGE 1 257)
  list(APPEND many_bindings --bindings x)
endforeach()

run_prism(FALSE -i "${valid}" -g cpp -o "${first}" ${many_bindings})
require_diagnostic("too many binding files")

set(large "${TEST_ROOT}/large.toml")
string(REPEAT " " 1048576 block)
file(WRITE "${large}" "#")

foreach(i RANGE 1 16)
  file(APPEND "${large}" "${block}")
endforeach()
unset(block)

run_prism(FALSE -i "${valid}" -g cpp -o "${first}" --bindings "${large}")
require_diagnostic("file exceeds remaining byte limit")

file(REMOVE "${large}")
