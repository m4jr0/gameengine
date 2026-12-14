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
