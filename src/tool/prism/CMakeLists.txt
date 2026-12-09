cmake_minimum_required(VERSION 3.21)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(Prism VERSION 0.1.0 LANGUAGES CXX)
  include(CTest)
endif()

set(PRISM_COMPILER_SOURCES
  "${CMAKE_CURRENT_SOURCE_DIR}/src/compiler.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/lexer.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/parser.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/semantic_analyzer.cc"
)

add_library(prism_compiler STATIC ${PRISM_COMPILER_SOURCES})
target_include_directories(prism_compiler PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(prism_compiler PUBLIC cxx_std_20)
set_target_properties(prism_compiler PROPERTIES CXX_EXTENSIONS OFF)

add_executable(prismc "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cc")
target_link_libraries(prismc PRIVATE prism_compiler)

# An embedded Comet build may reuse the existing command-line library.
# The parser/library themselves are independent of Comet Core.
if(DEFINED COMET_CORE_TARGET AND TARGET ${COMET_CORE_TARGET})
  target_link_libraries(prismc PRIVATE ${COMET_CORE_TARGET})
  target_compile_definitions(prismc PRIVATE PRISM_WITH_COMET_COMMAND_LINE)
  comet_configure_target(prismc)
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set(PRISM_TESTS_ENABLED ${BUILD_TESTING})
else()
  set(PRISM_TESTS_ENABLED ${COMET_BUILD_TESTS})
endif()

if(PRISM_TESTS_ENABLED)
  add_executable(prism_tests
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/compiler_tests.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/frontend_tests.cc")
  target_link_libraries(prism_tests PRIVATE prism_compiler)
  add_test(NAME prism_compiler COMMAND prism_tests)
  add_test(NAME prism_cli COMMAND "${CMAKE_COMMAND}"
    "-DPRISMC=$<TARGET_FILE:prismc>"
    "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/smoke-$<CONFIG>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_smoke.cmake")
endif()
