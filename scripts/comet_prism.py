#!/usr/bin/env python3
# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

"""Install or uninstall Prism syntax highlighting for an editor."""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import plistlib
import shutil
import sys
from tempfile import TemporaryDirectory
from typing import Optional


EDITORS = ("vscode", "clion", "vs", "vim", "nvim")
ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "src" / "tool" / "prism" / "editors"
GRAMMAR = ASSETS / "textmate" / "prism.tmLanguage.json"
MARKER = ".comet-prism"
BUNDLE_ID = "c1f4d0c8-abc6-47a8-b05d-d1bb0e07793a"


def add_prism_arguments(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("action", choices=("install", "uninstall"))
    parser.add_argument("editor", choices=EDITORS)
    parser.add_argument(
        "--directory",
        type=Path,
        metavar="PATH",
        help="override the editor's installation parent directory",
    )


def _data_dir() -> Path:
    if os.name == "nt":
        return Path(
            os.environ.get("LOCALAPPDATA") or Path.home() / "AppData" / "Local"
        )
    if sys.platform == "darwin":
        return Path.home() / "Library" / "Application Support"
    return Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local" / "share")


def _default_directory(editor: str) -> Path:
    home = Path.home()

    if editor == "vscode":
        return home / ".vscode" / "extensions"
    if editor == "clion":
        return _data_dir() / "comet"
    if editor == "vs":
        if os.name != "nt":
            raise RuntimeError(
                "Visual Studio is only supported on Windows; "
                "use --directory to export a bundle."
            )
        return home / ".vs" / "Extensions"
    if editor == "vim":
        root = home / ("vimfiles" if os.name == "nt" else ".vim")
        return root / "pack" / "comet" / "start"
    if editor == "nvim":
        if os.name == "nt":
            root = _data_dir() / "nvim-data"
        else:
            root = Path(os.environ.get("XDG_DATA_HOME") or home / ".local" / "share")
            root /= "nvim"
        return root / "site" / "pack" / "comet" / "start"

    raise ValueError(f"Unknown editor: {editor}")


def _destination(editor: str, directory: Optional[Path]) -> Path:
    parent = directory if directory is not None else _default_directory(editor)
    names = {
        "vscode": "m4jr0.comet-prism-0.1.0",
        "clion": "CometPrism.tmbundle",
        "vs": "CometPrism",
        "vim": "prism",
        "nvim": "prism",
    }
    return parent.expanduser().absolute() / names[editor]


def _check_destination(destination: Path, editor: str) -> bool:
    if destination.is_symlink():
        raise RuntimeError(f"Refusing to modify a symbolic link: {destination}")
    if not destination.exists():
        return False

    marker = destination / MARKER
    if (
        not marker.is_file()
        or marker.is_symlink()
        or marker.read_text(encoding="utf-8") != editor
    ):
        raise RuntimeError(
            f"Refusing to modify an unmanaged directory: {destination}"
        )

    return True


def _write_bundle(destination: Path, editor: str) -> None:
    if editor == "vscode":
        for name in ("package.json", "language-configuration.json"):
            shutil.copyfile(ASSETS / "vscode" / name, destination / name)
        syntaxes = destination / "syntaxes"
        syntaxes.mkdir()
        shutil.copyfile(GRAMMAR, syntaxes / GRAMMAR.name)
    elif editor == "clion":
        # Traditional TextMate bundle layout, generated from the shared JSON grammar.
        with (destination / "info.plist").open("wb") as file:
            plistlib.dump({"name": "Comet Prism", "uuid": BUNDLE_ID}, file)

        syntaxes = destination / "Syntaxes"
        syntaxes.mkdir()
        with GRAMMAR.open(encoding="utf-8") as file:
            grammar = json.load(file)
        with (syntaxes / "Prism.tmLanguage").open("wb") as file:
            plistlib.dump(grammar, file)
    elif editor == "vs":
        syntaxes = destination / "Syntaxes"
        syntaxes.mkdir()
        shutil.copyfile(GRAMMAR, syntaxes / "Prism.json")
    else:
        for name in ("ftdetect", "syntax"):
            shutil.copytree(ASSETS / "vim" / name, destination / name)

    (destination / MARKER).write_text(editor, encoding="utf-8")


def run_prism_command(args: argparse.Namespace) -> None:
    destination = _destination(args.editor, args.directory)
    managed = _check_destination(destination, args.editor)

    if args.action == "uninstall":
        if args.editor == "clion":
            print("Remove the bundle from CLion's Editor | TextMate Bundles settings.")
        if managed:
            shutil.rmtree(destination)
            print(f"Removed {destination}")
        else:
            print(f"Not installed: {destination}")
        return

    destination.parent.mkdir(parents=True, exist_ok=True)
    # Prepare the complete bundle before replacing an older managed installation.
    with TemporaryDirectory(dir=destination.parent) as temporary:
        bundle = Path(temporary) / "bundle"
        bundle.mkdir()
        _write_bundle(bundle, args.editor)

        if managed:
            shutil.rmtree(destination)
        bundle.rename(destination)

    print(f"Installed {destination}")
    if args.editor == "clion":
        print(
            "In CLion, add this directory under Settings | Editor | TextMate Bundles."
        )
    else:
        print("Restart the editor or reopen Prism files to apply highlighting.")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    add_prism_arguments(parser)

    try:
        run_prism_command(parser.parse_args())
    except (OSError, RuntimeError) as error:
        sys.exit(f"Comet: {error}")


if __name__ == "__main__":
    main()
