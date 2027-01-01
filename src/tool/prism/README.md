# Prism

Prism is a domain-specific language for defining structured data in Comet. Describe a component and its constraints once in a `.prism` file, then use that definition for serialization and validation across the engine and its tools.

Prism generates C++ headers and JSON schemas. In the future, we could also generate Rust bindings for an editor, or network message definitions.

Since Prism generates Comet structures, it builds independently of Comet to avoid a circular dependency. It uses C++20, **tomlplusplus** and **nlohmann_json**.

## Quick Example

Say you want to implement a turret in an action-adventure game. A **fixed** turret fires in a predefined direction, whereas a **tracking** turret automatically aims at nearby targets. So only a tracking turret needs a positive detection range.

Here's how we'd express that in `turret.prism`.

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

The author writes `mode` in JSON. Inside Prism, we still refer to the property as `targeting`.

| Authored JSON | Result |
| --- | --- |
| `{"mode":"fixed"}` | Valid. The range defaults to zero. |
| `{"mode":"tracking","range":10}` | Valid. |
| `{"mode":"tracking"}` | Invalid. The default range is zero. |
| `{"mode":"tracking","range":-5}` | Invalid. The range is negative. |
| `{"range":10}` | Invalid. The mode is missing. |

## Types

### Primitive Types

| Kind | Types |
| --- | --- |
| Boolean | `bool` (`true` or `false`) |
| Signed integer | `s8`, `s16`, `s32`, `s64` |
| Unsigned integer | `u8`, `u16`, `u32`, `u64` |
| Floating point | `f32`, `f64` |

### Non-Primitive Types

* `struct`s group properties together. For each property, you can supply a default, e.g. `property f32 range = 0.0;`.
* `enum`s are pretty similar to C++ (see `Mode.Tracking` example above).
* `extern type`s describe existing native types. Comet declares [strings, containers and math types](../../comet/prism/types) this way. Use `extern const` for native constants.

To use a declaration from another file, import its qualified name after the namespace, say `import game.Turret;`. You can then write `property Turret turret;`.

### Built-in Constants

Use these in compatible defaults and bounds without importing anything.

| Names | Meaning |
| --- | --- |
| `bool_min`, `bool_max` | `false`, `true` |
| Integer type + `_min` or `_max` | Smallest or largest value, e.g. `s16_min`, `u32_max` |
| `f32_min`, `f64_min` | Smallest positive normal value |
| `f32_lowest`, `f64_lowest` | Most negative finite value |
| `f32_max`, `f64_max` | Largest finite value |
| `half_pi`, `pi`, `two_pi` | π/2, π, 2π |

## Annotations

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

### Authored Names and Defaults

Say your JSON files already use `mode`, but you'd prefer `targeting` in C++. With `@alias("mode")`, a tool can look up the JSON key directly from the member.

```cpp
#include "comet/core/reflection/reflection.h"
#include "turret.generated.h"

constexpr auto key{comet::reflection::FindAuthoredName(&game::Turret::targeting)};
constexpr auto label{game::GetPrismEnumName(game::Mode::Tracking)};
// key is "mode" and label is "tracking".
```

`@required` checks whether the author supplied the key. So `{}` fails when reading JSON, even though `game::Turret{}` initializes `targeting` to `game::Mode::Fixed` in C++.

### Custom Messages

If a tracking turret has zero range, the `@message` after `@positive_if` supplies the text “Tracking needs a positive range.” An editor can use `diagnostic.violation.GetMessageKey()` to look up a translation under `turret.range.positive`. Prism leaves translation to the caller.

### Combining Flags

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

### Comet Metadata

Comet uses Prism metadata to identify scene components and track the files they depend on.

#### Scene components
When reading an entity's `components` object, `assetc` uses each JSON key to find the schema that describes the component.

With `@meta("scene.component")`, Comet uses the namespace and struct name as the key. So a `Turret` in `namespace game;` looks like this in a scene.

```json
{"components": {"game.Turret": {"mode": "fixed"}}}
```

Say your scenes already use `"game.Gun"`. Write `@meta("scene.component", "game.Gun")` above `struct Turret` to keep that key. The cooked type is still `game.Turret`.

```cpp
using Traits = comet::reflection::ReflectionTraits<game::Turret>;
constexpr auto name{Traits::FindMetadata("scene.component")};
// Returns "" for the default spelling or "game.Gun" for the custom one.
```

#### Asset dependencies

`assetc` uses `@meta("asset.ref")` to track which files a scene or data asset depends on. Say a turret uses a sound and a model. Import `comet.TString` and add these properties to `Turret`.

```prism
@meta("asset.ref") property TString shot_sound;
@meta("asset.ref", "model") property TString model_path;
```

If a turret in `arena.cscene` sets `"shot_sound": "sounds/shot.wav"`, replacing `shot.wav` makes `assetc` recook `arena.cscene` on the next incremental build, even if the scene file hasn't changed. The turret is part of that scene.

For `"model_path": "models/turret.glb"`, `assetc` also checks the model extension. Arrays of paths work too.

```cpp
constexpr auto kind{Traits::FindPropertyMetadata("model_path", "asset.ref")};
// kind is "model". Use the Prism property name even if it has an alias.
```

Prism generates each lookup only when that kind of metadata exists. A missing key returns `nullptr`. A key without a value returns `""`.

## Bindings

Say you want a base with up to five turrets. Save this as `base.prism` alongside `turret.prism`.

```prism
namespace game;

import comet.Array;
import game.Turret;

@meta("scene.component")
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

Say your game already has a C++ type called `game::Callsign` with a `GetLength()` method. Map it in `game.toml` and pass `--bindings game.toml` after Comet's bindings.

```toml
[native."game"]
include = "game/callsign.h"

[native."game".types]
Callsign = { name = "::game::Callsign", length = "GetLength" }
```

Now declare the existing type in Prism. The generated validator can call `value.callsign.GetLength()` to enforce the limit.

```prism
namespace game;

@sized extern type Callsign;

struct Pilot {
  @max_length(12) property Callsign callsign;
}
```

## Schemas

Say you add a sixth turret to a base. How does `assetc` know that's one too many when it was compiled before you even wrote `Base`?

Prism generates a JSON schema from each `.prism` file. The schema describes the rules. The scene supplies the values. For example, the generated `base.schema.json` contains `"max_length": 5` for `turrets`.

In your [scene](../../../assets/scenes/sandbox.cscene), list the schemas for `Base` and its imports, then give each base its own turrets.

```json
{
  "version": 1,
  "schemas": [
    "schemas/array.schema.json",
    "schemas/turret.schema.json",
    "schemas/base.schema.json"
  ],
  "entities": [
    {
      "id": "d0ba1e44-c1e8-47fa-9322-a345d01bc953",
      "components": {
        "game.Base": {
          "turrets": [{"mode": "fixed"}, {"mode": "tracking", "range": 10}]
        }
      }
    }
  ]
}
```

`assetc` loads those schemas, checks the array length, then validates each turret. The example passes. A sixth entry in that array fails.

The limit applies **per base**. A level can have six turrets split across two bases. Listing a schema in a scene doesn't override the limit. To allow six on every base, change `@max_length(5)` in `base.prism`, regenerate the schema and C++ header, then recook the scenes.

At runtime, [register a handler](../../sandbox/scene_components.cc) in the game to attach the decoded `Base` to the entity. Its turrets are nested values.

For standalone tools, `prism::schema::Registry` loads schemas and `ValueCodec` validates JSON and serializes values. Native types such as `Callsign` also need a [codec layout](../assetc/exporter/prism/comet_bindings.cc) for dynamic use.

## Editor Support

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

## Build and Generate

Comet's CMake build picks up `.prism` files under each [registered source directory](../../sandbox/CMakeLists.txt). To run Prism manually from the repository root, use the following commands.

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug --target prismc
build/linux-debug/prismc -i example.prism
build/linux-debug/prismc -i example.prism \
  -g cpp --bindings src/comet/prism/cpp.toml -o example.generated.h \
  -g schema -o example.schema.json
```

Omit `-g` to validate only. Each `-g` starts a group with its own output and bindings. Repeat `-I <dir>` for import roots.

Batch mode uses `-g cpp --batch headers.tsv` with tab-separated input, output and logical header paths.

Comet also uses `cpp-handlers` to generate the order in which built-in handlers run. For example, the [scene registry](../../comet/runtime/src/scene/scene_handlers.toml) places `LightHandler` after `TransformHandler` so each light has a transform.
