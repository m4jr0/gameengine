#!/usr/bin/env python3
# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT license.

"""Command-line entry point for Comet development."""

import argparse
from pathlib import Path
import subprocess
import sys

from comet_assets import export_assets
from comet_build import (
    add_parallel_argument,
    add_preset_argument,
    build,
    build_dir,
    report_command_failure,
)
from comet_config import add_quality_arguments, write_config_from_args


def _parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    preset_options = argparse.ArgumentParser(add_help=False)
    add_preset_argument(preset_options)

    for name, description in (
        ("build", "build the engine, sandbox, tools, and tests"),
        ("assets", "build assetc and generate binary resources"),
        ("prepare", "build everything, set up config, and generate binary resources"),
        ("config", "create the sandbox config or switch graphics quality"),
    ):
        command = commands.add_parser(
            name, parents=[preset_options], help=description
        )

        if name != "config":
            add_parallel_argument(command)

        if name in ("config", "prepare"):
            add_quality_arguments(command)

        if name == "config":
            command.add_argument(
                "--output-dir",
                type=Path,
                metavar="PATH",
                help="write config here instead of the preset build folder",
            )

        if name in ("assets", "prepare"):
            command.add_argument(
                "--asset-root",
                type=Path,
                metavar="PATH",
                help="source asset directory (default: repository assets/)",
            )

    return parser.parse_args()


def main() -> int:
    args = _parse_args()

    try:
        if args.command in ("build", "prepare"):
            build(args.preset, parallel=args.parallel)

        if args.command in ("config", "prepare"):
            directory = getattr(args, "output_dir", None) or build_dir(args.preset)
            write_config_from_args(directory, args)

        if args.command in ("assets", "prepare"):
            export_assets(
                args.preset,
                args.asset_root,
                parallel=args.parallel,
                build_compiler=args.command == "assets",
            )

    except subprocess.CalledProcessError as error:
        return report_command_failure(error)
    except (OSError, RuntimeError) as error:
        print(f"Comet: {error}", file=sys.stderr)
        return 1

    return 0


if __name__ == "__main__":
    sys.exit(main())
