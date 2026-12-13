# Prism

Prism is a declarative interface definition language (IDL) with a standalone compiler written in C++20. It validates `.prism` files and generates C++ declarations compatible with Comet. The generated C++ code uses Comet types, but Prism itself has no dependency on Comet.

## Build

From this directory:

```sh
cmake -S . -B build -DBUILD_TESTING=OFF
cmake --build build
```

Enable `BUILD_TESTING` to build the tests (requires Catch2 3). Comet builds discover `.prism` files automatically and generate headers in the build directory.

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
