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
