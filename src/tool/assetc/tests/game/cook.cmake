# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

cmake_minimum_required(VERSION 3.21)

function(run_tool expected)
  execute_process(COMMAND "${TOOL}" ${ARGN} WORKING_DIRECTORY "${ROOT}"
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 30)

  if(NOT status STREQUAL expected)
    message(FATAL_ERROR "Unexpected compiler exit ${status}: ${output}${errors}")
  endif()

  set(log "${output}${errors}" PARENT_SCOPE)
endfunction()

run_tool(0 --help)
if(NOT log MATCHES "Usage: comet_test_game_assetc" OR NOT log MATCHES "default: input assets")
  message(FATAL_ERROR "Missing game CLI defaults: ${log}")
endif()

run_tool(1 --unknown)

set(assets "${ROOT}/input assets")
file(WRITE "${assets}/axe.weapon" "42 15 3")
set(data [=[
{
  "type": "game.Weapon",
  "schemas": ["schemas/weapon.schema.json", "schemas/rank.schema.json"],
  "value": {"damage": 17, "rank": 4}
}
]=])
file(WRITE "${assets}/sword.cdata" "${data}")

run_tool(0 --force)
if(NOT EXISTS "${ROOT}/game resources/42" OR
   NOT EXISTS "${ROOT}/game metadata/axe.weapon.meta" OR
   NOT EXISTS "${ROOT}/game metadata/sword.cdata.meta")
  message(FATAL_ERROR "Missing game or built-in exporter output")
endif()

run_tool(0 -a "input assets" --resources override -m metadata -f)
if(NOT EXISTS "${ROOT}/override/42" OR NOT EXISTS "${ROOT}/metadata/sword.cdata.meta")
  message(FATAL_ERROR "CLI flags did not override the game defaults")
endif()

string(REPLACE [=["rank": 4]=] [=["rank": 11]=] invalid "${data}")
file(WRITE "${assets}/sword.cdata" "${invalid}")
run_tool(1 -f)
if(NOT log MATCHES "weapon rank exceeds 10")
  message(FATAL_ERROR "Expected a game-defined validation error: ${log}")
endif()

file(WRITE "${assets}/sword.cdata" "${data}")
