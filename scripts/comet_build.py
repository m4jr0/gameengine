#!/usr/bin/env python3
# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

"""Configure and build Comet using the same presets as the IDEs."""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from typing import Optional


ROOT = Path(__file__).resolve().parents[1]
CMAKE_PRESETS = ROOT / "CMakePresets.json"


def build_dir(preset: str) -> Path:
    return ROOT / "build" / preset


def add_preset_argument(parser: argparse.ArgumentParser) -> None:
    platform = "windows" if os.name == "nt" else "linux"
    prefixes = (f"{platform}-", f"ci-{platform}-")

    with CMAKE_PRESETS.open(encoding="utf-8") as file:
        presets = json.load(file)["buildPresets"]

    names = [
        entry["name"] for entry in presets if entry["name"].startswith(prefixes)
    ]

    parser.add_argument(
        "--preset",
        choices=names,
        default=f"{platform}-debug",
        help="CMake preset (default: %(default)s)",
    )


def _positive_int(value: str) -> int:
    number = int(value)

    if number < 1:
        raise argparse.ArgumentTypeError("must be at least 1")

    return number


def add_parallel_argument(parser: argparse.ArgumentParser) -> None:
    parser.add_argument(
        "--parallel",
        type=_positive_int,
        metavar="JOBS",
        help="limit the number of build jobs",
    )


def _configure_if_needed(preset: str) -> None:
    cache = build_dir(preset) / "CMakeCache.txt"

    if not cache.is_file():
        subprocess.run(["cmake", "--preset", preset], cwd=ROOT, check=True)


def _build_command(
    preset: str, target: Optional[str], parallel: Optional[int]
) -> list[str]:
    command = ["cmake", "--build", "--preset", preset]

    if target:
        command.extend(["--target", target])

    if parallel is not None:
        command.extend(["--parallel", str(parallel)])

    return command


def build(
    preset: str, *, target: Optional[str] = None, parallel: Optional[int] = None
) -> None:
    if not shutil.which("cmake"):
        raise RuntimeError(
            "CMake was not found on PATH. See the README for setup."
        )

    _configure_if_needed(preset)

    subprocess.run(
        _build_command(preset, target, parallel), cwd=ROOT, check=True
    )


def report_command_failure(error: subprocess.CalledProcessError) -> int:
    code = error.returncode
    print(f"Comet: command failed with exit status {code}", file=sys.stderr)
    return code if code >= 0 else 128 - code


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    add_preset_argument(parser)
    add_parallel_argument(parser)
    parser.add_argument("--target", help="build a specific CMake target")
    args = parser.parse_args()

    try:
        build(args.preset, target=args.target, parallel=args.parallel)
    except subprocess.CalledProcessError as error:
        sys.exit(report_command_failure(error))
    except (OSError, RuntimeError) as error:
        sys.exit(f"Comet: {error}")


if __name__ == "__main__":
    main()
