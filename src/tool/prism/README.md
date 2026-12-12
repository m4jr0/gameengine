# Prism

Prism is a standalone interface-definition compiler written in C++20. It validates `.prism` files and generates C++ declarations compatible with Comet. The generated C++ code uses Comet types, but Prism itself has no dependency on Comet.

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

## Definitions

```cpp
namespace comet.example;

struct Settings {
  property bool enabled = true;
  property f32 speed = 1.0;
  property u32 count;
}
```

Properties are value-initialized unless an explicit default is provided. Integer defaults must be representable by their destination type, including exact integer-to-floating-point conversions. Decimal floating-point literals allow normal rounding.
