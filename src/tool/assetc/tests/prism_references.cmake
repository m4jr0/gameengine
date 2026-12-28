# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

# Use the same generate() and cook() helpers as the runtime fixture.
function(test_references)
  set(TEST_ROOT "${TEST_ROOT}/references")
  set(assets "${TEST_ROOT}/assets")
  set(resources "${TEST_ROOT}/resources")
  set(metadata "${TEST_ROOT}/metadata")
  file(MAKE_DIRECTORY "${assets}/schemas" "${TEST_ROOT}/game")
  file(COPY "${TYPES}/../../data/include/comet/data/scene/scene_entity_id.prism"
       DESTINATION "${TEST_ROOT}/game/")
  file(WRITE "${TEST_ROOT}/game/links.prism" [=[
namespace game;
import comet.Array;
import comet.StaticArray;
import comet.TString;
import comet.scene.SceneEntityId;

struct Group {
  @alias("to") @required property StaticArray<SceneEntityId, 2> targets;
}
@meta("scene.component", "game.Links")
struct Controller {
  @required property Array<Group> groups;
  @meta("asset.ref") @alias("files") property Array<TString> paths;
  property TString label;
}
struct Unused { property u32 id; }
struct Settings {
  @meta("asset.ref") property TString file;
}
]=])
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
      "groups":[{"to":["@id@21","@id@22"]}],"files":["b.txt"]}}}}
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
  # Even an omitted property must have a supported kind and path type.
  file(READ "${assets}/schemas/links.schema.json" schema)
  string(JSON invalid SET "${schema}" types 2 properties 0 metadata
    [[{"asset.ref":""}]])
  file(WRITE "${assets}/schemas/links.schema.json" "${invalid}")
  cook(1)
  string(JSON invalid SET "${schema}" types 1 properties 1 metadata
    [[{"asset.ref":"unsupported"}]])
  file(WRITE "${assets}/schemas/links.schema.json" "${invalid}")
  cook(1)
  file(WRITE "${assets}/schemas/links.schema.json" "${schema}")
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
  file(REMOVE_RECURSE "${TEST_ROOT}")
endfunction()
test_references()
