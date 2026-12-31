# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

cmake_minimum_required(VERSION 3.21)

function(run_assetc expect_success)
  execute_process(
    COMMAND "${ASSETC}" ${ARGN}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE errors
    TIMEOUT 60
  )

  if (expect_success AND NOT result STREQUAL "0")
    message(FATAL_ERROR "assetc failed (${result}):\n${output}\n${errors}")
  elseif (NOT expect_success AND NOT result STREQUAL "1")
    message(FATAL_ERROR "expected assetc to exit with 1, got ${result}:\n${output}\n${errors}")
  endif ()

endfunction()

run_assetc(TRUE --help)
run_assetc(TRUE -h)
run_assetc(FALSE --unknown)
run_assetc(FALSE --assets)
run_assetc(FALSE --resources)
run_assetc(FALSE --force=true)
run_assetc(FALSE --force --force)
run_assetc(FALSE --assets=)
run_assetc(FALSE -a)
run_assetc(FALSE -hf)
run_assetc(FALSE -f=yes)
run_assetc(FALSE -f --force)

file(MAKE_DIRECTORY "${TEST_ROOT}")
string(RANDOM LENGTH 12 ALPHABET "0123456789abcdef" test_id)

set(test_dir "${TEST_ROOT}/run-${test_id}")
set(assets "${test_dir}/input assets")
set(resources "${test_dir}/resources")
set(metadata "${test_dir}/asset metadata")
set(asset_args --assets "${assets}" --resources "${resources}" --metadata "${metadata}")

file(MAKE_DIRECTORY "${assets}/shaders")
file(WRITE "${assets}/shaders/smoke.vk.vert" [=[
#version 460
void main() { gl_Position = vec4(0.0); }
]=])

run_assetc(TRUE ${asset_args})

file(GLOB compiled "${resources}/*")
list(LENGTH compiled resource_count)

if (NOT resource_count EQUAL 1)
  message(FATAL_ERROR "expected one compiled shader module, got ${resource_count}")
endif ()

set(shader_meta "${metadata}/shaders/smoke.vk.vert.meta")
set(library_meta "${metadata}/library.meta")
file(READ "${library_meta}" original_library)
file(READ "${shader_meta}" original_metadata)
file(GLOB_RECURSE source_metadata "${assets}/*.meta")

if (source_metadata)
  message(FATAL_ERROR "generated metadata leaked into assets: ${source_metadata}")
endif ()

run_assetc(TRUE ${asset_args})

file(READ "${library_meta}" refreshed_library)
if (NOT original_library STREQUAL refreshed_library)
  message(FATAL_ERROR "unchanged cook advanced the library version")
endif ()

file(READ "${shader_meta}" refreshed_metadata)

if (NOT original_metadata STREQUAL refreshed_metadata)
  message(FATAL_ERROR "unchanged asset was exported again")
endif ()

# An unchanged source still needs a fresh resource after a file format change.
string(JSON legacy_metadata REMOVE "${original_metadata}" resource_file_version)
file(WRITE "${shader_meta}" "${legacy_metadata}")
file(WRITE "${compiled}" "legacy resource")
run_assetc(TRUE ${asset_args})

file(READ "${shader_meta}" migrated_metadata)
string(JSON format_version GET "${migrated_metadata}" resource_file_version)
file(READ "${compiled}" prefix LIMIT 6 HEX)
if (NOT format_version EQUAL 1 OR NOT prefix STREQUAL "434d54520100")
  message(FATAL_ERROR "assetc did not replace an unversioned resource with CMTR v1")
endif ()

file(READ "${library_meta}" original_library)
file(REMOVE "${compiled}")

run_assetc(TRUE ${asset_args})

file(READ "${library_meta}" repaired_library)
if (original_library STREQUAL repaired_library)
  message(FATAL_ERROR "regenerating a missing resource did not update the library")
endif ()

if (NOT EXISTS "${compiled}")
  message(FATAL_ERROR "missing resource was not regenerated")
endif ()

run_assetc(FALSE --assets "${assets}" --resources "${assets}/invalid-output")

run_assetc(FALSE --assets "${assets}"
    --resources "${assets}/shaders/../invalid-output")

run_assetc(FALSE --assets "${assets}" --resources "${resources}"
    --metadata "${resources}/nested")

run_assetc(FALSE --assets "${assets}" --resources "${resources}/nested"
    --metadata "${resources}")

if (EXISTS "${assets}/invalid-output" OR EXISTS "${resources}/nested")
  message(FATAL_ERROR "created an output directory before validating its path")
endif ()

# Exercise the real asset discovery, scene cook and resource metadata path.
file(MAKE_DIRECTORY "${assets}/scenes" "${assets}/models")
file(WRITE "${assets}/models/triangle.obj" [=[
o triangle
v 0 0 0
v 1 0 0
v 0 1 0
vt 0 0
vt 1 0
vt 0 1
vn 0 0 1
f 1/1/1 2/2/1 3/3/1
]=])
file(WRITE "${assets}/scenes/test.cscene" [=[
{
  "version": 1,
  "name": "Scene smoke",
  "entities": [
    {
      "id": "00000000-0000-0000-0000-000000000002",
      "parent": "00000000-0000-0000-0000-000000000001",
      "components": {
        "comet.scene.Transform": {
          "position": [1, 2, 3], "rotation": [1, 0, 0, 0]
        },
        "comet.scene.StaticModel": {"asset": "models/triangle.obj"}
      }
    },
    { "id": "00000000-0000-0000-0000-000000000001" }
  ]
}
]=])
run_assetc(TRUE ${asset_args})
set(scene_meta "${metadata}/scenes/test.cscene.meta")
file(READ "${scene_meta}" scene_metadata)
string(JSON scene_id GET "${scene_metadata}" resource_files 0)
string(JSON scene_compression GET "${scene_metadata}" compression_mode)
if(NOT EXISTS "${resources}/${scene_id}" OR
   NOT scene_compression STREQUAL "none")
  message(FATAL_ERROR "scene resource or metadata is invalid")
endif()
run_assetc(TRUE ${asset_args})
file(READ "${scene_meta}" scene_metadata_again)
if(NOT scene_metadata STREQUAL scene_metadata_again)
  message(FATAL_ERROR "unchanged scene was exported again")
endif()
string(JSON legacy_scene_metadata SET "${scene_metadata}" resource_layout 0)
file(WRITE "${scene_meta}" "${legacy_scene_metadata}")
run_assetc(TRUE ${asset_args})
file(READ "${scene_meta}" migrated_scene_metadata)
string(JSON cooked_layout GET "${migrated_scene_metadata}" resource_layout)
if(NOT cooked_layout EQUAL 1)
  message(FATAL_ERROR "outdated scene metadata was not migrated")
endif()
file(REMOVE "${resources}/${scene_id}")
run_assetc(TRUE ${asset_args})
if(NOT EXISTS "${resources}/${scene_id}")
  message(FATAL_ERROR "missing scene resource was not regenerated")
endif()

# Cook the actual shipped Sandbox document with a small glTF standing in for
# Sponza, so the smoke test does not need the full model or its textures.
file(MAKE_DIRECTORY "${assets}/models/sponza")
configure_file("${SANDBOX_SCENE}" "${assets}/scenes/sandbox.cscene" COPYONLY)
get_filename_component(sandbox_assets "${SANDBOX_PREFABS}" DIRECTORY)
file(COPY "${sandbox_assets}/schemas" DESTINATION "${assets}")
file(MAKE_DIRECTORY "${assets}/prefabs")
file(COPY "${SANDBOX_PREFABS}/sponza.cprefab" DESTINATION "${assets}/prefabs")
# Small animated rig stands in for both actual characters in this smoke test.
file(COPY "${FIXTURES}/animated_rig.gltf" DESTINATION "${assets}/models")
foreach(character IN ITEMS eve dancing_vampire)
  file(READ "${SANDBOX_PREFABS}/${character}.cprefab" character_prefab)
  string(REPLACE "models/eve/eve.gltf" "models/animated_rig.gltf" character_prefab "${character_prefab}")
  string(REPLACE "models/dancing_vampire/dancing_vampire.dae" "models/animated_rig.gltf" character_prefab "${character_prefab}")
  string(REPLACE [=["idle"]=] [=["MoveJoint"]=] character_prefab "${character_prefab}")
  string(REPLACE [=["Hips"]=] [=["MoveJoint"]=] character_prefab "${character_prefab}")
  file(WRITE "${assets}/prefabs/${character}.cprefab" "${character_prefab}")
endforeach()
file(WRITE "${assets}/models/sponza/Sponza.gltf" [=[
{
  "asset": {"version":"2.0"},
  "scene": 0,
  "scenes": [{"nodes":[0]}],
  "nodes": [{"mesh":0}],
  "meshes": [{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3}]}],
  "buffers": [{"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAAAAAAAAAAAAAAAIA/AAAAAAAAAAAAAIA/AAAAAAAAAAAAAIA/AAAAAAAAAAAAAIA/AAAAAAAAAAAAAIA/AAABAAIA","byteLength":102}],
  "bufferViews": [
    {"buffer":0,"byteOffset":0,"byteLength":36,"target":34962},
    {"buffer":0,"byteOffset":36,"byteLength":36,"target":34962},
    {"buffer":0,"byteOffset":72,"byteLength":24,"target":34962},
    {"buffer":0,"byteOffset":96,"byteLength":6,"target":34963}
  ],
  "accessors": [
    {"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
    {"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},
    {"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"},
    {"bufferView":3,"componentType":5123,"count":3,"type":"SCALAR"}
  ]
}
]=])
# Supply all 103 mesh subassets referenced by the authored document while
# keeping the fixture's geometry tiny. Each primitive becomes an Assimp mesh.
file(READ "${assets}/models/sponza/Sponza.gltf" sandbox_model)
string(JSON primitive GET "${sandbox_model}" meshes 0 primitives 0)
foreach(index RANGE 1 102)
  string(JSON sandbox_model SET "${sandbox_model}" meshes 0 primitives ${index}
         "${primitive}")
endforeach()
file(WRITE "${assets}/models/sponza/Sponza.gltf" "${sandbox_model}")
file(READ "${SANDBOX_SCENE}" sandbox_document)
string(JSON sandbox_count LENGTH "${sandbox_document}" entities)
if(NOT sandbox_count EQUAL 9)
  message(FATAL_ERROR "Sandbox should contain three prefab instances, four lights, one camera and one environment")
endif()
run_assetc(TRUE ${asset_args})
set(sandbox_meta "${metadata}/scenes/sandbox.cscene.meta")
file(READ "${sandbox_meta}" sandbox_metadata)
string(JSON sandbox_id GET "${sandbox_metadata}" resource_files 0)
string(JSON sandbox_compression GET "${sandbox_metadata}" compression_mode)
if(NOT EXISTS "${resources}/${sandbox_id}" OR
   NOT sandbox_compression STREQUAL "none")
  message(FATAL_ERROR "Sandbox scene resource or metadata is invalid")
endif()

# The unchanged scene must be revalidated when a source mesh disappears.
string(JSON incomplete_model REMOVE "${sandbox_model}" meshes 0 primitives 102)
file(WRITE "${assets}/models/sponza/Sponza.gltf" "${incomplete_model}")
run_assetc(FALSE ${asset_args})
file(WRITE "${assets}/models/sponza/Sponza.gltf" "${sandbox_model}")
run_assetc(TRUE ${asset_args})

# Asset spellings stay stable even if display labels change.
set(light_scene "${assets}/scenes/lights.cscene")
file(WRITE "${light_scene}" [=[{"version":1,"entities":[
  {"id":"00000000-0000-0000-0000-000000000001","parent":null,
   "components":{"comet.scene.Light":{"type":"directional"}}},
  {"id":"00000000-0000-0000-0000-000000000002",
   "components":{"comet.scene.Light":{"type":"point"}}},
  {"id":"00000000-0000-0000-0000-000000000003",
   "components":{"comet.scene.Light":{"type":"spot","outer_angle":0.5}}}
]}]=])
run_assetc(TRUE ${asset_args})
file(REMOVE "${light_scene}")

set(bad_scene "${assets}/scenes/bad.cscene")
# Root parents may be omitted or null. Explicit IDs must always be valid.
foreach(invalid IN ITEMS
    [=[{"entities":[]}]=]
    [=[{"version":1}]=]
    [=[{"version":1,"entities":[{}]}]=]
    [=[{"version":1,"entities":[{"id":"00000000-0000-0000-0000-000000000000"}]}]=]
    [=[{"version":1,"entities":[{"id":"00000000-0000-0000-0000-000000000001","parent":"00000000-0000-0000-0000-000000000000"}]}]=])
  file(WRITE "${bad_scene}" "${invalid}")
  run_assetc(FALSE ${asset_args})
endforeach()

file(WRITE "${bad_scene}" [=[{"version":1,"entities":[
  {"id":"00000000-0000-0000-0000-000000000001",
   "parent":"00000000-0000-0000-0000-000000000001"}]}]=])
run_assetc(FALSE ${asset_args})
file(WRITE "${bad_scene}" [=[{"version":1,"entities":[
  {"id":"00000000-0000-0000-0000-000000000001",
   "components":{"comet.scene.Unknown":{}}}]}]=])
run_assetc(FALSE ${asset_args})
file(WRITE "${bad_scene}" [=[{"version":1,"entities":[
  {"id":"00000000-0000-0000-0000-000000000001",
   "components":{"comet.scene.StaticModel":{"asset":"models/missing.obj"}}}]}]=])
run_assetc(FALSE ${asset_args})
# Generated field lists keep the scene spelling, required keys and strict JSON types.
foreach(component IN ITEMS
    [=["comet.scene.Camera":{"is_main":true}]=]
    [=["comet.scene.Camera":{"main":true,"is_main":false}]=]
    [=["comet.scene.StaticModel":{}]=]
    [=["comet.scene.Camera":{"main":1}]=]
    [=["comet.scene.Light":{"type":"spot","outer_angle":0}]=]
    [=["comet.scene.Light":{"type":2}]=]
    [=["comet.scene.Light":{"type":"unknown"}]=]
    [=["comet.scene.Light":{"type":"Point"}]=]
    [=["comet.scene.Light":{"type":"point\u0000extra"}]=]
    [=["comet.scene.Transform":{"position":[1,true,3]}]=]
    [=["comet.scene.Light":{"cascade_count":4294967297}]=]
    [=["comet.scene.Light":{"shadows":true,"typo":1}]=]
    [=["comet.scene.Transform":{"rotation":[1,0,0]}]=]
    [=["comet.scene.StaticModel":{"asset_path":"models/triangle.obj"}]=]
    [=["comet.scene.Mesh":{"asset":"models/triangle.obj"}]=])
  file(WRITE "${bad_scene}" "{\"version\":1,\"entities\":[{\"id\":\"00000000-0000-0000-0000-000000000001\",\"components\":{${component}}}]}")
  run_assetc(FALSE ${asset_args})
endforeach()
foreach(invalid_mesh_id IN ITEMS 0 -1 2 4294967295 4294967296 1.5)
  file(WRITE "${bad_scene}" "{\"version\":1,\"entities\":[{\"id\":\"00000000-0000-0000-0000-000000000001\",\"components\":{\"comet.scene.Mesh\":{\"asset\":\"models/triangle.obj\",\"mesh_id\":${invalid_mesh_id}}}}]}")
  run_assetc(FALSE ${asset_args})
endforeach()
file(WRITE "${bad_scene}" [=[{"version":1,"entities":[
  {"id":"00000000-0000-0000-0000-000000000001",
   "components":{"comet.scene.Mesh":{"asset":"models/triangle.obj","mesh_id":1},
                 "comet.scene.StaticModel":{"asset":"models/triangle.obj"}}}]}]=])
run_assetc(FALSE ${asset_args})
file(WRITE "${bad_scene}" [=[{"version":1,"version":1,"entities":[]}]=])
run_assetc(FALSE ${asset_args})
file(REMOVE "${bad_scene}")

# Shader fields and enum spellings come from Prism. Keep the existing
# shorthand spellings for vector and square matrix types.
set(shader "${assets}/shaders/test.cshader")
set(valid_shader [=[
{
  "shader_module_paths": ["shaders/smoke.vk.vert"],
  "bindings": [{
    "name": "Frame", "type": "uniform_buffer", "scope": "global",
    "stages": ["vertex"], "layout": "std140",
    "fields": [
      {"name": "view", "type": "mat4"},
      {"name": "ids", "type": "svec3", "array_count": 8}
    ]
  }]
}
]=])
file(WRITE "${shader}" "${valid_shader}")
run_assetc(TRUE ${asset_args})

function(reject_shader_binding key value)
  string(JSON invalid SET "${valid_shader}" bindings 0 "${key}" "${value}")
  file(WRITE "${shader}" "${invalid}")
  run_assetc(FALSE ${asset_args})
endfunction()

reject_shader_binding(type [=["unsupported"]=])
reject_shader_binding(layout [=["typo"]=])
reject_shader_binding(stages [=[["vertex","invalid"]]=])
reject_shader_binding(stages [=[["vertex","vertex"]]=])
reject_shader_binding(stages [=[["all","compute"]]=])
reject_shader_binding(stages "[]")
reject_shader_binding(descriptor_count 0)
reject_shader_binding(fields [=[[{"name":"x","type":"vec4","count":8}]]=])
reject_shader_binding(fields [=[[{"name":"x","type":"vec4","array_count":0}]]=])
reject_shader_binding(fields [=[[{"name":"x"}]]=])

file(REMOVE "${shader}")
file(WRITE "${assets}/shaders/bad.cshader" "not JSON")

run_assetc(FALSE ${asset_args})

file(REMOVE_RECURSE "${test_dir}")
