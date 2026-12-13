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



