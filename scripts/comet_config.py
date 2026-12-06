# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT license.

"""Create and update the sandbox configuration for a build preset."""

from pathlib import Path
import re
import shutil
from tempfile import NamedTemporaryFile

from comet_build import build_dir


CONFIG_NAME = "comet_config.cfg"

# The complete starter file. Keep its header and section comments in the output.
DEFAULT_CONFIG = r"""################################################################################
#    ___ ___  __  __ ___ _____                                                 #
#   / __/ _ \|  \/  | __|_   _|                                                #
#  | (_| (_) | |\/| | _|  | |                                                  #
#   \___\___/|_| _|_|___|_|_|_ _   _ ___    _ _____ ___ ___  _  _              #
#   / __/ _ \| \| | __|_ _/ __| | | | _ \  /_\_   _|_ _/ _ \| \| |             #
#  | (_| (_) | .` | _| | | (_ | |_| |   / / _ \| |  | | (_) | .` |             #
#   \___\___/|_|\_|_| |___\___|\___/|_|_\/_/ \_\_| |___\___/|_|\_|             #
#                                                                              #
################################################################################

# APPLICATION ##################################################################
application_name = Comet
application_major_version = 0
application_minor_version = 1
application_patch_version = 0

# CORE #########################################################################
core_ms_per_update = 16.66
core_forced_fiber_worker_count = 0
core_forced_io_worker_count = 0
core_large_fiber_count = 128
core_gigantic_fiber_count = 32
core_external_library_fiber_count = 32
core_job_counter_count = 256
core_job_queue_count = 2048
core_is_main_thread_worker_disabled = 0
core_tagged_heap_capacity = 4294967296 # 4 GiB.
core_fiber_frame_allocator_base_capacity = 4194304 # 4 MiB.
core_io_frame_allocator_base_capacity = 4194304 # 4 MiB.
core_tstring_allocator_capacity = 134217728 # 128 MiB.

# EVENT ########################################################################
event_max_queue_size = 200

# RENDERING ####################################################################
# Common
rendering_driver = opengl
rendering_window_width = 800
rendering_window_height = 600
rendering_clear_color_r = 0.5
rendering_clear_color_g = 0.5
rendering_clear_color_b = 0.5
rendering_clear_color_a = 1.0
rendering_is_vsync = 1
rendering_is_triple_buffering = 1
rendering_fps_cap = 0
rendering_anti_aliasing = msaa
rendering_is_sampler_anisotropy = 1
rendering_is_sample_rate_shading = 1

# Shadows
rendering_shadow_resolution = 256
rendering_shadow_distance = 30.0
rendering_shadow_cascade_count = 4
rendering_shadow_cascade_lambda = 0.5
rendering_shadow_bias_constant = 0.00001
rendering_shadow_bias_slope = 0.00010
rendering_shadow_caster_extrusion_factor = 4.0
rendering_shadow_receiver_pad_xy = 2.0
rendering_shadow_receiver_pad_z = 5.0
rendering_shadow_cascade_blend_ratio = 0.10
rendering_shadow_pcf_radius = 1.0
rendering_shadow_pcf_samples = 4
rendering_shadow_debug_cascades = 0
rendering_shadow_debug_single_cascade = -1
rendering_shadow_disable_blending = 0

# OpenGL
rendering_opengl_major_version = 4
rendering_opengl_minor_version = 6

# Vulkan
rendering_vulkan_variant_version = 0
rendering_vulkan_major_version = 1
rendering_vulkan_minor_version = 3
rendering_vulkan_patch_version = 0
rendering_vulkan_max_frames_in_flight = 2

# RESOURCE #####################################################################
resource_root_path = resources""".replace("\n", "\r\n")

# Default and High use the built-in settings.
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


def _apply_quality(config, quality):
    quality_keys = {key for overrides in QUALITY_OVERRIDES.values() for key in overrides}
    settings = {match[2]: match[3] for match in _ASSIGNMENT.finditer(DEFAULT_CONFIG)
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

    try:
        existing = path.read_bytes().decode("utf-8")
    except FileNotFoundError:
        existing = None
    except UnicodeError as error:
        raise RuntimeError(f"Expected UTF-8 config at {path}") from error

    if existing is None:
        config = _apply_quality(DEFAULT_CONFIG, quality) if quality else DEFAULT_CONFIG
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
        config = _apply_quality(existing, quality)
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
