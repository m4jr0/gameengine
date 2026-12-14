# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

import argparse
import os
import platform
import shlex
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "experiments" / "serialization"
OUTPUT = ROOT / "build" / "serialization-validation"


def main() -> int:
    parser = argparse.ArgumentParser(description="Serialization S6 validation")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--tsan-no-aslr", action="store_true")
    args = parser.parse_args()
    if args.jobs < 1 or platform.system() != "Linux":
        parser.error("requires Linux and a positive job count")

    OUTPUT.mkdir(parents=True, exist_ok=True)
    results: dict[str, str] = {}
    for name in (
        "environment", "debug", "rust", "interop", "benchmark-debug",
        "release", "asan-ubsan", "tsan", "summary",
    ):
        suffix = "txt" if name == "summary" else "log"
        (OUTPUT / f"{name}.{suffix}").unlink(missing_ok=True)
    parallel = ["--parallel", str(args.jobs)]

    def stage(
        name: str,
        commands: list[list[str]],
        env: dict[str, str] | None = None,
    ) -> bool:
        log = OUTPUT / f"{name}.log"
        passed = True
        with log.open("w", encoding="utf-8") as stream:
            for command in commands:
                print(shlex.join(command), flush=True)
                stream.write(f"\n$ {shlex.join(command)}\n")
                stream.flush()
                try:
                    result = subprocess.run(
                        command, cwd=ROOT, env=env, stdout=stream,
                        stderr=subprocess.STDOUT, check=False,
                    )
                    if result.returncode:
                        passed = False
                        break
                except OSError as error:
                    stream.write(f"{error}\n")
                    passed = False
                    break
        results[name] = "PASS" if passed else "FAIL"
        print(f"{name}: {'PASS' if passed else 'FAIL'}", flush=True)
        return passed

    def skip(name: str) -> None:
        results[name] = "SKIPPED"
        (OUTPUT / f"{name}.log").write_text(
            "SKIPPED: prerequisite stage failed\\n", encoding="utf-8"
        )
        print(f"{name}: SKIPPED", flush=True)

    def configure(preset: str, directory: Path, foundation: bool) -> list[str]:
        return [
            "cmake", "--preset", preset, "-B", str(directory),
            "-DCOMET_BUILD_TESTS=ON", "-DCOMET_BUILD_PRISM=ON",
            f"-DCOMET_BUILD_FOUNDATION_ONLY={'ON' if foundation else 'OFF'}",
        ]

    def build(directory: Path, *targets: str) -> list[str]:
        return [
            "cmake", "--build", str(directory), *parallel,
            *(["--target", *targets] if targets else []),
        ]

    def test(directory: Path, *extra: str) -> list[str]:
        return [
            "ctest", "--test-dir", str(directory),
            "--output-on-failure", *extra,
        ]

    reference = "prism_serialization_reference"
    benchmark = "prism_serialization_benchmark"
    debug = ROOT / "build" / "linux-debug"
    release = OUTPUT / "release"
    rust = str(OUTPUT / "rust-reference")
    cpp_bytes = str(OUTPUT / "cpp.bin")
    rust_bytes = str(OUTPUT / "rust.bin")
    stage("environment", [
        ["git", "rev-parse", "HEAD"], ["git", "status", "--short"],
        ["g++", "--version"], ["rustc", "--version"], ["uname", "-a"],
    ])
    stage("debug", [
        configure("linux-debug", debug, False),
        build(debug), test(debug), build(debug, reference, benchmark),
    ])
    stage("rust", [
        ["rustc", "--edition=2021", "-O", str(SOURCE / "reference.rs"),
         "-o", rust],
        [rust, "write", rust_bytes],
    ])
    if results["debug"] == "PASS" and results["rust"] == "PASS":
        stage("interop", [
            [str(debug / reference), "write", cpp_bytes],
            [rust, "read", cpp_bytes],
            [str(debug / reference), "read", rust_bytes],
            ["cmp", cpp_bytes, rust_bytes],
        ])
    else:
        skip("interop")
    if results["debug"] == "PASS":
        stage("benchmark-debug", [
            [str(debug / benchmark)], [str(debug / reference), "benchmark"],
        ])
    else:
        skip("benchmark-debug")

    stage("release", [
        configure("linux-release", release, True),
        build(release, reference, benchmark, "prism_generated_tests"),
        test(release, "-R", "^prism_generated_cpp$"),
        [str(release / benchmark)], [str(release / reference), "benchmark"],
    ])
    for name, flags in (
        ("asan-ubsan", "-fsanitize=address,undefined"),
        ("tsan", "-fsanitize=thread"),
    ):
        directory = OUTPUT / name
        prefix = (
            ["setarch", platform.machine(), "-R"]
            if name == "tsan" and args.tsan_no_aslr else []
        )
        env = os.environ.copy()
        env["ASAN_OPTIONS"] = "halt_on_error=1:detect_leaks=1"
        env["UBSAN_OPTIONS"] = "halt_on_error=1:print_stacktrace=1"
        env["TSAN_OPTIONS"] = "halt_on_error=1"
        commands = [
            configure("linux-debug", directory, True) + [
                "-DCOMET_IS_ASAN=OFF", "-DCOMET_IS_TSAN=OFF",
                f"-DCMAKE_CXX_FLAGS={flags} -fno-omit-frame-pointer",
            ],
            prefix + build(directory, "prismc", "prism_tests",
                           "prism_generated_tests", reference),
            prefix + test(directory, "-R", "^prism_"),
        ]
        if results["rust"] == "PASS":
            commands.append(prefix + [str(directory / reference), "read", rust_bytes])
        stage(name, commands, env)

    summary = "\n".join(
        f"{name}: {status}"
        for name, status in results.items()
    )
    summary += "\nManual code audit and Windows validation: NOT RUN\n"
    (OUTPUT / "summary.txt").write_text(summary, encoding="utf-8")
    print(f"\n{summary}\nLogs: {OUTPUT}")
    return 0 if all(status == "PASS" for status in results.values()) else 1


if __name__ == "__main__":
    raise SystemExit(main())
