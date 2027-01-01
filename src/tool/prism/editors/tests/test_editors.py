# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

"""Run with python3 -m unittest discover -s src/tool/prism/editors/tests."""

import argparse
import contextlib
import io
import json
import os
from pathlib import Path
import plistlib
import re
import sys
import tempfile
import unittest
from unittest.mock import patch


sys.path.insert(0, str(Path(__file__).resolve().parents[5] / "scripts"))
import comet_prism


class EditorTests(unittest.TestCase):
    def setUp(self):
        self.grammar = json.loads(comet_prism.GRAMMAR.read_text(encoding="utf-8"))

    def test_install_update_and_uninstall(self):
        for editor in comet_prism.EDITORS:
            with self.subTest(editor=editor), tempfile.TemporaryDirectory() as root:
                args = argparse.Namespace(
                    action=comet_prism.ACTION_INSTALL, editor=editor, directory=Path(root)
                )
                destination = comet_prism.EDITORS[editor].destination(args.directory)

                with contextlib.redirect_stdout(io.StringIO()) as output:
                    comet_prism.run_prism_command(args)
                    self.assertEqual(
                        (destination / comet_prism.MARKER).read_text(encoding="utf-8"),
                        editor,
                    )
                    comet_prism.run_prism_command(args)

                    if editor == comet_prism.EDITOR_VSCODE:
                        manifest = json.loads(
                            (destination / "package.json").read_text(encoding="utf-8")
                        )
                        contribution = manifest["contributes"]["grammars"][0]
                        grammar = destination / contribution["path"]
                        self.assertEqual(contribution["scopeName"], self.grammar["scopeName"])
                        self.assertEqual(json.loads(grammar.read_text(encoding="utf-8")), self.grammar)
                        language = manifest["contributes"]["languages"][0]
                        self.assertIn(".prism", language["extensions"])
                        self.assertTrue((destination / language["configuration"]).is_file())
                    elif editor == comet_prism.EDITOR_CLION:
                        with (destination / "info.plist").open("rb") as file:
                            self.assertEqual(
                                plistlib.load(file),
                                {"name": "prism", "uuid": comet_prism.BUNDLE_ID},
                            )
                        with (destination / "Syntaxes" / "Prism.tmLanguage").open("rb") as file:
                            self.assertEqual(
                                plistlib.load(file), dict(self.grammar, name="prism")
                            )
                        self.assertIn("add this directory", output.getvalue())
                    elif editor == comet_prism.EDITOR_VS:
                        grammar = destination / "Syntaxes" / "Prism.json"
                        self.assertEqual(json.loads(grammar.read_text(encoding="utf-8")), self.grammar)
                    else:
                        for file in ("ftdetect/prism.vim", "syntax/prism.vim"):
                            self.assertTrue((destination / file).is_file())

                    if editor != comet_prism.EDITOR_CLION:
                        self.assertIn("Restart the editor", output.getvalue())

                    args.action = comet_prism.ACTION_UNINSTALL
                    comet_prism.run_prism_command(args)
                    comet_prism.run_prism_command(args)

                    if editor == comet_prism.EDITOR_CLION:
                        self.assertIn("Remove the bundle from CLion", output.getvalue())

                self.assertFalse(destination.exists())
                self.assertTrue(Path(root).is_dir())

    def test_unmanaged_directory_is_preserved(self):
        with tempfile.TemporaryDirectory() as root:
            args = argparse.Namespace(
                action=comet_prism.ACTION_INSTALL,
                editor=comet_prism.EDITOR_VSCODE,
                directory=Path(root),
            )
            destination = comet_prism.EDITORS[args.editor].destination(args.directory)
            destination.mkdir()
            existing = destination / "user-file"
            existing.write_text("keep", encoding="utf-8")

            for action in (comet_prism.ACTION_INSTALL, comet_prism.ACTION_UNINSTALL):
                args.action = action
                with self.assertRaises(RuntimeError):
                    comet_prism.run_prism_command(args)
                self.assertEqual(existing.read_text(encoding="utf-8"), "keep")

    def test_symlink_destination_is_preserved(self):
        with tempfile.TemporaryDirectory() as root:
            args = argparse.Namespace(
                action=comet_prism.ACTION_INSTALL,
                editor=comet_prism.EDITOR_CLION,
                directory=Path(root),
            )
            target = Path(root) / "target"
            target.mkdir()
            marker = target / comet_prism.MARKER
            marker.write_text(args.editor, encoding="utf-8")
            destination = comet_prism.EDITORS[args.editor].destination(args.directory)

            try:
                destination.symlink_to(target, target_is_directory=True)
            except (OSError, NotImplementedError):
                self.skipTest("Symbolic links are unavailable")

            for action in (comet_prism.ACTION_INSTALL, comet_prism.ACTION_UNINSTALL):
                args.action = action
                with self.assertRaises(RuntimeError):
                    comet_prism.run_prism_command(args)
                self.assertTrue(destination.is_symlink())
                self.assertEqual(marker.read_text(encoding="utf-8"), args.editor)

    def test_default_directories(self):
        editors = comet_prism.EDITORS
        for platform in ("windows", "macos", "linux"):
            with self.subTest(platform=platform), tempfile.TemporaryDirectory() as root:
                home = Path(root)
                windows = platform == "windows"
                macos = platform == "macos"

                with patch.object(Path, "home", return_value=home), patch.object(
                    comet_prism, "_is_windows", return_value=windows
                ), patch.object(
                    comet_prism, "_is_macos", return_value=macos
                ), patch.dict(os.environ, {}, clear=True):
                    xdg = home / ".local" / "share"
                    local = home / "AppData" / "Local"
                    data = {
                        "windows": local,
                        "macos": home / "Library" / "Application Support",
                        "linux": xdg,
                    }[platform]
                    self.assertEqual(comet_prism._data_dir(), data)
                    self.assertEqual(
                        editors[comet_prism.EDITOR_VSCODE].destination(None),
                        home / ".vscode" / "extensions" / "m4jr0.comet-prism-0.1.0",
                    )
                    self.assertEqual(
                        editors[comet_prism.EDITOR_CLION].destination(None),
                        data / "comet" / "CometPrism.tmbundle",
                    )
                    vim_root = home / ("vimfiles" if windows else ".vim")
                    self.assertEqual(
                        editors[comet_prism.EDITOR_VIM].destination(None),
                        vim_root / "pack" / "comet" / "start" / "prism",
                    )
                    nvim_root = local / "nvim-data" if windows else xdg / "nvim"
                    self.assertEqual(
                        editors[comet_prism.EDITOR_NVIM].destination(None),
                        nvim_root / "site" / "pack" / "comet" / "start" / "prism",
                    )
                    vs = editors[comet_prism.EDITOR_VS]
                    if windows:
                        self.assertEqual(
                            vs.destination(None), home / ".vs" / "Extensions" / "CometPrism"
                        )
                    else:
                        with self.assertRaises(RuntimeError):
                            vs.destination(None)
                    self.assertEqual(vs.destination(home), home / "CometPrism")

                    with patch.dict(os.environ, {
                        comet_prism.ENV_LOCALAPPDATA: str(home / "local"),
                        comet_prism.ENV_XDG_DATA_HOME: str(home / "xdg"),
                    }):
                        expected = {
                            "windows": home / "local",
                            "macos": data,
                            "linux": home / "xdg",
                        }[platform]
                        self.assertEqual(comet_prism._data_dir(), expected)
                        nvim_root = (
                            home / "local" / "nvim-data" if windows else home / "xdg" / "nvim"
                        )
                        self.assertEqual(
                            editors[comet_prism.EDITOR_NVIM].destination(None),
                            nvim_root / "site" / "pack" / "comet" / "start" / "prism",
                        )

    def test_upgrade_existing_clion_bundle(self):
        with tempfile.TemporaryDirectory() as root:
            args = argparse.Namespace(
                action=comet_prism.ACTION_INSTALL,
                editor=comet_prism.EDITOR_CLION,
                directory=Path(root),
            )
            destination = Path(root) / "CometPrism.tmbundle"
            destination.mkdir()
            (destination / ".comet-prism").write_text("clion", encoding="utf-8")
            with (destination / "info.plist").open("wb") as file:
                plistlib.dump({"name": "Comet Prism", "uuid": "c1f4d0c8-abc6-47a8-b05d-d1bb0e07793a"}, file)

            syntaxes = destination / "Syntaxes"
            syntaxes.mkdir()
            with (syntaxes / "Prism.tmLanguage").open("wb") as file:
                plistlib.dump(self.grammar, file)

            with contextlib.redirect_stdout(io.StringIO()):
                comet_prism.run_prism_command(args)

            with (destination / "info.plist").open("rb") as file:
                self.assertEqual(
                    plistlib.load(file),
                    {"name": "prism", "uuid": "c1f4d0c8-abc6-47a8-b05d-d1bb0e07793a"},
                )

            with (syntaxes / "Prism.tmLanguage").open("rb") as file:
                self.assertEqual(plistlib.load(file), dict(self.grammar, name="prism"))

    def test_grammar_patterns(self):
        # Smoke-test the portable regular expressions, not TextMate tokenization.
        patterns = {
            rule["name"]: re.compile(rule["match"])
            for rule in self.grammar["patterns"]
            if "match" in rule and "name" in rule
        }
        for scope, samples in (
            ("keyword.declaration.prism", ("struct", "property", "constructor")),
            ("storage.type.primitive.prism", ("bool", "u64", "s16", "f32")),
            ("storage.modifier.annotation.prism", ("@positive_if", "@ required")),
            ("constant.numeric.prism", ("-0x2a", "0XFF", "-2.5e-2", ".5", "1.", "0")),
            ("constant.language.prism", ("bool_min", "u32_max", "f64_lowest", "pi")),
            ("constant.language.boolean.prism", ("true", "false")),
        ):
            for sample in samples:
                with self.subTest(scope=scope, sample=sample):
                    source = sample + "(" if sample == "constructor" else sample
                    self.assertEqual(patterns[scope].match(source).group(), sample)

        self.assertIsNone(patterns["constant.numeric.prism"].search("value123"))
        self.assertIsNone(patterns["keyword.declaration.prism"].search("property_name"))


if __name__ == "__main__":
    unittest.main()
