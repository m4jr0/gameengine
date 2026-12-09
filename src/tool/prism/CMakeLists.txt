cmake_minimum_required(VERSION 3.21)
project(Prism VERSION 0.1.0 LANGUAGES CXX)

add_library(prism_compiler STATIC src/compiler.cc)
target_include_directories(prism_compiler PUBLIC include)
target_compile_features(prism_compiler PUBLIC cxx_std_20)
set_target_properties(prism_compiler PROPERTIES CXX_EXTENSIONS OFF)

add_executable(prismc src/main.cc)
target_link_libraries(prismc PRIVATE prism_compiler)

include(CTest)
if(BUILD_TESTING)
  add_executable(prism_tests tests/compiler_test.cc)
  target_link_libraries(prism_tests PRIVATE prism_compiler)
  add_test(NAME prism_compiler COMMAND prism_tests)
endif()
