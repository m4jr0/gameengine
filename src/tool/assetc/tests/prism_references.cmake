# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

# Use the same generate() and cook() helpers as the runtime fixture.
function(test_references)
  set(TEST_ROOT "${TEST_ROOT}/references")
  set(assets "${TEST_ROOT}/assets")
  set(resources "${TEST_ROOT}/resources")
  set(metadata "${TEST_ROOT}/metadata")
  # This is the already-built tool, before any game files are staged.
  file(SHA256 "${ASSETC}" tool_hash)
  file(TIMESTAMP "${ASSETC}" tool_time "%s.%f" UTC)
  file(MAKE_DIRECTORY "${assets}/schemas" "${TEST_ROOT}/game")
  file(COPY "${TYPES}/../../data/include/comet/data/scene/scene_entity_id.prism"
       DESTINATION "${TEST_ROOT}/game/")
  set(links "${TEST_ROOT}/game/links.prism")
  file(COPY "${CMAKE_CURRENT_LIST_DIR}/fixtures/prism/links.prism"
       DESTINATION "${TEST_ROOT}/game/")
  foreach(name array tstring)
    generate("${name}" "${TYPES}/${name}.prism")
  endforeach()
  foreach(name scene_entity_id links)
    generate("${name}" "${TEST_ROOT}/game/${name}.prism")
  endforeach()
  set(schemas [=[["schemas/links.schema.json","schemas/scene_entity_id.schema.json",
                 "schemas/array.schema.json","schemas/tstring.schema.json"]]=])
  set(id "00000000-0000-0000-0000-0000000000")
  file(WRITE "${assets}/a.txt" "a")
  file(WRITE "${assets}/b.txt" "b")
  file(WRITE "${assets}/settings.cdata"
    "{\"type\":\"game.Settings\",\"schemas\":${schemas},\"value\":{\"file\":\"b.txt\"}}")
  set(leaf [=[
{"version":1,"schemas":@schemas@,"entities":[
  {"id":"@id@11","components":{"game.Links":{
    "groups":[{"to":["@id@12","@id@11"]}],"files":["a.txt","a.txt"],"label":"@id@12"}}},
  {"id":"@id@12","parent":"@id@11"}
]}
]=])
  set(middle [=[
{"version":1,"entities":[
  {"id":"@id@21","prefab":"leaf.cprefab","entity_ids":{"@id@12":"@id@22"}}
]}
]=])
  set(outer [=[
{"version":1,"entities":[
  {"id":"@id@31","prefab":"middle.cprefab","entity_ids":{"@id@22":"@id@32"}},
  {"id":"@id@41","prefab":"middle.cprefab","entity_ids":{"@id@22":"@id@42"},
   "overrides":{"@id@21":{"game.Links":{
      "groups":[{"to":["@id@21","@id@22"]}],"files":["b.txt"],"mode":"patrol","speed":7}}}}
]}
]=])
  foreach(name leaf middle outer)
    string(CONFIGURE "${${name}}" ${name} @ONLY)
  endforeach()
  file(WRITE "${assets}/leaf.cprefab" "${leaf}")
  file(WRITE "${assets}/middle.cprefab" "${middle}")
  file(WRITE "${assets}/outer.cscene" "${outer}")
  cook(0)
  file(READ "${metadata}/outer.cscene.meta" original)
  string(JSON resource GET "${original}" resource_files 0)
  file(READ "${resources}/${resource}" bytes HEX)
  # Two little-endian u64 words per ID. Check both pairs in the game table
  # and verify that an ordinary string resembling a local ID stayed untouched.
  string(HEX "${id}12" label)
  set(word "0000000000000000")
  foreach(pair 3231 4142)
    string(SUBSTRING "${pair}" 0 2 first)
    string(SUBSTRING "${pair}" 2 2 second)
    if(NOT bytes MATCHES "${word}${first}00000000000000${word}${second}00000000000000")
      message(FATAL_ERROR "Incorrect nested prefab IDs for ${pair}")
    endif()
  endforeach()
  string(JSON count LENGTH "${original}" asset_inputs)
  if(NOT bytes MATCHES "${label}" OR NOT count EQUAL 2)
    message(FATAL_ERROR "Unexpected reference discovery")
  endif()
  cook(0)
  file(READ "${metadata}/outer.cscene.meta" unchanged)
  if(NOT original STREQUAL unchanged)
    message(FATAL_ERROR "Unchanged references invalidated the scene")
  endif()

  function(check_retained_scene)
    file(READ "${resources}/${resource}" retained HEX)
    file(READ "${metadata}/outer.cscene.meta" retained_meta)
    if(NOT retained STREQUAL bytes OR NOT retained_meta STREQUAL original)
      message(FATAL_ERROR "Rejected path constraint replaced the last good scene")
    endif()
  endfunction()

  # Two paths fit the base budget. Only the patrol override forbids them.
  string(REPLACE [=["files":["b.txt"]]=] [=["files":["b.txt","b.txt"]]=]
    invalid "${outer}")
  file(WRITE "${assets}/outer.cscene" "${invalid}")
  cook(1 DIAGNOSTIC "Patrol accepts one path.")
  check_retained_scene()
  file(WRITE "${assets}/outer.cscene" "${outer}")

  # Tighten only the item rule in the inherited schema. Each path still
  # fits the total byte budget, so the diagnostic must identify the item.
  file(READ "${links}" source)
  string(REPLACE "@max_length(12)" "@max_length(4)" restricted "${source}")
  file(WRITE "${links}" "${restricted}")
  generate(links "${links}")
  cook(1 DIAGNOSTIC "game.Controller.paths[0]")
  check_retained_scene()

  # Both copies of "a.txt" count toward storage, even though dependency
  # tracking deduplicates them. Each uses five bytes and a u64 prefix.
  string(REPLACE "@max_length_bytes(26)" "@max_length_bytes(25)" restricted "${source}")
  file(WRITE "${links}" "${restricted}")
  generate(links "${links}")
  cook(1)
  check_retained_scene()

  # Only the game schema changes. The native test still has a default of 3.
  string(REPLACE "speed = 3" "speed = 6" revised "${source}")
  file(WRITE "${links}" "${revised}")
  generate(links "${links}")
  cook(0)
  file(READ "${resources}/${resource}" revised_bytes HEX)
  if(revised_bytes STREQUAL bytes)
    message(FATAL_ERROR "Schema-only default change did not update the scene")
  endif()

  file(WRITE "${assets}/b.txt" "changed")
  cook(0)
  file(READ "${metadata}/outer.cscene.meta" updated)
  file(READ "${metadata}/settings.cdata.meta" settings)
  string(JSON before GET "${original}" asset_inputs b.txt)
  string(JSON after GET "${updated}" asset_inputs b.txt)
  string(JSON standalone GET "${settings}" asset_inputs b.txt)
  if(before STREQUAL after OR NOT after STREQUAL standalone)
    message(FATAL_ERROR "Referenced file did not invalidate its consumers")
  endif()
  # Even an omitted property must have valid dependency metadata.
  string(REPLACE "property u32 id;" [[@meta("asset.ref") property u32 id;]]
    invalid "${revised}")
  file(WRITE "${links}" "${invalid}")
  generate(links "${links}")
  cook(1)
  string(REPLACE [[@meta("asset.ref")]] [[@meta("asset.ref", "unsupported")]]
    invalid "${revised}")
  file(WRITE "${links}" "${invalid}")
  generate(links "${links}")
  cook(1 DIAGNOSTIC "asset.ref takes no argument")
  file(WRITE "${links}" "${revised}")
  generate(links "${links}")
  cook(0)
  file(READ "${metadata}/outer.cscene.meta" updated)
  foreach(bad IN ITEMS "${id}99" "${id}31" "bad-id")
    string(REPLACE "\"${id}21\",\"${id}22\"" "\"${bad}\",\"${id}22\"" invalid "${outer}")
    file(WRITE "${assets}/outer.cscene" "${invalid}")
    cook(1)
  endforeach()
  foreach(bad IN ITEMS "../a.txt" "missing.txt")
    string(REPLACE "b.txt" "${bad}" invalid "${outer}")
    file(WRITE "${assets}/outer.cscene" "${invalid}")
    cook(1)
  endforeach()
  file(READ "${metadata}/outer.cscene.meta" final)
  if(NOT final STREQUAL updated)
    message(FATAL_ERROR "Rejected reference replaced valid metadata")
  endif()
  # Tightening the limit rejects the second instance's override. Preserve
  # the previous resource for the game, including its new default.
  file(WRITE "${assets}/outer.cscene" "${outer}")
  cook(0)
  string(REPLACE "@range(1, 8)" "@range(1, 6)" restricted "${revised}")
  file(WRITE "${links}" "${restricted}")
  generate(links "${links}")
  cook(1)
  file(READ "${resources}/${resource}" retained HEX)
  if(NOT retained STREQUAL revised_bytes)
    message(FATAL_ERROR "Rejected game schema replaced the last good scene")
  endif()
  file(SHA256 "${ASSETC}" final_hash)
  file(TIMESTAMP "${ASSETC}" final_time "%s.%f" UTC)
  if(NOT final_hash STREQUAL tool_hash OR NOT final_time STREQUAL tool_time)
    message(FATAL_ERROR "Game component test changed the assetc executable")
  endif()

  if(DEFINED RUNTIME_TEST)
    file(REMOVE_RECURSE "${assets}" "${metadata}" "${TEST_ROOT}/game")
    execute_process(COMMAND "${RUNTIME_TEST}" "[game-links]"
      WORKING_DIRECTORY "${TEST_ROOT}" COMMAND_ERROR_IS_FATAL ANY TIMEOUT 60)
  endif()
  file(REMOVE_RECURSE "${TEST_ROOT}")
endfunction()
test_references()

# Use an isolated asset root so failed cooks cannot affect the runtime fixture.
function(test_mixed_references)
  set(TEST_ROOT "${TEST_ROOT}/mixed-references")
  set(assets "${TEST_ROOT}/assets")
  set(resources "${TEST_ROOT}/resources")
  set(metadata "${TEST_ROOT}/metadata")
  file(MAKE_DIRECTORY "${assets}/schemas" "${TEST_ROOT}/game")
  file(WRITE "${TEST_ROOT}/game/bundle.prism" [=[
namespace game;
import comet.Array;
import comet.AssetRef;
import comet.TString;
import comet.asset.Prefab;

struct Settings { property u32 id; }

@meta("scene.component")
struct Bundle {
  @meta("asset.ref") property TString raw;
  property Array<AssetRef<Prefab>> prefabs;
  property AssetRef<Settings> settings;
}
]=])
  generate(bundle "${TEST_ROOT}/game/bundle.prism")
  foreach(name array asset asset_ref tstring)
    generate("${name}" "${TYPES}/${name}.prism")
  endforeach()

  set(schemas [=[["schemas/bundle.schema.json","schemas/array.schema.json",
                 "schemas/asset.schema.json","schemas/asset_ref.schema.json",
                 "schemas/tstring.schema.json"]]=])
  set(id "00000000-0000-0000-0000-000000000001")
  set(settings [=[{"type":"game.Settings","schemas":@schemas@,"value":{"id":1}}]=])
  set(bundle [=[{"raw":"notes.txt","prefabs":["leaf.cprefab","leaf.cprefab"],
                 "settings":"settings.cdata"}]=])
  set(level [=[{"version":1,"schemas":@schemas@,"entities":[
    {"id":"@id@","components":{"game.Bundle":@bundle@}}]}]=])
  set(data [=[{"type":"game.Bundle","schemas":@schemas@,"value":@bundle@}]=])
  foreach(name settings level data)
    string(CONFIGURE "${${name}}" ${name} @ONLY)
  endforeach()
  file(WRITE "${assets}/leaf.cprefab" "{\"version\":1,\"entities\":[{\"id\":\"${id}\"}]}")
  file(WRITE "${assets}/notes.txt" "sidecar")
  file(WRITE "${assets}/settings.cdata" "${settings}")
  file(WRITE "${assets}/level.cscene" "${level}")
  file(WRITE "${assets}/bundle.cdata" "${data}")
  cook(0)

  foreach(file level.cscene bundle.cdata)
    file(READ "${metadata}/${file}.meta" original)
    string(JSON count LENGTH "${original}" asset_inputs)
    if(NOT count EQUAL 3)
      message(FATAL_ERROR "Expected three distinct dependencies for ${file}")
    endif()
    string(JSON before_${file} GET "${original}" asset_inputs settings.cdata)
  endforeach()

  string(JSON changed SET "${settings}" value id 22)
  file(WRITE "${assets}/settings.cdata" "${changed}")
  cook(0)
  foreach(file level.cscene bundle.cdata)
    file(READ "${metadata}/${file}.meta" current)
    string(JSON after GET "${current}" asset_inputs settings.cdata)
    if("${before_${file}}" STREQUAL "${after}")
      message(FATAL_ERROR "Changed data dependency did not invalidate ${file}")
    endif()
  endforeach()

  # An earlier untyped use or a different typed use must never bypass the check.
  file(READ "${metadata}/bundle.cdata.meta" valid_bundle)
  foreach(wrong_target notes.txt leaf.cprefab)
    string(JSON invalid SET "${data}" value settings "\"${wrong_target}\"")
    file(WRITE "${assets}/bundle.cdata" "${invalid}")
    cook(1)
  endforeach()
  file(READ "${metadata}/bundle.cdata.meta" retained)
  if(NOT retained STREQUAL valid_bundle)
    message(FATAL_ERROR "Rejected reference replaced valid bundle metadata")
  endif()

  # The data exporter requires schemas even though a built-in scene can omit them.
  file(WRITE "${assets}/bundle.cdata" "${data}")
  cook(0)
  file(READ "${metadata}/bundle.cdata.meta" current)
  string(JSON incomplete SET "${current}" prism_schemas "{}")
  file(WRITE "${metadata}/bundle.cdata.meta" "${incomplete}")
  cook(0)
  file(READ "${metadata}/bundle.cdata.meta" repaired)
  string(JSON count LENGTH "${repaired}" prism_schemas)
  if(NOT count EQUAL 5)
    message(FATAL_ERROR "Missing data schema stamps did not trigger a recook")
  endif()
  file(REMOVE_RECURSE "${TEST_ROOT}")
endfunction()
test_mixed_references()

function(test_typed_references)
  set(TEST_ROOT "${TEST_ROOT}/typed-references")
  set(assets "${TEST_ROOT}/assets")
  set(resources "${TEST_ROOT}/resources")
  set(metadata "${TEST_ROOT}/metadata")
  file(MAKE_DIRECTORY "${assets}/schemas" "${TEST_ROOT}/game")
  foreach(name array asset asset_ref)
    generate("${name}" "${TYPES}/${name}.prism")
  endforeach()

  set(source [=[
namespace game;
import comet.Array;
import comet.AssetRef;
import comet.StaticArray;
import comet.asset.Any;
import comet.asset.Prefab;

struct Settings { property u32 id; }

struct Slot {
  @alias("choices") property Array<StaticArray<AssetRef<Settings>, 2>> alternatives;
}

@meta("scene.component", "game.Items")
struct Inventory {
  property AssetRef<Any> preview;
  property AssetRef<Prefab> prefab;
  @alias("slots") property Array<Slot> entries;
}
]=])
  set(input "${TEST_ROOT}/game/inventory.prism")
  file(WRITE "${input}" "${source}")
  generate(inventory "${input}")
  set(schemas [=[["schemas/inventory.schema.json","schemas/array.schema.json",
                 "schemas/asset.schema.json","schemas/asset_ref.schema.json"]]=])
  set(id "00000000-0000-0000-0000-000000000001")
  set(settings [=[{"type":"game.Settings","schemas":@schemas@,"value":{"id":1}}]=])
  set(data [=[{"type":"game.Inventory","schemas":@schemas@,"value":{
    "preview":"item.cdata","prefab":"leaf.cprefab",
    "slots":[{},{"choices":[["item.cdata","item.cdata"],["","item.cdata"]]}]}}]=])
  foreach(name settings data)
    string(CONFIGURE "${${name}}" ${name} @ONLY)
  endforeach()
  file(WRITE "${assets}/leaf.cprefab" "{\"version\":1,\"entities\":[{\"id\":\"${id}\"}]}")
  file(WRITE "${assets}/item.cdata" "${settings}")
  file(WRITE "${assets}/bag.cdata" "${data}")
  cook(0)

  # Only the effective value of an override belongs to the expanded scene.
  set(base [=[
{"version":1,"schemas":@schemas@,"entities":[
  {"id":"@id@","components":{"game.Items":{
    "slots":[{"choices":[["item.cdata","item.cdata"]]}]}}}
]}
]=])
  set(level [=[
{"version":1,"entities":[
  {"id":"00000000-0000-0000-0000-000000000002","prefab":"base.cprefab",
   "overrides":{"@id@":{"game.Items":{"slots":[{"choices":[["other.cdata",""]]}]}}}}
]}
]=])
  foreach(name base level)
    string(CONFIGURE "${${name}}" ${name} @ONLY)
  endforeach()
  # This record uses its own schema file, outside the scene's schema list.
  configure_file("${assets}/schemas/inventory.schema.json"
    "${assets}/schemas/other.schema.json" COPYONLY)
  string(REPLACE "inventory.schema.json" "other.schema.json" other "${settings}")
  file(WRITE "${assets}/other.cdata" "${other}")
  file(WRITE "${assets}/base.cprefab" "${base}")
  file(WRITE "${assets}/arena.cscene" "${level}")
  cook(0)

  function(check_inputs file)
    file(READ "${metadata}/${file}.meta" meta)
    string(JSON count LENGTH "${meta}" asset_inputs)
    list(LENGTH ARGN expected)
    if(NOT count EQUAL expected)
      message(FATAL_ERROR "Unexpected dependency count for ${file}: ${count}")
    endif()
    foreach(path IN LISTS ARGN)
      string(JSON stamp GET "${meta}" asset_inputs "${path}")
      string(JSON identity GET "${meta}" asset_input_types "${path}")
    endforeach()
  endfunction()
  check_inputs(bag.cdata item.cdata leaf.cprefab)
  check_inputs(base.cprefab item.cdata)
  check_inputs(arena.cscene other.cdata)
  file(READ "${metadata}/bag.cdata.meta" original)
  file(READ "${metadata}/arena.cscene.meta" original_scene)
  cook(0)
  file(READ "${metadata}/bag.cdata.meta" unchanged)
  if(NOT original STREQUAL unchanged)
    message(FATAL_ERROR "Typed references recooked an unchanged inventory")
  endif()

  # Old cooks do not have type metadata. Rebuild once and also invalidate
  # an exporter declaration that changed while the source files stayed put.
  string(JSON stale REMOVE "${original}" asset_input_types)
  file(WRITE "${metadata}/bag.cdata.meta" "${stale}")
  cook(0)
  check_inputs(bag.cdata item.cdata leaf.cprefab)
  file(READ "${metadata}/bag.cdata.meta" original)
  string(JSON stale SET "${original}" asset_input_types leaf.cprefab native [["comet.asset.Scene"]])
  file(WRITE "${metadata}/bag.cdata.meta" "${stale}")
  cook(0)
  file(READ "${metadata}/bag.cdata.meta" original)
  string(JSON repaired GET "${original}" asset_input_types leaf.cprefab native)
  if(NOT repaired STREQUAL "comet.asset.Prefab")
    message(FATAL_ERROR "Stale exporter identity was reused")
  endif()

  # An unrestricted earlier use cannot mask the wrong root record.
  # Both records are defined in the exact same schema set.
  string(JSON changed SET "${settings}" type [["game.Slot"]])
  string(JSON changed SET "${changed}" value "{}")
  file(WRITE "${assets}/item.cdata" "${changed}")
  cook(1 DIAGNOSTIC "game.Inventory.slots[1].choices[0][0]: expected game.Settings, found game.Slot")
  file(READ "${metadata}/bag.cdata.meta" retained)
  if(NOT original STREQUAL retained)
    message(FATAL_ERROR "Type mismatch replaced valid dependency metadata")
  endif()
  file(WRITE "${assets}/item.cdata" "${settings}")
  cook(0)

  file(APPEND "${assets}/other.cdata" " ")
  cook(0)
  file(READ "${metadata}/arena.cscene.meta" updated_scene)
  if(original_scene STREQUAL updated_scene)
    message(FATAL_ERROR "Updated override dependency didn't invalidate the scene")
  endif()

  file(APPEND "${assets}/schemas/other.schema.json" " ")
  cook(0)
  file(READ "${metadata}/arena.cscene.meta" schema_update)
  if(schema_update STREQUAL updated_scene)
    message(FATAL_ERROR "Referenced record schema didn't invalidate the scene")
  endif()

  # The scene and prefab formats share an exporter but have distinct types.
  string(JSON invalid SET "${data}" value prefab [["arena.cscene"]])
  file(WRITE "${assets}/bag.cdata" "${invalid}")
  cook(1 DIAGNOSTIC "game.Inventory.prefab: expected comet.asset.Prefab, found comet.asset.Scene")
  file(WRITE "${assets}/notes.txt" "sidecar")
  string(JSON invalid SET "${data}" value preview [["notes.txt"]])
  file(WRITE "${assets}/bag.cdata" "${invalid}")
  cook(1 DIAGNOSTIC "game.Inventory.preview: no declared asset type")
  string(JSON invalid SET "${data}" value preview [["missing.cdata"]])
  file(WRITE "${assets}/bag.cdata" "${invalid}")
  cook(1 DIAGNOSTIC "game.Inventory.preview: missing or invalid asset")

  # An indexed diagnostic uses authored aliases all the way to the leaf.
  string(JSON invalid SET "${data}" value slots 1 choices 1 1 [["../item.cdata"]])
  file(WRITE "${assets}/bag.cdata" "${invalid}")
  cook(1 DIAGNOSTIC "game.Inventory.slots[1].choices[1][1]: expected a canonical asset-relative path")
  file(WRITE "${assets}/bag.cdata" "${data}")

  # Removing an authored reference removes its old dependency.
  string(JSON reduced SET "${data}" value slots "[]")
  string(JSON reduced REMOVE "${reduced}" value preview)
  file(WRITE "${assets}/bag.cdata" "${reduced}")
  cook(0)
  check_inputs(bag.cdata leaf.cprefab)

  # Resolve target declarations even for absent fields.
  foreach(bad IN ITEMS "AssetRef<u32>" "AssetRef<Array<Settings>>")
    string(REPLACE "AssetRef<Settings>" "${bad}" invalid "${source}")
    file(WRITE "${input}" "${invalid}")
    generate(inventory "${input}")
    cook(1 -f DIAGNOSTIC "game.Slot.choices: expected a named asset type")
  endforeach()

  string(REPLACE "property AssetRef<Any>" [[@meta("asset.ref") property AssetRef<Any>]]
    invalid "${source}")
  file(WRITE "${input}" "${invalid}")
  generate(inventory "${input}")
  cook(1 -f DIAGNOSTIC "game.Inventory.preview: AssetRef already declares its target")
  file(REMOVE_RECURSE "${TEST_ROOT}")
endfunction()
test_typed_references()

# A one-triangle GLB and a one-pixel PNG exercise two real exporters.
function(test_model_reference)
  set(TEST_ROOT "${TEST_ROOT}/model-reference")
  set(assets "${TEST_ROOT}/assets")
  set(resources "${TEST_ROOT}/resources")
  set(metadata "${TEST_ROOT}/metadata")
  file(MAKE_DIRECTORY "${assets}/schemas" "${TEST_ROOT}/game")
  file(COPY "${CMAKE_CURRENT_LIST_DIR}/fixtures/turret.glb" DESTINATION "${assets}/models")
  file(COPY "${CMAKE_CURRENT_LIST_DIR}/fixtures/brick.png" DESTINATION "${assets}/textures")
  file(WRITE "${TEST_ROOT}/game/turret.prism" [=[
namespace game;
import comet.AssetRef;
import comet.asset.Model;

struct Turret {
  @required @nonempty property AssetRef<Model> model;
}

struct Base {
  property AssetRef<Turret> turret;
}
]=])
  foreach(name asset asset_ref)
    generate("${name}" "${TYPES}/${name}.prism")
  endforeach()
  generate(turret "${TEST_ROOT}/game/turret.prism")
  set(schemas [=[["schemas/turret.schema.json","schemas/asset.schema.json",
                 "schemas/asset_ref.schema.json"]]=])
  set(turret [=[{"type":"game.Turret","schemas":@schemas@,"value":{"model":"models/turret.glb"}}]=])
  set(base [=[{"type":"game.Base","schemas":@schemas@,"value":{"turret":"turret.cdata"}}]=])
  foreach(name turret base)
    string(CONFIGURE "${${name}}" ${name} @ONLY)
    file(WRITE "${assets}/${name}.cdata" "${${name}}")
  endforeach()
  cook(0)

  # Changing the model rechecks the turret. The base still stores the same path.
  file(READ "${metadata}/base.cdata.meta" original)
  file(READ "${metadata}/turret.cdata.meta" old_turret)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 1)
  file(TOUCH "${assets}/models/turret.glb")
  cook(0)
  file(READ "${metadata}/base.cdata.meta" current)
  file(READ "${metadata}/turret.cdata.meta" new_turret)
  if(NOT current STREQUAL original OR old_turret STREQUAL new_turret)
    message(FATAL_ERROR "Unexpected invalidation through a path-only reference")
  endif()

  # All built-in model roles use the same typed check and JSON alias.
  foreach(role StaticModel Mesh Skeleton SkinnedMesh Animation)
    set(bad [=[
{"version":1,"entities":[
  {"id":"00000000-0000-0000-0000-000000000001","components":{
    "comet.scene.@role@":{"asset":"textures/brick.png"}
  }}
]}
]=])
    string(CONFIGURE "${bad}" bad @ONLY)
    file(WRITE "${assets}/bad.cscene" "${bad}")
    cook(1 DIAGNOSTIC "comet.scene.${role}.asset: expected comet.asset.Model, found comet.asset.Texture at textures/brick.png")
  endforeach()
  file(REMOVE "${assets}/bad.cscene")

  string(JSON invalid SET "${turret}" value model [["textures/brick.png"]])
  file(WRITE "${assets}/turret.cdata" "${invalid}")
  cook(1 DIAGNOSTIC "game.Turret.model: expected comet.asset.Model, found comet.asset.Texture at textures/brick.png")
  file(REMOVE_RECURSE "${TEST_ROOT}")
endfunction()
test_model_reference()
