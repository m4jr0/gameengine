# Prism

Standalone interface compiler prototype. No Comet or LLVM dependency.

## Milestone 01

Validate structures containing primitive field declarations. The compiler
returns an owning semantic model or a diagnostic with a zero-based byte offset.
The CLI validates a single input file; it does not generate code yet.

```text
struct Health {
  property f32 health;
  property bool alive;
}
```

Supported primitives: bool, s8/s16/s32/s64, u8/u16/u32/u64, f32/f64.
Identifiers are ASCII. Line comments use //.
Empty structures and multiple structures are supported. Duplicate names,
unknown types and malformed declarations are rejected.

Grammar (provisional):

```text
file      = structure* EOF
structure = "struct" identifier "{" field* "}"
field     = "property" primitive identifier ";"
```

Build independently:

```sh
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

Run prismc with a .prism file. Defaults, accessors, namespaces, imports,
user-defined field types, callable declarations, adapters and generators
are future milestones. The semantic model is not yet a stable public ABI.
