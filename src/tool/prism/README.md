# Prism

Prism is a declarative interface definition language (IDL) with a standalone compiler written in C++20. It validates `.prism` files and generates C++ declarations compatible with Comet. The generated C++ code uses Comet types, but Prism itself has no dependency on Comet.

## Build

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
- `-g, --generator <name>`: output generator (`cpp`).
- `-o, --output <path>`: generated file (required with a generator).
- `--header-path <path>`: logical include path for the include guard.
- `-I, --import-dir <directory>`: recursively index `.prism` files (repeatable).
- `-j, --jobs <count>`: module indexing workers (default: 1).
- `--bindings <path>`: generator binding file.
- `-h, --help`: show usage.

Without a generator, Prism only validates the source and its imports.