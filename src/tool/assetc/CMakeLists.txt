# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

################################################################################
#
# Comet asset compiler CMake file
#
################################################################################

add_library(${COMET_ASSETC_LIB_TARGET} STATIC)
add_library(Comet::AssetCompiler ALIAS ${COMET_ASSETC_LIB_TARGET})
include("cmake/AssetCompiler.cmake")

comet_configure_target(${COMET_ASSETC_LIB_TARGET})

# Packages #####################################################################
find_package(nlohmann_json CONFIG REQUIRED)
find_package(assimp CONFIG REQUIRED)
find_package(Stb REQUIRED)
find_package(SPIRV-Tools-opt CONFIG REQUIRED)
find_package(glslang CONFIG REQUIRED)
find_package(unofficial-shaderc CONFIG REQUIRED)
find_package(Threads REQUIRED)

# Source files #################################################################
set(COMET_ASSETC_SOURCES
  "${CMAKE_CURRENT_SOURCE_DIR}/asset.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/asset_allocator.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/asset_processor.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/asset_processor.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/asset_utils.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/asset_utils.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/json_field.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/json_field.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/command_line.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/compiler.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/comet/tool/assetc/asset_exporter.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/comet/tool/assetc/asset_types.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/comet/tool/assetc/compiler.h"

  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/asset_exporter.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/exporter_registry.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/exporter_registry.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/assimp_utils.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/assimp_utils.h"

  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/prism/comet_bindings.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/prism/comet_bindings.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/prism/prism_references.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/prism/prism_references.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/prism/prism_exporter.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/prism/prism_exporter.h"

  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/scene/prefab_expander.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/scene/prefab_expander.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/scene/scene_components.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/scene/scene_components.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/scene/scene_exporter.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/scene/scene_exporter.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/scene/scene_keys.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/scene/scene_model_validation.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/scene/scene_model_validation.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/scene/scene_reader.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/scene/scene_reader.h"

  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/model/mesh_identity.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/model/mesh_identity.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/model/model_export.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/model/model_export_label.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/model/model_export_label.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/model/model_exporter.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/model/model_exporter.h"

  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/model/utils/animation_export_utils.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/model/utils/animation_export_utils.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/model/utils/model_exporter_utils.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/model/utils/model_exporter_utils.h"

  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/shader/shader_exporter.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/shader/shader_exporter.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/shader/shader_module_exporter.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/shader/shader_module_exporter.h"

  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/shader/utils/shader_export_utils.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/shader/utils/shader_export_utils.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/shader/utils/shader_module_export_utils.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/shader/utils/shader_module_export_utils.h"

  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/texture/data/texture_export_keys.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/texture/texture_exporter.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/exporter/texture/texture_exporter.h"
)

target_sources(${COMET_ASSETC_LIB_TARGET}
  PRIVATE
    ${COMET_ASSETC_SOURCES}
)

# Compiling ####################################################################
target_include_directories(${COMET_ASSETC_LIB_TARGET}
  PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
  PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${Stb_INCLUDE_DIR}"
)

# Precompiled headers ##########################################################
target_precompile_headers(${COMET_ASSETC_LIB_TARGET}
  PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/assetc_pch.h"
)

# Linking ######################################################################
target_link_libraries(${COMET_ASSETC_LIB_TARGET}
  PUBLIC
    ${COMET_CORE_TARGET}
    ${COMET_DATA_TARGET}
    nlohmann_json::nlohmann_json
    prism_schema
  PRIVATE
    assimp::assimp
    SPIRV-Tools-opt
    glslang::glslang
    unofficial::shaderc::shaderc
    Threads::Threads
)

# Standalone compiler ##########################################################
comet_add_asset_compiler(TARGET ${COMET_ASSETC_TARGET} SOURCES main.cc)

if(COMET_BUILD_TESTS)
  find_package(Catch2 3 CONFIG REQUIRED)

  add_executable(comet_assetc_lib_tests
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_compiler.cc"
  )
  target_link_libraries(comet_assetc_lib_tests
    PRIVATE Catch2::Catch2WithMain ${COMET_ASSETC_LIB_TARGET} prism_compiler
  )

  set(compiler_test_dir "${CMAKE_CURRENT_BINARY_DIR}/compiler-test-$<CONFIG>")
  file(GENERATE OUTPUT "${compiler_test_dir}/input assets/test.vk.vert"
    CONTENT [=[#version 460
void main() { gl_Position = vec4(0.0); }
]=]
  )
  add_test(NAME comet_assetc_lib COMMAND comet_assetc_lib_tests
    WORKING_DIRECTORY "${compiler_test_dir}"
  )
  set_tests_properties(comet_assetc_lib PROPERTIES TIMEOUT 60)

  set(prism_runtime_argument "")
  if(TARGET comet_prism_resource_tests)
    set(prism_runtime_argument "-DRUNTIME_TEST=$<TARGET_FILE:comet_prism_resource_tests>")
  endif()
  add_test(NAME comet_prism_cook
    COMMAND "${CMAKE_COMMAND}"
      "-DASSETC=$<TARGET_FILE:${COMET_ASSETC_TARGET}>"
      "-DPRISMC=$<TARGET_FILE:prismc>"
      ${prism_runtime_argument}
      "-DTYPES=${PROJECT_SOURCE_DIR}/src/comet/prism/types"
      "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/prism-cook-$<CONFIG>"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/prism_cook.cmake"
  )
  add_test(NAME comet_assetc_smoke
    COMMAND "${CMAKE_COMMAND}"
      "-DASSETC=$<TARGET_FILE:${COMET_ASSETC_TARGET}>"
      "-DSANDBOX_SCENE=${PROJECT_SOURCE_DIR}/assets/scenes/sandbox.cscene"
      "-DSANDBOX_PREFABS=${PROJECT_SOURCE_DIR}/assets/prefabs"
      "-DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures"
      "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/smoke-$<CONFIG>"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/assetc_smoke.cmake"
  )

  add_executable(comet_model_import_tests
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/tests_model_import.cc"
  )
  target_link_libraries(comet_model_import_tests
    PRIVATE Catch2::Catch2WithMain ${COMET_DATA_TARGET} assimp::assimp
  )
  set(model_factory_argument "")
  if(TARGET comet_model_factory_tests)
    set(model_factory_argument "-DFACTORY_TEST=$<TARGET_FILE:comet_model_factory_tests>")
  endif()
  add_test(NAME comet_model_import
    COMMAND "${CMAKE_COMMAND}"
      "-DASSETC=$<TARGET_FILE:${COMET_ASSETC_TARGET}>"
      "-DIMPORT_TEST=$<TARGET_FILE:comet_model_import_tests>"
      ${model_factory_argument}
      "-DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures"
      "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/model-$<CONFIG>"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/model_import.cmake"
  )
  set_tests_properties(comet_model_import PROPERTIES TIMEOUT 120)
endif()
