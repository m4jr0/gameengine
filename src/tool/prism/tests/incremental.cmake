# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

cmake_minimum_required(VERSION 3.21)

file(REMOVE_RECURSE "${TEST_ROOT}")

set(source "${TEST_ROOT}/source")
set(build "${TEST_ROOT}/build")

file(MAKE_DIRECTORY "${source}/definitions" "${source}/imports")

function(run_command)
  execute_process(COMMAND ${ARGN}
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors
    TIMEOUT 60)

  if(NOT status STREQUAL "0")
    message(FATAL_ERROR "Command failed: ${ARGN}\n${output}\n${errors}")
  endif()
endfunction()

function(build_fixture)
  run_command("${CMAKE_COMMAND}" --build "${build}" --target fixture_prism_generated)
endfunction()

function(wait_for_timestamp)
  run_command("${CMAKE_COMMAND}" -E sleep 2)
endfunction()

function(require_timestamp path expected)
  file(TIMESTAMP "${path}" actual UTC)

  if(NOT actual STREQUAL expected)
    message(FATAL_ERROR "Unexpected timestamp change: ${path}")
  endif()
endfunction()

function(require_regeneration)
  file(TIMESTAMP "${stamp}" current UTC)

  if(current STREQUAL "" OR current STREQUAL stamp_time)
    message(FATAL_ERROR "Prism generation did not run")
  endif()

  set(stamp_time "${current}" PARENT_SCOPE)
endfunction()

# Reuse the already built compiler; do not build a second Comet instance.
file(WRITE "${source}/CMakeLists.txt" [=[
cmake_minimum_required(VERSION 3.21)
project(PrismIncrementalFixture LANGUAGES CXX)
add_executable(prismc IMPORTED GLOBAL)
set_target_properties(prismc PROPERTIES IMPORTED_LOCATION "${PRISMC}")
add_library(prism_cli_driver INTERFACE)
add_library(fixture STATIC dummy.cc)
include("${PRISM_CMAKE}")
comet_generate_prism(TARGET fixture PUBLIC_HEADERS
  SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/definitions"
  IMPORT_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/imports"
  BINDINGS "${CMAKE_CURRENT_SOURCE_DIR}/game.toml")
]=])

file(WRITE "${source}/dummy.cc" "void fixture() {}\n")

set(definition "${source}/definitions/item.prism")
set(import "${source}/imports/native.prism")
set(binding "${source}/game.toml")

file(WRITE "${definition}"
  "namespace fixture; import fixture.Id; struct Item { property Id id; }")

file(WRITE "${import}" "namespace fixture; extern type Id;")

file(WRITE "${binding}" [=[
[native."fixture"]
include = "cstdint"
[native."fixture".types]
Id = "::std::uint32_t"
]=])

run_command("${CMAKE_COMMAND}" -S "${source}" -B "${build}" -G Ninja
  "-DCMAKE_MAKE_PROGRAM=${NINJA}" "-DCMAKE_CXX_COMPILER=${CXX}"
  "-DCMAKE_BUILD_TYPE=Debug" "-DPRISMC=${PRISMC}" "-DPRISM_CMAKE=${PRISM_CMAKE}")

build_fixture()

set(generated "${build}/generated/prism/fixture/config-Debug")
set(stamp "${generated}/generation.stamp")
set(header "${generated}/item.generated.h")
set(wrapper "${generated}/item.h")

foreach(path IN ITEMS "${stamp}" "${header}" "${wrapper}")
  if(NOT EXISTS "${path}")
    message(FATAL_ERROR "Missing fixture output: ${path}")
  endif()
endforeach()

file(TIMESTAMP "${stamp}" stamp_time UTC)
file(TIMESTAMP "${header}" header_time UTC)
file(TIMESTAMP "${wrapper}" wrapper_time UTC)

# A no-op build must not run Prism.
wait_for_timestamp()
build_fixture()
require_timestamp("${stamp}" "${stamp_time}")

# Comment-only changes to a used import and binding must trigger generation.
file(APPEND "${import}" "\n// Comment-only change.\n")
build_fixture()
require_regeneration()
require_timestamp("${header}" "${header_time}")
require_timestamp("${wrapper}" "${wrapper_time}")

wait_for_timestamp()
file(APPEND "${binding}" "\n# Comment-only change.\n")
build_fixture()
require_regeneration()
require_timestamp("${header}" "${header_time}")
require_timestamp("${wrapper}" "${wrapper_time}")

# A binding change must affect the generated C++ type.
wait_for_timestamp()
file(READ "${binding}" content)
string(REPLACE "uint32_t" "uint64_t" content "${content}")
file(WRITE "${binding}" "${content}")
build_fixture()
require_regeneration()
file(READ "${header}" content)

if(NOT content MATCHES "::std::uint64_t id")
  message(FATAL_ERROR "Binding change did not reach generated output")
endif()

file(TIMESTAMP "${header}" header_time UTC)

# Adding and removing an unused import must invalidate the dependency inventory.
set(extra "${source}/imports/extra.prism")
wait_for_timestamp()
file(WRITE "${extra}" "namespace fixture; struct Extra { property bool value; }")
build_fixture()
require_regeneration()
require_timestamp("${header}" "${header_time}")

wait_for_timestamp()
file(REMOVE "${extra}")
build_fixture()
require_regeneration()
require_timestamp("${header}" "${header_time}")

# Recover a missing byproduct with identical content.
file(SHA256 "${header}" expected)
file(REMOVE "${header}")
build_fixture()
file(SHA256 "${header}" actual)

if(NOT actual STREQUAL expected)
  message(FATAL_ERROR "Recovered header differs")
endif()

# Remove obsolete generated headers and wrappers, but preserve handwritten files.
set(extra "${source}/definitions/extra.prism")
file(WRITE "${extra}" "namespace fixture; struct Extra { property bool value; }")
build_fixture()

if(NOT EXISTS "${generated}/extra.generated.h" OR NOT EXISTS "${generated}/extra.h")
  message(FATAL_ERROR "Added definition was not generated")
endif()

file(WRITE "${generated}/handwritten.h" "// Handwritten\n")
file(REMOVE "${extra}")
build_fixture()

if(EXISTS "${generated}/extra.generated.h" OR EXISTS "${generated}/extra.h"
    OR NOT EXISTS "${generated}/handwritten.h")
  message(FATAL_ERROR "Incorrect obsolete output cleanup")
endif()

file(TIMESTAMP "${stamp}" stamp_time UTC)
wait_for_timestamp()
build_fixture()
require_timestamp("${stamp}" "${stamp_time}")

file(REMOVE_RECURSE "${TEST_ROOT}")
