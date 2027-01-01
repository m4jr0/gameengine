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
  property Mode targeting = Mode.Fixed;

  @finite
  @min(0)
  @positive_if(targeting, Mode.Tracking)
  property f32 range = 0.0;
}
```

### Constraints

A fixed turret fires in one direction. A tracking turret aims at nearby targets, so it needs a positive detection range.

* `@finite` rejects infinity and NaN.
* `@min(0)` allows zero but rejects negative ranges.
* `@positive_if(targeting, Mode.Tracking)` rules out zero when tracking.

### Try It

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

* `struct`s group properties together. For each property, you can supply a default, e.g. `property f32 range = 0.0;`.
* `enum`s are pretty similar to C++ (see `Mode.Tracking` example above).
* `extern type`s describe existing native types. Comet declares [strings, containers and math types](../../comet/prism/types) this way. Use `extern const` for native constants.

To use a declaration from another file, import its qualified name after the namespace, say `import game.Turret;`. You can then write `property Turret turret;`.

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

Place annotations before the declaration they describe. Below, `other` is another numeric property of the same type. Each `*_if` rule applies only when `field` equals `trigger`, an integer or enum member.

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
| `@less_than(other)` | Value < `other`. |
| `@less_equal(other)` | Value ≤ `other`. |
| `@greater_than(other)` | Value > `other`. |
| `@greater_equal(other)` | Value ≥ `other`. |
| `@required_if(field, trigger)` | Require an explicit key. |
| `@nonempty_if(field, trigger)` | Require a nonzero length. |
| `@positive_if(field, trigger)` | Require a positive value. |
| `@negative_if(field, trigger)` | Require a negative value. |
| `@zero_if(field, trigger)` | Require zero. |
| `@nonzero_if(field, trigger)` | Reject zero. |
| `@equal_if(field, trigger, n)` | Require the value `n`. |
| `@not_equal_if(field, trigger, n)` | Reject the value `n`. |
| `@message("text", "key")` | Customize the preceding constraint's diagnostic. The localization key is optional. |

The examples below show how to combine annotations. For the complete turret example, see [Scene Management](#scene-management).

#### Authored Names and Defaults

Say your existing levels store the targeting mode under `"mode"`, but you'd like to call the member `targeting` in C++ without editing every level. Use `@alias` on the property and enum members.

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

In C++, `game::Turret{}` starts in fixed mode. In JSON, `{}` fails because `@required` asks the designer to supply the key explicitly.

#### Custom Messages

In `Turret`, `@message` customizes the constraint immediately above it.

```prism
@finite
@min(0)
@positive_if(targeting, Mode.Tracking)
@message("Tracking needs a positive range.", "turret.range.positive")
property f32 range = 0.0;
```

If a tracking turret omits `range`, it defaults to zero and fails `@positive_if`. A negative range fails `@min(0)` first, so you get the standard minimum diagnostic. See [Editor Tools](#editor-tools-future-work) for a translation example.

#### Combining Flags

Say a turret can target both ground and air units. Give each category one bit and combine them with `|`.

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

Reserving `None` makes zero invalid, even as an explicit Prism default. By default, Prism picks the first non-reserved member, `Ground`. Omit `@reserved` if a turret can have no targets.

#### Metadata

`@meta` attaches a key and an optional string value to a struct or property. The tool reading the metadata decides what it means. For instance, Comet uses `scene.component` to [identify components](#scene-management) and `asset.ref` to [track dependencies](#asset-dependencies).

A lookup returns `nullptr` for a missing key and `""` for a key without a value. Prism generates `FindMetadata` for structs with metadata and `FindPropertyMetadata` for structs with property metadata.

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

How does `assetc` know about the five-turret limit from [Bindings](#bindings) if it was compiled before you wrote `Base`?

`prismc` turns `base.prism` into `base.schema.json`. This file describes the types, imports, defaults, constraints and metadata in Prism's JSON format. A tool can read it without implementing a Prism parser. The actual turret values live in a separate data file.

For example, change `@max_length(5)` to `@max_length(6)` and regenerate both outputs. The schema now contains `"max_length": 6`, so the next cook accepts six turrets per base. Rebuild the game with the updated C++ header to keep its validator in sync.

For standalone tools, `prism::schema::Registry` loads schemas and `ValueCodec` validates JSON and serializes values. Native types such as `PlayerName` also need a [codec layout](../assetc/exporter/prism/comet_bindings.cc) for dynamic use.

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

Comet's CMake build picks up `.prism` files under each [registered source directory](../../sandbox/CMakeLists.txt). To run the compiler manually, [build it first](#try-it), then run these commands from the repository root.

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

Say you're adding a new component to a game. Generate its schema with `prismc -g schema` and put it under the asset root. List its path and the schemas for its imports in the scene's `schemas` array. The paths are relative to the asset root.

At cook time, `assetc` loads the schemas, validates the component values in the scene and writes a binary resource for the game. You can add game components this way without rebuilding `assetc`.

After saving the [example scene](#scene-management) and generating its schema, run the following commands from the repository root.

```sh
cmake --build --preset linux-debug --target comet_assetc
build/linux-debug/comet_assetc --assets assets \
  --resources build/linux-debug/resources --metadata build/linux-debug/asset_metadata
```

### Scene Management

Say you want level designers to place turrets without writing C++ to spawn each one. Add `@meta("scene.component")` above `struct Turret`. This lets `assetc` recognize the type in an entity's `components` object. Without the annotation, a turret can still be a nested value inside a base.

Here is the complete `turret.prism` with the aliases and custom message from the reference.

```prism
namespace game;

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

**`assets/arena.cscene`** supplies values for one turret. A level designer can edit this JSON by hand or use an editor that writes it.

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

```cpp
using Traits = comet::reflection::ReflectionTraits<game::Turret>;
constexpr auto name{Traits::FindMetadata("scene.component")};
// Returns "" for the default spelling or "game.Gun" for the custom one.
```

Try changing the object under `"game.Turret"` and [run `assetc`](#cooking-assets-with-assetc) again.

| Component JSON | Result | Diagnostic from `assetc` |
| --- | --- | --- |
| `{"mode":"fixed"}` | Valid | — |
| `{"mode":"tracking","range":10}` | Valid | — |
| `{"mode":"tracking"}` | Invalid | `game.Turret.range: Tracking needs a positive range.` |
| `{"mode":"tracking","range":-5}` | Invalid | `game.Turret.range: expected a minimum of 0, got -5` |
| `{"range":10}` | Invalid | `game.Turret.targeting: missing required field mode` |

#### Attaching Components at Runtime

A **handler** is game code that receives an entity and its decoded component. For example, a turret handler can attach the `Turret` value to the entity so the targeting system can use it. [Sandbox](../../sandbox/scene_components.cc) shows how a game registers handlers.

Comet also uses `cpp-handlers` to generate the order in which built-in handlers run. For example, the [scene registry](../../comet/runtime/src/scene/scene_handlers.toml) places `LightHandler` after `TransformHandler` so each light has a transform.

#### Asset Dependencies

`assetc` uses `@meta("asset.ref")` to track which files a scene or data asset depends on. Say a turret uses a sound and a model. Import `comet.TString` and add these properties to `Turret`.

```prism
@meta("asset.ref") property TString shot_sound;
@meta("asset.ref", "model") property TString model_path;
```

If a turret in `arena.cscene` sets `"shot_sound": "sounds/shot.wav"`, replacing `shot.wav` makes `assetc` recook `arena.cscene` on the next incremental build, even if the scene file hasn't changed. The turret is part of that scene.

For `"model_path": "models/turret.glb"`, `assetc` also checks the model extension. If the turret can play several sounds, add `import comet.Array;` and replace `shot_sound` with an array. The same annotation tracks each file separately.

```prism
@meta("asset.ref") property Array<TString> shot_sounds;
```

```json
{"shot_sounds": ["sounds/shot1.wav", "sounds/shot2.wav"]}
```

Include the schemas for `TString` and `Array` in the scene when using both types.

```cpp
constexpr auto kind{Traits::FindPropertyMetadata("model_path", "asset.ref")};
// kind is "model". Use the Prism property name even if it has an alias.
```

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

You can already try this part in C++. Using the header from [Scene Management](#scene-management), `inspect.cc` looks up the JSON key and enum spelling that an editor would save.

```cpp
#include <cstdio>

#include "comet/core/reflection/reflection.h"
#include "turret.generated.h"

int main() {
  constexpr auto key{comet::reflection::FindAuthoredName(&game::Turret::targeting)};
  constexpr auto label{game::GetPrismEnumName(game::Mode::Tracking)};
  std::printf("%s = %s\n", key, label);  // mode = tracking
}
```

To support French, the editor could keep a translation in `fr.json` and use the optional second argument of `@message` as a lookup key.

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
