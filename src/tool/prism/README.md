# Prism

Prism is a declarative interface definition language (IDL) with a standalone compiler written in C++20. It validates `.prism` files and generates C++ declarations or machine-readable Prism schemas. The generated C++ code uses Comet types, but Prism itself has no dependency on Comet.

## Build

Standalone builds require the CMake packages `tomlplusplus` and `nlohmann_json`.

From the Comet repository root:

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug --parallel
ctest --test-dir build/linux-debug -R '^prism_' --output-on-failure
```

CMake discovers definitions at configuration time and generates headers at build time.
Select the consumer's `<target>_prism_debug` executable in your IDE to run generation
directly with the same arguments, without building the consumer.

## Usage

```sh
build/prismc -i example.prism
build/prismc -i example.prism -g cpp -o example.generated.h --header-path example.generated.h
```

Options:

- `-i, --input <file>`: source file (required).
- `-g, --generator <name>`: output generator (`cpp`, `cpp-handlers`, or `schema`).
- `-o, --output <path>`: generated file (required with a generator).
- `--header-path <path>`: logical include path for the include guard.
- `-I, --import-dir <directory>`: recursively index `.prism` files (repeatable).
- `-j, --jobs <count>`: module indexing workers (default: 1).
- `--bindings <path>`: generator binding file.
- `-h, --help`: show usage.

Without a generator, Prism only validates the source and its imports.

## Prism schemas

```sh
build/prismc -i health.prism -g schema -o health.schema.json
```

The `schema` generator writes one JSON document per module. Use `-I` to resolve
imports. Generate each imported module separately for its structure definitions.
The output uses fully qualified Prism names and excludes C++ paths and bindings.

`types` lists local structures and their properties in declaration order. Simple
type references are strings. Generic references carry a name and ordered
arguments, with integer arguments encoded as typed values. A missing `default`
means no explicit initializer. Constants remain symbolic, and constructor calls
include the selected parameter types. Read integer literals with a parser that
preserves signed and unsigned 64-bit values.

`format_version` identifies the schema document format only. Generating a schema
does not cook assets or change resource formats.

## Loading schemas

Link the C++20 target `prism_schema` and include `prism/schema/registry.h`.
Pass the generated JSON buffers for a module and all its dependencies in any
order. The source names identify documents in diagnostics.

```cpp
prism::schema::Registry registry{};
const prism::schema::Source sources[]{
    {"game.schema.json", game_json},
    {"shared.schema.json", shared_json},
};
std::string error{};
if (!registry.Load(sources, error)) return false;

const auto* player{registry.FindType("game.Player")};
const auto* health{player ? player->FindProperty("health") : nullptr};
if (!health) return false;
const auto* health_type{health->type.definition};
```

The registry owns the decoded data. You can release the JSON buffers after
`Load`. A successful reload replaces all definitions and invalidates previous
pointers. A failed reload leaves them valid. Type references point directly to
their definitions, including nested generic arguments. External constants
remain symbolic until a consumer supplies their values.
