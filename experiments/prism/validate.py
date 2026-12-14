# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

import argparse
import os
import platform
import shlex
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]


def run(
    command: list[str], log: Path, env: dict[str, str] | None = None
) -> bool:
    print(f"  {shlex.join(command)}", flush=True)
    with log.open("a", encoding="utf-8") as stream:
        stream.write(f"\n$ {shlex.join(command)}\n")
        stream.flush()
        result = subprocess.run(
            command, cwd=ROOT, stdout=stream, stderr=subprocess.STDOUT,
            env=env, check=False,
        )
    return result.returncode == 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Prism P6 validation")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--modules", type=int, default=100)
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument("--tsan-no-aslr", action="store_true")
    args = parser.parse_args()
    if min(args.jobs, args.modules, args.repeats) < 1:
        parser.error("counts must be positive")
    if platform.system() != "Linux":
        parser.error("this validation script requires Linux")

    output = ROOT / "build" / "prism-validation"
    output.mkdir(parents=True, exist_ok=True)
    results: dict[str, bool] = {}
    metadata = output / "environment.log"
    metadata.write_text("", encoding="utf-8")
    for command in (
        ["git", "rev-parse", "HEAD"], ["git", "status", "--short"],
        ["cmake", "--version"], ["g++", "--version"],
        ["uname", "-a"],
    ):
        run(command, metadata)

    def stage(name: str, commands: list[list[str]],
              env: dict[str, str] | None = None) -> bool:
        print(f"\n{name}", flush=True)
        log = output / f"{name}.log"
        log.write_text("", encoding="utf-8")
        try:
            passed = all(run(command, log, env) for command in commands)
        except OSError as error:
            with log.open("a", encoding="utf-8") as stream:
                stream.write(f"\n{error}\n")
            passed = False
        results[name] = passed
        print("PASS" if passed else f"FAIL: {log}", flush=True)
        return passed

    parallel = ["--parallel", str(args.jobs)]
    debug = stage("debug", [
        ["cmake", "--preset", "linux-debug", "-DCOMET_BUILD_TESTS=ON",
         "-DCOMET_BUILD_PRISM=ON", "-DCOMET_BUILD_FOUNDATION_ONLY=OFF"],
        ["cmake", "--build", "--preset", "linux-debug", *parallel],
        ["ctest", "--test-dir", "build/linux-debug", "--output-on-failure"],
        ["cmake", "--build", "--preset", "linux-debug", *parallel],
    ])
    if debug:
        for workers in (1, 8):
            stage(f"benchmark-{workers}", [[
                sys.executable, "experiments/prism/benchmark.py",
                "--compiler", "build/linux-debug/prismc",
                "--modules", str(args.modules), "--repeats", str(args.repeats),
                "--jobs", str(workers), "--batch",
            ]])

    for name, flags in (
        ("asan-ubsan", "-fsanitize=address,undefined -fno-omit-frame-pointer"),
        ("tsan", "-fsanitize=thread -fno-omit-frame-pointer"),
    ):
        directory = f"build/prism-validation/{name}"
        prefix = (
            ["setarch", platform.machine(), "-R"]
            if name == "tsan" and args.tsan_no_aslr else []
        )
        env = os.environ.copy()
        env["ASAN_OPTIONS"] = "halt_on_error=1:detect_leaks=1"
        env["UBSAN_OPTIONS"] = "halt_on_error=1:print_stacktrace=1"
        env["TSAN_OPTIONS"] = "halt_on_error=1"
        stage(name, [
            ["cmake", "--preset", "linux-debug", "-B", directory,
             "-DCOMET_BUILD_TESTS=ON", "-DCOMET_BUILD_PRISM=ON",
             "-DCOMET_BUILD_FOUNDATION_ONLY=ON",
             "-DCOMET_IS_ASAN=OFF", "-DCOMET_IS_TSAN=OFF",
             f"-DCMAKE_CXX_FLAGS={flags}"],
            [*prefix, "cmake", "--build", directory, *parallel,
             "--target", "prismc", "prism_tests", "prism_generated_tests"],
            [*prefix, "ctest", "--test-dir", directory,
             "-R", "^prism_", "--output-on-failure"],
        ], env)

    summary = "\n".join(
        f"{name}: {'PASS' if passed else 'FAIL'}"
        for name, passed in results.items()
    )
    if not debug:
        summary += "\nBenchmarks: SKIPPED (debug validation failed)"
    summary += "\nWindows and manual code review: NOT RUN\n"
    (output / "summary.txt").write_text(summary, encoding="utf-8")
    print(f"\n{summary}\nLogs: {output}")
    return 0 if all(results.values()) else 1


if __name__ == "__main__":
    sys.exit(main())
