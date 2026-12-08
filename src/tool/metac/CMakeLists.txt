# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

################################################################################
#
# Comet meta compiler CMake file
#
################################################################################

add_executable(${COMET_METAC_TARGET})

comet_configure_target(${COMET_METAC_TARGET})

# Packages #####################################################################
find_package(LLVM REQUIRED CONFIG)
find_package(Clang REQUIRED CONFIG)

# Source files #################################################################
set(COMET_METAC_SOURCES
  "${CMAKE_CURRENT_SOURCE_DIR}/main.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/metac_pch.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/metadata_action.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/metadata_action.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/metadata_consumer.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/metadata_consumer.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/metadata_visitor.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/metadata_visitor.h"
)

target_sources(${COMET_METAC_TARGET}
  PRIVATE
    ${COMET_METAC_SOURCES}
)

# Compiling ####################################################################
target_include_directories(${COMET_METAC_TARGET}
  PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_include_directories(${COMET_METAC_TARGET}
  SYSTEM PRIVATE
    ${LLVM_INCLUDE_DIRS}
    ${CLANG_INCLUDE_DIRS}
)

# Precompiled headers ##########################################################
target_precompile_headers(${COMET_METAC_TARGET}
  PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/metac_pch.h"
)

# Linking ######################################################################
target_link_libraries(${COMET_METAC_TARGET}
  PRIVATE
    ${COMET_CORE_TARGET}

    clangTooling
    clangFrontend
    clangAST
    clangBasic
)

if(COMET_BUILD_TESTS)
  add_test(NAME comet_metac_smoke
    COMMAND "${CMAKE_COMMAND}"
      "-DMETAC=$<TARGET_FILE:${COMET_METAC_TARGET}>"
      "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/smoke-$<CONFIG>"
      -P "${PROJECT_SOURCE_DIR}/src/tests/tool/metac/metac_smoke.cmake"
  )
endif()
