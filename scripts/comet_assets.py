#!/usr/bin/env python3
# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

"""Compile source assets into the selected build's binary resources."""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
from typing import Optional

from comet_build import (
    ROOT,
    add_parallel_argument,
    add_preset_argument,
    build,
    build_dir,
    report_command_failure,
)


def add_asset_arguments(
    parser: argparse.ArgumentParser, *, for_prepare: bool = False
) -> None:
    parser.add_argument(
        "--asset-root",
        type=Path,
        metavar="PATH",
        help="source asset directory (default: repository assets/)",
    )

    if not for_prepare:
        actions = parser.add_mutually_exclusive_group()

        actions.add_argument(
            "--clean",
            action="store_true",
            help="remove generated resources and metadata without exporting",
        )

        actions.add_argument(
            "--no-build",
            dest="build_compiler",
            action="store_false",
            help="use the asset compiler already built for this preset",
        )


def _source_path(source: Optional[Path]) -> Path:
    directory = source if source is not None else ROOT / "assets"
    return directory.expanduser().resolve()


def _output_paths(directory: Path) -> tuple[Path, Path]:
    return directory / "resources", directory / "asset_metadata"


def _check_output_paths(source: Path, *outputs: Path) -> None:
    for output in outputs:
        resolved = output.resolve()

        if (
            resolved == source
            or source in resolved.parents
            or resolved in source.parents
        ):
            raise RuntimeError(
                f"Asset input overlaps generated output: {output}"
            )


def export_assets(
    preset: str,
    source: Optional[Path],
    *,
    parallel: Optional[int] = None,
    build_compiler: bool = True,
) -> None:
    directory = build_dir(preset)
    source = _source_path(source)
    resources, metadata = _output_paths(directory)

    if not source.is_dir():
        raise RuntimeError(
            f"No asset directory at {source}. Pass --asset-root PATH."
        )

    _check_output_paths(source, resources, metadata)

    if build_compiler:
        build(preset, target="comet_assetc", parallel=parallel)

    executable = "comet_assetc.exe" if os.name == "nt" else "comet_assetc"
    assetc = directory / executable

    if not assetc.is_file():
        raise RuntimeError(
            f"Could not find the built asset compiler: {assetc}. "
            "Build this preset or rerun assets without --no-build."
        )

    subprocess.run(
        [
            str(assetc),
            "--force",
            "--assets",
            str(source),
            "--resources",
            str(resources),
            "--metadata",
            str(metadata),
        ],
        cwd=directory,
        check=True,
    )


def clean_assets(preset: str, source: Optional[Path]) -> None:
    directory = build_dir(preset)

    if directory.parent != ROOT / "build" or directory.resolve() != directory:
        raise RuntimeError(
            f"Refusing to clean an unexpected build path: {directory}"
        )

    if directory.exists() and not directory.is_dir():
        raise RuntimeError(f"Not a build directory: {directory}")

    outputs = _output_paths(directory)
    existing: list[Path] = []

    for output in outputs:
        if output.is_symlink() or output.resolve() != output:
            raise RuntimeError(f"Refusing to clean a linked output: {output}")

        if output.exists():
            if not output.is_dir():
                raise RuntimeError(
                    f"Refusing to clean a non-directory: {output}"
                )

            existing.append(output)

    _check_output_paths(_source_path(source), *outputs)

    if not existing:
        print(f"Comet: no generated assets to clean in {directory}")
        return

    for output in existing:
        shutil.rmtree(output)
        print(f"Comet: removed {output}")


def run_asset_command(args: argparse.Namespace) -> None:
    if args.clean:
        clean_assets(args.preset, args.asset_root)
        return

    export_assets(
        args.preset,
        args.asset_root,
        parallel=args.parallel,
        build_compiler=args.build_compiler,
    )


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    add_preset_argument(parser)
    add_parallel_argument(parser)
    add_asset_arguments(parser)
    args = parser.parse_args()

    try:
        run_asset_command(args)
    except subprocess.CalledProcessError as error:
        sys.exit(report_command_failure(error))
    except (OSError, RuntimeError) as error:
        sys.exit(f"Comet: {error}")


if __name__ == "__main__":
    main()
