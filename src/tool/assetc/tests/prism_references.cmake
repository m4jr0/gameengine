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
  # Only the game schema changes. The native test still has a default of 3.
  file(READ "${links}" source)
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
  # Even an omitted property must have a supported kind and path type.
  string(REPLACE "property u32 id;" [[@meta("asset.ref") property u32 id;]]
    invalid "${revised}")
  file(WRITE "${links}" "${invalid}")
  generate(links "${links}")
  cook(1)
  string(REPLACE [[@meta("asset.ref")]] [[@meta("asset.ref", "unsupported")]]
    invalid "${revised}")
  file(WRITE "${links}" "${invalid}")
  generate(links "${links}")
  cook(1)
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
