# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT license.

"""Compile source assets into the selected build's binary resources."""

from __future__ import annotations

import argparse
import os
from pathlib import Path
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
    parser: argparse.ArgumentParser, *, allow_no_build: bool = True
) -> None:
    parser.add_argument(
        "--asset-root",
        type=Path,
        metavar="PATH",
        help="source asset directory (default: repository assets/)",
    )

    if allow_no_build:
        parser.add_argument(
            "--no-build",
            dest="build_compiler",
            action="store_false",
            help="use the asset compiler already built for this preset",
        )


def _resolve_source(source: Optional[Path]) -> Path:
    directory = source if source is not None else ROOT / "assets"
    directory = directory.expanduser().resolve()

    if not directory.is_dir():
        raise RuntimeError(
            f"No asset directory at {directory}. Pass --asset-root PATH."
        )

    return directory


def _check_output_paths(source: Path, *outputs: Path) -> None:
    for output in outputs:
        resolved = output.resolve()

        if (
            resolved == source
            or source in resolved.parents
            or resolved in source.parents
        ):
            raise RuntimeError(f"Asset input overlaps generated output: {output}")


def export_assets(
    preset: str,
    source: Optional[Path],
    *,
    parallel: Optional[int] = None,
    build_compiler: bool = True,
) -> None:
    directory = build_dir(preset)
    source = _resolve_source(source)
    resources = directory / "resources"
    metadata = directory / "asset_metadata"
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


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    add_preset_argument(parser)
    add_parallel_argument(parser)
    add_asset_arguments(parser)
    args = parser.parse_args()

    try:
        export_assets(
            args.preset,
            args.asset_root,
            parallel=args.parallel,
            build_compiler=args.build_compiler,
        )
    except subprocess.CalledProcessError as error:
        sys.exit(report_command_failure(error))
    except (OSError, RuntimeError) as error:
        sys.exit(f"Comet: {error}")


if __name__ == "__main__":
    main()
