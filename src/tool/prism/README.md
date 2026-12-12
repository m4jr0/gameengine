# Prism

Prism is a standalone interface-definition compiler written in C++20. It validates `.prism` files and generates C++ declarations compatible with Comet. Although its generated code uses Comet types, the compiler itself has no dependency on Comet.

## Build

From this directory:

```sh
cmake -S . -B build -DBUILD_TESTING=OFF
cmake --build build
```

Enable `BUILD_TESTING` to build the tests (requires Catch2 3).

## Usage

```sh
build/prismc -i example.prism
build/prismc -i example.prism -g cpp -o example.generated.h
```
