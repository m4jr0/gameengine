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

You can combine annotations on the same property. For example, `@min(0) @max(10)` accepts values from 0 through 10.

* **Duplicates.** `prismc` rejects `@required @required`. Two lower bounds such as `@min(0) @min(5)` also fail with `duplicate validation bound`. The second one doesn't replace the first.
* **Contradictions.** No number can satisfy `@min(10) @max(5)` or `@positive @max(0)`. Both fail with `validation bounds admit no representable value`.

The examples below explain selected annotations. See [Scene Management](#scene-management) for a complete example.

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
@positive_if(targeting, Mode.Tracking)
@message("tracking needs a positive range.")
property f32 range = 0.0;
```

If a tracking turret omits `range`, it defaults to zero and fails `@positive_if`. A negative range fails `@min(0)` first, so you get the standard minimum diagnostic.

You can also supply a key, as in `@message("tracking needs a positive range.", "turret.range.positive")`. See [Editor Tools](#editor-tools-future-work) for a translation example.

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

Comet declares `@sized extern type Array<T>;` in [array.prism](../../comet/prism/types/array.prism). So Prism knows it can check the length. How does it know which C++ method to call? That's where [bindings](../../comet/prism/cpp.toml) come in!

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

The matching Prism declaration marks `PlayerName` as a type with a length.

```prism
namespace game;

@sized extern type PlayerName;

struct ScoreboardEntry {
  @max_length(12) property PlayerName name;
}
```

The generated validator will call `value.name.GetLength()` to enforce the 12-character limit.

### Schemas

The `schema` generator writes a JSON file describing types, imports, defaults, constraints and metadata. External tools such as `assetc` can read those rules without parsing Prism source or compiling game code.

In the [five-turret example](#bindings), `prismc` turns `base.prism` into `base.schema.json`. The schema sets the five-turret limit per base, while the scene specifies each turret's targeting mode and range.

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
  @positive_if(targeting, Mode.Tracking)
  @message("tracking needs a positive range.", "turret.range.positive")
  property f32 range = 0.0;
}
```

These commands generate the turret header and the schema the scene references.

```sh
mkdir -p assets/schemas
build/linux-debug/prismc -i turret.prism \
  -g cpp --bindings src/comet/prism/cpp.toml -o turret.generated.h \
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

By default, Comet combines the namespace and struct name into `game.Turret`. If your levels already use `game.Gun`, write `@meta("scene.component", "game.Gun")` to keep that key. The cooked type is still `game.Turret`.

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

Say a turret has a model and several firing sounds. With `@meta("asset.ref")`, `assetc` tracks each referenced file as an input to the scene.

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
  @positive_if(targeting, Mode.Tracking)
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
  -g cpp --bindings src/comet/prism/cpp.toml -o turret.generated.h \
  -g schema -o assets/schemas/turret.schema.json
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

The `"model"` tag also tells `assetc` to check the file extension. If you replace `shot1.wav`, the next incremental cook rebuilds `arena.cscene` even if the scene file hasn't changed.

### Custom Validation

Say a level limits visibility to 20 metres in fog. The turret's own rules still apply, but the visibility limit depends on the level. Game code can combine the generated validator with that extra check.

```cpp
#include "turret.generated.h"

bool CanPlaceTurret(const game::Turret& turret, comet::f32 visibility) {
  if (!game::ValidatePrism(turret)) return false;
  return turret.targeting != game::Mode::Tracking || turret.range <= visibility;
}
```

A tracking turret with a range of 30 passes Prism's rules but fails `CanPlaceTurret(turret, 20.0f)`. The game calls this function when placing the turret. `assetc` only sees the rules in the schema.

### Serialization and Deserialization

To save and restore a turret in C++, you can use Comet's binary archives. The Prism C++ generator provides reflection information, so the archives can read and write each property in declaration order without a handwritten serializer.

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
