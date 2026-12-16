# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

cmake_minimum_required(VERSION 3.21)

string(RANDOM LENGTH 12 ALPHABET "0123456789abcdef" test_id)
set(test_dir "${TEST_ROOT}/run-${test_id}")
file(MAKE_DIRECTORY "${test_dir}/assets")
file(COPY "${FIXTURES}/hierarchy.gltf" "${FIXTURES}/rig_without_clips.gltf"
     "${FIXTURES}/animated_rig.gltf" "${FIXTURES}/mixed_rig.gltf" "${FIXTURES}/authored_rig.cscene" "${FIXTURES}/scene_views.cscene"
     DESTINATION "${test_dir}/assets")

# Reorder the first visible node without reordering the source mesh table.
# Subasset IDs should not be assigned in first-reference order.
file(READ "${test_dir}/assets/hierarchy.gltf" reordered_model)
string(JSON reordered_model SET "${reordered_model}" scenes 0 nodes "[3,0,5]")
file(WRITE "${test_dir}/assets/hierarchy_reordered.gltf" "${reordered_model}")

function(run_checked executable)
  execute_process(
    COMMAND "${executable}" ${ARGN}
    WORKING_DIRECTORY "${test_dir}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors
    TIMEOUT 45
  )
  if(NOT result STREQUAL "0")
    message(FATAL_ERROR "${executable} failed (${result}):\n${output}\n${errors}\n"
                        "Fixtures and outputs retained in ${test_dir}")
  endif()
  message(STATUS "${output}")
endfunction()

run_checked("${ASSETC}" --assets "${test_dir}/assets"
            --resources "${test_dir}/resources"
            --metadata "${test_dir}/metadata")
# Simulate metadata from before the model layout migration. The asset must
# recook even when its source and all listed resources still exist.
set(model_metadata "${test_dir}/metadata/hierarchy.gltf.meta")
file(READ "${model_metadata}" original_metadata)
string(JSON legacy_metadata SET "${original_metadata}" model_resource_version 1)
file(WRITE "${model_metadata}" "${legacy_metadata}")
run_checked("${ASSETC}" --assets "${test_dir}/assets"
            --resources "${test_dir}/resources"
            --metadata "${test_dir}/metadata")
file(READ "${model_metadata}" updated_metadata)
string(JSON migrated_version GET "${updated_metadata}" model_resource_version)
if(NOT migrated_version EQUAL 4)
  message(FATAL_ERROR "Outdated model metadata was not migrated")
endif()
# Stage 4 scenes must be recooked even if their source timestamp is unchanged.
set(scene_metadata "${test_dir}/metadata/authored_rig.cscene.meta")
file(READ "${scene_metadata}" original_scene_metadata)
string(JSON legacy_scene_metadata SET "${original_scene_metadata}" scene_resource_version 3)
file(WRITE "${scene_metadata}" "${legacy_scene_metadata}")
run_checked("${ASSETC}" --assets "${test_dir}/assets"
            --resources "${test_dir}/resources"
            --metadata "${test_dir}/metadata")
file(READ "${scene_metadata}" updated_scene_metadata)
string(JSON migrated_scene_version GET "${updated_scene_metadata}" scene_resource_version)
if(NOT migrated_scene_version EQUAL 4)
  message(FATAL_ERROR "Outdated scene metadata was not migrated")
endif()
run_checked("${IMPORT_TEST}")
if(DEFINED FACTORY_TEST AND NOT FACTORY_TEST STREQUAL "")
  run_checked("${FACTORY_TEST}")
endif()
# The cooker must not allow a scene to reference a nonexistent clip.
file(READ "${test_dir}/assets/authored_rig.cscene" authored_scene)
string(REPLACE "MoveJoint" "MissingClip" invalid_scene "${authored_scene}")
file(WRITE "${test_dir}/assets/invalid_rig.cscene" "${invalid_scene}")
execute_process(
  COMMAND "${ASSETC}" --assets "${test_dir}/assets"
          --resources "${test_dir}/resources" --metadata "${test_dir}/metadata"
  WORKING_DIRECTORY "${test_dir}"
  RESULT_VARIABLE invalid_result
  TIMEOUT 45)
if(NOT invalid_result MATCHES "^[1-9][0-9]*$")
  message(FATAL_ERROR "Invalid animation reference was not rejected: ${invalid_result}")
endif()
file(REMOVE "${test_dir}/assets/invalid_rig.cscene")
file(READ "${test_dir}/assets/scene_views.cscene" views_scene)
string(REPLACE [=["near_plane": 0.2]=] [=["near_plane": -1]=] invalid_views "${views_scene}")
file(WRITE "${test_dir}/assets/invalid_views.cscene" "${invalid_views}")
execute_process(
  COMMAND "${ASSETC}" --assets "${test_dir}/assets"
          --resources "${test_dir}/resources" --metadata "${test_dir}/metadata"
  WORKING_DIRECTORY "${test_dir}"
  RESULT_VARIABLE invalid_views_result TIMEOUT 45)
if(NOT invalid_views_result MATCHES "^[1-9][0-9]*$")
  message(FATAL_ERROR "Invalid camera reference was not rejected: ${invalid_views_result}")
endif()
file(REMOVE_RECURSE "${test_dir}")
