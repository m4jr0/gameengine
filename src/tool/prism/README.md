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

## Usage

```sh
build/prismc -i example.prism
build/prismc -i example.prism -g cpp -o example.generated.h --header-path example.generated.h
build/prismc -i example.prism -g cpp -o example.generated.h -g schema -o example.schema.json
build/prismc -g cpp --batch headers.tsv -g schema --batch schemas.tsv
```

Options:

- `-i, --input <file>`: source shared by all generators in single-input mode.
- `-g, --generator <name>`: start a generator group (`cpp`, `cpp-handlers`, or `schema`).
- `-o, --output <path>`: output for the current generator in single-input mode.
- `--batch <manifest>`: one manifest per generator in batch mode. Each row has three tab-separated fields for the input, output and logical header path.
- `--header-path <path>`: logical include path for the include guard.
- `-I, --import-dir <directory>`: recursively index `.prism` files (repeatable).
- `-j, --jobs <count>`: module indexing workers (default: 1).
- `--bindings <path>`: binding file for the current generator (repeatable).
- `-h, --help`: show usage.

Without a generator, Prism only validates the source and its imports.
Each subsequent `-g` starts a fresh group of output options and bindings.