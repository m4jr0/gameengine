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

  string(FIND "${log}" "${diagnostic}" position)
  if(position EQUAL -1)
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
file(WRITE "${assets}/dagger.weapon" "43 Dagger 1 spares.txt")
file(WRITE "${assets}/bow.weapon" "44 Bow 2 spares.txt")
file(WRITE "${assets}/spares.txt" "8")

file(WRITE "${assets}/blade.cprefab" [=[
{
  "version": 1,
  "entities": [{"id": "00000000-0000-0000-0000-000000000002"}]
}
]=])
file(WRITE "${assets}/fire.cdata" [=[
{
  "type": "game.Enchantment",
  "schemas": ["schemas/enchantment.schema.json"],
  "value": {"bonus": 5}
}
]=])

# Both the game exporter and the dynamic Prism exporter produce game.Weapon.

set(data [=[
{
  "type": "game.Weapon",
  "schemas": [
    "schemas/weapon.schema.json", "schemas/native.schema.json",
    "schemas/enchantment.schema.json",
    "schemas/asset.schema.json", "schemas/asset_ref.schema.json"
  ],
  "value": {
    "name": "Sword", "damage": 17, "rank": 4,
    "appearance": "blade.cprefab", "enchantment": "fire.cdata"
  }
}
]=])

set(scene [=[
{
  "version": 1,
  "schemas": [
    "schemas/loadout.schema.json", "schemas/weapon.schema.json",
    "schemas/native.schema.json", "schemas/enchantment.schema.json",
    "schemas/array.schema.json", "schemas/asset.schema.json",
    "schemas/asset_ref.schema.json"
  ],
  "entities": [{
    "id": "00000000-0000-0000-0000-000000000001",
    "components": {
      "game.Loadout": {
        "primary": "axe.weapon",
        "secondary": "sword.cdata",
        "inventory": ["dagger.weapon", "axe.weapon"],
        "fallback": {"name": "Blade", "damage": 7, "rank": 10},
        "equipment": {
          "preview": "sword.cdata",
          "sets": [
            ["axe.weapon", "sword.cdata"],
            ["dagger.weapon", "bow.weapon"]
          ]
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

# Repeated paths share one identity, even across nested and unrestricted uses.
function(check_references asset expected)
  file(READ "${metadata}/${asset}.meta" document)
  string(JSON actual GET "${document}" asset_input_types)
  string(JSON matches EQUAL "${actual}" "${expected}")
  string(JSON inputs LENGTH "${document}" asset_inputs)
  string(JSON count LENGTH "${expected}")
  if(NOT matches OR NOT inputs EQUAL count)
    message(FATAL_ERROR "${asset}: unexpected references in ${document}")
  endif()
endfunction()

check_references(arena.cscene [=[
{
  "axe.weapon": {"record": "game.Weapon"},
  "dagger.weapon": {"record": "game.Weapon"},
  "bow.weapon": {"record": "game.Weapon"},
  "sword.cdata": {"dynamic": "game.Weapon"}
}
]=])

check_references(sword.cdata [=[
{
  "fire.cdata": {"dynamic": "game.Enchantment"},
  "blade.cprefab": {"native": "comet.asset.Prefab"}
}
]=])

# asset_version increments even if the exporter produces identical bytes.
function(check_recook)
  set(sources axe.weapon dagger.weapon bow.weapon sword.cdata fire.cdata
    blade.cprefab arena.cscene)
  foreach(asset IN LISTS sources)
    file(READ "${metadata}/${asset}.meta" document)
    string(JSON before_${asset} GET "${document}" asset_version)
  endforeach()

  run_tool(0)
  foreach(asset IN LISTS sources)
    set(expected "${before_${asset}}")
    if(asset IN_LIST ARGN)
      math(EXPR expected "${expected} + 1")
    endif()

    file(READ "${metadata}/${asset}.meta" document)
    string(JSON version GET "${document}" asset_version)
    if(NOT version EQUAL expected)
      message(FATAL_ERROR "${asset}: expected version ${expected}, got ${version}")
    endif()
  endforeach()
endfunction()

check_recook()

# Separate the edits from the initial cook on coarse timestamp filesystems.
execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 1)

# Only the custom exporter reads balance.txt through TrackDependency.
file(WRITE "${assets}/balance.txt" "120")
check_recook(axe.weapon)
check_game(120)

# A reference tracks its target's source, without inheriting its inputs.
file(APPEND "${assets}/fire.cdata" " ")
check_recook(fire.cdata sword.cdata)

file(APPEND "${assets}/blade.cprefab" " ")
check_recook(blade.cprefab sword.cdata)

# The bow is reachable only through equipment.sets[1][1].
file(WRITE "${assets}/bow.weapon" "44 Bow 4 spares.txt")
check_recook(bow.weapon arena.cscene)

file(APPEND "${assets}/axe.weapon" "\n")
check_recook(axe.weapon arena.cscene)

file(APPEND "${assets}/schemas/native.schema.json" "\n")
check_recook(sword.cdata arena.cscene)

file(APPEND "${assets}/sword.cdata" " ")
check_recook(sword.cdata arena.cscene)
check_recook()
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

string(JSON invalid SET "${scene}" entities 0 components game.Loadout inventory 0 [[""]])
expect_rejection("${assets}/arena.cscene" "${invalid}" "expected a nonempty value")

string(REPLACE [=["sword.cdata"]=] [=["../sword.cdata"]=] invalid "${scene}")
expect_rejection("${assets}/arena.cscene" "${invalid}" "canonical asset-relative path")

string(REPLACE [=["sword.cdata"]=] [=[{"path":"sword.cdata"}]=] invalid "${scene}")
expect_rejection("${assets}/arena.cscene" "${invalid}" "expected a string")

string(JSON invalid SET "${scene}" entities 0 components game.Loadout primary [["balance.txt"]])
expect_rejection("${assets}/arena.cscene" "${invalid}"
  "game.Loadout.primary: no declared asset type for balance.txt")

string(JSON invalid SET "${scene}" entities 0 components game.Loadout inventory 1 [["missing.weapon"]])
expect_rejection("${assets}/arena.cscene" "${invalid}"
  "game.Loadout.inventory[1]: missing or invalid asset: missing.weapon")

string(JSON invalid SET "${scene}" entities 0 components game.Loadout equipment sets 1 1 [["fire.cdata"]])
expect_rejection("${assets}/arena.cscene" "${invalid}"
  "game.Loadout.equipment.sets[1][1]: expected game.Weapon, found game.Enchantment at fire.cdata")

string(JSON invalid SET "${data}" value enchantment [["axe.weapon"]])
expect_rejection("${assets}/sword.cdata" "${invalid}"
  "game.Weapon.enchantment: expected game.Enchantment, found game.Weapon at axe.weapon")

string(JSON invalid SET "${data}" value appearance [["fire.cdata"]])
expect_rejection("${assets}/sword.cdata" "${invalid}"
  "game.Weapon.appearance: expected comet.asset.Prefab, found game.Enchantment at fire.cdata")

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

  file(COPY "${assets}/schemas" "${assets}/sword.cdata"
    "${assets}/fire.cdata" "${assets}/blade.cprefab" DESTINATION "${stock_input}")
  run_tool(1 -a stock_input -r stock -m stock_metadata -f)
  if(NOT log MATCHES "missing layout for game[.](WeaponName|Rank)")
    message(FATAL_ERROR "Expected a missing game layout: ${log}")
  endif()

  file(REMOVE "${stock_input}/sword.cdata")
  string(JSON stock_scene REMOVE "${scene}" entities 0 components game.Loadout equipment)
  string(REPLACE "sword.cdata" "axe.weapon" stock_scene "${stock_scene}")
  string(REPLACE "dagger.weapon" "axe.weapon" stock_scene "${stock_scene}")
  file(WRITE "${stock_input}/arena.cscene" "${stock_scene}")
  run_tool(1 -a stock_input -r stock -m stock_metadata -f)
  if(NOT log MATCHES "game[.]Loadout[.]primary: no declared asset type for axe[.]weapon")
    message(FATAL_ERROR "Expected an unregistered game asset type: ${log}")
  endif()
endif()
