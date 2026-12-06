# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT license.

"""Run with python -m unittest discover -s scripts/tests."""

from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]


class CometConfigTests(unittest.TestCase):
    def setUp(self):
        workspace = tempfile.TemporaryDirectory()
        self.addCleanup(workspace.cleanup)
        self.root = Path(workspace.name)
        shutil.copyfile(ROOT / "CMakePresets.json", self.root / "CMakePresets.json")
        shutil.copytree(ROOT / "scripts", self.root / "scripts",
                        ignore=shutil.ignore_patterns("__pycache__", "tests"))
        self.preset = "windows-release" if sys.platform == "win32" else "linux-release"
        self.output = self.root / "build" / self.preset / "comet_config.cfg"

    def config(self, *args):
        return subprocess.run(
            [sys.executable, str(self.root / "scripts" / "comet.py"), "config",
             "--preset", self.preset, *args],
            cwd=self.root, check=True, capture_output=True, text=True,
        )

    def test_seed_default_then_keep_local_edits(self):
        self.config()
        config = self.output.read_text(encoding="utf-8")
        self.assertTrue(config.startswith("#" * 80 + "\n"))
        self.assertIn("___ ___  __  __ ___ _____", config.splitlines()[1])
        self.assertIn("rendering_anti_aliasing = msaa\n", config)
        self.assertIn("resource_root_path = resources", config)
        self.assertFalse((self.root / "comet_config.cfg").exists())
        self.output.write_bytes(b"rendering_driver = vulkan\r\n# My local settings\r\n")
        before = self.output.stat().st_mtime_ns
        self.config()
        self.assertEqual(self.output.read_bytes(),
                         b"rendering_driver = vulkan\r\n# My local settings\r\n")
        self.assertEqual(self.output.stat().st_mtime_ns, before)

    def test_all_quality_levels(self):
        self.config()
        original = self.output.read_bytes()
        for quality in ("default", "high"):
            with self.subTest(quality=quality):
                self.config("--quality", quality)
                self.assertEqual(self.output.read_bytes(), original)
        self.config("--quality", "medium")
        medium = self.output.read_text(encoding="utf-8")
        self.assertIn("rendering_anti_aliasing = msaa\n", medium)
        self.assertIn("rendering_is_sample_rate_shading = 0\n", medium)
        self.assertIn("rendering_shadow_cascade_count = 2\n", medium)
        self.config("--quality", "low")
        low = self.output.read_text(encoding="utf-8")
        self.assertIn("rendering_anti_aliasing = none\n", low)
        self.assertIn("rendering_window_width = 400\n", low)
        self.assertIn("rendering_shadow_cascade_count = 1\n", low)
        self.assertIn("rendering_shadow_pcf_samples = 0\n", low)
        self.config("--quality", "high")
        self.assertEqual(self.output.read_bytes(), original)

    def test_quality_keeps_unrelated_settings_and_fills_missing_keys(self):
        self.output.parent.mkdir(parents=True)
        self.output.write_bytes(
            b"rendering_driver = vulkan\r\n"
            b"  rendering_anti_aliasing  =  msaa  # keep this note\r\n"
            b"core_forced_fiber_worker_count = 2\r\n"
            b"resource_root_path = custom-assets"
        )
        self.config("--quality", "low")
        updated = self.output.read_bytes()
        self.assertIn(b"rendering_driver = vulkan\r\n", updated)
        self.assertIn(b"  rendering_anti_aliasing  =  none  # keep this note\r\n", updated)
        self.assertIn(b"core_forced_fiber_worker_count = 2\r\n", updated)
        self.assertIn(b"resource_root_path = custom-assets\r\n", updated)
        self.assertIn(b"rendering_shadow_resolution = 128\r\n", updated)
        before = self.output.stat().st_mtime_ns
        self.config("--quality", "low")
        self.assertEqual(self.output.stat().st_mtime_ns, before)
