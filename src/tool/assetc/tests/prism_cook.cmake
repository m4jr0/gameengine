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
  execute_process(COMMAND "${ASSETC}" -a "${assets}" -r "${resources}" -m "${metadata}" ${ARGN}
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 30)
  if(NOT status STREQUAL expected)
    message(FATAL_ERROR "Unexpected assetc exit ${status}: ${output} ${errors}")
  endif()
endfunction()

foreach(name array vector matrix quaternion tstring material_resource_id entity_id)
  generate("${name}" "${TYPES}/${name}.prism")
endforeach()
file(WRITE "${TEST_ROOT}/game/stats.prism" [=[
namespace game;
struct Stats { property u16 health = 100; }
]=])
file(WRITE "${TEST_ROOT}/game/player.prism" [=[
namespace game;
import game.Stats;
import comet.TString;
import comet.Array;
import comet.StaticArray;
import comet.math.Vec3;
import comet.math.Mat2;
import comet.math.Quat;
import comet.resource.MaterialResourceId;
import comet.entity.EntityId;
import comet.entity.kInvalidEntityId;
struct Player {
  property Stats stats;
  property TString name;
  property Array<StaticArray<u8, 2>> slots;
  property Vec3 scale = Vec3(1.0);
  property Mat2 local = Mat2(1.0);
  property Quat initial = Quat(1.0, 0.0, 0.0, 0.0);
  property Quat rotation;
  property MaterialResourceId material;
  property EntityId parent = kInvalidEntityId;
}
]=])
generate(stats "${TEST_ROOT}/game/stats.prism")
generate(player "${TEST_ROOT}/game/player.prism")
set(document [=[
{
  "type":"game.Player",
  "schemas":["schemas/player.schema.json","schemas/stats.schema.json",
    "schemas/array.schema.json","schemas/vector.schema.json","schemas/quaternion.schema.json",
    "schemas/matrix.schema.json","schemas/tstring.schema.json",
    "schemas/material_resource_id.schema.json","schemas/entity_id.schema.json"],
  "value":{"name":"A","slots":[[2,3]],"rotation":[0,1,0,0]}
}
]=])
file(WRITE "${assets}/hero.cdata" "${document}")
cook(0)
set(meta "${metadata}/hero.cdata.meta")
file(READ "${meta}" first)
string(JSON id GET "${first}" resource_files 0)
set(file "${resources}/${id}")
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

# Rebuild a dependency without modifying the data asset.
file(WRITE "${TEST_ROOT}/game/stats.prism"
  "namespace game; struct Stats { property u16 health = 101; }")
generate(stats "${TEST_ROOT}/game/stats.prism")
cook(0)
file(READ "${file}" updated HEX)
string(REGEX REPLACE "^6400" "6500" changed "${payload}")
if(NOT updated MATCHES "${changed}$")
  message(FATAL_ERROR "A changed dependency did not refresh the asset")
endif()

file(READ "${meta}" good)
foreach(bad IN ITEMS "game.Unknown" "game.Player")
  string(REPLACE "game.Player" "${bad}" invalid "${document}")
  if(bad STREQUAL "game.Player")
    string(REPLACE "[0,1,0,0]" "[1,2]" invalid "${invalid}")
  endif()
  file(WRITE "${assets}/hero.cdata" "${invalid}")
  cook(1 -f)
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
