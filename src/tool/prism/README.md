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
structures and multiple declarations are supported. Duplicate names,
unknown types, and malformed declarations produce source diagnostics.

Provisional grammar:

```text
file      = structure* EOF
structure = "struct" identifier "{" field* "}"
field     = "property" primitive identifier ";"
```

The frontend AST references the source text, while the semantic model owns
its names and can outlive that text. The library uses no STL containers.

## Build and test independently

```sh
cmake -S src/tool/prism -B build-prism
cmake --build build-prism --config Debug
ctest --test-dir build-prism -C Debug --output-on-failure
build-prism/prismc --input file.prism
```

When enabled inside a Comet build, the CLI reuses Comet Core's command-line
parser. The compiler library remains independent, and standalone builds
use a minimal equivalent CLI argument reader. The library's small owning
string/vector primitives may be replaced by a standalone shared foundation
in the future.

No code generation yet. Namespaces, attributes, imports, defaults, custom
types, methods, adapters and generators are later milestones.
