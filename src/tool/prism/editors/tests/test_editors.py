# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

"""Run with python3 -m unittest discover -s src/tool/prism/editors/tests."""

import argparse
import contextlib
import io
import json
from pathlib import Path
import plistlib
import re
import sys
import tempfile
import unittest


sys.path.insert(0, str(Path(__file__).resolve().parents[5] / "scripts"))
import comet_prism


class EditorTests(unittest.TestCase):
    def setUp(self):
        self.grammar = json.loads(comet_prism.GRAMMAR.read_text(encoding="utf-8"))

    def test_install_update_and_uninstall(self):
        for editor in comet_prism.EDITORS:
            with self.subTest(editor=editor), tempfile.TemporaryDirectory() as root:
                args = argparse.Namespace(
                    action="install", editor=editor, directory=Path(root)
                )
                destination = comet_prism._destination(editor, args.directory)

                with contextlib.redirect_stdout(io.StringIO()):
                    comet_prism.run_prism_command(args)
                    comet_prism.run_prism_command(args)

                    if editor == "vscode":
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
                    elif editor == "clion":
                        self.assertTrue((destination / "info.plist").is_file())
                        with (destination / "Syntaxes" / "Prism.tmLanguage").open("rb") as file:
                            self.assertEqual(plistlib.load(file), self.grammar)
                    elif editor == "vs":
                        grammar = destination / "Syntaxes" / "Prism.json"
                        self.assertEqual(json.loads(grammar.read_text(encoding="utf-8")), self.grammar)
                    else:
                        for file in ("ftdetect/prism.vim", "syntax/prism.vim"):
                            self.assertTrue((destination / file).is_file())

                    args.action = "uninstall"
                    comet_prism.run_prism_command(args)
                    comet_prism.run_prism_command(args)

                self.assertFalse(destination.exists())
                self.assertTrue(Path(root).is_dir())

    def test_unmanaged_directory_is_preserved(self):
        with tempfile.TemporaryDirectory() as root:
            args = argparse.Namespace(
                action="install", editor="vscode", directory=Path(root)
            )
            destination = comet_prism._destination(args.editor, args.directory)
            destination.mkdir()
            existing = destination / "user-file"
            existing.write_text("keep", encoding="utf-8")

            for action in ("install", "uninstall"):
                args.action = action
                with self.assertRaises(RuntimeError):
                    comet_prism.run_prism_command(args)
                self.assertEqual(existing.read_text(encoding="utf-8"), "keep")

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
