# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT license.

"""Configure and build Comet using the same presets as the IDEs."""

from pathlib import Path
import shutil
import subprocess


ROOT = Path(__file__).resolve().parents[1]


def build_dir(preset):
    return ROOT / "build" / preset


def build(preset, *, target=None, parallel=None):
    if not shutil.which("cmake"):
        raise RuntimeError("CMake was not found on PATH. See the README for setup.")

    directory = build_dir(preset)
    if not (directory / "CMakeCache.txt").is_file():
        subprocess.run(["cmake", "--preset", preset], cwd=ROOT, check=True)

    command = ["cmake", "--build", "--preset", preset]
    if target:
        command.extend(["--target", target])
    if parallel is not None:
        command.extend(["--parallel", str(parallel)])
    subprocess.run(command, cwd=ROOT, check=True)
