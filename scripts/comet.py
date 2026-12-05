#!/usr/bin/env python3
# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT license.

"""Command-line entry point for Comet development."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

from comet_assets import export_assets
from comet_build import ROOT, build
from comet_config import QUALITY_OVERRIDES, write_config


def positive_int(value):
    number = int(value)
    if number < 1:
        raise argparse.ArgumentTypeError("must be at least 1")
    return number


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    platform = "windows" if os.name == "nt" else "linux"
    with (ROOT / "CMakePresets.json").open(encoding="utf-8") as file:
        presets = json.load(file)["buildPresets"]
    names = [entry["name"] for entry in presets
             if entry["name"].startswith((f"{platform}-", f"ci-{platform}-"))]
    for name, description in (
        ("build", "build the engine, sandbox, tools, and tests"),
        ("assets", "build assetc and generate binary resources"),
        ("prepare", "build everything, set up config, and generate binary resources"),
        ("config", "create the sandbox config or switch graphics quality"),
    ):
        command = commands.add_parser(name, help=description)
        command.add_argument("--preset", choices=names, default=f"{platform}-debug",
                             help="CMake preset (default: %(default)s)")
        if name != "config":
            command.add_argument("--parallel", type=positive_int, metavar="JOBS",
                                 help="limit the number of build jobs")
        if name in ("config", "prepare"):
            command.add_argument("--quality", type=str.lower, choices=QUALITY_OVERRIDES,
                                 help="apply graphics quality (otherwise keep existing config)")
        if name in ("assets", "prepare"):
            command.add_argument("--asset-root", type=Path, metavar="PATH",
                                 help="source asset directory (default: repository assets/)")

    args = parser.parse_args()
    try:
        if args.command in ("build", "prepare"):
            build(args.preset, parallel=args.parallel)
        if args.command in ("config", "prepare"):
            write_config(args.preset, args.quality)
        if args.command in ("assets", "prepare"):
            export_assets(args.preset, args.asset_root, parallel=args.parallel,
                          build_compiler=args.command == "assets")
    except subprocess.CalledProcessError as error:
        print(f"Comet: command failed with exit status {error.returncode}", file=sys.stderr)
        return error.returncode if error.returncode > 0 else 128 - error.returncode
    except (OSError, RuntimeError) as error:
        print(f"Comet: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
