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
  @positive_if(targeting, Mode.Tracking)
  property f32 range = 0.0;
}
```

### Constraints

A fixed turret fires in one direction. A tracking turret aims at nearby targets, so it needs a positive detection range.

* `@required` means the input must specify `targeting`, even though the generated C++ member defaults to `Mode::Fixed`.
* `@finite` rejects infinity and NaN.
* `@min(0)` allows zero but rejects negative ranges.
* `@positive_if(targeting, Mode.Tracking)` rules out zero when tracking.

### Try It!

From the repository root on Linux, build the compiler and check the file.

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug --target prismc
build/linux-debug/prismc -i turret.prism
```

A valid file passes silently. Try changing the default range to `-1.0` and running the last command again. You should see `default value violates validation bounds`. Restore `0.0` before continuing.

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

Place annotations before the declaration they describe. Each `*_if` rule applies only when `field` equals `trigger`, an integer or enum member.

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
| `@min(n)` | At least `n`. |
| `@max(n)` | At most `n`. |
| `@range(lo, hi)` | Between `lo` and `hi`, inclusive. |
| `@exclusive_min(n)` | Greater than `n`. |
| `@exclusive_max(n)` | Less than `n`. |
| `@nonempty` | Require a nonzero length. |
| `@max_length(n)` | Limit the length to `n`. |
| `@less_than(other)` | Value < `other`. Both properties must have the same numeric type. |
| `@less_equal(other)` | Value ≤ `other`. Both properties must have the same numeric type. |
| `@greater_than(other)` | Value > `other`. Both properties must have the same numeric type. |
| `@greater_equal(other)` | Value ≥ `other`. Both properties must have the same numeric type. |
| `@required_if(field, trigger)` | Require an explicit key. |
| `@nonempty_if(field, trigger)` | Require a nonzero length. |
| `@positive_if(field, trigger)` | Require a positive value. |
| `@negative_if(field, trigger)` | Require a negative value. |
| `@zero_if(field, trigger)` | Require zero. |
| `@nonzero_if(field, trigger)` | Reject zero. |
| `@equal_if(field, trigger, n)` | Require the value `n`. |
| `@not_equal_if(field, trigger, n)` | Reject the value `n`. |
| `@message("text", "key")` | Customize the preceding constraint's diagnostic. The localization key is optional. |

The sections below explain selected annotations in more detail. See [Scene Management](#scene-management) for a complete example.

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

#### `@required`

Use `@required` when you want the designer to make an explicit choice. In the example above, `game::Turret{}` starts in fixed mode in C++. In JSON, `{}` fails because the `"mode"` key is missing. Remove `@required` to let the default apply when the key is absent.

#### `@message`

In `Turret`, `@message` customizes the constraint immediately above it.

```prism
@finite
@min(0)
@positive_if(targeting, Mode.Tracking)
@message("Tracking needs a positive range.", "turret.range.positive")
property f32 range = 0.0;
```

If a tracking turret omits `range`, it defaults to zero and fails `@positive_if`. A negative range fails `@min(0)` first, so you get the standard minimum diagnostic. See [Editor Tools](#editor-tools-future-work) for a translation example.

#### `@reserved`

Say the engine uses `Target.None` to signal that a sensor has lost its target. That state is useful at runtime, but a designer must choose which units the sensor can detect. Marking `None` with `@reserved` keeps the member available in C++ while excluding it from valid data and Prism defaults.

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

### Bindings

Say you want a base with up to five turrets. Save this as `base.prism` alongside `turret.prism`.

```prism
namespace game;

import comet.Array;
import game.Turret;

struct Base {
  @max_length(5) property Array<Turret> turrets;
}
```

Comet declares `@sized extern type Array<T>;` in [array.prism](../../comet/prism/types/array.prism). So Prism knows it can check the length. How does it know which C++ method to call? That's where [bindings](../../comet/prism/cpp.toml) come in.

```toml
[native."comet"]
include = "comet/core/container/array.h"

[native."comet".types]
Array = { name = "::comet::Array", length = "GetSize", sequence = true }
```

- `include` tells the generator which header to include.
- `name` gives the C++ type, so the member becomes `::comet::Array<::game::Turret>`.
- `length` turns `@max_length(5)` into a check against `value.turrets.GetSize()`. For `TString`, Comet uses `GetUtf8ByteCount()` instead.
- `sequence` tells the validator to walk the array and validate each turret.

Say your scoreboard fits 12 characters per player name. Your existing C++ type `game::PlayerName` counts characters with `GetLength()`. Map it in `game.toml` and pass `--bindings game.toml` after Comet's bindings.

```toml
[native."game"]
include = "game/player_name.h"

[native."game".types]
PlayerName = { name = "::game::PlayerName", length = "GetLength" }
```

Now declare the existing type in Prism. The generated validator can call `value.name.GetLength()` to enforce the limit.

```prism
namespace game;

@sized extern type PlayerName;

struct ScoreboardEntry {
  @max_length(12) property PlayerName name;
}
```

### Schemas

The `schema` generator writes a JSON file describing types, imports, defaults, constraints and metadata. External tools such as `assetc` can read those rules without parsing Prism source or compiling game code.

In the [five-turret example](#bindings), `prismc` turns `base.prism` into `base.schema.json`. The schema contains the limit. The scene contains the turrets.

Change `@max_length(5)` to `@max_length(6)` and regenerate both outputs. On the next cook, `assetc` reads `"max_length": 6` from the updated schema. Recompile the game with the new header so its C++ validator accepts the same values.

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

For Sandbox, put your `.prism` files in `src/sandbox/components` or any of its subdirectories. The build generates the C++ headers automatically.

For your own target, call `comet_generate_prism` in its build file after declaring the target. Set `TARGET` to its name and `SOURCE_DIR` to the directory containing your Prism files.

To generate files manually, [build the compiler](#try-it) and run these commands from the repository root.

```sh
build/linux-debug/prismc -i example.prism
build/linux-debug/prismc -i example.prism \
  -g cpp --bindings src/comet/prism/cpp.toml -o example.generated.h \
  -g schema -o example.schema.json
```

Omit `-g` to validate only. Each `-g` starts a group with its own output and bindings. Repeat `-I <dir>` for import roots.

Batch mode uses `-g cpp --batch headers.tsv` with tab-separated input, output and logical header paths.

## Use Cases

[Asset Cooking](#cooking-assets-with-assetc) · [Scenes](#scene-management) · [Serialization](#serialization-and-deserialization) · [Editor Tools](#editor-tools-future-work) · [Networking](#networking-future-work)

### Cooking Assets with `assetc`

`assetc` uses generated schemas to validate game components and writes the results into a binary scene resource. List each schema and its imports in the scene's `schemas` array, using paths relative to the asset root.

After saving the [example scene](#scene-management) and generating its schema, run these commands from the repository root.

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
| `{"mode":"tracking"}` | Invalid | `game.Turret.range: Tracking needs a positive range.` |
| `{"mode":"tracking","range":-5}` | Invalid | `game.Turret.range: expected a minimum of 0, got -5` |
| `{"range":10}` | Invalid | `game.Turret.targeting: missing required field mode` |

</details>

#### Asset Dependencies

`assetc` uses `@meta("asset.ref")` to track files a scene depends on. Say your turret has a model and several firing sounds. Import `comet.TString` and `comet.Array` and add these properties to `Turret`.

```prism
@meta("asset.ref", "model") property TString model_path;
@meta("asset.ref") property Array<TString> shot_sounds;
```

Include the imported schemas and supply the paths alongside the other turret settings.

```json
{
  "model_path": "models/turret.glb",
  "shot_sounds": ["sounds/shot1.wav", "sounds/shot2.wav"]
}
```

`assetc` checks the model extension and tracks each file separately. If you replace `shot1.wav`, the next incremental cook rebuilds `arena.cscene` even if the scene file hasn't changed.

### Scene Management

To place a turret directly on an entity, save this version of `turret.prism` at the repository root.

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
  @positive_if(targeting, Mode.Tracking)
  @message("Tracking needs a positive range.", "turret.range.positive")
  property f32 range = 0.0;
}
```

Generate both files from the repository root.

```sh
mkdir -p assets/schemas
build/linux-debug/prismc -i turret.prism \
  -g cpp --bindings src/comet/prism/cpp.toml -o turret.generated.h \
  -g schema -o assets/schemas/turret.schema.json
```

Save the scene as `assets/arena.cscene`, then [run `assetc`](#cooking-assets-with-assetc).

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

By default, Comet combines the namespace and struct name into `game.Turret`. If your levels already use `game.Gun`, write `@meta("scene.component", "game.Gun")` to keep that key. The cooked type is still `game.Turret`.

### Serialization and Deserialization

Say you want to save a turret's settings. With Comet's C++ bindings, the generated header describes the properties in declaration order. Comet's binary archives use that information to write and read the fields.

```cpp
#include "comet/core/serialization/serialization.h"
#include "turret.generated.h"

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

  turret = decoded;
  return true;
}
```

Give `DeserializeExact` a buffer containing just one turret. It rejects trailing bytes. `ValidatePrism` checks the gameplay rules before the new settings replace the old ones.

### Editor Tools (Future Work)

A future editor could use the enum to build a mode dropdown, set the range field's minimum from `@min(0)` and display validation errors beside that field. A Rust generator could expose the same types to the editor.

To support French, the editor could keep a translation in `fr.json` and use the optional key from `@message("Tracking needs a positive range.", "turret.range.positive")` to find it.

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
