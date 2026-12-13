#!/usr/bin/env python3
# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

"""Benchmark Prism module indexing from the Comet repository root."""

import argparse
import hashlib
import os
from pathlib import Path
import statistics
import sys
import subprocess
import tempfile
import time


def benchmark(compiler, root, count, jobs, repeats, profile, structures, properties):
    schemas = root / f"{profile}-{count}"
    schemas.mkdir()
    for i in range(count):
        declarations = [f"namespace bench;"]
        if profile == "dependency" and i:
            declarations.append(f"import bench.Module{(i - 1) // 2};")
        fields = " ".join(
            f"property f32 value{k};"
            for k in range(properties if profile == "compute" else 1)
        )
        if profile == "dependency" and i:
            fields += f" property Module{(i - 1) // 2} parent;"
        declarations.append(f"struct Module{i} {{ {fields} }}")
        if profile == "compute":
            declarations.extend(
                f"struct Extra{i}_{k} {{ {fields} }}"
                for k in range(structures - 1)
            )
        (schemas / f"module_{i}.prism").write_text(
            "\n".join(declarations) + "\n", encoding="utf-8"
        )
    source = schemas / "main.prism"
    if profile == "dependency":
        # Import every leaf to reach all modules through a shallow binary tree.
        leaves = range(count // 2, count)
        imports = " ".join(f"import bench.Module{i};" for i in leaves)
        fields = " ".join(f"property Module{i} value{i};" for i in leaves)
        source.write_text(f"{imports} struct Main {{ {fields} }}\n", encoding="utf-8")
    else:
        source.write_text(
            "import bench.Module0; struct Main { property Module0 value; }\n",
            encoding="utf-8",
        )
    output = root / "main.generated.h"
    samples = {j: [] for j in jobs}
    expected = None
    stages = {j: {} for j in jobs}
    memory = {j: [] for j in jobs}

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
            result = subprocess.run(command, check=True, capture_output=True, timeout=120, text=True, env={**os.environ, "PRISM_PROFILE": "1"})
            elapsed = time.perf_counter() - start
            digest = hashlib.sha256(output.read_bytes()).digest()
            if expected is None:
                expected = digest
            elif digest != expected:
                raise RuntimeError(f"output differs: {count} modules, {j} workers")
            if iteration:
                samples[j].append(elapsed)
                for line in result.stderr.splitlines():
                    if line.startswith("prism-profile "):
                        _, name, value = line.split()
                        stages[j].setdefault(name, []).append(float(value))

    # Measure RSS separately to avoid including the time wrapper in timings.
    if sys.platform.startswith("linux") and Path("/usr/bin/time").is_file():
        rss_file = root / "peak-rss.txt"
        for j in jobs:
            command = [
                str(compiler), "-i", str(source), "-I", str(schemas),
                "-j", str(j), "-g", "cpp", "-o", str(output),
                "--header-path", "main.generated.h",
            ]
            for _ in range(repeats):
                subprocess.run(
                    ["/usr/bin/time", "-f", "%M", "-o", str(rss_file), *command],
                    check=True, capture_output=True, timeout=120,
                )
                memory[j].append(int(rss_file.read_text().strip()))
                if hashlib.sha256(output.read_bytes()).digest() != expected:
                    raise RuntimeError(f"output differs during RSS measurement: {j} workers")

    baseline = statistics.median(samples[1])
    for j in jobs:
        median = statistics.median(samples[j])
        print(f"{profile:>10} {count + 1:8d} {j:7d} {median * 1000:12.3f} {baseline / median:9.2f}x")
        if memory[j]:
            print(f"  peak_rss={statistics.median(memory[j]) / 1024:.3f}MiB")
        if stages[j]:
            print("  " + "  ".join(f"{name}={statistics.median(values):.3f}ms" for name, values in stages[j].items()))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", type=Path, default=Path("build/linux-release/prismc"))
    parser.add_argument("--modules", type=int, nargs="+", default=[10, 100, 1000, 10000])
    parser.add_argument("--jobs", type=int, nargs="+", default=[1, 2, 4, 8])
    parser.add_argument("--profiles", nargs="+", choices=["filesystem", "compute", "dependency"], default=["filesystem", "compute", "dependency"])
    parser.add_argument("--structures", type=int, default=32)
    parser.add_argument("--properties", type=int, default=16)
    parser.add_argument("--repeats", type=int, default=5)
    args = parser.parse_args()
    if min(args.modules + args.jobs + [args.repeats, args.structures, args.properties]) < 1:
        parser.error("counts must be positive")
    compiler = args.compiler.resolve()
    if not compiler.is_file():
        parser.error(f"compiler not found: {compiler}")
    if not sys.platform.startswith("linux") or not Path("/usr/bin/time").is_file():
        print("peak RSS unavailable: GNU time on Linux required", file=sys.stderr)
    jobs = sorted(set(args.jobs + [1]))
    print(f"{'profile':>10} {'modules':>8} {'workers':>7} {'median (ms)':>12} {'speedup':>10}")
    with tempfile.TemporaryDirectory(prefix="prism-benchmark-") as directory:
        for profile in dict.fromkeys(args.profiles):
            for count in sorted(set(args.modules)):
                benchmark(compiler, Path(directory), count, jobs, args.repeats,
                          profile, args.structures, args.properties)


if __name__ == "__main__":
    main()
