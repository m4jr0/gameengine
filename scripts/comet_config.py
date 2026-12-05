# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT license.

"""Create and update the sandbox configuration for a build preset."""

from pathlib import Path
import re
import shutil
from tempfile import NamedTemporaryFile

from comet_build import ROOT, build_dir


CONFIG_NAME = "comet_config.cfg"

# Default and High use the values from the checked-in config.
QUALITY_OVERRIDES = {
    "default": {},
    "high": {},
    "medium": {
        "rendering_is_sample_rate_shading": "0",
        "rendering_shadow_cascade_count": "2",
    },
    "low": {
        "rendering_window_width": "400",
        "rendering_window_height": "300",
        "rendering_anti_aliasing": "none",
        "rendering_is_sampler_anisotropy": "0",
        "rendering_is_sample_rate_shading": "0",
        "rendering_shadow_resolution": "128",
        "rendering_shadow_distance": "15.0",
        "rendering_shadow_cascade_count": "1",
        "rendering_shadow_pcf_samples": "0",
        "rendering_shadow_disable_blending": "1",
    },
}

_ASSIGNMENT = re.compile(
    r"^([ \t]*([a-z0-9_]+)[ \t]*=[ \t]*)([^#\r\n]*?)([ \t]*(?:#[^\r\n]*)?)(?=\r?$)",
    re.MULTILINE,
)


def _apply_quality(config, template, quality):
    quality_keys = {key for overrides in QUALITY_OVERRIDES.values() for key in overrides}
    settings = {match[2]: match[3] for match in _ASSIGNMENT.finditer(template)
                if match[2] in quality_keys}
    missing_defaults = quality_keys - settings.keys()
    if missing_defaults:
        raise RuntimeError(f"Missing config defaults: {', '.join(sorted(missing_defaults))}")
    settings.update(QUALITY_OVERRIDES[quality])

    updated = set()

    def replace(match):
        key = match[2]
        if key not in settings:
            return match[0]
        updated.add(key)
        return f"{match[1]}{settings[key]}{match[4]}"

    config = _ASSIGNMENT.sub(replace, config)
    missing = [f"{key} = {value}" for key, value in settings.items() if key not in updated]
    if missing:
        newline = "\r\n" if "\r\n" in config else "\n"
        if config and not config.endswith("\n"):
            config += newline
        config += newline.join(missing) + newline
    return config


def write_config(preset, quality=None):
    """Seed a missing config; update quality only if explicitly requested."""
    path = build_dir(preset) / CONFIG_NAME
    path.parent.mkdir(parents=True, exist_ok=True)
    if quality is None and (path.exists() or path.is_symlink()):
        print(f"Comet: keeping {path}")
        return
    if path.is_symlink():
        raise RuntimeError(f"Refusing to overwrite symlink: {path}")

    template = (ROOT / CONFIG_NAME).read_bytes().decode("utf-8")
    try:
        existing = path.read_bytes().decode("utf-8")
    except FileNotFoundError:
        existing = None
    except UnicodeError as error:
        raise RuntimeError(f"Expected UTF-8 config at {path}") from error

    if existing is None:
        config = _apply_quality(template, template, quality) if quality else template
        # Exclusive creation also protects a config created by another process.
        try:
            with path.open("xb") as file:
                file.write(config.encode("utf-8"))
        except FileExistsError:
            if quality is not None:
                raise
            print(f"Comet: keeping {path}")
            return
    elif quality is not None:
        config = _apply_quality(existing, template, quality)
        if config != existing:
            # Close before replacing so this also works on Windows.
            temporary = None
            try:
                with NamedTemporaryFile(dir=path.parent, delete=False) as file:
                    temporary = Path(file.name)
                    file.write(config.encode("utf-8"))
                shutil.copymode(path, temporary)
                temporary.replace(path)
            finally:
                if temporary is not None:
                    temporary.unlink(missing_ok=True)
    else:
        print(f"Comet: keeping {path}")
        return

    print(f"Comet: {quality or 'default'} config at {path}")
