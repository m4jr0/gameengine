# Prism

Prism defines data types once for generated C++ and tools that read JSON schemas.
The standalone C++20 compiler uses `tomlplusplus` and `nlohmann_json`.

## Example

In `turret.prism`, only tracking mode requires a positive range.

```prism
namespace game;

enum Mode : u8 {
  @alias("fixed") Fixed = 1;
  @alias("tracking") Tracking = 2;
}

@meta("scene.component")
struct Turret {
  @required @alias("mode") property Mode targeting;
  @finite @min(0) @positive_if(targeting, Mode.Tracking)
  property f32 range = 0.0;
}
```

Both `{"mode":"fixed"}` and `{"mode":"tracking","range":10}` are valid. Rules refer to the property name (`targeting`), even when the authored key is `mode`.

- Import a type with `import game.Turret;`.
- Primitives include `bool`, `s8`–`s64`, `u8`–`u64`, `f32` and `f64`.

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

Bounds accept named constants such as `u32_max`, `f32_lowest`, `half_pi`, `pi` and `two_pi`.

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
| Visual Studio (Windows) | `vs` | Restart Visual Studio or reopen the file. |
| Vim 8+ | `vim` | Enable `filetype on` and `syntax on` if not already enabled. |
| Neovim | `nvim` | Restart Neovim. |

The installer copies files into the editor's per-user directory; rerun it to
update. Use `--directory PATH` to override the parent directory (for example, a
custom VS Code extensions directory). There is no language server or compiler
dependency. The shared TextMate grammar and Vim syntax definitions are in
[`editors/`](editors/).

## Build and generate

Run from the repository root. Omit `-g` to validate only.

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

## Bindings and schemas

- `cpp` uses [TOML bindings](../../comet/prism/cpp.toml) to map primitives, `extern type` and `extern const` declarations to C++ names and headers.
- `cpp-handlers` uses a [handler registry](../../comet/runtime/src/scene/scene_handlers.toml) to assign document fields to handlers and order them by `after` dependencies.
- `schema` emits JSON describing types, defaults, constraints and metadata. Tools load schemas and imports into `prism::schema::Registry`, then use `ValueCodec` to validate JSON and serialize values without compiling C++.
