# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

cmake_minimum_required(VERSION 3.21)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(Prism VERSION 0.1.0 LANGUAGES CXX)
  include(CTest)
endif()

set(PRISM_COMPILER_SOURCES
  "${CMAKE_CURRENT_SOURCE_DIR}/src/compiler.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/lexer.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/literal.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/parser.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/property_constraints.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/property_relationships.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/semantic_analyzer.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/generator/cpp/cpp_bindings.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/generator/cpp/cpp_generator.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/generator/cpp/cpp_handlers.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/generator/cpp/cpp_model_validation.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/generator/cpp/cpp_names.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/generator/cpp/cpp_validators.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/generator/cpp/cpp_writer.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/generator/generator_registry.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/generator/schema_generator.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/semantic/condition_index.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/semantic/symbol_table.cc"
)

set(PRISM_COMPILER_HEADERS
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/generator/generator_registry.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/generator/schema_generator.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/generator/cpp/cpp_bindings.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/generator/cpp/cpp_generator.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/semantic/symbol.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/semantic/symbol_table.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/semantic/condition.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/semantic/constraint_message.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/semantic/property_authoring.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/semantic/model.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/semantic/type.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/generator/generator.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/compiler.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/frontend/ast.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/frontend/diagnostic.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/frontend/lexer.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/frontend/parser.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/frontend/semantic_analyzer.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/frontend/source_location.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/frontend/token.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/literal.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/numeric_constants.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/property_constraints.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/property_relationships.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/semantic_diagnostic.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/spelling.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/generator/cpp/cpp_binding_utils.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/generator/cpp/cpp_handlers.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/generator/cpp/cpp_model_validation.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/generator/cpp/cpp_names.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/generator/cpp/cpp_validators.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/generator/cpp/cpp_writer.h"
)

add_library(prism_compiler STATIC ${PRISM_COMPILER_SOURCES} ${PRISM_COMPILER_HEADERS})

target_include_directories(prism_compiler PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/include")

target_compile_features(prism_compiler PUBLIC cxx_std_20)

find_package(tomlplusplus CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

add_library(prism_schema STATIC
  "${CMAKE_CURRENT_SOURCE_DIR}/support/prism/validation.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/semantic/type.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/schema/registry.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/schema/value.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/schema/value.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/schema/json.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/semantic/constraints.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/semantic/type_reference.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/schema/constraints.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/schema/decode.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/schema/decode.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/schema/registry.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/ascii.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/concatenate.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/semantic/property_relation.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/prism/schema/format.h")
target_include_directories(prism_schema PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/support")
target_compile_features(prism_schema PUBLIC cxx_std_20)
target_link_libraries(prism_schema PRIVATE nlohmann_json::nlohmann_json)
set_target_properties(prism_schema PROPERTIES CXX_EXTENSIONS OFF)

target_link_libraries(prism_compiler PUBLIC prism_schema PRIVATE
  tomlplusplus::tomlplusplus nlohmann_json::nlohmann_json)

set_target_properties(prism_compiler PROPERTIES CXX_EXTENSIONS OFF)

target_precompile_headers(prism_compiler PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/src/prism_pch.h")

add_library(prism_cli_driver STATIC
  "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/driver.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/driver.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/options.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/options.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/file_io.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/file_io.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/module_resolver.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/module_resolver.cc")

find_package(Threads REQUIRED)
target_precompile_headers(prism_cli_driver PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/prism_pch.h")
target_link_libraries(prism_cli_driver PUBLIC prism_compiler Threads::Threads)
target_include_directories(prism_cli_driver PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
add_executable(prismc "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cc")
target_link_libraries(prismc PRIVATE prism_cli_driver)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set(PRISM_TESTS_ENABLED ${BUILD_TESTING})
else()
  set(PRISM_TESTS_ENABLED ${COMET_BUILD_TESTS})
endif()

if(PRISM_TESTS_ENABLED)
  if(NOT TARGET Catch2::Catch2WithMain)
    find_package(Catch2 3 CONFIG REQUIRED)
  endif()

  add_executable(prism_tests
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/schema_tests.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/value_tests.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/compiler_tests.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/frontend_tests.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/generator_tests.cc")

  target_link_libraries(prism_tests PRIVATE prism_compiler Catch2::Catch2WithMain nlohmann_json::nlohmann_json)

  add_test(NAME prism_compiler COMMAND prism_tests)
  add_test(NAME prism_cli COMMAND "${CMAKE_COMMAND}"
    "-DPRISMC=$<TARGET_FILE:prismc>"
    "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/smoke-$<CONFIG>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_smoke.cmake")
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/Prism.cmake")
prism_get_cpp_marker(prism_cpp_marker)
target_compile_definitions(prism_compiler PRIVATE PRISM_CPP_MARKER="${prism_cpp_marker}")

# Compile generated code against the real Comet headers in embedded builds.
if(PRISM_TESTS_ENABLED AND DEFINED COMET_CORE_TARGET)
  set(value_schema "${CMAKE_CURRENT_BINARY_DIR}/values-$<CONFIG>.schema.json")
  add_custom_command(OUTPUT "${value_schema}"
    COMMAND prismc -i "${CMAKE_CURRENT_SOURCE_DIR}/tests/value_fixture.prism"
      -g schema -o "${value_schema}"
    DEPENDS prismc "${CMAKE_CURRENT_SOURCE_DIR}/tests/value_fixture.prism"
    VERBATIM)
  add_executable(prism_generated_tests
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/generation_tests.cc"
    "${value_schema}")
  target_compile_definitions(prism_generated_tests PRIVATE
    PRISM_VALUE_SCHEMA_PATH="${value_schema}")

  comet_generate_prism(TARGET prism_generated_tests PUBLIC_HEADERS
    SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/tests")

  target_include_directories(prism_generated_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests")
  target_link_libraries(prism_generated_tests PRIVATE prism_schema ${COMET_CORE_TARGET} ${COMET_DATA_TARGET} Catch2::Catch2WithMain)
  comet_configure_target(prism_generated_tests)

  add_test(NAME prism_generated_cpp COMMAND prism_generated_tests)

  # Exercise the actual generation rules with an isolated Ninja fixture.
  if(CMAKE_GENERATOR STREQUAL "Ninja")
    add_test(NAME prism_incremental COMMAND "${CMAKE_COMMAND}"
      "-DPRISMC=$<TARGET_FILE:prismc>"
      "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/incremental-$<CONFIG>"
      "-DPRISM_CMAKE=${CMAKE_CURRENT_SOURCE_DIR}/cmake/Prism.cmake"
      "-DNINJA=${CMAKE_MAKE_PROGRAM}"
      "-DCXX=${CMAKE_CXX_COMPILER}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/incremental.cmake")
  endif()
endif()
