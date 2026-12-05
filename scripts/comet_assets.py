# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT license.

"""Compile source assets into the selected build's binary resources."""

import os
import subprocess

from comet_build import ROOT, build, build_dir


def export_assets(preset, source, *, parallel=None, build_compiler=True):
    directory = build_dir(preset)
    source = source.expanduser().resolve() if source is not None else ROOT / "assets"
    if not source.is_dir():
        raise RuntimeError(f"No asset directory at {source}. Pass --asset-root PATH.")

    resources = directory / "resources"
    metadata = directory / "asset_metadata"
    for output in (resources, metadata):
        resolved = output.resolve()
        if resolved == source or source in resolved.parents or resolved in source.parents:
            raise RuntimeError(f"Asset input overlaps generated output: {output}")

    if build_compiler:
        build(preset, target="comet_assetc", parallel=parallel)

    assetc = directory / ("comet_assetc.exe" if os.name == "nt" else "comet_assetc")
    if not assetc.is_file():
        raise RuntimeError(f"Could not find the built asset compiler: {assetc}")

    # Force regeneration so that sidecars (such as a model's .bin) are included.
    subprocess.run(
        [str(assetc), "--force", "--assets", str(source),
         "--resources", str(resources), "--metadata", str(metadata)],
        cwd=directory,
        check=True,
    )
