# Prism playground

From the Prism directory, build a standalone debug compiler:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=OFF
cmake --build build
build/prismc -i playground/schemas/transform.prism -I playground/schemas
```

Generate both headers:

```sh
mkdir -p build/playground
build/prismc -i playground/schemas/position.prism -I playground/schemas -g cpp -o build/playground/position.generated.h
build/prismc -i playground/schemas/transform.prism -I playground/schemas -g cpp -o build/playground/transform.generated.h
```

Debug the resolver directly, without running Comet's build:

```sh
gdb --args build/prismc -i playground/schemas/transform.prism -I playground/schemas
```

In GDB:

```text
break prism::ModuleResolver::IndexRoot
break prism::ModuleResolver::Resolve
break prism::ModuleResolver::ValidateModule
run
```

For a circular import experiment, add `import playground.Transform;` after
the namespace declaration in `position.prism`. Restore the file afterwards.
