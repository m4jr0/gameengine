# Prism

Prism is a domain-specific language for defining structured data in Comet. You write the types and their rules in a `.prism` file. The Prism compiler (`prismc`) can generate two files from it.

* **C++ headers** define the types, validators and reflection information the game uses.
* **Prism schemas in JSON files** describe the same types, defaults and rules for tools. For instance, Comet's asset compiler (`assetc`) reads these generated schemas to validate game components without parsing Prism source or compiling game code.

In the future, we could also generate Rust bindings for an editor, or network message definitions.

Since Prism generates Comet structures, it builds independently of Comet to avoid circular dependencies. It uses C++20, **tomlplusplus** and **nlohmann_json**.

[Quick Start](#quick-start) · [Documentation](#documentation) · [Use Cases](#use-cases)

## Quick Start

To try Prism out, save this as `turret.prism` in the repository root:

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

A fixed turret fires in one direction. A tracking turret aims at nearby targets, so it needs a **positive** detection range.

* `@required` means the input **must** specify `targeting`, even though the generated C++ member defaults to `Mode::Fixed`.
* `@finite` rejects infinity and NaN.
* `@min(0)` allows zero, but rejects negative ranges.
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

A `struct` groups properties together. Put annotations above each property, and use `=` to supply a default.

For example, in the code block below, the minimum range can't exceed the maximum:

```prism
namespace game;

struct DetectionRange {
  @finite @min(0) @less_equal(maximum)
  property f32 minimum = 0.0;

  @finite @positive
  property f32 maximum = 10.0;
}
```

To use the `DetectionRange` in another file, add `import game.DetectionRange;` after the namespace. You can then declare `property DetectionRange range;` inside a `struct`.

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

Without an explicit default, Prism picks the **first non-reserved member**, `Target.Ground`.

In this example, `@reserved` prevents `Target` from having `None` as an authored value.

If you want to let a sensor target both ground and air units, you can use [`@flags`](#flags) instead.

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
| `@when(condition)` | Apply **one property constraint** or a **braced group of constraints** when the condition is true. |
| `@message("text", "key")` | Customize the preceding constraint's diagnostic. The localization key is optional. |

You can combine annotations on the same property. For example, `@min(0) @max(10)` accepts values from `0` through `10`.

* **Duplicates.** `prismc` rejects `@required @required`. Two lower bounds such as `@min(0) @min(5)` also fail with `duplicate validation bound`. **The second one doesn't replace the first.**
* **Contradictions.** No number can satisfy `@min(10) @max(5)` or `@positive @max(0)`. Both fail with `validation bounds admit no representable value`.

#### Constraints on array items

A constraint above `property` applies to the whole array. A constraint inside `<…>` applies to each item. For instance:

```prism
namespace game;

import comet.Array;

struct Scores {
  property bool ranked = false;

  @max_length(4)
  @when(ranked) @nonempty
  property Array<@nonempty Array<@range(1, 10) u8>> rounds;
}
```

A ranked game needs at least one round. The four-round limit and all item rules apply to every game. Each round needs at least one score, and each score must be between `1` and `10`.

Prism supports item constraints on `Array` and `StaticArray`.

#### Annotation Specifics

##### `@when`

The short form guards **one constraint**. In `@when(enabled) @positive @max(100)`, the maximum always applies.

**Line breaks don't change the scope.**

For readability, put unconditional rules first and start each `@when` on its own line.

When several rules share a condition, you can use braces (akin to several statements in an `if` block). You can also nest another `@when` inside the block if needed.

For example, say every enabled turret needs a nonnegative range, and tracking turrets also need the designer to enter a positive value:

```prism
namespace game;

enum Mode : u8 { Fixed = 1; Tracking = 2; }

struct Turret {
  property bool enabled = true;
  property Mode targeting = Mode.Fixed;

  @finite
  @when(enabled) {
    @min(0)
    @when(targeting == Mode.Tracking) {
      @required
      @positive @message("tracking needs a positive range.", "turret.range.positive")
    }
  }
  property f32 range = 0.0;
}
```

* `@finite` always applies, even to a disabled turret.
* `@min(0)` applies whenever the turret is enabled.
* `@required` and `@positive` apply only when **both** conditions hold, just as if you'd written `@when(enabled && targeting == Mode.Tracking)`.

The inner `@when` can also use the short form if it guards just one constraint.

For more complex conditions, `!`, `&&`, `||` and parentheses are supported.

Also, rules with the same condition **share a scope**. For example, `@when(enabled)` and `@when(enabled != false)` refer to the same Boolean case. **Within each scope**, Prism also checks the rules that always apply.

`@alias` and `@meta` describe how tools interpret a property, which means **they are not compatible within a `@when` annotation**.

##### `@alias`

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

A tool reading `{"mode":"tracking"}` maps `mode` to `targeting` and `tracking` to `Mode.Tracking`, while constraints still refer to `targeting`.

Here's how a hypothetical Python tool might read a `mode` (alias) property in a JSON string:

```python
import json

turret = json.loads('{"mode":"tracking"}')
is_tracking = turret["mode"] == "tracking"
```

The equivalent C++ check reads the generated `targeting` (Prism name) member on a decoded turret:

```cpp
bool IsTracking(const game::Turret& turret) {
  return turret.targeting == game::Mode::Tracking;
}
```

##### `@required`

Use `@required` when you want the designer to make an explicit choice.

In the previous example, an empty object `{}` would fail, because the JSON key `"mode"` is missing. In C++, `game::Turret{}` still initializes `targeting` to `Mode::Fixed` without complaining.

##### `@message`

In `Turret`, `@message` customizes the constraint immediately before it.

```prism
@finite
@min(0)
@when(targeting == Mode.Tracking) @positive
@message("tracking needs a positive range.")
property f32 range = 0.0;
```

If **any** turret omits `range`, it defaults to zero.

If a **tracking** turret does not provide a positive range, the guarded `@positive` check then reports `tracking needs a positive range.`

If a **tracking** turret provides a (non-zero) negative range, `@min(0)` fails first, so you get `@min`'s default error message.

You can also supply a key for i18n, as in `@message("tracking needs a positive range.", "turret.range.positive")`. See [Editor Tools](#editor-tools-future-work) for a translation example.

##### `@reserved`

This annotation prevents enum members from being authored.

Say the engine uses `Target.None` to signal that a sensor has lost its target.

This makes sense at runtime, but data-wise, we might want a game designer to pick a specific value between `Target.Ground` and `Target.Air`, where `Target.None`is a forbidden value that can't be authored.

We can express this intent in Prism:

```prism
namespace game;

enum Target : u8 {
  @reserved None = 0;
  @alias("ground") Ground = 1;
  @alias("air") Air = 2;
}
```

Only non-reserved members can have an alias.

##### `@flags`

Use `@flags` on an unsigned `enum` when several options can apply at once. Give each option one bit and combine them with `|`.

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

##### `@meta`

`@meta` attaches a key and an optional string value to a `struct` or property. This is completely agnostic: it's the tool reading the metadata that decides what it means. For instance, Comet uses `@meta("scene.component")` to [identify components](#scene-management) and `assetc` uses `@meta("asset.ref")` to [track dependencies](#asset-dependencies).

### Public Headers

For the [Quick Start](#quick-start) example, `prismc -g cpp` writes the C++ definition of `game::Turret` to the output file you specify.

When you enable `PUBLIC_HEADERS`, Comet's [build helper](#integrating-prism-into-a-game) uses two headers:
* `turret.generated.h` contains the generated implementation. Its name and contents can change. **This should not be included in your code.**
* `turret.h` **is the public header**.

**Always include the public header in game code.** Other generated files might be subject to change and belong to implementation details. For example:

```cpp
#include "turret.h"
#include "turret.generated.h" // Don't.

int main() {
  const game::Turret turret{};
  return game::ValidatePrism(turret) ? 0 : 1;
}
```

### Bindings

Bindings are TOML files that describe how generated C++ code can use types defined outside Prism. They supply details such as which header to include, how to spell the type and which methods to call.

Bindings are provided to `prismc` with the `--bindings` option. Comet's [build helper](#integrating-prism-into-a-game) supplies its own bindings automatically.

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
- `serialized_elements` lets the Comet generator measure the serialized elements of `Array` and `StaticArray` when a byte limit is present.

#### Using an existing C++ class

Say your game already has a `game::PlayerName` class. You want to use it in a Prism `ScoreboardEntry` and limit names to 12 Unicode code points.

You can reference the class without duplicating its definition in Prism.

Here's the binding in `game.toml`, which should be passed with `--bindings game.toml` after Comet's bindings.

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

The generated validator compares `value.name.GetLength()` with `12`.

The class chooses what `GetLength()` counts. To agree with Prism's dynamic UTF-8 validation, it should count **Unicode code points**. For example, `André` has five code points and six UTF-8 bytes.

The TOML binding only guides C++ generation. Cooking this record with stock `comet_assetc` would report `game.ScoreboardEntry.name: missing layout for game.PlayerName`. The tool needs the **binary layout**, which specifies what bytes to write and in what order.

For example, Comet's standard UTF-8 layout stores `André` in 14 bytes.

| Part | Bytes in the cooked file (hex) |
| --- | --- |
| Number of UTF-8 bytes, stored as a little-endian `u64` | `06 00 00 00 00 00 00 00` |
| UTF-8 text, without a trailing null | `41 6e 64 72 c3 a9` |

#### Registering a native layout or codec

If your C++ reader already expects those 14 bytes, register that layout in a [game asset compiler](#building-a-game-asset-compiler). Comet installs its built-in layouts and exporters when you construct `Compiler`.

```cpp
#include "comet/tool/assetc/compiler.h"

int main(int argc, char** argv) {
  comet::tool::assetc::Compiler compiler{};
  if (!compiler.RegisterLayout("game.PlayerName", prism::schema::Container::Utf8)) {
    return 1;
  }
  return compiler.Run(argc, argv);
}
```

Say the game instead stores the byte count in a single `u8`. Now `André` occupies seven bytes, starting with `06 41 6e`. Use `compiler.RegisterCodec<PlayerNameCodec>()` and implement the matching [C++ serialization](#serialization-and-deserialization) in the game. The [test game's RankCodec](../../tests/asset_compiler_game/main.cc) and [reader traits](../../tests/asset_compiler_game/native.h) show both sides of a custom encoding.

- `kName` identifies the external type. `kLayout` describes its logical value, such as UTF-8 text, a scalar or a tuple.
- An optional static `Validate` checks the value on JSON input, serialization and deserialization. It can also be the only callback.
- Static `Encode` and `Decode` work in pairs. Each writes or reads one value. Prism handles surrounding records and arrays, including their element limits.
- Registration closes when cooking starts. Callbacks can run concurrently and must be deterministic. Check lengths before allocating, including `CodecReader::MaxTextBytes()` when expanding text. Prism may call `Encode` to measure an array before writing it.
- Start `kRevision` at 1 and increment it whenever callback behavior changes. The next cook checks the layout and revision for each game type declared in an asset's schemas. Custom exporters can track the same dependencies with `context.GetValueCodec(registry)`.

#### Measuring an asset path

With Comet's `TString` you can limit both measurements. The path `café.txt` fits exactly, with eight code points and nine UTF-8 bytes:

```prism
namespace game;

import comet.TString;

struct Manifest {
  @max_length(8) @max_length_bytes(9) property TString path;
}
```

Comet supplies both measurements through its `TString` binding:

```toml
[native."comet".types]
TString = { name = "::comet::TString", include = "comet/core/string/tstring.h", length = "GetLength", measure = "MeasureText" }
```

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

Say you're building a game named *Turrets, Turrets Everywhere!* as part of Comet's build. Here's a minimal target that checks a turret's default settings:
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

`comet_generate_prism()` finds `.prism` files recursively under `SOURCE_DIR` and adds the generated C++ headers to `TARGET`. Of course, it already knows about Comet's own types and bindings.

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

This target generates C++ headers. To generate JSON schemas in the same pass, add `SCHEMA_DIR` as shown below. The same option works with `comet_generate_prism()` and `comet_add_asset_compiler()`.

#### Building a Game Asset Compiler

**Use `comet_assetc` by default.** Adding a Prism record, enum or scene component only requires its schemas and imports if every native type already has a supported layout.

**Build a game compiler** when cooking needs game code, such as a new file format, an external type with a new qualified name or a native validation callback. Link the same static library into your tool. The stock executable stays independent.

For example, the [test game](../../tests/asset_compiler_game) registers a `.weapon` exporter, a bounded UTF-8 layout for `game.WeaponName` and a custom codec for `game.Rank`. Its entry point can share Comet's command line.

```cpp
#include "comet/tool/assetc/compiler.h"
#include "rank_codec.h"
#include "weapon_exporter.h"

int main(int argc, char** argv) {
  comet::tool::assetc::Compiler compiler{};
  if (!compiler.RegisterExporter<WeaponExporter>() ||
      !compiler.RegisterLayout("game.WeaponName", prism::schema::BoundedUtf8{32}) ||
      !compiler.RegisterCodec<RankCodec>()) {
    return 1;
  }
  return compiler.Run(argc, argv);
}
```

Register everything on the main thread before the first cook. A failed registration returns `false` and leaves the original registration intact. Each cook constructs one exporter per registered type and destroys it after processing.

The compiler walks source files and their content dependencies on one fiber. An exporter can schedule work in parallel. Keep the shared codec and game state read-only. Give each job its own scratch storage and synchronize any writes to the same context, including calls to `TrackDependency`. Join the jobs before returning from `PopulateFiles` so the compiler can safely publish the results.

##### Adding an exporter

The [weapon exporter](../../tests/asset_compiler_game/main.cc) illustrates the contract in [AssetExporter](../assetc/include/comet/tool/assetc/asset_exporter.h).

- Declare `static constexpr comet::CTStringView kExtensions[]{COMET_TCHAR("weapon")}`. Each lowercase extension has one owner. The compiler reserves `meta` for its own files.
- Declare the [source type](#source-types-and-subassets) each extension supplies through `DescribeAssetTypes`. Override `IsCompatible` to narrow the accepted extensions.
- In `PopulateFiles`, read `context.asset_descr.asset_abs_path`. Call `context.TrackDependency("balance.txt")` **before** reading a sidecar. It returns the resolved path and records the dependency for incremental cooks. An empty path fails the export.
- Pack resources using `context.allocator`. Transfer a completed file with `context.files.PushLast(std::move(file))` to avoid copying its buffers. An empty result signals failure unless you set `context.source_only` for a validated input that intentionally emits nothing.
- For exporter-specific invalidation, save a revision in `context.asset_descr.metadata` and check it in `AreInputsCurrent`. Returning `false` requests a recook. The compiler already checks the source, tracked dependencies, registered codec revisions and missing outputs.

##### Reference and content dependencies

Say a weapon reads a balance table and stores the path to its icon. A custom exporter can declare both uses in `PopulateFiles`.

```cpp
const auto balance{context.TrackDependency("balance.cdata")};
const auto icon{context.TrackDependency(
    "icons/axe.png", comet::tool::assetc::DependencyKind::Reference)};
if (balance.IsEmpty() || icon.IsEmpty()) return;
```

- **Reference** checks the file itself. Changing `icons/axe.png` rechecks the weapon. Changes to the icon's own inputs stop at the icon. Prism `AssetRef<T>` fields use this behavior automatically and also check the source type.
- **Content** is the default for `TrackDependency`. If a change to the balance table's inputs causes it to be re-exported, the weapon is rebuilt too. A raw file without an exporter has only its own timestamp.

Both calls return source paths. Read those files directly during export. The compiler resolves content dependencies after `PopulateFiles` returns and before publishing the consumer. It processes each source once per cook and rejects content cycles. Stored paths may refer back to each other. When a file serves both purposes, content takes precedence.

The compiler checks modification times for source files and dependencies. If you restore different bytes with the same timestamps, use `--force`. A change to a custom exporter's algorithm also needs a revision check in `AreInputsCurrent` or a forced cook.

##### Source types and subassets

The extension selects an exporter. The exporter describes what each format represents. For example, the test game's `.weapon` files represent the Prism record `game.Weapon`. Inside `WeaponExporter`, the declaration uses the qualified name from generated reflection.

```cpp
static constexpr comet::tool::assetc::AssetTypes DescribeAssetTypes(
    comet::CTStringView) {
  return {.source = comet::asset::kPrismAssetType<game::Weapon>};
}
```

A game can also declare a native type with `comet::asset::AssetType{"game.Dialogue"}`. Compatibility requires the same domain (native or Prism record) and the same case-sensitive qualified name. Several formats can share an identity. Each exporter supplies its declarations at compile time alongside its extensions.

Inside `PopulateFiles`, `context.GetAssetTypes(path)` queries the selected exporter without opening the file or tracking a dependency.

- `HasSource()` accepts any declared source, including authoring-only prefabs. Ordinary sidecars can still be tracked with `TrackDependency`.
- `CheckSource(expected)` compares the whole source. A `.cdata` file needs inspection for a Prism record. Pass its actual root declaration to `MatchesRecord(expected, root)` to distinguish a weapon from another record in the same schema.
- `CanContain(expected)` checks whether a format can expose a subasset of that type. For example, `eve.fbx` is a model. Selecting a mesh also requires a persistent mesh ID and a check that it exists in that model. A model can contain zero animation clips.

A model may cook into a static or skeletal model resource and additional resources. Meshes can live inside the model. The source type stays the same regardless of the cooked resource types, and loading a resource gives it a separate runtime handle.

##### Linking the tool

In a separate project, configure Comet's dependencies in the parent build before adding Comet. A tools-only build can use the following setup with a Comet checkout under `comet/`.

```cmake
cmake_minimum_required(VERSION 3.21)
project(TurretsEverywhere LANGUAGES C CXX)

set(COMET_BUILD_FOUNDATION_ONLY ON)
set(COMET_BUILD_TESTS OFF)
add_subdirectory(comet EXCLUDE_FROM_ALL)

comet_add_asset_compiler(
  TARGET turrets_assetc
  SOURCES main.cc weapon_exporter.cc
  PRISM_DIR types
  BINDINGS game.toml
  IMPORT_DIRS imports
  SCHEMA_DIR "assets/schemas"
  SCHEMA_IMPORTS imports/native.prism
    comet/src/comet/prism/types/array.prism
    comet/src/comet/prism/types/asset.prism
    comet/src/comet/prism/types/asset_ref.prism
)
```

Only `TARGET` and `SOURCES` are required. If you already have a tool target, you can link it directly with `target_link_libraries(turrets_assetc PRIVATE Comet::AssetCompiler)`.

- `PRISM_DIR` selects game declarations for C++ generation. `BINDINGS` adds your TOML files to Comet's bindings. `IMPORT_DIRS` adds search roots.
- `SCHEMA_DIR` selects a generated output directory relative to the current **build** directory. A file under `types/weapons/axe.prism` produces `assets/schemas/weapons/axe.schema.json`. `SCHEMA_IMPORTS` also emits schemas for explicitly listed imports, such as `assets/schemas/native.schema.json`.
- With the example above, stage the game's authored files under the build's `assets/` directory and run the tool from the build directory. Scenes and data files list paths relative to that asset root, including imported schemas.

`Run(argc, argv, defaults)` accepts [CompilerOptions](../assetc/include/comet/tool/assetc/compiler.h). CLI paths override the defaults. For programmatic cooking, `Compile(options)` skips argument parsing.

Optional hooks initialize game state before workers start and release it after workers join. Exporters can read that state through `context.user_data`. Both hooks run on the calling thread with Comet's allocator attached. If initialization fails, it must clean up its own partial state. Call the compiler outside a running engine. Overlapping or recursive cooks fail before initializing services.

You can build the test game independently with the same dependencies as Comet. Its reader links only to `comet_data` and checks the cooked weapons and scene against the game's generated C++ types.

```sh
cmake -S src/tests/asset_compiler_game -B build/weapon-game \
  -DCOMET_SOURCE_DIR="$PWD" -DCMAKE_BUILD_TYPE=Debug

cmake --build build/weapon-game --config Debug

ctest --test-dir build/weapon-game -C Debug --output-on-failure
```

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

`assetc` uses Prism's generated schemas to validate game components and writes the results into a binary scene resource. The scene's `schemas` array lists the files for its components and their imports. All paths are relative to the asset root.

#### Typed asset paths

An `AssetRef<T>` owns an asset-relative path. The type argument says what you expect to find at that path. For example, a turret can reference a model, several textures and a preview of any source type.

```prism
namespace game;

import comet.Array;
import comet.AssetRef;
import comet.asset.Any;
import comet.asset.Model;
import comet.asset.Texture;

struct Turret {
  @required @nonempty property AssetRef<Model> model;
  property Array<@nonempty AssetRef<Texture>> textures;
  property AssetRef<Any> preview;
}
```

```json
{
  "model": "models/turret.obj",
  "textures": ["textures/metal.png"],
  "preview": "previews/turret.png"
}
```

The C++ field `turret.model.path` is a `TString`. Copying the reference copies its path. Loading and releasing resources remains the resource system's job. The generated C++ type and the schema retain the target type, so the binary payload needs only the usual UTF-8 string. A game record such as `Weapon` can also be a target.

`AssetRef<Any>` corresponds to `comet::AssetRef<>`. Empty paths mean unset. Use `@required` for explicit presence and `@nonempty` to require a path. Nonempty paths must be canonical, such as `models/turret.obj`. Include the schemas for `asset_ref.prism`, `asset.prism` and any other imports when cooking.

`assetc` discovers these paths in Prism records and scene components, including nested arrays. It checks each nonempty path against the source type declared by its exporter. For `AssetRef<Weapon>`, a `.cdata` file must declare `game.Weapon` as its root record. Importing the weapon schema alone is insufficient. `AssetRef<Any>` accepts any declared source, including prefabs.

The compiler tracks each distinct path once per consumer and checks every use against its own target. In a scene, the effective path after prefab overrides determines the dependency. If the file or a referenced record's schema changes, the next incremental cook rebuilds the consumer.

For example, a base references a turret that references a model. Editing the model rechecks the turret. The base still stores the same turret path, so it stays untouched. A scene that inspects the model's meshes or skeleton also depends on its [contents](#reference-and-content-dependencies). Changing an external geometry buffer rebuilds both the model and that scene.

Comet's built-in model components use `AssetRef<Model>`. The alias keeps the JSON key `"asset"` while the Prism property stays `asset_path`. Mesh IDs, skeleton owners and clip names select parts of that model separately.

```prism
@alias("asset")
@required @nonempty
property AssetRef<Model> asset_path;
```

#### Game-defined references

The [test game](../../tests/asset_compiler_game) equips a character with weapons. Here is a shortened version of its [loadout](../../tests/asset_compiler_game/types/loadout.prism).

```prism
namespace game;

import comet.Array;
import comet.AssetRef;
import game.Weapon;

@meta("scene.component")
struct Loadout {
  @required @nonempty property AssetRef<Weapon> primary;
  @required @nonempty property AssetRef<Weapon> secondary;
  @required property Array<@nonempty AssetRef<Weapon>> inventory;
}
```

In an entity's `components` object, two formats can supply the same type.

```json
{
  "game.Loadout": {
    "primary": "axe.weapon",
    "secondary": "sword.cdata",
    "inventory": ["dagger.weapon", "axe.weapon"]
  }
}
```

The [game exporter](#source-types-and-subassets) declares that `.weapon` files represent `game.Weapon`. For `sword.cdata`, the Prism exporter reads the document's `"type": "game.Weapon"`. A game using only `.cdata` with supported native layouts can use stock `comet_assetc`.

The [weapon](../../tests/asset_compiler_game/types/weapon.prism) also references a built-in prefab and a game-defined enchantment. The [integration test](../../tests/asset_compiler_game/cook.cmake) checks which files a single edit rebuilds.

| Edited file | Recooked sources | Reason |
|---|---|---|
| `axe.weapon` | Axe and scene | The scene references the axe twice. One dependency covers both uses. |
| `balance.txt` | Axe | The axe reads the balance file. The scene stores only the axe path. |
| `fire.cdata` | Enchantment and sword | The sword references the enchantment. The scene still references the same sword source. |
| `blade.cprefab` | Prefab and sword | The sword references the prefab as its appearance. |

Diagnostics use authored keys and zero-based indices. For example, putting the enchantment in the second inventory slot gives the following error.

```text
game.Loadout.inventory[1]: expected game.Weapon, found game.Enchantment at fire.cdata
```

#### Asset Dependencies

Say a turret has a model and several firing sounds. The model must come from an exporter that declares `comet.asset.Model`. The game reads the sound files directly, so they only need to exist under the asset root.

```prism
property AssetRef<Model> model_path;
@meta("asset.ref") property Array<TString> shot_sounds;
```

Use `@meta("asset.ref")` for raw file dependencies on a `TString` or an array of paths. It takes no argument. Use `AssetRef<Any>` when any declared source type will do. Combining either typed or unrestricted `AssetRef` with the metadata is a schema error.

<details>
<summary>Complete turret.prism and arena.cscene with asset references</summary>

This version of `turret.prism` mixes a typed model reference with raw sound files.

```prism
namespace game;

import comet.Array;
import comet.AssetRef;
import comet.TString;
import comet.asset.Model;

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

  property AssetRef<Model> model_path;
  @meta("asset.ref") property Array<TString> shot_sounds;
}
```

The `-I` option lets `prismc` find the imported types. Each import also needs its own schema.

```sh
mkdir -p assets/schemas

build/linux-debug/prismc -i turret.prism -I src/comet/prism/types \
  -g cpp --public-headers --bindings src/comet/prism/cpp.toml -o turret.generated.h \
  -g schema -o assets/schemas/turret.schema.json

# Generate the schemas for the imported types.
build/linux-debug/prismc -i src/comet/prism/types/array.prism \
  -g schema -o assets/schemas/array.schema.json

build/linux-debug/prismc -i src/comet/prism/types/asset.prism \
  -g schema -o assets/schemas/asset.schema.json

build/linux-debug/prismc -i src/comet/prism/types/asset_ref.prism \
  -g schema -o assets/schemas/asset_ref.schema.json

build/linux-debug/prismc -i src/comet/prism/types/tstring.prism \
  -g schema -o assets/schemas/tstring.schema.json
```

The corresponding `assets/arena.cscene` references all five schemas and supplies the actual paths.

```json
{
  "version": 1,
  "schemas": [
    "schemas/array.schema.json",
    "schemas/asset.schema.json",
    "schemas/asset_ref.schema.json",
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

#### Inspector and Properties

A future editor could use the annotations to generate proper forms for the users to use. It could also run its own validation methods upon saving Prism data.

#### Localization

Since `@message` supports an optional key, an I18N module might take advantage of this and provide translated diagnostic for non-English speakers. For instance, to support French, the editor could keep a translation in `fr.json` somewhere, and use the optional key from `@message("tracking needs a positive range.", "turret.range.positive")` to find it:

```json
{"turret.range.positive": "La portée doit être positive en mode tracking."}
```

### Networking (Future Work)

Say a multiplayer game needs to replicate a turret's mode and range.

A future generator could emit matching packet readers and writers for the client and server: the game would still decide which changes to send and how to encode them, while the network transport would handle authentication and encryption.
