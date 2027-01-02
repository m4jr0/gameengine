# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

cmake_minimum_required(VERSION 3.21)

string(RANDOM LENGTH 12 ALPHABET "0123456789abcdef" test_id)
set(test_dir "${TEST_ROOT}/run-${test_id}")
file(MAKE_DIRECTORY "${test_dir}/assets")
file(COPY "${FIXTURES}/hierarchy.gltf" "${FIXTURES}/rig_without_clips.gltf"
     "${FIXTURES}/animated_rig.gltf" "${FIXTURES}/transformed_rig.gltf" "${FIXTURES}/mixed_rig.gltf" "${FIXTURES}/authored_rig.cscene" "${FIXTURES}/scene_views.cscene"
     "${FIXTURES}/rig_leaf.cprefab" "${FIXTURES}/rig_nested.cprefab"
     "${FIXTURES}/prefab_scene.cscene"
     DESTINATION "${test_dir}/assets")

file(WRITE "${test_dir}/assets/rigid_part.cscene" [=[
{"version":1,"name":"Rigid part","entities":[
  {"id":"00000000-0000-0000-0000-000000000001","components":{
    "comet.scene.Mesh":{"asset":"mixed_rig.gltf","mesh_id":2}
  }}
]}
]=])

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
string(JSON legacy_metadata SET "${original_metadata}" resource_layout 2)
file(WRITE "${model_metadata}" "${legacy_metadata}")
run_checked("${ASSETC}" --assets "${test_dir}/assets"
            --resources "${test_dir}/resources"
            --metadata "${test_dir}/metadata")
file(READ "${model_metadata}" updated_metadata)
string(JSON migrated_version GET "${updated_metadata}" resource_layout)
if(NOT migrated_version EQUAL 1)
  message(FATAL_ERROR "Outdated model metadata was not migrated")
endif()

# Model-specific metadata is required even with a current resource layout.
string(JSON missing_identity REMOVE "${updated_metadata}" mesh_identity)
file(WRITE "${model_metadata}" "${missing_identity}")
run_checked("${ASSETC}" --assets "${test_dir}/assets"
            --resources "${test_dir}/resources"
            --metadata "${test_dir}/metadata")
file(READ "${model_metadata}" repaired)
string(JSON identity_type TYPE "${repaired}" mesh_identity)
if(NOT identity_type STREQUAL "OBJECT")
  message(FATAL_ERROR "Missing mesh identities did not trigger a model recook")
endif()

# Stale scenes must be recooked even if their source timestamp is unchanged.
set(scene_metadata "${test_dir}/metadata/authored_rig.cscene.meta")
file(READ "${scene_metadata}" original_scene_metadata)
string(JSON legacy_scene_metadata SET "${original_scene_metadata}" resource_layout 0)
file(WRITE "${scene_metadata}" "${legacy_scene_metadata}")
run_checked("${ASSETC}" --assets "${test_dir}/assets"
            --resources "${test_dir}/resources"
            --metadata "${test_dir}/metadata")
file(READ "${scene_metadata}" updated_scene_metadata)
string(JSON cooked_layout GET "${updated_scene_metadata}" resource_layout)
if(NOT cooked_layout EQUAL 1)
  message(FATAL_ERROR "Outdated scene metadata was not migrated")
endif()
# Prefabs are authoring inputs and must not emit runtime resources.
set(prefab_meta "${test_dir}/metadata/rig_nested.cprefab.meta")
file(READ "${prefab_meta}" prefab_metadata)
string(JSON prefab_resources LENGTH "${prefab_metadata}" resource_files)
if(NOT prefab_resources EQUAL 0)
  message(FATAL_ERROR "Prefab generated runtime resource files")
endif()
set(prefab_scene_meta "${test_dir}/metadata/prefab_scene.cscene.meta")
file(READ "${prefab_scene_meta}" prefab_scene_metadata)
string(JSON prefab_dependencies LENGTH "${prefab_scene_metadata}" scene_prefab_assets)
if(NOT prefab_dependencies EQUAL 2)
  message(FATAL_ERROR "Transitive prefab dependencies were not recorded")
endif()
string(JSON prefab_scene_id GET "${prefab_scene_metadata}" resource_files 0)
set(prefab_resource "${test_dir}/resources/${prefab_scene_id}")
file(SHA256 "${prefab_resource}" original_prefab_hash)
run_checked("${ASSETC}" --assets "${test_dir}/assets"
            --resources "${test_dir}/resources"
            --metadata "${test_dir}/metadata")
file(READ "${prefab_scene_meta}" unchanged_prefab_metadata)
if(NOT unchanged_prefab_metadata STREQUAL prefab_scene_metadata)
  message(FATAL_ERROR "Unchanged prefab scene was unnecessarily recooked")
endif()
# Even unchanged outer scenes and prefabs must recook following a leaf edit.
set(leaf_path "${test_dir}/assets/rig_leaf.cprefab")
file(READ "${leaf_path}" original_leaf)
string(REPLACE [=["intensity": 2]=] [=["intensity": 9]=] edited_leaf "${original_leaf}")
file(WRITE "${leaf_path}" "${edited_leaf}")
run_checked("${ASSETC}" --assets "${test_dir}/assets"
            --resources "${test_dir}/resources"
            --metadata "${test_dir}/metadata")
file(SHA256 "${prefab_resource}" edited_prefab_hash)
if(edited_prefab_hash STREQUAL original_prefab_hash)
  message(FATAL_ERROR "Nested prefab update did not change the cooked scene")
endif()
file(WRITE "${leaf_path}" "${original_leaf}")
run_checked("${ASSETC}" --assets "${test_dir}/assets"
            --resources "${test_dir}/resources"
            --metadata "${test_dir}/metadata")
file(SHA256 "${prefab_resource}" restored_prefab_hash)
if(NOT restored_prefab_hash STREQUAL original_prefab_hash)
  message(FATAL_ERROR "Prefab restoration changed stable cooked identifiers")
endif()
# Reordering template entities must not affect IDs (and parent-first cooking
# restores the same sequence for this permutation).
string(JSON leaf_root GET "${original_leaf}" entities 0)
string(JSON leaf_mesh GET "${original_leaf}" entities 1)
string(JSON reordered_leaf SET "${original_leaf}" entities 0 "${leaf_mesh}")
string(JSON reordered_leaf SET "${reordered_leaf}" entities 1 "${leaf_root}")
file(WRITE "${leaf_path}" "${reordered_leaf}")
run_checked("${ASSETC}" --assets "${test_dir}/assets"
            --resources "${test_dir}/resources"
            --metadata "${test_dir}/metadata")
file(SHA256 "${prefab_resource}" reordered_prefab_hash)
if(NOT reordered_prefab_hash STREQUAL original_prefab_hash)
  message(FATAL_ERROR "Prefab reordering changed persistent identifiers")
endif()
file(WRITE "${leaf_path}" "${original_leaf}")
run_checked("${ASSETC}" --assets "${test_dir}/assets"
            --resources "${test_dir}/resources"
            --metadata "${test_dir}/metadata")
# The old built-in dependency stamps had no target identity. Refresh them
# without requiring an edit to the source scene or a forced cook.
file(READ "${prefab_scene_meta}" current_prefab_metadata)
string(JSON old_prefab_metadata SET "${current_prefab_metadata}" scene_compiler_version 1)
string(JSON old_prefab_metadata SET "${old_prefab_metadata}" asset_input_types "{}")
file(WRITE "${prefab_scene_meta}" "${old_prefab_metadata}")
run_checked("${ASSETC}" --assets "${test_dir}/assets"
            --resources "${test_dir}/resources"
            --metadata "${test_dir}/metadata")
file(READ "${prefab_scene_meta}" current_prefab_metadata)
string(JSON compiler_version GET "${current_prefab_metadata}" scene_compiler_version)
string(JSON target GET "${current_prefab_metadata}" asset_input_types animated_rig.gltf native)
if(NOT compiler_version EQUAL 2 OR NOT target STREQUAL "comet.asset.Model")
  message(FATAL_ERROR "Prefab source compiler metadata was not migrated")
endif()
run_checked("${IMPORT_TEST}")
if(DEFINED FACTORY_TEST AND NOT FACTORY_TEST STREQUAL "")
  run_checked("${FACTORY_TEST}")
endif()
# Reorder the actual mesh table and repair the source node indices. The
# persistent IDs must follow their geometry, including both glTF primitives.
file(READ "${test_dir}/assets/hierarchy.gltf" reordered)
string(JSON first GET "${reordered}" meshes 0)
string(JSON second GET "${reordered}" meshes 1)
string(JSON left GET "${second}" primitives 0)
string(JSON right GET "${second}" primitives 1)
string(JSON second SET "${second}" primitives 0 "${right}")
string(JSON second SET "${second}" primitives 1 "${left}")
string(JSON reordered SET "${reordered}" meshes 0 "${second}")
string(JSON reordered SET "${reordered}" meshes 1 "${first}")
foreach(node IN ITEMS 0 2 4 5)
  string(JSON reordered SET "${reordered}" nodes ${node} mesh 1)
endforeach()
string(JSON reordered SET "${reordered}" nodes 3 mesh 0)
file(WRITE "${test_dir}/assets/hierarchy.gltf" "${reordered}")
run_checked("${ASSETC}" --assets "${test_dir}/assets" --force
            --resources "${test_dir}/resources"
            --metadata "${test_dir}/metadata")
file(READ "${model_metadata}" reimported)
# Assimp may normalize mesh order and rename the primitives. The geometry
# and material for each persistent ID must stay the same.
foreach(index RANGE 2)
  string(JSON signature GET "${original_metadata}" mesh_identity meshes ${index} signature)
  string(JSON id GET "${original_metadata}" mesh_identity meshes ${index} id)
  set("expected_${id}" "${signature}")
endforeach()
function(check_mesh_owner metadata index)
  string(JSON id GET "${${metadata}}" mesh_identity meshes ${index} id)
  string(JSON actual GET "${${metadata}}" mesh_identity meshes ${index} signature)
  if(NOT actual STREQUAL expected_${id})
    message(FATAL_ERROR "Mesh ID ${id} changed ownership on reimport")
  endif()
endfunction()
foreach(index RANGE 2)
  check_mesh_owner(reimported ${index})
endforeach()
# Removing SharedTriangle must leave two sparse IDs, regardless of order.
foreach(node IN ITEMS 0 2 4 5)
  string(JSON reordered REMOVE "${reordered}" nodes ${node} mesh)
endforeach()
string(JSON reordered REMOVE "${reordered}" meshes 1)
file(WRITE "${test_dir}/assets/hierarchy.gltf" "${reordered}")
run_checked("${ASSETC}" --assets "${test_dir}/assets" --force
            --resources "${test_dir}/resources"
            --metadata "${test_dir}/metadata")
file(READ "${model_metadata}" reimported)
foreach(index RANGE 1)
  check_mesh_owner(reimported ${index})
  string(JSON id GET "${reimported}" mesh_identity meshes ${index} id)
  if(id EQUAL 1)
    message(FATAL_ERROR "Removed mesh ID was reused")
  endif()
endforeach()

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
file(REMOVE "${test_dir}/assets/invalid_views.cscene")
function(expect_invalid_prefab filename contents)
  file(WRITE "${test_dir}/assets/${filename}" "${contents}")
  execute_process(
    COMMAND "${ASSETC}" --assets "${test_dir}/assets"
            --resources "${test_dir}/resources" --metadata "${test_dir}/metadata"
    WORKING_DIRECTORY "${test_dir}"
    RESULT_VARIABLE result TIMEOUT 45)
  if(NOT result STREQUAL "1")
    message(FATAL_ERROR "Invalid prefab was not rejected: ${filename} (${result})")
  endif()
  file(REMOVE "${test_dir}/assets/${filename}")
endfunction()
file(READ "${test_dir}/assets/prefab_scene.cscene" original_prefab_scene)
string(REPLACE [=["speed": 3]=] [=["speed": "fast"]=] bad_override "${original_prefab_scene}")
expect_invalid_prefab("bad.cscene" "${bad_override}")
string(REPLACE [=["speed": 3]=] [=["unknown": 3]=] bad_override "${original_prefab_scene}")
expect_invalid_prefab("bad.cscene" "${bad_override}")
string(REPLACE "00000000-0000-0000-0000-000000000103"
               "00000000-0000-0000-0000-000000000101" duplicate_id "${original_prefab_scene}")
expect_invalid_prefab("bad.cscene" "${duplicate_id}")
string(REPLACE "rig_nested.cprefab" "missing.cprefab" missing_prefab "${original_prefab_scene}")
expect_invalid_prefab("bad.cscene" "${missing_prefab}")
string(REPLACE "rig_nested.cprefab" "../rig_nested.cprefab" escaped_prefab "${original_prefab_scene}")
expect_invalid_prefab("bad.cscene" "${escaped_prefab}")
# A cycle is rejected even in a prefab that no scene references.
expect_invalid_prefab("cycle.cprefab" [=[{"version":1,"entities":[
  {"id":"00000000-0000-0000-0000-000000000001","prefab":"cycle.cprefab"}]}]=])
# Mutually recursive assets are invalid even without an instance in a scene.
file(WRITE "${test_dir}/assets/cycle_a.cprefab" [=[{"version":1,"entities":[
  {"id":"00000000-0000-0000-0000-000000000001","prefab":"cycle_b.cprefab"}]}]=])
expect_invalid_prefab("cycle_b.cprefab" [=[{"version":1,"entities":[
  {"id":"00000000-0000-0000-0000-000000000001","prefab":"cycle_a.cprefab"}]}]=])
file(REMOVE "${test_dir}/assets/cycle_a.cprefab")
expect_invalid_prefab("two_roots.cprefab" [=[{"version":1,"entities":[
  {"id":"00000000-0000-0000-0000-000000000001"},
  {"id":"00000000-0000-0000-0000-000000000002"}]}]=])

# Assimp consumes the material file. Only the mesh scene inspects the
# model's contents, while the whole-model scene stores a path-derived ID.
file(WRITE "${test_dir}/assets/surface.mtl" "newmtl Surface\nKd 1 0 0\n")
file(WRITE "${test_dir}/assets/surface.obj" [=[
mtllib surface.mtl
o Surface
v 0 0 0
v 1 0 0
v 0 1 0
vt 0 0
vt 1 0
vt 0 1
vn 0 0 1
usemtl Surface
f 1/1/1 2/2/1 3/3/1
]=])
file(WRITE "${test_dir}/assets/mesh.cscene" [=[
{"version":1,"entities":[
  {"id":"00000000-0000-0000-0000-000000000001","components":{
    "comet.scene.Mesh":{"asset":"surface.obj","mesh_id":1}
  }}
]}
]=])
file(WRITE "${test_dir}/assets/whole.cscene" [=[
{"version":1,"entities":[
  {"id":"00000000-0000-0000-0000-000000000001","components":{
    "comet.scene.StaticModel":{"asset":"surface.obj"}
  }}
]}
]=])
function(check_surface_version asset expected)
  file(READ "${test_dir}/metadata/${asset}.meta" meta)
  string(JSON version GET "${meta}" asset_version)
  if(NOT version EQUAL expected)
    message(FATAL_ERROR "${asset}: expected version ${expected}, got ${version}")
  endif()
endfunction()

run_checked("${ASSETC}" -a assets -r resources -m metadata)
execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 1)
file(WRITE "${test_dir}/assets/surface.mtl" "newmtl Surface\nKd 0 1 0\n")
run_checked("${ASSETC}" -a assets -r resources -m metadata)
run_checked("${ASSETC}" -a assets -r resources -m metadata)
check_surface_version(surface.obj 2)
check_surface_version(mesh.cscene 2)
check_surface_version(whole.cscene 1)

# Missing a previously recorded transitive dependency must invalidate the scene.
file(REMOVE "${leaf_path}")
execute_process(
  COMMAND "${ASSETC}" --assets "${test_dir}/assets"
          --resources "${test_dir}/resources" --metadata "${test_dir}/metadata"
  WORKING_DIRECTORY "${test_dir}" RESULT_VARIABLE missing_leaf TIMEOUT 45)
if(NOT missing_leaf STREQUAL "1")
  message(FATAL_ERROR "Missing transitive prefab was not rejected")
endif()
file(REMOVE_RECURSE "${test_dir}")
