# Prism

Prism is a domain-specific language for defining structured data in Comet. You write the types and their rules in a `.prism` file. The Prism compiler (`prismc`) can generate two files from it.

* **C++ headers** define the types, validators and reflection information the game uses.
* **Prism schemas in JSON files** describe the same types, defaults and rules for tools. For instance, Comet's asset compiler (`assetc`) reads these generated schemas to validate game components without parsing Prism source or compiling game code.

In the future, we could also generate Rust bindings for an editor, or network message definitions.

Since Prism generates Comet structures, it builds independently of Comet to avoid circular dependencies. It uses C++20, **tomlplusplus** and **nlohmann_json**.

[Quick Start](#quick-start) · [Documentation](#documentation) · [Use Cases](#use-cases)

## Quick Start

Save this as `turret.prism` in the repository root.

```prism
namespace game;

enum Mode : u8 {
  Fixed = 1;
  Tracking = 2;
}

struct Turret {
  @required property Mode targeting = Mode.Fixed;

  @finite
  @min(0)
  @when(targeting == Mode.Tracking) @positive
  property f32 range = 0.0;
}
```

### Constraints

A fixed turret fires in one direction. A tracking turret aims at nearby targets, so it needs a positive detection range.

* `@required` means the input must specify `targeting`, even though the generated C++ member defaults to `Mode::Fixed`.
* `@finite` rejects infinity and NaN.
* `@min(0)` allows zero but rejects negative ranges.
* `@when(targeting == Mode.Tracking) @positive` rules out zero when tracking.

### Try It!

From the repository root, build the compiler and check the file.

**Linux (Bash)**

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug --target prismc

build/linux-debug/prismc -i turret.prism
```

**Windows (PowerShell)**

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug --target prismc

.\build\windows-debug\prismc.exe -i turret.prism
```

A valid file passes silently. If you want to see validation in action, try changing the default range to `-1.0` and running the last command again. You should see `default value violates validation bounds`.

## Documentation

[Types](#types) · [Constants](#built-in-constants) · [Annotations](#annotations) · [Bindings](#bindings) · [Schemas](#schemas) · [Editor Support](#editor-support) · [Build and Generate](#build-and-generate)

### Types

#### Primitive Types

| Kind | Types |
| --- | --- |
| Boolean | `bool` (`true` or `false`) |
| Signed integer | `s8`, `s16`, `s32`, `s64` |
| Unsigned integer | `u8`, `u16`, `u32`, `u64` |
| Floating point | `f32`, `f64` |

#### Non-Primitive Types

##### Structs

A `struct` groups properties. Put annotations above each property and use `=` to supply a default. Here, the minimum range can't exceed the maximum.

```prism
namespace game;

struct DetectionRange {
  @finite @min(0) @less_equal(maximum)
  property f32 minimum = 0.0;

  @finite @positive
  property f32 maximum = 10.0;
}
```

To use this type in another file, add `import game.DetectionRange;` after the namespace. You can then declare `property DetectionRange range;` inside a struct.

##### Enums

An `enum` gives names to integer values. Here, `u8` is the storage type.

```prism
namespace game;

enum Target : u8 {
  @reserved None = 0;
  Ground = 1;
  Air = 2;
}

struct Sensor {
  property Target target;
}
```

Without an explicit default, Prism picks the first non-reserved member, `Target.Ground`. Omit `@reserved` if a sensor can have no target. To let a sensor target both ground and air units, see [`@flags`](#flags).

##### External Types

Use `extern type` to describe a type that already exists in native code and `extern const` to expose a native constant.

```prism
namespace comet.entity;

extern type EntityId;
extern const EntityId kInvalidEntityId;
```

Comet also declares strings, containers and math types this way. [Bindings](#bindings) tell the generator where to find their C++ definitions.

#### Built-in Constants

Use these in compatible defaults and bounds without importing anything.

| Names | Meaning |
| --- | --- |
| `bool_min`, `bool_max` | `false`, `true` |
| Integer type + `_min` or `_max` | Smallest or largest value, e.g. `s16_min`, `u32_max` |
| `f32_min`, `f64_min` | Smallest positive normal value |
| `f32_lowest`, `f64_lowest` | Most negative finite value |
| `f32_max`, `f64_max` | Largest finite value |
| `half_pi`, `pi`, `two_pi` | π/2, π, 2π |

### Annotations

Place annotations before the declaration they describe.

| Annotation | Meaning |
| --- | --- |
| `@alias("name")` | Give a property or enum member an authored spelling. |
| `@required` | Require an explicit key, even if a default exists. |
| `@meta("key", "value")` | Attach metadata to a struct or property. The value is optional. |
| `@reserved` | Keep a sentinel like `Unknown` available in C++ but invalid in data. |
| `@flags` | Treat an unsigned enum as a bit mask. |
| `@sized` | Enable length checks on an external type. |
| `@components(f32, x, y, z)` | Apply numeric rules to each named component of an external type. |
| `@finite` | Reject infinities and NaNs. |
| `@positive` | Require a value above zero. |
| `@negative` | Require a value below zero. |
| `@equal(n)` | Require the numeric value `n`. |
| `@not_equal(n)` | Exclude `n`. Repeat with distinct values to exclude several. |
| `@zero` | Shorthand for `@equal(0)`. |
| `@nonzero` | Shorthand for `@not_equal(0)`. |
| `@min(n)` | At least `n`. |
| `@max(n)` | At most `n`. |
| `@range(lo, hi)` | Between `lo` and `hi`, inclusive. |
| `@exclusive_min(n)` | Greater than `n`. |
| `@exclusive_max(n)` | Less than `n`. |
| `@nonempty` | Require a nonzero length. |
| `@max_length(n)` | Limit text to `n` Unicode code points or a collection to `n` elements. |
| `@max_length_bytes(n)` | Limit the encoded payload to `n` bytes. |
| `@less_than(other)` | Value < `other`. Both properties must have the same numeric type. |
| `@less_equal(other)` | Value ≤ `other`. Both properties must have the same numeric type. |
| `@greater_than(other)` | Value > `other`. Both properties must have the same numeric type. |
| `@greater_equal(other)` | Value ≥ `other`. Both properties must have the same numeric type. |
| `@when(condition)` | Apply one property constraint or a braced group of constraints when the condition is true. |
| `@message("text", "key")` | Customize the preceding constraint's diagnostic. The localization key is optional. |

You can combine annotations on the same property. For example, `@min(0) @max(10)` accepts values from 0 through 10.

* **Duplicates.** `prismc` rejects `@required @required`. Two lower bounds such as `@min(0) @min(5)` also fail with `duplicate validation bound`. The second one doesn't replace the first.
* **Contradictions.** No number can satisfy `@min(10) @max(5)` or `@positive @max(0)`. Both fail with `validation bounds admit no representable value`.

The examples below explain selected annotations. See [Scene Management](#scene-management) for a complete example.

#### `@when`

The short form guards **one constraint**. In `@when(enabled) @positive @max(100)`, the maximum always applies. Line breaks don't change the scope. For readability, put unconditional rules first and start each `@when` on its own line.

Use braces when several rules share a condition. Here an enabled tracking turret needs an explicit, positive range. A disabled turret can keep its default range.

```prism
namespace game;

enum Mode : u8 { Fixed = 1; Tracking = 2; }

struct Turret {
  property bool enabled = true;
  property Mode targeting = Mode.Fixed;

  @finite
  @when(enabled && targeting == Mode.Tracking) {
    @required
    @positive @message("tracking needs a positive range", "turret.range.positive")
  }
  property f32 range = 0.0;
}
```

The closing brace restores the property's unconditional scope. Here `@finite` always applies. A message belongs to the rule immediately before it and must stay inside the same block.

A block needs at least one constraint. Keep `@alias` and `@meta` outside it. To combine conditions, use `@when(a && b)` instead of nesting blocks.

| Input | Result |
| --- | --- |
| `{"targeting":"Tracking"}` | Missing `range`. The default doesn't count as an explicit key. |
| `{"targeting":"Tracking","range":0}` | The key is present, but zero fails `@positive`. |
| `{"targeting":"Tracking","enabled":false}` | Valid. The range defaults to zero. |

Use the Prism name of another property in the same record, even if it's declared later or has a JSON alias. Compare it with a literal or enum member using `==` or `!=`. A Boolean can stand alone. Negation applies to a comparison or group, and `&&` binds more tightly than `||`. For example, `a || b && !c` means `a || (b && !c)`. Evaluation short-circuits from left to right.

**Migrating older declarations.** Replace `@positive_if(targeting, Mode.Tracking)` with `@when(targeting == Mode.Tracking) @positive`. A rule with a value keeps that argument, so `@equal_if(targeting, Mode.Fixed, 3)` becomes `@when(targeting == Mode.Fixed) @equal(3)`. Regenerate the C++ headers and schemas together.

Rules with the same condition share a scope. For example, `@when(enabled)` and `@when(enabled != false)` refer to the same Boolean case. Within each scope, Prism also checks the rules that always apply.

* `@positive @when(enabled) @exclusive_min(0)` repeats the same lower bound. Use `@min(0) @when(enabled) @positive` to allow zero only when disabled.
* `@less_than(limit) @when(enabled) @greater_equal(limit)` leaves no valid value when enabled. Changing `@less_than` to `@less_equal` allows equality.

Prism preserves operand order and checks distinct conditions separately. If several conditions hold at runtime, the value must satisfy all their rules.

Both generated C++ and dynamic schemas check values. Only an authoring reader can check `@required`, since a cooked record no longer says which keys the designer supplied. In C++, that reader passes its key lookup to `ValidatePrismPresence`.

#### `@max_length` and `@max_length_bytes`

Say a manifest stores a path and a list of related files. You can limit both the number of entries and the space they take in the cooked resource.

```prism
namespace game;

import comet.Array;
import comet.TString;

struct Manifest {
  @max_length(8) @max_length_bytes(9)
  property TString path;

  @max_length(2) @max_length_bytes(26)
  property Array<TString> files;
}
```

**Paths.** Comet uses `TString` for asset paths. Its C++ storage uses `tchar`, which is narrow on Linux and wide on Windows. Prism applies the same limits on both platforms.

| `path` | Unicode code points | UTF-8 bytes | Result |
| --- | ---: | ---: | --- |
| `café.txt` | 8 | 9 | Fits both limits |
| `cafe1.txt` | 9 | 9 | Exceeds the code point limit |
| `café.été` | 8 | 11 | Exceeds the byte limit |

A visible character can contain several code points. For example, writing `é` as `e` followed by the combining accent U+0301 uses two code points and three bytes. Prism preserves that spelling.

**Arrays.** `["a.txt", "b.txt"]` fits exactly. Each path takes five UTF-8 bytes plus its eight-byte length prefix. The array's own count is outside its 26-byte budget. Empty arrays use zero payload bytes. C++ padding and allocator storage don't count.

If you used `@max_length` to cap UTF-8 bytes on `TString`, switch that limit to `@max_length_bytes`. Regenerate the schemas and C++ headers together.

#### Numeric equality

Say a game reserves the first and last slot numbers. Each excluded value can have its own message.

```prism
struct Loadout {
  @nonzero @message("Select a slot.")
  @not_equal(u8_max) @message("The last slot is reserved.")
  property u8 slot = 1;
}
```

Equality is exact at the declared precision. Both signs of floating-point zero satisfy `@zero`. All four rules reject NaN. For a tolerance around zero, use a range such as `@range(-0.001, 0.001)`.

#### Constraints on array items

A constraint above `property` applies to the whole array. A constraint inside `<…>` applies to each item.

```prism
namespace game;

import comet.Array;

struct Scores {
  property bool ranked = false;

  @when(ranked) @nonempty
  @max_length(4)
  property Array<@nonempty Array<@range(1, 10) u8>> rounds;
}
```

A ranked game needs at least one round. The four-round limit and all item rules apply to every game. Each round needs at least one score, and each score must be between 1 and 10.

| `rounds` | Result |
| --- | --- |
| `[]` | Valid only when `ranked` is false. |
| `[[8], []]` | The second round fails `@nonempty` at `game.Scores.rounds[1]`. |
| `[[8], [5, 11]]` | The score 11 fails `@range` at `game.Scores.rounds[1][1]`. |

Both generated C++ and the schema reader use zero-based indices. Put `@when` on a property. To give each item its own condition, use an array of structs and put the condition on a property inside that struct.

Comet supports item constraints on `Array` and `StaticArray`. A custom C++ sequence needs a `sequence = true` binding, with the element type as its first argument. Tools using the schema also need a matching array layout.

#### `@alias`

Say your existing levels store the targeting mode under `"mode"`, but you'd like to call the member `targeting` in C++ without editing every level.

```prism
namespace game;

enum Mode : u8 {
  @alias("fixed") Fixed = 1;
  @alias("tracking") Tracking = 2;
}

struct Turret {
  @required @alias("mode") property Mode targeting = Mode.Fixed;
}
```

A tool reading `{"mode":"tracking"}` maps `mode` to `targeting` and `tracking` to `Mode.Tracking`. Constraints still refer to `targeting`.

Here's how a hypothetical Python tool might read the JSON directly.

```python
import json

turret = json.loads('{"mode":"tracking"}')
is_tracking = turret["mode"] == "tracking"
```

The equivalent C++ check reads the generated member on a decoded turret.

```cpp
bool IsTracking(const game::Turret& turret) {
  return turret.targeting == game::Mode::Tracking;
}
```

#### `@required`

Use `@required` when you want the designer to make an explicit choice. In the example above, `game::Turret{}` starts in fixed mode because we set the default to `Mode.Fixed`. As explained in [Enums](#enums), Prism would also pick `Fixed` here if we omitted the default.

In JSON, `{}` fails because the `"mode"` key is missing. Remove `@required` to let the default apply when the key is absent.

#### `@message`

In `Turret`, `@message` customizes the constraint immediately above it.

```prism
@finite
@min(0)
@when(targeting == Mode.Tracking) @positive
@message("tracking needs a positive range.")
property f32 range = 0.0;
```

If a tracking turret omits `range`, it defaults to zero and fails the guarded `@positive` check. A negative range fails `@min(0)` first, so you get the standard minimum diagnostic.

You can also supply a key, as in `@message("tracking needs a positive range.", "turret.range.positive")`. See [Editor Tools](#editor-tools-future-work) for a translation example.

#### `@reserved`

Say the engine uses `Target.None` to signal that a sensor has lost its target. That state is useful at runtime, but a designer **must** choose which units the sensor can detect. Marking `None` with `@reserved` keeps the member available in C++ while excluding it from valid data and Prism defaults.

#### `@flags`

Use `@flags` on an unsigned enum when several options can apply at once. Give each option one bit and combine them with `|`.

```prism
namespace game;

@flags
enum TargetFlags : u8 {
  @reserved None = 0x0;
  Ground = 0x1;
  Air = 0x2;
  Both = Ground | Air;
}
```

Here, `Both` combines `Ground` and `Air`, so its value is `0x3`.

#### `@meta`

`@meta` attaches a key and an optional string value to a struct or property. The tool reading the metadata decides what it means. For instance, Comet uses `@meta("scene.component")` to [identify components](#scene-management) and `assetc` uses `@meta("asset.ref")` to [track dependencies](#asset-dependencies).

### Public Headers

For the [Quick Start](#quick-start) example, `prismc -g cpp` writes the C++ definition of `game::Turret` to the output file you specify. Comet's [build helper](#integrating-prism-into-a-game) uses two headers when you enable `PUBLIC_HEADERS`.

* `turret.generated.h` contains the generated implementation. Its name and contents can change.
* `turret.h` is the public header. The build creates this wrapper unless you supply one beside `turret.prism`.

**Always include the public header in game code.** That way, your `main.cc` stays the same even if you later add your own wrapper.

```cpp
#include "turret.h"

int main() {
  const game::Turret turret{};
  return game::ValidatePrism(turret) ? 0 : 1;
}
```

### Bindings

Bindings describe how generated C++ code can use types defined outside Prism. They supply details such as which header to include, how to spell the type and which methods to call. Pass the TOML files to `prismc` with `--bindings`. Comet's [build helper](#integrating-prism-into-a-game) supplies its own bindings automatically.

#### A base with up to five turrets

Say each base in your game can hold up to five turrets. Here's how `base.prism` expresses that limit.

```prism
namespace game;

import comet.Array;
import game.Turret;

struct Base {
  @max_length(5) property Array<Turret> turrets;
}
```

Comet declares `@sized extern type Array<T>;` in [array.prism](../../comet/prism/types/array.prism). The `@sized` annotation allows length constraints on arrays. The [C++ bindings](../../comet/prism/cpp.toml) tell the generator how to get that length.

```toml
[native."comet"]
include = "comet/core/container/array.h"

[native."comet".types]
Array = { name = "::comet::Array", length = "GetSize", sequence = true, serialized_elements = true }
```

- `include` tells the generator which header to include.
- `name` gives the C++ type, so the member becomes `::comet::Array<::game::Turret>`.
- `length` turns `@max_length(5)` into a check against `value.turrets.GetSize()`.
- `sequence` tells the validator to walk the array and validate each turret.
- `serialized_elements` lets the Comet generator measure the serialized elements of `Array` and `StaticArray` when a byte limit is present. It counts bytes without allocating a second buffer.

#### Using an existing C++ class

Say your game already has a `game::PlayerName` class. You want to use it in a Prism `ScoreboardEntry` and limit names to 12 characters. You can reference the class without duplicating its definition in Prism.

Here's the binding in `game.toml`. Pass `--bindings game.toml` after Comet's bindings.

```toml
[native."game"]
include = "game/player_name.h"

[native."game".types]
PlayerName = { name = "::game::PlayerName", length = "GetLength" }
```

Here, `name` identifies the existing C++ class and `length` names its `GetLength()` method. In `scoreboard_entry.prism`, `@sized` lets you put a length constraint on any `PlayerName` property.

```prism
namespace game;

@sized extern type PlayerName;

struct ScoreboardEntry {
  @max_length(12) property PlayerName name;
}
```

The generated validator will call `value.name.GetLength()` to enforce the limit. The class chooses the unit returned by this method.

**Can `assetc` cook this entry?** The binding tells the C++ generator how to use `PlayerName`. It doesn't describe how to encode a name in a binary file. With this definition, `assetc` reports `game.ScoreboardEntry.name: missing layout for game.PlayerName`.

To cook `ScoreboardEntry` with this field, register the binary layout of `game.PlayerName` in `assetc`, rebuild the tool and provide matching [C++ serialization](#serialization-and-deserialization) in the game.

#### Measuring an asset path

The `path` in the [manifest example](#max_length-and-max_length_bytes) has two limits. Comet supplies both measurements through its `TString` binding.

```toml
[native."comet".types]
TString = { name = "::comet::TString", include = "comet/core/string/tstring.h", length = "GetLength", measure = "MeasureText" }
```

The generated validator calls `MeasureText()` once, checks `IsValid()` and compares `length` (code points) and `bytes` (UTF-8) against their limits. An emptiness check alone can use `GetLength()`, which counts native code units. A binding that only supplies `length` cannot enforce `@max_length_bytes`, so the C++ generator rejects that combination.

### Schemas

The `schema` generator writes a JSON file describing types, imports, defaults, constraints and metadata. External tools such as `assetc` can read those rules without parsing Prism source or compiling game code.

In the [five-turret example](#bindings), `prismc` turns `base.prism` into `base.schema.json`. The schema sets the five-turret limit per base, while the scene specifies each turret's targeting mode and range.

After a change to a `.prism` file, regenerate both outputs. `assetc` reads the updated JSON on the next cook. **Recompile the game too**, since its validators are compiled into the executable.

### Editor Support

To add or remove syntax highlighting, run the corresponding command from the repository root. On Windows, use `py -3` instead of `python3`.

```sh
python3 scripts/comet.py prism install vscode
python3 scripts/comet.py prism uninstall vscode
```

Replace `vscode` with the argument for your editor.

| Editor | Argument | Setup |
| --- | --- | --- |
| VS Code | `vscode` | Restart VS Code after installation. |
| CLion | `clion` | In Settings > Editor > TextMate Bundles, add the printed bundle directory. Remove the entry before uninstalling. |
| Visual Studio (Windows) | `vs` | Restart Visual Studio or reopen the file. |
| Vim | `vim` | Enable `filetype on` and `syntax on` if not already enabled. |
| Neovim | `nvim` | Restart Neovim. |

Use `--directory PATH` to override the editor's per-user installation directory.

### Build and Generate

#### Integrating Prism into a Game

Say you're building *Turrets Everywhere* as part of Comet's build. Here's a minimal target that checks a turret's default settings.

1. Put the [Quick Start](#quick-start) definition in `games/turrets_everywhere/types/turret.prism` and the [public header example](#public-headers) in `games/turrets_everywhere/main.cc`.
2. Add `add_subdirectory(games/turrets_everywhere)` to the root `CMakeLists.txt` after the `src/tool` subdirectory.
3. Define the game target in `games/turrets_everywhere/CMakeLists.txt` and register its Prism source directory.

```cmake
add_executable(turrets_everywhere main.cc)
comet_configure_target(turrets_everywhere)
target_link_libraries(turrets_everywhere PRIVATE comet)

comet_generate_prism(
  TARGET turrets_everywhere
  SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/types"
  PUBLIC_HEADERS
)
```

`comet_generate_prism` finds `.prism` files recursively under `SOURCE_DIR` and adds the generated C++ headers to `TARGET`. It already knows about Comet's types and bindings.

Run the check from the repository root. It exits with code zero for a valid default turret.

**Linux (Bash)**

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug --target turrets_everywhere

build/linux-debug/turrets_everywhere
```

**Windows (PowerShell)**

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug --target turrets_everywhere

.\build\windows-debug\turrets_everywhere.exe
```

<details>
<summary>Adding game bindings, import directories and handwritten public headers</summary>

For the [player name example](#using-an-existing-c-class), say `game.toml` sits beside the game's `CMakeLists.txt` and `include/game/player_name.h` defines the class. This version also looks for Prism imports in `shared` and lets you supply a handwritten `types/turret.h`.

```cmake
add_executable(turrets_everywhere main.cc)
comet_configure_target(turrets_everywhere)
target_link_libraries(turrets_everywhere PRIVATE comet)
target_include_directories(turrets_everywhere PRIVATE include types)

comet_generate_prism(
  TARGET turrets_everywhere
  SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/types"
  BINDINGS "${CMAKE_CURRENT_SOURCE_DIR}/game.toml"
  IMPORT_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/shared"
  PUBLIC_HEADERS
)
```

`BINDINGS` adds the game's mappings to Comet's. `IMPORT_DIRS` tells `prismc` where to look for additional Prism declarations. `target_include_directories` tells the C++ compiler where to find the native and handwritten headers.

</details>

This target generates C++ headers. For a scene that also needs a JSON schema, use the `schema` generator below.

#### Generating Files Manually

These commands assume you [built `prismc`](#try-it) and have `turret.prism` in the repository root.

```sh
# Check the file without generating anything.
build/linux-debug/prismc -i turret.prism

# Generate the C++ implementation and JSON schema.
build/linux-debug/prismc -i turret.prism \
  -g cpp --public-headers --bindings src/comet/prism/cpp.toml -o turret.generated.h \
  -g schema -o turret.schema.json
```

Each `-g` starts a group with its own output and bindings. Repeat `-I <dir>` for import roots. The `--public-headers` flag makes generated imports use public headers. When running `prismc` directly, supply your own `turret.h` wrapper around `turret.generated.h`. Only that wrapper needs to know the generated filename.

Batch mode uses `-g cpp --batch headers.tsv` with tab-separated input, output and logical header paths.

## Use Cases

[Scenes](#scene-management) · [Asset Cooking](#cooking-assets-with-assetc) · [Validation](#custom-validation) · [Serialization](#serialization-and-deserialization) · [Editor Tools](#editor-tools-future-work) · [Networking](#networking-future-work)

### Scene Management

In `turret.prism`, `@meta("scene.component")` lets a level designer place a turret directly on an entity.

```prism
namespace game;

enum Mode : u8 {
  @alias("fixed") Fixed = 1;
  @alias("tracking") Tracking = 2;
}

@meta("scene.component")  // Expose this type in a scene entity's components.
struct Turret {
  @required @alias("mode") property Mode targeting = Mode.Fixed;

  @finite
  @min(0)
  @when(targeting == Mode.Tracking) @positive
  @message("tracking needs a positive range.", "turret.range.positive")
  property f32 range = 0.0;
}
```

These commands generate the turret header and the schema the scene references.

```sh
mkdir -p assets/schemas

build/linux-debug/prismc -i turret.prism \
  -g cpp --public-headers --bindings src/comet/prism/cpp.toml -o turret.generated.h \
  -g schema -o assets/schemas/turret.schema.json
```

In `assets/arena.cscene`, the entity below has a tracking turret with a range of 10.

```json
{
  "version": 1,
  "schemas": ["schemas/turret.schema.json"],
  "entities": [{
    "id": "d0ba1e44-c1e8-47fa-9322-a345d01bc953",
    "components": {
      "game.Turret": {"mode": "tracking", "range": 10}
    }
  }]
}
```

By default, Comet combines the namespace and struct name into `game.Turret`. If your levels already use `game.Gun`, write `@meta("scene.component", "game.Gun")` above `struct Turret`. After regenerating the schema, the entity's `components` object uses that key.

```json
{
  "components": {
    "game.Gun": {"mode": "tracking", "range": 10}
  }
}
```

The cooked type is still `game.Turret`. You can see the same name in the C++ reflection data.

```cpp
#include "turret.h"

constexpr auto kTurretType{
    comet::reflection::ReflectionTraits<game::Turret>::kPrismName};  // "game.Turret"
```

### Cooking Assets with `assetc`

`assetc` uses generated schemas to validate game components and writes the results into a binary scene resource. The scene's `schemas` array lists the files for its components and their imports. All paths are relative to the asset root.

If you'd like to try it, run these commands from the repository root with the [example scene](#scene-management) and its generated schema in place.

```sh
cmake --build --preset linux-debug --target comet_assetc

build/linux-debug/comet_assetc --assets assets \
  --resources build/linux-debug/resources --metadata build/linux-debug/asset_metadata
```

<details>
<summary>Example diagnostics for the turret component</summary>

| Component JSON | Result | Diagnostic from `assetc` |
| --- | --- | --- |
| `{"mode":"fixed"}` | Valid | — |
| `{"mode":"tracking","range":10}` | Valid | — |
| `{"mode":"tracking"}` | Invalid | `game.Turret.range: tracking needs a positive range.` |
| `{"mode":"tracking","range":-5}` | Invalid | `game.Turret.range: expected a minimum of 0, got -5` |
| `{"range":10}` | Invalid | `game.Turret.targeting: missing required field mode` |

</details>

#### Asset Dependencies

Say a turret has a model and several firing sounds. Both are inputs to the scene, but only the model needs a specific exporter.

```prism
@meta("asset.ref", "model") property TString model_path;
@meta("asset.ref") property Array<TString> shot_sounds;
```

* **Typed references** specify an exporter kind. For `model_path`, `assetc` looks up `"model"` in the [exporter registry](../assetc/exporter/exporter_registry.cc) and checks that the file extension selects that exporter. So `models/turret.obj` passes the check and `sounds/shot1.wav` fails. An unknown kind is a schema error even if the property is omitted.
* **Untyped references** track a file without requiring an exporter. This works for sidecar files and other inputs such as the firing sounds. Each entry in `shot_sounds` is tracked separately.

Both forms require existing files under the asset root. Paths are relative to that root. Use `TString` for one path, or `Array<TString>` or `StaticArray<TString, N>` for several.

| Kind | Accepted extensions |
| --- | --- |
| `model` | `.obj`, `.fbx`, `.dae`, `.gltf`, `.glb` |
| `texture` | `.png`, `.jpg`, `.tga` |
| `shader` | `.cshader` |
| `shader_module` | `.comp`, `.vert`, `.frag` |
| `scene` | `.cscene`, `.cprefab` |
| `data` | `.cdata` |

<details>
<summary>Complete turret.prism and arena.cscene with asset references</summary>

This version of `turret.prism` uses `TString` for one model path and `Array<TString>` for the sound paths.

```prism
namespace game;

import comet.Array;
import comet.TString;

enum Mode : u8 {
  @alias("fixed") Fixed = 1;
  @alias("tracking") Tracking = 2;
}

@meta("scene.component")
struct Turret {
  @required @alias("mode") property Mode targeting = Mode.Fixed;

  @finite
  @min(0)
  @when(targeting == Mode.Tracking) @positive
  @message("tracking needs a positive range.", "turret.range.positive")
  property f32 range = 0.0;

  @meta("asset.ref", "model") property TString model_path;
  @meta("asset.ref") property Array<TString> shot_sounds;
}
```

The `-I` option lets `prismc` find the two imported types. Each import also needs its own schema.

```sh
mkdir -p assets/schemas

build/linux-debug/prismc -i turret.prism -I src/comet/prism/types \
  -g cpp --public-headers --bindings src/comet/prism/cpp.toml -o turret.generated.h \
  -g schema -o assets/schemas/turret.schema.json

# Generate the schemas for the imported types.
build/linux-debug/prismc -i src/comet/prism/types/array.prism \
  -g schema -o assets/schemas/array.schema.json

build/linux-debug/prismc -i src/comet/prism/types/tstring.prism \
  -g schema -o assets/schemas/tstring.schema.json
```

The corresponding `assets/arena.cscene` references all three schemas and supplies the actual paths.

```json
{
  "version": 1,
  "schemas": [
    "schemas/array.schema.json",
    "schemas/tstring.schema.json",
    "schemas/turret.schema.json"
  ],
  "entities": [{
    "id": "d0ba1e44-c1e8-47fa-9322-a345d01bc953",
    "components": {
      "game.Turret": {
        "mode": "tracking",
        "range": 10,
        "model_path": "models/turret.obj",
        "shot_sounds": ["sounds/shot1.wav", "sounds/shot2.wav"]
      }
    }
  }]
}
```

</details>

Repeated references count once for dependency tracking. Each occurrence still contributes to the array's serialized size.

During an incremental cook, `assetc` compares the recorded file stamps with the current ones. Replacing `sounds/shot1.wav` or editing `models/turret.obj` triggers a recook of `arena.cscene` even if the scene itself hasn't changed. The same dependency tracking applies to prefabs and standalone `.cdata` records.

### Custom Validation

Say a level limits visibility to 20 metres in fog. The turret's own rules still apply, but the visibility limit depends on the level. Game code can combine the generated validator with that extra check.

```cpp
#include "turret.h"

bool CanPlaceTurret(const game::Turret& turret, comet::f32 visibility) {
  if (!game::ValidatePrism(turret)) return false;
  return turret.targeting != game::Mode::Tracking || turret.range <= visibility;
}
```

A tracking turret with a range of 30 passes Prism's rules but fails `CanPlaceTurret(turret, 20.0f)`. The game calls this function when placing the turret.

**`assetc` doesn't run your game's custom C++ validators.** It checks the Prism rules in the schema. Your game decides when to call `CanPlaceTurret`.

### Serialization and Deserialization

To save and restore a turret in C++, you can use Comet's binary archives. The Prism C++ generator provides reflection information, so the archives can read and write each property in declaration order without a handwritten serializer.

```cpp
#include "comet/core/serialization/serialization.h"
#include "turret.h"

bool SaveTurret(comet::serialization::BinaryWriter& writer,
                const game::Turret& turret) {
  return game::ValidatePrism(turret) &&
         comet::serialization::Serialize(writer, turret);
}

bool LoadTurret(comet::serialization::BinaryReader& reader,
                game::Turret& turret) {
  game::Turret decoded{};
  if (!comet::serialization::DeserializeExact(reader, decoded) ||
      !game::ValidatePrism(decoded)) {
    return false;
  }

  // Use std::move(decoded) if Turret owns a buffer such as an Array.
  turret = decoded;
  return true;
}
```

Give `DeserializeExact` a buffer containing just one turret. It rejects trailing bytes. `ValidatePrism` checks the gameplay rules before the new settings replace the old ones. This turret holds only an enum and a float, so a plain assignment copies both values.

#### What goes into the buffer?

Here's the [Quick Start](#quick-start) definition again so you can match each property to its bytes.

```prism
namespace game;

enum Mode : u8 {
  Fixed = 1;
  Tracking = 2;
}

struct Turret {
  @required property Mode targeting = Mode.Fixed;

  @finite
  @min(0)
  @when(targeting == Mode.Tracking) @positive
  property f32 range = 0.0;
}
```

A tracking turret with a range of `10.0` takes five bytes. Comet writes the properties in declaration order, leaving out field names, JSON aliases and C++ struct padding.

| Property | Stored as | Bytes in hexadecimal |
| --- | --- | --- |
| `targeting` | `Mode::Tracking` has the underlying `u8` value `2` | `02` |
| `range` | `10.0f` has the `f32` bit pattern `0x41200000` | `00 00 20 41` |

* `Scalar` covers booleans, fixed-width integers and floating-point values. Comet writes integers and floating-point bit patterns in little-endian order. Scoped enums use their underlying integer type by default. Unscoped enums require explicit serialization traits.
* A `bool` occupies one byte. The reader accepts only `0` and `1`, so it checks every boolean even in an array.
* An `Array<T>` starts with a `u64` element count. To read a nonempty array, give `BinaryReader` an allocator and sufficient allocation and element budgets.
* `BulkScalar` means Comet can copy the array elements in one block. This works for trivially copyable scalars other than `bool` when the machine is little-endian or the element occupies one byte (endianness makes no difference for a single byte).

Comet stores a `TString` as a `u64` byte count followed by UTF-8 bytes. For the path `café.txt`, `@max_length_bytes` counts the nine bytes of text. The complete string occupies 17 bytes including its prefix.

#### Custom readers and writers

For a non-scalar type like [`PlayerName`](#using-an-existing-c-class), specialize `comet::serialization::SerializationTraits<game::PlayerName>`. Comet detects each direction independently.

* `HasCustomWriter` looks for `Write(archive, value)`. A templated writer can use the same logic to count bytes with `SizeArchive` and emit them with `BinaryWriter`.
* `HasCustomReader` looks for `Read(reader, value)`. It must consume the same fields in the same order. Custom readers count toward the nesting limit because they can read other objects.

These hooks take precedence over the default enum and reflection logic. They apply to C++ archives. A separate tool like `assetc` still needs to know the type's binary layout.

### Editor Tools (Future Work)

A future editor could use the enum to build a mode dropdown, set the range field's minimum from `@min(0)` and display validation errors beside that field. A Rust generator could expose the same types to the editor.

To support French, the editor could keep a translation in `fr.json` and use the optional key from `@message("tracking needs a positive range.", "turret.range.positive")` to find it.

```json
{"turret.range.positive": "La portée doit être positive en mode tracking."}
```

The editor would handle translation. In pseudocode, it could fall back to the original message like this.

```text
key = diagnostic.violation.GetMessageKey()
message = translations.get(key, diagnostic.violation.GetMessage())
```

### Networking (Future Work)

Say a multiplayer game needs to replicate a turret's mode and range. A future generator could emit matching packet readers and writers for the client and server. The game would still decide which changes to send and how to encode them. The network transport would handle authentication and encryption.
