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

function(check_game damage)
  execute_process(COMMAND "${READER}" "${damage}" WORKING_DIRECTORY "${ROOT}"
    COMMAND_ERROR_IS_FATAL ANY TIMEOUT 15)
endfunction()

function(expect_rejection path content diagnostic)
  file(READ "${path}" original)
  file(WRITE "${path}" "${content}")
  run_tool(1 -f)
  file(WRITE "${path}" "${original}")

  if(NOT log MATCHES "${diagnostic}")
    message(FATAL_ERROR "Missing diagnostic '${diagnostic}': ${log}")
  endif()
endfunction()

set(assets "${ROOT}/input assets")
set(metadata "${ROOT}/game metadata")
file(REMOVE_RECURSE "${ROOT}")
file(COPY "${SCHEMAS}/" DESTINATION "${assets}/schemas")

run_tool(0 --help)
if(NOT log MATCHES "Usage: comet_test_game_assetc" OR NOT log MATCHES "default: input assets")
  message(FATAL_ERROR "Missing game CLI defaults: ${log}")
endif()

run_tool(1 --unknown)
run_tool(0 --test-registrations)

file(WRITE "${assets}/axe.weapon" "42 Axe 3 balance.txt")
file(WRITE "${assets}/balance.txt" "15")
set(data [=[
{
  "type": "game.Weapon",
  "schemas": ["schemas/weapon.schema.json", "schemas/native.schema.json"],
  "value": {"name": "Sword", "damage": 17, "rank": 4}
}
]=])
set(scene [=[
{
  "version": 1,
  "schemas": [
    "schemas/loadout.schema.json", "schemas/weapon.schema.json",
    "schemas/native.schema.json",
    "schemas/array.schema.json", "schemas/asset.schema.json",
    "schemas/asset_ref.schema.json"
  ],
  "entities": [{
    "id": "00000000-0000-0000-0000-000000000001",
    "components": {
      "game.Loadout": {
        "source": "axe.weapon",
        "fallback": {"name": "Blade", "damage": 7, "rank": 10},
        "equipment": {
          "preview": "sword.cdata",
          "weapons": ["axe.weapon", "sword.cdata"]
        }
      }
    }
  }]
}
]=])
file(WRITE "${assets}/sword.cdata" "${data}")
file(WRITE "${assets}/arena.cscene" "${scene}")

run_tool(0 --force)
check_game(15)

run_tool(0 -a "input assets" --resources override -m metadata -f)
if(NOT EXISTS "${ROOT}/override/42" OR NOT EXISTS "${ROOT}/metadata/sword.cdata.meta")
  message(FATAL_ERROR "CLI flags did not override the game defaults")
endif()

# asset_version increments on each successful export, even if its output
# bytes stay the same. Check exactly which assets each cook invalidated.
function(check_version asset expected)
  file(READ "${metadata}/${asset}.meta" document)
  string(JSON version GET "${document}" asset_version)
  if(NOT version EQUAL expected)
    message(FATAL_ERROR "${asset}: expected version ${expected}, got ${version}")
  endif()
endfunction()

function(check_versions axe sword scene)
  check_version(axe.weapon ${axe})
  check_version(sword.cdata ${sword})
  check_version(arena.cscene ${scene})
endfunction()

check_versions(1 1 1)
run_tool(0)
check_versions(1 1 1)

# Separate the edits from the initial cook on coarse timestamp filesystems.
execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 1)

# Only the custom exporter reads balance.txt through TrackDependency.
file(WRITE "${assets}/balance.txt" "120")
run_tool(0)
check_versions(2 1 1)
check_game(120)

# The scene tracks the .weapon source through AssetRef<Weapon>.
file(APPEND "${assets}/axe.weapon" "\n")
run_tool(0)
check_versions(3 1 2)

# Both dynamic records use the native schema. The exporter uses C++.
file(APPEND "${assets}/schemas/native.schema.json" "\n")
run_tool(0)
check_versions(3 2 3)

# Only the typed paths refer to sword.cdata. A change to this record must
# invalidate the scene even if the exporter-specific source stays the same.
file(APPEND "${assets}/sword.cdata" " ")
run_tool(0)
check_versions(3 3 4)
check_game(120)

# A previously accepted game record cannot satisfy a native model target.
string(REPLACE [=["preview": "sword.cdata"]=]
  [=["model": "axe.weapon", "preview": "sword.cdata"]=] invalid "${scene}")
expect_rejection("${assets}/arena.cscene" "${invalid}" "expected comet.asset.Model, found game.Weapon")

string(REPLACE [=["rank": 4]=] [=["rank": 11]=] invalid "${data}")
expect_rejection("${assets}/sword.cdata" "${invalid}" "weapon rank exceeds 10")

string(REPLACE "Sword" "123456789012345678901234567890123" invalid "${data}")
expect_rejection("${assets}/sword.cdata" "${invalid}" "native buffer capacity")

string(REPLACE [=["rank": 10]=] [=["rank": 111]=] invalid "${scene}")
expect_rejection("${assets}/arena.cscene" "${invalid}" "weapon rank exceeds 10")

string(REPLACE [=["axe.weapon", "sword.cdata"]=] [=["", "sword.cdata"]=] invalid "${scene}")
expect_rejection("${assets}/arena.cscene" "${invalid}" "expected a nonempty value")

string(REPLACE [=["sword.cdata"]=] [=["../sword.cdata"]=] invalid "${scene}")
expect_rejection("${assets}/arena.cscene" "${invalid}" "canonical asset-relative path")

string(REPLACE [=["sword.cdata"]=] [=[{"path":"sword.cdata"}]=] invalid "${scene}")
expect_rejection("${assets}/arena.cscene" "${invalid}" "expected a string")

string(REPLACE "axe.weapon" "balance.txt" invalid "${scene}")
expect_rejection("${assets}/arena.cscene" "${invalid}" "game.Loadout.source: no declared asset type for balance.txt")

expect_rejection("${assets}/axe.weapon" "42 Axe 3 missing.txt" "missing or invalid dependency")
check_game(120)
run_tool(0)
check_game(120)

# Check each registration in isolation so one failed export cannot mask another.
if(DEFINED STOCK)
  set(TOOL "${STOCK}")
  set(stock_input "${ROOT}/stock_input")
  file(COPY "${assets}/axe.weapon" "${assets}/balance.txt" DESTINATION "${stock_input}")
  run_tool(0 -a stock_input -r stock -m stock_metadata -f)
  if(EXISTS "${ROOT}/stock/42" OR EXISTS "${ROOT}/stock_metadata/axe.weapon.meta")
    message(FATAL_ERROR "The stock compiler exported a game-only extension")
  endif()

  file(COPY "${assets}/schemas" "${assets}/sword.cdata" DESTINATION "${stock_input}")
  run_tool(1 -a stock_input -r stock -m stock_metadata -f)
  if(NOT log MATCHES "missing layout for game[.](WeaponName|Rank)")
    message(FATAL_ERROR "Expected a missing game layout: ${log}")
  endif()

  file(REMOVE "${stock_input}/sword.cdata")
  file(COPY "${assets}/arena.cscene" DESTINATION "${stock_input}")
  run_tool(1 -a stock_input -r stock -m stock_metadata -f)
  if(NOT log MATCHES "no declared asset type for axe.weapon")
    message(FATAL_ERROR "Expected an unregistered game asset type: ${log}")
  endif()
endif()
