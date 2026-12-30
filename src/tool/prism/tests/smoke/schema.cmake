# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

set(root "${TEST_ROOT}/schema")

file(MAKE_DIRECTORY "${root}")

file(WRITE "${root}/common.prism" [=[
namespace shared;
extern type Fixed<T, u8 N>;
extern const u32 Limit;
struct Item { property u32 id; }
]=])

file(WRITE "${root}/game.prism" [=[
namespace game;
import shared.Fixed;
import shared.Limit;
import shared.Item;
extern type Point { constructor(f32, f32); }
extern const u32 LocalLimit;
struct Player {
  property Health health;
  property Point origin = Point(0.5, 1.0);
  property Fixed<Fixed<Item, 2>, 3> items;
  property u32 count = Limit;
  property u64 maximum = 18446744073709551615;
}
struct Health {
  property f32 current;
  property f32 minimum = 0;
  property bool enabled = false;
}
]=])

set(input -i "${root}/game.prism" -I "${root}")
set(output "${root}/game.schema.json")

run_prism(TRUE ${input} -g schema -o "${output}")

file(READ "${output}" schema)

function(check_schema expected)
  string(JSON actual GET "${schema}" ${ARGN})

  if(NOT actual STREQUAL expected)
    message(FATAL_ERROR "Schema mismatch at ${ARGN}: '${actual}' != '${expected}'")
  endif()
endfunction()

check_schema(1 format_version)
check_schema(game namespace)

check_schema(shared.Fixed imports 0 name)
check_schema(u8 imports 0 parameters 1 type)
check_schema(shared.Limit imported_constants 0 name)

check_schema(game.LocalLimit external_constants 0 name)
check_schema(f32 external_types 0 constructors 0 1)

check_schema(game.Player types 0 name)
check_schema(game.Health types 0 properties 0 type)

check_schema(game.Point types 0 properties 1 default constructor)
check_schema(f32 types 0 properties 1 default parameter_types 0)
check_schema(0.5 types 0 properties 1 default arguments 0)

check_schema(shared.Item types 0 properties 2 type arguments 0 arguments 0)
check_schema(3 types 0 properties 2 type arguments 1 value)
check_schema(u8 types 0 properties 2 type arguments 1 type)

check_schema(shared.Limit types 0 properties 3 default constant)

check_schema(game.Health types 1 name)
check_schema(OFF types 1 properties 2 default)

string(JSON fields LENGTH "${schema}" types 1 properties 0)
string(JSON minimum GET "${schema}" types 1 properties 1 default)

if(NOT fields EQUAL 2 OR NOT minimum EQUAL 0 OR
   NOT schema MATCHES "18446744073709551615" OR schema MATCHES "common.generated.h")
  message(FATAL_ERROR "Lost a default, added an implicit one or leaked a header")
endif()

run_prism(TRUE ${input} -g schema -o "${output}" --header-path other.h -j 2)

file(READ "${output}" regenerated)

if(NOT schema STREQUAL regenerated)
  message(FATAL_ERROR "Schema output depends on header path or job count")
endif()

run_prism(FALSE ${input} -g schema -o "${output}" --bindings "${root}/common.prism")
require_diagnostic("schema generator does not accept bindings")

file(WRITE "${root}/owned.json" "{}")

run_prism(FALSE ${input} -g schema -o "${root}/owned.json")
require_diagnostic("refusing to overwrite non-generated output")

run_prism(FALSE ${input} -g cpp -o "${output}")
require_diagnostic("refusing to overwrite non-generated output")
