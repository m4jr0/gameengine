# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

cmake_minimum_required(VERSION 3.21)

set(assets "${TEST_ROOT}/assets")
set(resources "${TEST_ROOT}/resources")
set(metadata "${TEST_ROOT}/metadata")
file(REMOVE_RECURSE "${TEST_ROOT}")
file(MAKE_DIRECTORY "${assets}/schemas" "${TEST_ROOT}/game")

function(generate name input)
  execute_process(COMMAND "${PRISMC}" -i "${input}" -g schema
    -I "${TYPES}" -I "${TEST_ROOT}/game"
    -o "${assets}/schemas/${name}.schema.json" COMMAND_ERROR_IS_FATAL ANY)
endfunction()

function(cook expected)
  cmake_parse_arguments(PARSE_ARGV 1 check "" "DIAGNOSTIC" "")
  execute_process(COMMAND "${ASSETC}" -a "${assets}" -r "${resources}" -m "${metadata}"
    ${check_UNPARSED_ARGUMENTS}
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 30)
  if(NOT status STREQUAL expected)
    message(FATAL_ERROR "Unexpected assetc exit ${status}: ${output} ${errors}")
  endif()

  if(DEFINED check_DIAGNOSTIC)
    string(FIND "${output}${errors}" "${check_DIAGNOSTIC}" match)
    if(match EQUAL -1)
      message(FATAL_ERROR "Missing diagnostic '${check_DIAGNOSTIC}': ${output} ${errors}")
    endif()
  endif()
endfunction()

include("${CMAKE_CURRENT_LIST_DIR}/prism_references.cmake")

# A game can import an enum without a native binding in assetc.
file(WRITE "${TEST_ROOT}/game/mode.prism" [=[
namespace game;
enum Mode : u8 { @reserved Unknown = 0; @alias("dash") Dash = 9; Walk = 2; }
]=])
file(WRITE "${TEST_ROOT}/game/movement.prism" [=[
namespace game;
import game.Mode;
struct Movement {
  property Mode mode = Mode.Walk;
  @when(mode == Mode.Dash) @positive property u8 speed = 0;
  @when(mode == Mode.Dash) @required
  @when(mode == Mode.Dash) @zero
  property u8 delay = 0;
}
]=])
generate(mode "${TEST_ROOT}/game/mode.prism")
generate(movement "${TEST_ROOT}/game/movement.prism")
set(movement [=[
{"type":"game.Movement","schemas":["schemas/mode.schema.json","schemas/movement.schema.json"],
 "value":{"mode":"dash","speed":3,"delay":0}}
]=])
file(WRITE "${assets}/movement.cdata" "${movement}")
cook(0)
file(READ "${metadata}/movement.cdata.meta" movement_meta)
string(JSON movement_id GET "${movement_meta}" resource_files 0)
file(READ "${resources}/${movement_id}" movement_bytes HEX)
if(NOT movement_bytes MATCHES "090300$")
  message(FATAL_ERROR "Unexpected mode, speed or delay byte")
endif()
foreach(value IN ITEMS
    [[{"mode":"Dash","speed":3,"delay":0}]]
    [[{"mode":"dash","delay":0}]]
    [[{"mode":9,"speed":3,"delay":0}]]
    [[{"mode":"dash","speed":3}]]
    [[{"mode":"dash","speed":3,"delay":1}]])
  string(JSON invalid SET "${movement}" value "${value}")
  file(WRITE "${assets}/movement.cdata" "${invalid}")
  cook(1)
endforeach()
file(WRITE "${assets}/movement.cdata" "${movement}")

foreach(name array vector matrix quaternion tstring material_resource_id entity_id)
  generate("${name}" "${TYPES}/${name}.prism")
endforeach()
file(COPY "${CMAKE_CURRENT_LIST_DIR}/fixtures/prism/stats.prism"
          "${CMAKE_CURRENT_LIST_DIR}/fixtures/prism/player.prism"
     DESTINATION "${TEST_ROOT}/game/")
generate(stats "${TEST_ROOT}/game/stats.prism")
generate(player "${TEST_ROOT}/game/player.prism")
set(document [=[
{
  "type":"game.Player",
  "schemas":["schemas/player.schema.json","schemas/stats.schema.json",
    "schemas/array.schema.json","schemas/vector.schema.json","schemas/quaternion.schema.json",
    "schemas/matrix.schema.json","schemas/tstring.schema.json",
    "schemas/material_resource_id.schema.json","schemas/entity_id.schema.json"],
  "value":{"display_name":"A","slots":[[2,3]],"rotation":[0,1,0,0]}
}
]=])
file(WRITE "${assets}/hero.cdata" "${document}")

# A prefab supplies its own schemas. The containing scene inherits them.
string(JSON schemas GET "${document}" schemas)
set(local "00000000-0000-0000-0000-000000000001")
set(root "00000000-0000-0000-0000-000000000002")
set(child "00000000-0000-0000-0000-000000000003")
set(prefab [=[
{"version":1,"schemas":@schemas@,"entities":[
  {"id":"@local@","components":{"game.Stats":{},"game.Hero":{"display_name":"A","slots":[[2,3]]}}}
]}
]=])
string(CONFIGURE "${prefab}" prefab @ONLY)
file(WRITE "${assets}/hero.cprefab" "${prefab}")
set(scene [=[
{"version":1,"entities":[
  {"id":"@child@","parent":"@root@","prefab":"hero.cprefab",
   "overrides":{"@local@":{"game.Stats":{"health":75}}}},
  {"id":"@root@","prefab":"hero.cprefab"}
]}
]=])
string(CONFIGURE "${scene}" scene @ONLY)
# Only the first player has its required Stats component.
set(missing [=[
{"version":1,"schemas":@schemas@,"entities":[
  {"id":"@root@","prefab":"hero.cprefab"},
  {"id":"@child@","components":{"game.Hero":{"display_name":"A","slots":[[2,3]]}}}
]}
]=])
string(CONFIGURE "${missing}" missing @ONLY)
file(WRITE "${assets}/missing.cscene" "${missing}")
file(WRITE "${assets}/party.cscene" "${scene}")
cook(0)
file(READ "${metadata}/party.cscene.meta" scene_meta)
string(JSON scene_id GET "${scene_meta}" resource_files 0)
set(scene_file "${resources}/${scene_id}")
file(READ "${scene_file}" original_scene HEX)
set(meta "${metadata}/hero.cdata.meta")
file(READ "${meta}" first)
string(JSON id GET "${first}" resource_files 0)
set(file "${resources}/${id}")
if(DEFINED RUNTIME_TEST)
  execute_process(COMMAND "${RUNTIME_TEST}" WORKING_DIRECTORY "${TEST_ROOT}"
    COMMAND_ERROR_IS_FATAL ANY TIMEOUT 60)
endif()
file(READ "${file}" original HEX)

# Descriptor, two identity words, then the native archive in declaration order.
string(HEX "game.Player" descriptor)
string(CONCAT payload "6400" "010000000000000041" "01000000000000000203"
  "0000803f0000803f0000803f" "0000803f00000000000000000000803f"
  "0000000000000000000000000000803f" "0000803f000000000000000000000000"
  "ffffffff" "ffffffffffffffff")
if(NOT original MATCHES "${descriptor}................${payload}$")
  message(FATAL_ERROR "Invalid Prism resource bytes: ${original}")
endif()
cook(0)
file(READ "${meta}" second)
if(NOT first STREQUAL second)
  message(FATAL_ERROR "Unchanged Prism data was cooked again")
endif()

file(READ "${metadata}/party.cscene.meta" second_scene_meta)
if(NOT scene_meta STREQUAL second_scene_meta)
  message(FATAL_ERROR "Unchanged Prism scene was cooked again")
endif()

# Rebuild a dependency without modifying the data asset.
file(WRITE "${TEST_ROOT}/game/stats.prism"
  "namespace game; @meta(\"scene.component\") struct Stats { @range(1, 101) property u16 health = 101; }")
generate(stats "${TEST_ROOT}/game/stats.prism")
cook(0)
file(READ "${file}" updated HEX)
string(REGEX REPLACE "^6400" "6500" changed "${payload}")
if(NOT updated MATCHES "${changed}$")
  message(FATAL_ERROR "A changed dependency did not refresh the asset")
endif()

file(READ "${scene_file}" updated_scene HEX)
if(updated_scene STREQUAL original_scene)
  message(FATAL_ERROR "Scene ignored a transitive component schema change")
endif()
# Changing only a constraint must invalidate the inherited prefab override.
file(WRITE "${TEST_ROOT}/game/stats.prism"
  "namespace game; @meta(\"scene.component\") struct Stats { @range(80, 101) property u16 health = 101; }")
generate(stats "${TEST_ROOT}/game/stats.prism")
cook(1)
file(READ "${scene_file}" rejected_scene HEX)
if(NOT rejected_scene STREQUAL updated_scene)
  message(FATAL_ERROR "Rejected override replaced the last good scene")
endif()
file(WRITE "${TEST_ROOT}/game/stats.prism"
  "namespace game; @meta(\"scene.component\") struct Stats { @range(1, 101) property u16 health = 101; }")
generate(stats "${TEST_ROOT}/game/stats.prism")
cook(0)

# Neither an unregistered record nor a stale schema can expose a component.
file(READ "${assets}/schemas/stats.schema.json" stats_schema)
string(JSON unregistered REMOVE "${stats_schema}" types 0 metadata)
file(WRITE "${assets}/schemas/stats.schema.json" "${unregistered}")
cook(1)
string(JSON stale SET "${stats_schema}" format_version 6)
file(WRITE "${assets}/schemas/stats.schema.json" "${stale}")
cook(1)
file(WRITE "${assets}/schemas/stats.schema.json" "${stats_schema}")
cook(0)

# Scene aliases replace the authored spelling. The .cdata root and runtime
# registration above still use the stable game.Player identity.
string(REPLACE "game.Hero" "game.Player" invalid "${prefab}")
file(WRITE "${assets}/hero.cprefab" "${invalid}")
cook(1)
file(WRITE "${assets}/hero.cprefab" "${prefab}")

# Registration is checked across all schemas, before looking up any row.
file(READ "${assets}/schemas/player.schema.json" player_schema)
foreach(key IN ITEMS "game.Hero" "game.Stats" "comet.scene.Camera" "game..Broken")
  string(JSON invalid SET "${player_schema}" types 0 metadata
    "{\"scene.component\":\"${key}\"}")
  file(WRITE "${assets}/schemas/player.schema.json" "${invalid}")
  cook(1)
endforeach()
file(WRITE "${assets}/schemas/player.schema.json" "${player_schema}")

# Exercise normal incremental cooking, including rapid edits and restoration.
# A helper struct can be used as data but cannot be attached to a scene.
string(JSON invalid SET "${prefab}" entities 0 components game.Helper "{}")
file(WRITE "${assets}/hero.cprefab" "${invalid}")
cook(1)
foreach(bad IN ITEMS "game.Unknown" "comet.scene.Typo" "game.Stats")
  string(REPLACE "game.Stats" "${bad}" invalid "${prefab}")
  if(bad STREQUAL "game.Stats")
    string(REPLACE [["game.Stats":{}]] [["game.Stats":{"health":65536}]] invalid "${invalid}")
  endif()
  file(WRITE "${assets}/hero.cprefab" "${invalid}")
  cook(1)
endforeach()
file(WRITE "${assets}/hero.cprefab" "${prefab}")
string(REPLACE "75" "99999" invalid "${scene}")
file(WRITE "${assets}/party.cscene" "${invalid}")
cook(1)
file(READ "${scene_file}" after_invalid HEX)
if(NOT after_invalid STREQUAL updated_scene)
  message(FATAL_ERROR "Invalid game component replaced cooked scene")
endif()
file(WRITE "${assets}/party.cscene" "${scene}")
cook(0)
# Six code points, twelve UTF-8 bytes. Exceeding either limit fails below.
string(JSON boundary SET "${document}" value display_name [["éééééé"]])
file(WRITE "${assets}/hero.cdata" "${boundary}")
cook(0)
file(WRITE "${assets}/hero.cdata" "${document}")
cook(0)
file(READ "${meta}" good)

# Reject omitted keys and the C++ spelling, as well as invalid values.
foreach(value IN ITEMS [[{}]] [[{"name":"A"}]] [[{"display_name":""}]] [=[{"display_name":"A","slots":[[1,2],[3,4]]}]=]
                       [[{"display_name":"123456789"}]] [[{"display_name":"ééééééé"}]]
                       [[{"display_name":"A","stats":{"health":102}}]])
  string(JSON invalid SET "${document}" value "${value}")
  file(WRITE "${assets}/hero.cdata" "${invalid}")
  cook(1)
endforeach()
foreach(bad IN ITEMS "game.Unknown" "game.Player")
  string(REPLACE "game.Player" "${bad}" invalid "${document}")
  if(bad STREQUAL "game.Player")
    string(REPLACE "[0,1,0,0]" "[1,2]" invalid "${invalid}")
  endif()
  file(WRITE "${assets}/hero.cdata" "${invalid}")
  cook(1)
endforeach()
file(WRITE "${assets}/hero.cdata" "${document}")
file(REMOVE "${assets}/schemas/stats.schema.json")
cook(1)
file(READ "${file}" after HEX)
file(READ "${meta}" final)
if(NOT updated STREQUAL after OR NOT good STREQUAL final)
  message(FATAL_ERROR "Failed cook replaced the previous valid output")
endif()
file(REMOVE_RECURSE "${TEST_ROOT}")
