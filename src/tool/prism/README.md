# Prism

Prism is a standalone interface-definition compiler prototype. Its frontend
is inspired by Fell Script's separation of lexer, parser, AST, semantic
analysis and diagnostics. Prism does not depend on Fell or Clang.

## Milestone 01

Validate primitive property declarations in structures:

```text
struct Health {
  property f32 health;
  property bool alive;
}
```

Supported primitives: bool, s8/s16/s32/s64, u8/u16/u32/u64, f32/f64.
Identifiers are ASCII. Line and block comments are supported. Empty
structures and multiple declarations are supported. Duplicate names, reserved primitive names,
unknown types, and malformed declarations produce source diagnostics.

Provisional grammar:

```text
file      = namespace? structure* EOF
namespace = "namespace" identifier ("." identifier)* ";"
structure = "struct" identifier "{" field* "}"
field     = "property" primitive identifier ";"
```

The frontend AST references the source text, while the semantic model owns
its names and can outlive that text. The compiler uses the C++20 standard library.

## Build and test independently

Tests require Catch2 3, discoverable by CMake (for example via a Vcpkg
toolchain or `Catch2_DIR`). Embedded builds use Comet's Catch2 package.
For a dependency-free standalone compiler build, configure with
`-DBUILD_TESTING=OFF`.

```sh
cmake -S src/tool/prism -B build-prism
cmake --build build-prism --config Debug
ctest --test-dir build-prism -C Debug --output-on-failure
build-prism/prismc --input file.prism
```

Prism has no dependency on Comet Core, including when built as a Comet
tool. Its CLI uses the same argument reader in both build modes.

Namespaces are explicit; no namespace declaration means global scope.
## Generate C++

```sh
build-prism/prismc --input file.prism --generator cpp --output file.generated.h
```

Generated headers use Comet primitive aliases and explicit namespaces.
Standalone tests validate generator output; embedded tests compile generated
headers against Comet Core. Attributes, imports, defaults, custom
types, methods, adapters and generators are later milestones.
