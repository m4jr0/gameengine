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

## Language

Prism supports namespaces, imports, structures, primitive properties, literal defaults,
native constants, native constructor signatures, and native generics.

```cpp
namespace game;

import comet.Array;
import comet.StaticArray;

struct Item {
  property u32 id;
  property f32 weight = 1.0;
}

struct Inventory {
  property Array<Item> items;
  property StaticArray<u32, 4> slots;
}
```

Native declarations describe types implemented outside Prism:

```cpp
namespace comet;

extern type Array<T>;
extern type StaticArray<T, u64 N>;
```

Type arguments can be nested. Value parameters accept signed or unsigned integer
literals within the declared primitive range. Generic constructors, generic
user-defined structures and constant expressions are not supported.

## C++ bindings

Bindings map Prism primitive and qualified native names to C++ spellings.
For example:

```text
include <cstdint>

u32 ::std::uint32_t

native comet.Array ::comet::Array "comet/core/container/array.h"
native comet.StaticArray ::comet::StaticArray "comet/core/container/array.h"
```

Comet's complete binding file is at `src/comet/prism/cpp.bindings`.

### Planned TOML binding format

The TOML migration will retain the built-in Comet reflection backend. The base
binding file declares the target and all primitive mappings. Additional game
binding files may add native types and constants without repeating the base
configuration. Conflicting declarations and unknown keys will be rejected.

```toml
target = "cpp"

[primitives]
include = "comet/core/essentials.h"

[primitives.types]
u32 = "::comet::u32"

[native."comet.math"]
include = "comet/core/math/vector.h"

[native."comet.math".types]
Vec3 = "::comet::math::Vec3"
Mat4 = { name = "::comet::math::Mat4", include = "comet/core/math/matrix.h" }

[reflection]
backend = "comet"
```

This is an abbreviated schema example, not a complete binding file. A native
binding may inherit its namespace header or specify its own. Headers in the
native catalogue are not unconditional includes. The generator collects and
deduplicates dependencies from the semantic model. Reflection is optional.
The TOML loader will remain private to Prism; no Comet library is required to
build the compiler. Until the migration is complete, use the existing format
above.

## Reflection

Add `reflection comet` to a C++ binding file to generate Comet `ReflectionTraits` specializations for every generated structure. Standard bindings leave reflection disabled. Properties retain declaration order; native types are not given new reflection specializations.

## Public headers and generated file ownership

Comet targets opt into `PUBLIC_HEADERS` in `comet_generate_prism`. Each generated module receives a public `.h` wrapper in the build directory unless a sibling handwritten `.h` exists in the source tree. Handwritten overrides must include their `.generated.h` counterpart. Consumers always include the ordinary public header; generated imports use ordinary headers with `--public-headers`. Native bindings retain their explicit include paths. Standalone generation defaults to generated dependency headers.

Keep handwritten declarations, implementations and future callback bodies in source-controlled headers and source files. Never edit generated output. CMake writes generated headers into its dedicated build directory. The CLI refuses to replace existing output without the Prism generation marker, and rejects existing symbolic links and multiply linked output files. This is a guard against accidental overwrites, not a security sandbox; use a dedicated build directory. Do not store handwritten files in generated directories, which may be removed by build cleanup.

Future interface extensions may describe accessors, qualifiers, native methods and hooks. Their handwritten implementations must remain separate from generated files.
