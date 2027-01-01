# Prism

Prism is a domain-specific language for defining structured data, expressing constraints and generating code across programming languages and runtime systems for Comet. It provides a common data description layer across the engine. Data structures intended for serialization, deserialization or validation can be defined in Prism files, along with their associated constraints.

Currently, Prism only generates C++ code. In the future, Rust bindings for an editor or network message definitions could be included.

Prism code generation is fully integrated into the CMake build process. C++ definitions are automatically generated from Prism source files during the build.

Prism is independent of Comet's libraries, since we do not want to have circular dependencies (Prism generates Comet structures).

Prism is written in C++20 and relies on the C++ standard library, **tomlplusplus** and **nlohmann_json**.

## Quick Example

Say for instance you want to implement a simple turret in an action-adventure game.

The turret has two targeting modes: **fixed** and **tracking**. A **fixed** turret fires in a predefined direction, whereas a **tracking** turret automatically aims at nearby targets.

A **tracking** turret therefore requires a positive detection range, while a **fixed** turret does not need one.

Rather than implementing this validation manually in C++, we can express the constraint directly in Prism:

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

If we represent serialized data as JSON, authored data would be validated as the following:

| JSON | Validity |
| --- | --- |
| `{"mode":"fixed"}` | valid |
| `{"mode":"tracking","range":10}` | valid |
| `{"mode":"tracking"}` | Invalid: zero range |
| `{"mode":"tracking","range":-5}` | Invalid: negative range |
| `{"range":10}` | Invalid: missing mode |

## Built-in Types

### Primitive Types

Prism supports primitive types similar to Comet's C++ code.

### Non-Primitive Types

...

## Annotations

| Purpose | Syntax |
| --- | --- |
| Authored keys | `@required` checks key presence. `@alias("name")` renames a key or enum spelling. |
| Metadata | `@meta("key")` or `@meta("key", "value")` on a struct or property |
| Enums | `@reserved` excludes a member from valid values. `@flags` enables bit masks. |
| Numbers | `@finite`, `@positive`, `@negative`, `@min(n)`, `@max(n)`, `@range(lo, hi)` (inclusive), `@exclusive_min(n)`, `@exclusive_max(n)` |
| Length | `@nonempty`, `@max_length(n)` |
| Compare with another property | `@less_than(other)`, `@less_equal(other)`, `@greater_than(other)`, `@greater_equal(other)` |
| When `field` equals `trigger` | `@positive_if(field, trigger)`, `@negative_if`, `@zero_if`, `@nonzero_if`, `@required_if`, `@nonempty_if` |
| Conditional values | `@equal_if(field, trigger, value)`, `@not_equal_if(field, trigger, value)` |
| Diagnostics | Place `@message("text", "optional.key")` immediately after a constraint. |
| Native types | `@sized` enables length checks. `@components(f32, x, y, z)` applies numeric rules per component. |

## Built-in Constants

... put pi, etc. same as u32_max, etc.

## Editor support

From the repository root (use `py -3` instead of `python3` on Windows):

```sh
python3 scripts/comet.py prism install vscode
python3 scripts/comet.py prism uninstall vscode
```

Replace `vscode` with the desired editor:

| Editor | Argument | Setup |
| --- | --- | --- |
| VS Code | `vscode` | Restart VS Code after installation. |
| CLion | `clion` | In Settings > Editor > TextMate Bundles, add the printed bundle directory. Remove the entry before uninstalling. |
| Visual Studio | `vs` | Restart Visual Studio or reopen the file. |
| Vim | `vim` | Enable `filetype on` and `syntax on` if not already enabled. |
| Neovim | `nvim` | Restart Neovim. |

The installer copies files into the editor's per-user directory. Use `--directory PATH` to override it (for example, with a
custom VS Code extensions directory).

## Build and generate

As stated above, Prism will automatically generate code upon build. If you want to do it manually:

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug --target prismc
build/linux-debug/prismc -i turret.prism
build/linux-debug/prismc -i turret.prism \
  -g cpp --bindings src/comet/prism/cpp.toml -o turret.generated.h \
  -g schema -o turret.schema.json
```

Each `-g` starts a new group with its own `-o` and `--bindings`. Repeat `-I <dir>` for import roots.

Batch mode uses `-g cpp --batch headers.tsv` with tab-separated input, output and logical header paths.

If you want to run validation only, simply omit `-g`.

## Bindings and schemas

- `cpp` uses [TOML bindings](../../comet/prism/cpp.toml) to map primitives, `extern type` and `extern const` declarations to C++ names and headers.
- `cpp-handlers` uses a [handler registry](../../comet/runtime/src/scene/scene_handlers.toml) to assign document fields to handlers and order them by `after` dependencies.
- `schema` emits JSON describing types, defaults, constraints and metadata. Tools load schemas and imports into `prism::schema::Registry`, then use `ValueCodec` to validate JSON and serialize values without compiling C++.
