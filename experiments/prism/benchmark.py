# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

import argparse
import statistics
import subprocess
import tempfile
import time
from pathlib import Path


def prepare(root: Path, count: int, shared: bool) -> list[Path]:
    if shared:
        (root / "common.prism").write_text(
            "namespace bench; struct Common { property u32 id; }\n",
            encoding="utf-8",
        )

    modules = []

    for i in range(count):
        path = root / f"module_{i}.prism"
        imports = "import bench.Common; " if shared else ""
        field = "Common value" if shared else "u32 value"
        path.write_text(
            f"namespace bench; {imports}"
            f"struct Module{i} {{ property {field}; }}\n",
            encoding="utf-8",
        )
        modules.append(path)

    return modules


def measure(
    compiler: Path, root: Path, modules: list[Path], jobs: int, batch: bool
) -> tuple[float, int]:
    outputs = [path.with_suffix(".generated.h") for path in modules]
    before = {
        path: path.stat().st_mtime_ns for path in outputs if path.exists()
    }
    manifest = root / "batch.tsv"
    if batch:
        manifest.write_text(
            "".join(
                f"{source}\t{output}\t{output.name}\n"
                for source, output in zip(modules, outputs)
            ),
            encoding="utf-8",
        )

    start = time.perf_counter()

    if batch:
        subprocess.run(
            [str(compiler), "--batch", str(manifest), "-I", str(root),
             "-j", str(jobs), "-g", "cpp"],
            check=True,
        )

    for source, output in ([] if batch else zip(modules, outputs)):
        subprocess.run(
            [
                str(compiler),
                "-i", str(source),
                "-I", str(root),
                "-j", str(jobs),
                "-g", "cpp",
                "-o", str(output),
            ],
            check=True,
        )

    elapsed = time.perf_counter() - start
    rewritten = sum(
        before.get(path) != path.stat().st_mtime_ns for path in outputs
    )
    return elapsed, rewritten


def main() -> None:
    parser = argparse.ArgumentParser(description="Prism lifecycle benchmark")
    parser.add_argument("--compiler", type=Path, required=True)
    parser.add_argument("--modules", type=int, default=100)
    parser.add_argument("--jobs", type=int, default=1)
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument("--batch", action="store_true")
    args = parser.parse_args()

    if min(args.modules, args.jobs, args.repeats) < 1:
        parser.error("counts must be positive")

    compiler = args.compiler.resolve(strict=True)

    for shared in (False, True):
        for scenario in ("clean", "unchanged"):
            timings = []
            rewrites = []

            for _ in range(args.repeats):
                with tempfile.TemporaryDirectory() as directory:
                    root = Path(directory)
                    modules = prepare(root, args.modules, shared)

                    if scenario == "unchanged":
                        measure(compiler, root, modules, args.jobs, args.batch)

                    elapsed, rewritten = measure(
                        compiler, root, modules, args.jobs, args.batch
                    )
                    timings.append(elapsed)
                    rewrites.append(rewritten)

            profile = "shared" if shared else "independent"
            print(
                f"{profile:12} {scenario:10} "
                f"{statistics.median(timings) * 1000:10.3f} ms "
                f"rewritten={rewrites}"
            )


if __name__ == "__main__":
    main()
