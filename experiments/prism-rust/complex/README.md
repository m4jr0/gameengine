# Complex native types probe

Run from the repository root on Linux:

```sh
python3 experiments/prism-rust/complex/run.py --jobs 2
```

Requires Ninja, Rust 1.85+, Python, CMake and the existing .vcpkg checkout.
Use --vcpkg-root to override. Builds a separate PIC Release foundation build
under the ignored experiment build directory. No production CMake edits.
Tests EntityId, narrow TString (UTF-8 byte snapshots), and Array<f32>.
FloatArray is an experimental alias, not generic Prism syntax.
The C++ transfer adapters are handwritten; Rust FFI declarations, owning safe wrappers and native
struct are generated. The application contains no unsafe code. Single-threaded only; allocation failure is not tested.

The generated Array<'a, T> proxy exclusively borrows its owner and calls
native element operations without copying the entire container. Only f32
is bound in this probe; no generic Prism syntax or arbitrary T ABI is implied.
