#!/usr/bin/env python3
# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

"""Benchmark Prism module indexing from the Comet repository root."""

import argparse
import hashlib
from pathlib import Path
import statistics
import subprocess
import tempfile
import time


def benchmark(compiler, root, count, jobs, repeats):
    schemas = root / str(count)
    schemas.mkdir()
    for i in range(count):
        (schemas / f"module_{i}.prism").write_text(
            f"namespace bench; struct Module{i} {{ property f32 value; }}\n",
            encoding="utf-8",
        )
    source = schemas / "main.prism"
    source.write_text(
        "import bench.Module0; struct Main { property Module0 value; }\n",
        encoding="utf-8",
    )
    output = root / "main.generated.h"
    samples = {j: [] for j in jobs}
    expected = None

    # Warm up each configuration, then rotate execution order.
    for iteration in range(repeats + 1):
        offset = iteration % len(jobs)
        for j in jobs[offset:] + jobs[:offset]:
            command = [
                str(compiler), "-i", str(source), "-I", str(schemas),
                "-j", str(j), "-g", "cpp", "-o", str(output),
                "--header-path", "main.generated.h",
            ]
            start = time.perf_counter()
            subprocess.run(command, check=True, capture_output=True, timeout=120)
            elapsed = time.perf_counter() - start
            digest = hashlib.sha256(output.read_bytes()).digest()
            if expected is None:
                expected = digest
            elif digest != expected:
                raise RuntimeError(f"output differs: {count} modules, {j} workers")
            if iteration:
                samples[j].append(elapsed)

    baseline = statistics.median(samples[1])
    for j in jobs:
        median = statistics.median(samples[j])
        print(f"{count + 1:8d} {j:7d} {median * 1000:12.3f} {baseline / median:9.2f}x")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", type=Path, default=Path("build/linux-release/prismc"))
    parser.add_argument("--modules", type=int, nargs="+", default=[10, 100, 1000, 10000])
    parser.add_argument("--jobs", type=int, nargs="+", default=[1, 2, 4, 8])
    parser.add_argument("--repeats", type=int, default=5)
    args = parser.parse_args()
    if min(args.modules + args.jobs + [args.repeats]) < 1:
        parser.error("counts must be positive")
    compiler = args.compiler.resolve()
    if not compiler.is_file():
        parser.error(f"compiler not found: {compiler}")
    jobs = sorted(set(args.jobs + [1]))
    print(f"{'modules':>8} {'workers':>7} {'median (ms)':>12} {'speedup':>10}")
    with tempfile.TemporaryDirectory(prefix="prism-benchmark-") as directory:
        for count in sorted(set(args.modules)):
            benchmark(compiler, Path(directory), count, jobs, args.repeats)


if __name__ == "__main__":
    main()
