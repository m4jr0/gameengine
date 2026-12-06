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
    def setUp(self) -> None:
        workspace = tempfile.TemporaryDirectory()
        self.addCleanup(workspace.cleanup)
        self.root = Path(workspace.name)
        shutil.copyfile(ROOT / "CMakePresets.json", self.root / "CMakePresets.json")
        shutil.copytree(ROOT / "scripts", self.root / "scripts",
                        ignore=shutil.ignore_patterns("__pycache__", "tests"))
        self.preset = "windows-release" if sys.platform == "win32" else "linux-release"
        self.output = self.root / "build" / self.preset / "comet_config.cfg"

    def config(self, *args: str, check: bool = True) -> subprocess.CompletedProcess:
        return subprocess.run(
            [sys.executable, str(self.root / "scripts" / "comet.py"), "config",
             "--preset", self.preset, *args],
            cwd=self.root, check=check, capture_output=True, text=True,
        )

    def test_seed_default_then_keep_local_edits(self) -> None:
        self.config()
        config = self.output.read_text(encoding="utf-8")
        self.assertTrue(config.startswith("#" * 80 + "\n"))
        self.assertIn("___ ___  __  __ ___ _____", config.splitlines()[1])
        self.assertIn("rendering_anti_aliasing = none\n", config)
        self.assertIn("rendering_driver = vulkan\n", config)
        self.assertIn("rendering_window_width = 1920\n", config)
        self.assertIn("rendering_window_height = 1080\n", config)
        self.assertIn("rendering_shadow_resolution = 2048\n", config)
        self.assertIn("core_job_counter_count = 2048\n", config)
        self.assertIn("core_job_queue_count = 256\n", config)
        self.assertIn("rendering_vulkan_minor_version = 2\n", config)
        sections = [line.lstrip("# ").split()[0] for line in config.splitlines()[11:]
                    if line.startswith("# ")]
        self.assertEqual(sections, ["APPLICATION", "CORE", "EVENT", "RENDERING",
                                    "Common", "Shadows", "OpenGL", "Vulkan", "RESOURCE"])
        self.assertIn("resource_root_path = resources", config)
        self.assertFalse((self.root / "comet_config.cfg").exists())
        self.output.write_bytes(b"rendering_driver = vulkan\r\n# My local settings\r\n")
        before = self.output.stat().st_mtime_ns
        self.config()
        self.assertEqual(self.output.read_bytes(),
                         b"rendering_driver = vulkan\r\n# My local settings\r\n")
        self.assertEqual(self.output.stat().st_mtime_ns, before)

    def test_all_quality_levels(self) -> None:
        self.config("--quality", "HIGH")
        high = self.output.read_bytes()
        self.assertIn(b"rendering_anti_aliasing = msaa\r\n", high)
        self.assertIn(b"rendering_window_width = 1920\r\n", high)
        self.assertIn(b"rendering_window_height = 1080\r\n", high)
        self.assertIn(b"rendering_is_sample_rate_shading = 1\r\n", high)
        self.config("--quality", "medium")
        medium = self.output.read_text(encoding="utf-8")
        self.assertIn("rendering_anti_aliasing = none\n", medium)
        self.assertIn("rendering_window_width = 1280\n", medium)
        self.assertIn("rendering_window_height = 720\n", medium)
        self.assertIn("rendering_shadow_resolution = 512\n", medium)
        self.assertIn("rendering_is_sample_rate_shading = 0\n", medium)
        self.assertIn("rendering_shadow_cascade_count = 2\n", medium)
        self.config("--quality", "low")
        low = self.output.read_text(encoding="utf-8")
        self.assertIn("rendering_anti_aliasing = none\n", low)
        self.assertIn("rendering_window_width = 800\n", low)
        self.assertIn("rendering_window_height = 600\n", low)
        self.assertIn("rendering_shadow_cascade_count = 1\n", low)
        self.assertIn("rendering_shadow_pcf_samples = 0\n", low)
        self.config("--quality", "high")
        self.assertEqual(self.output.read_bytes(), high)

    def test_quality_keeps_unrelated_settings_and_fills_missing_keys(self) -> None:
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


    def test_explicit_overrides_win_and_custom_output_is_isolated(self) -> None:
        custom = self.root / "custom config"
        self.config("--output-dir", str(custom), "--quality", "low",
                    "--set", "rendering_window_width=640",
                    "--set", "rendering_window_width=720",
                    "--set", "rendering_is_vsync=false",
                    "--set", "rendering_driver=opengl")
        config = custom / self.output.name
        self.assertFalse(self.output.exists())
        original = config.read_bytes()
        self.assertIn(b"rendering_window_width = 720\r\n", original)
        self.assertIn(b"rendering_is_vsync = 0\r\n", original)
        self.assertIn(b"rendering_driver = opengl\r\n", original)
        self.config("--output-dir", str(custom), "--set", "rendering_window_height=480")
        self.assertEqual(config.read_bytes(), original.replace(
            b"rendering_window_height = 600", b"rendering_window_height = 480"))

    def test_invalid_overrides_do_not_touch_existing_config(self) -> None:
        self.config()
        original = self.output.read_bytes()
        for arg in ("typo=1", "rendering_window_width=65536",
                    "rendering_shadow_cascade_count=-1", "rendering_shadow_debug_single_cascade=128",
                    "rendering_shadow_bias_constant=1e39", "core_ms_per_update=nan",
                    "rendering_is_vsync=2", "application_name=x # comment", "missing-equals"):
            with self.subTest(arg=arg):
                result = self.config("--set", "rendering_window_width=640", "--set", arg,
                                     check=False)
                self.assertEqual(result.returncode, 2)
                self.assertIn("error:", result.stderr)
                self.assertEqual(self.output.read_bytes(), original)
