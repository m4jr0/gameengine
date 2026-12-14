# Serialization S6 validation

From the repository root, run:

    python3 experiments/serialization/validate.py --tsan-no-aslr

Requires Linux, the usual Comet build dependencies and rustc (edition 2021).
The optional flag works around TSan address-space layout issues on Linux.
All CMake builds use integrated Comet presets. Release and sanitizer builds
have isolated directories under build/serialization-validation; Debug uses
the normal full-engine build. No CI or external Rust crates are required.

The C++ reference uses Prism-generated reflected types. The independent
Rust reference writes and checks the same fixed fixture using explicit
little-endian encoding. Both directions and byte equality are checked.
The C++ reader checks every truncated prefix, invalid bool, invalid UTF-8,
oversized string length, trailing bytes and exhausted budgets, preserving
the destination. This is a reference fixture, not a Rust backend or fuzzer.

The mixed benchmark measures size, write and read for a small fixture and
a larger fixture with 100,000 vertex-like records, 256 x 256 animation-like
floats and 4 MiB texture bytes. Read includes allocation and destruction;
write reuses a buffer. Round-trip verification precedes timing. The scalar
microbenchmark remains separate. These are synthetic in-memory workloads,
not actual resource-loading measurements.

Logs and summary are under build/serialization-validation. Manual code
audit, Windows validation, allocator exhaustion and exhaustive malformed
input coverage remain separate tasks.
