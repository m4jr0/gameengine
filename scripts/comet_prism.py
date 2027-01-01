#!/usr/bin/env python3
# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

"""Install or uninstall Prism syntax highlighting for an editor."""

from __future__ import annotations

import argparse
import json
import os
import plistlib
import shutil
import sys

from abc import ABC, abstractmethod
from pathlib import Path
from tempfile import TemporaryDirectory
from typing import Optional

ACTION_INSTALL = "install"
ACTION_UNINSTALL = "uninstall"

EDITOR_VSCODE = "vscode"
EDITOR_CLION = "clion"
EDITOR_VS = "vs"
EDITOR_VIM = "vim"
EDITOR_NVIM = "nvim"

OS_WINDOWS = "nt"
PLATFORM_MACOS = "darwin"

ENV_LOCALAPPDATA = "LOCALAPPDATA"
ENV_XDG_DATA_HOME = "XDG_DATA_HOME"

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "src" / "tool" / "prism" / "editors"
GRAMMAR = ASSETS / "textmate" / "prism.tmLanguage.json"
LANGUAGE_NAME = "prism"
MARKER = ".comet-prism"
BUNDLE_ID = "c1f4d0c8-abc6-47a8-b05d-d1bb0e07793a"


def _is_windows() -> bool:
    return os.name == OS_WINDOWS


def _is_macos() -> bool:
    return sys.platform == PLATFORM_MACOS


def _windows_data_dir() -> Path:
    return Path(os.environ.get(ENV_LOCALAPPDATA) or Path.home() / "AppData" / "Local")


def _macos_data_dir() -> Path:
    return Path.home() / "Library" / "Application Support"


def _xdg_data_dir() -> Path:
    return Path(os.environ.get(ENV_XDG_DATA_HOME) or Path.home() / ".local" / "share")


def _data_dir() -> Path:
    if _is_windows():
        return _windows_data_dir()

    if _is_macos():
        return _macos_data_dir()

    return _xdg_data_dir()


class Editor(ABC):
    name: str
    bundle_name: str

    @abstractmethod
    def default_directory(self) -> Path:
        pass

    @abstractmethod
    def write_bundle(self, destination: Path) -> None:
        pass

    def destination(self, directory: Optional[Path]) -> Path:
        parent = directory if directory is not None else self.default_directory()
        return parent.expanduser().absolute() / self.bundle_name

    def post_install(self) -> None:
        print("Restart the editor or reopen Prism files to apply highlighting.")

    def pre_uninstall(self) -> None:
        pass


class VSCodeEditor(Editor):
    name = EDITOR_VSCODE
    bundle_name = "m4jr0.comet-prism-0.1.0"

    def default_directory(self) -> Path:
        return Path.home() / ".vscode" / "extensions"

    def write_bundle(self, destination: Path) -> None:
        for name in ("package.json", "language-configuration.json"):
            shutil.copyfile(ASSETS / self.name / name, destination / name)

        syntaxes = destination / "syntaxes"
        syntaxes.mkdir()
        shutil.copyfile(GRAMMAR, syntaxes / GRAMMAR.name)


class CLionEditor(Editor):
    name = EDITOR_CLION
    bundle_name = "CometPrism.tmbundle"

    def default_directory(self) -> Path:
        return _data_dir() / "comet"

    def write_bundle(self, destination: Path) -> None:
        with (destination / "info.plist").open("wb") as file:
            plistlib.dump({"name": LANGUAGE_NAME, "uuid": BUNDLE_ID}, file)

        syntaxes = destination / "Syntaxes"
        syntaxes.mkdir()

        with GRAMMAR.open(encoding="utf-8") as file:
            grammar = json.load(file)

        grammar["name"] = LANGUAGE_NAME

        with (syntaxes / "Prism.tmLanguage").open("wb") as file:
            plistlib.dump(grammar, file)

    def post_install(self) -> None:
        print(
            "In CLion, add this directory under Settings | Editor | TextMate Bundles."
        )

    def pre_uninstall(self) -> None:
        print("Remove the bundle from CLion's Editor | TextMate Bundles settings.")


class VisualStudioEditor(Editor):
    name = EDITOR_VS
    bundle_name = "CometPrism"

    def default_directory(self) -> Path:
        if not _is_windows():
            raise RuntimeError(
                "Visual Studio is only supported on Windows; "
                "use --directory to export a bundle."
            )

        return Path.home() / ".vs" / "Extensions"

    def write_bundle(self, destination: Path) -> None:
        syntaxes = destination / "Syntaxes"
        syntaxes.mkdir()
        shutil.copyfile(GRAMMAR, syntaxes / "Prism.json")


class VimEditor(Editor):
    name = EDITOR_VIM
    bundle_name = LANGUAGE_NAME

    def default_directory(self) -> Path:
        root = Path.home() / ("vimfiles" if _is_windows() else ".vim")
        return root / "pack" / "comet" / "start"

    def write_bundle(self, destination: Path) -> None:
        for name in ("ftdetect", "syntax"):
            shutil.copytree(ASSETS / EDITOR_VIM / name, destination / name)


class NeovimEditor(VimEditor):
    name = EDITOR_NVIM

    def default_directory(self) -> Path:
        if _is_windows():
            root = _windows_data_dir() / "nvim-data"
        else:
            root = _xdg_data_dir() / "nvim"

        return root / "site" / "pack" / "comet" / "start"


EDITORS = {
    editor.name: editor
    for editor in (
        VSCodeEditor(),
        CLionEditor(),
        VisualStudioEditor(),
        VimEditor(),
        NeovimEditor(),
    )
}


def add_prism_arguments(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("action", choices=(ACTION_INSTALL, ACTION_UNINSTALL))
    parser.add_argument("editor", choices=EDITORS)
    parser.add_argument(
        "--directory",
        type=Path,
        metavar="PATH",
        help="override the editor's installation parent directory",
    )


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
        raise RuntimeError(f"Refusing to modify an unmanaged directory: {destination}")

    return True


def run_prism_command(args: argparse.Namespace) -> None:
    editor = EDITORS[args.editor]
    destination = editor.destination(args.directory)
    managed = _check_destination(destination, editor.name)

    if args.action == ACTION_UNINSTALL:
        editor.pre_uninstall()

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
        editor.write_bundle(bundle)
        (bundle / MARKER).write_text(editor.name, encoding="utf-8")

        if managed:
            shutil.rmtree(destination)

        bundle.rename(destination)

    print(f"Installed {destination}")

    editor.post_install()


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    add_prism_arguments(parser)

    try:
        run_prism_command(parser.parse_args())
    except (OSError, RuntimeError) as error:
        sys.exit(f"Comet: {error}")


if __name__ == "__main__":
    main()
