# Disposable Prism/Rust probe

Linux, Python 3, C++20, Rust 1.85+ and an existing Comet build containing prismc and GLM headers.

From the repository root:

```sh
python3 experiments/prism-rust/run.py --build build/linux-debug
```

Use --glm-include if GLM is installed elsewhere. No production build changes.
Imports are experimental Python preprocessing, not production Prism syntax.
The real Prism compiler validates the lowered schema and generates C++.
The prototype replaces placeholder types with actual Comet aliases and emits
C ABI accessors and Rust wrappers. Matrices use column-major scalar snapshots.
The object is owned by C++, and Rust drops it through the C ABI.
No ECS, serialization, IPC or general-purpose binding support is claimed.
