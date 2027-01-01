# Prism

Prism is a domain-specific language for defining structured data in Comet. Describe a component and its constraints once in a `.prism` file, then use that definition for serialization and validation across the engine and its tools.

Prism generates C++ headers and JSON schemas. In the future, we could also generate Rust bindings for an editor or network message definitions.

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
  @required @alias("mode") property Mode targeting;

  @finite
  @min(0)
  @positive_if(targeting, Mode.Tracking)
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

- A `struct` groups properties. You can supply a default, as in `property f32 range = 0.0;`.
- An `enum` names integer values. Specify its storage type and qualify members, as in `Mode.Tracking`.
- An `extern type` describes an existing native type. Comet declares [strings, containers and math types](../../comet/prism/types) this way. Use `extern const` for a native constant.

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

Place annotations before the declaration they describe. Below, `other` is another numeric property of the same type. Each `_if` rule applies only when `field` equals `trigger`, an integer or enum member.

| Annotation | Meaning |
| --- | --- |
| `@alias("name")` | Give a property or enum member an authored spelling. |
| `@required` | Require an explicit key, even if a default exists. |
| `@meta("key", "value")` | Attach metadata to a struct or property. The value is optional. |
| `@reserved` | Exclude an enum member from valid values. |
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

### Limiting a Collection

Comet declares `@sized extern type Array<T>;` once. So if a turret can remember up to four targets, just import the type and constrain the property.

```prism
namespace game;

import comet.Array;

struct Targets {
  @max_length(4) property Array<u32> ids;
}
```

The binding determines what length means. Comet counts elements for `Array` and UTF-8 bytes for `TString`.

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

Here, reserving `None` makes zero invalid. Omit `@reserved` if a turret can have no targets.

### Comet Metadata

Tools can define their own keys. Comet's asset compiler recognizes these forms.

| Metadata | Use |
| --- | --- |
| `@meta("scene.component")` | Register a struct under its qualified name, e.g. `game.Turret`. |
| `@meta("scene.component", "game.Gun")` | Use a different component key in the scene. |
| `@meta("asset.ref")` | Track a `TString` asset path or an array of paths as dependencies. |
| `@meta("asset.ref", "model")` | Also check that each path has a supported model extension. |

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

Comet's CMake build picks up `.prism` files under each [registered source directory](../../sandbox/CMakeLists.txt). To try the turret example manually, save `turret.prism` at the repository root and run the following commands.

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug --target prismc
build/linux-debug/prismc -i turret.prism
build/linux-debug/prismc -i turret.prism \
  -g cpp --bindings src/comet/prism/cpp.toml -o turret.generated.h \
  -g schema -o turret.schema.json
```

Omit `-g` to validate only. Each `-g` starts a new group with its own output and bindings. Add `-I src/comet/prism/types` for the `Array` example. Repeat `-I` for other import roots.

Batch mode uses `-g cpp --batch headers.tsv` with tab-separated input, output and logical header paths.

## Bindings

A binding tells the C++ generator how to use a native declaration. Here's the entry for `Array` in [Comet's bindings](../../comet/prism/cpp.toml).

```toml
[native."comet"]
include = "comet/core/container/array.h"

[native."comet".types]
Array = { name = "::comet::Array", length = "GetSize", sequence = true }
```

The first binding file defines the primitive mappings. To add a native type, declare it with `extern type`, map its name and header in a second TOML file, then append `--bindings game.toml` after Comet's bindings. For `@sized`, supply the length method too.

The separate `cpp-handlers` generator reads a [handler registry](../../comet/runtime/src/scene/scene_handlers.toml). Each handler lists the document fields it processes and any handlers it must run `after`.

## Schemas

The `schema` generator writes a JSON description of types, defaults, constraints and metadata. So `assetc` can validate a new game component without recompiling.

To use the turret in a [scene](../../../assets/scenes/sandbox.cscene), follow these steps.

1. Copy `turret.schema.json` into `assets/schemas/`.
2. Append `"schemas/turret.schema.json"` to the scene's top-level `schemas` array. Include schemas for imported declarations too.
3. Add `"game.Turret": {"mode":"tracking","range":10}` to an entity's `components` object.
4. [Register a handler](../../sandbox/scene_components.cc) in the game to attach the component at runtime.

In a standalone tool, load the schemas with `prism::schema::Registry` and use `ValueCodec` to validate JSON and serialize values. Native types also need a [codec layout](../assetc/exporter/prism/comet_bindings.cc).
