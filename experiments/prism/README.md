# Prism lifecycle benchmark

Run from the Comet repository root after building the integrated preset:

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug --target prismc --parallel
python3 experiments/prism/benchmark.py --compiler build/linux-debug/prismc --modules 100 --jobs 1
```

Adjust the executable path for your build generator if necessary.

The benchmark invokes the current single-file CLI once per output, with
independent modules and modules sharing a native-independent Prism structure.
It reports median wall-clock time (including process startup) and the number
of output timestamps changed in each repetition. Unchanged runs explicitly
invoke the compiler again; they do not measure CMake no-op builds.

Temporary fixtures are removed automatically. Keep module counts, worker
counts, build configuration and machine conditions identical when comparing
revisions. Future batch and incremental experiments should retain these
fixtures for comparison.

## Baseline (c7f4ed0)

Linux Debug, 100 modules, median of three runs. All runs rewrote 100
headers in each repetition.

| Scenario | 1 worker (ms) | 8 workers (ms) |
| --- | ---: | ---: |
| Independent / clean | 428.281 | 380.728 |
| Independent / unchanged | 446.250 | 414.615 |
| Shared / clean | 455.787 | 379.449 |
| Shared / unchanged | 472.119 | 419.548 |

## Parse-once module lifecycle (P2, 812dc16)

Same configuration as the baseline. All runs still rewrote 100 headers
in each repetition. Batch generation is not yet enabled.

| Scenario | 1 worker (ms) | 8 workers (ms) |
| --- | ---: | ---: |
| Independent / clean | 409.227 | 374.260 |
| Independent / unchanged | 454.234 | 435.678 |
| Shared / clean | 444.505 | 390.693 |
| Shared / unchanged | 490.895 | 432.249 |

## Batch generation (P3, 35523a7)

Same configuration as the baseline, with `--batch` enabled. All runs
still rewrote 100 headers per repetition. The batch manifest is prepared
before timing starts.

| Scenario | 1 worker (ms) | 8 workers (ms) |
| --- | ---: | ---: |
| Independent / clean | 44.584 | 47.083 |
| Independent / unchanged | 88.938 | 79.682 |
| Shared / clean | 48.034 | 48.172 |
| Shared / unchanged | 88.988 | 92.639 |

Relative to P1, the measured speedups range from 4.53x to 9.61x.
Internal operation counts and peak memory have not yet been measured.

## Timestamp preservation and build integration (P4, d2fb746)

Same batch benchmark configuration as P3. Clean runs rewrote 100 headers;
unchanged runs rewrote zero headers in all repetitions.

| Scenario | 1 worker (ms) | 8 workers (ms) |
| --- | ---: | ---: |
| Independent / clean | 48.209 | 45.914 |
| Independent / unchanged | 78.801 | 75.597 |
| Shared / clean | 46.417 | 45.861 |
| Shared / unchanged | 83.580 | 80.293 |

Integrated Linux Debug build and all six CTest tests passed. A subsequent
build scheduled 148 steps, but the following Ninja build reported no work
to do. The cause of the transient rebuild was not established. Missing
output recovery has since been verified: deleting the transform generated
header restored identical SHA-256 content, followed by a no-op build and
six passing tests. Comment-only changes preserved the header timestamp
and skipped C++ compilation; adding and removing a property rebuilt its
consumers and updated reflection metadata. Dependency invalidation and
Visual Studio compatibility remain to be verified.

## Dependency invalidation and regression coverage (P4/P5)

Dependency membership is recorded in a configuration-specific inventory.
Adding or removing an unused import triggers generation without rewriting
unchanged headers. A VMA compatibility header was also changed to use
content-aware configuration after unconditional writes were found to
invalidate the rendering precompiled header.

The Linux Debug CLI and Ninja integration regression suites cover batch
equivalence, timestamp preservation, semantic and ownership failures,
malformed manifests, duplicate outputs, binding changes, import membership,
missing byproducts and obsolete output cleanup. All seven CTest entries
passed. Running the incremental test alone was followed by a no-op main
build. A separate 104-step rebuild after the full suite was observed but
its cause was not established.

## Final validation (P6, 5f9d73d)

Run from the repository root:

```sh
python3 experiments/prism/validate.py --tsan-no-aslr
```

The optional ASLR workaround applies only to TSan child processes.
The runner stores logs and a summary in build/prism-validation. It uses
separate foundation-only sanitizer build directories and runs Prism tests
there, not the entire engine test suite. The Debug stage runs the full
integrated suite. The post-test build is logged but not asserted to be a
no-op by the runner.

Linux Debug, 100 modules, median of three batch runs:

| Scenario | 1 worker (ms) | 8 workers (ms) | P1/P6 (1 worker) | P1/P6 (8 workers) |
| --- | ---: | ---: | ---: | ---: |
| Independent / clean | 43.778 | 46.755 | 9.78x | 8.14x |
| Independent / unchanged | 76.435 | 74.589 | 5.84x | 5.56x |
| Shared / clean | 46.956 | 45.767 | 9.71x | 8.29x |
| Shared / unchanged | 80.413 | 79.002 | 5.87x | 5.31x |

All clean repetitions rewrote 100 headers; all unchanged repetitions
rewrote zero. Debug, both benchmark runs, combined ASan/UBSan and TSan
stages reported PASS on the developer's Linux machine. These measurements
compare the original single-file process-per-output lifecycle against
batch generation; they do not isolate parser throughput or measure
downstream C++ compilation time. Peak memory and internal operation counts
remain unmeasured. One worker remains the default.

## Final lifecycle audit

- Module storage uses stable map nodes. Source text outlives parsed units,
  and retained compilation results are not moved during batch generation.
  Parallel parsing assigns distinct entries to workers and joins before
  consolidating declarations. Semantic resolution remains serial, with
  explicit analyzing/analyzed/failed states and circular import detection.
- Output ownership is checked before generation and again before writing.
  Semantic failures are detected before any requested output is written.
  Generator-specific failures and I/O failures can still leave partial
  batches; writes are not atomic and concurrent writers are unsupported.
- Existing-output alias checks scan indexed sources and requested inputs.
  This can produce quadratic filesystem work for large batches. Duplicate
  ownership reads and per-request option copies also remain. Profile larger
  workloads before changing these checks; do not remove alias protection
  solely to improve the benchmark.
- CMake invalidates conservatively at target level, rather than persisting
  a per-module dependency graph. Unchanged generated headers retain their
  timestamps. Public wrappers may still be rewritten when their underlying
  generated header changes.
- Wrapper temporary paths use a fixed suffix; collision/alias protection
  for temporary files and collisions between wrapper and generated-header
  names warrant a follow-up hardening pass. Case-insensitive path aliases
  for not-yet-existing outputs also need platform-specific verification.
- Visual Studio/MSVC incremental behavior remains unvalidated. The
  incremental fixture is registered for single-config Ninja only. No
  claim of Windows no-op or missing-output behavior is made.

No persistent AST cache or additional performance optimization is required
by the current measurements. The outstanding hardening and platform checks
are separate from the measured Linux lifecycle improvements.
