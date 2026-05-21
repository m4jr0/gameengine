#!/usr/bin/env python3
# Copyright 2026 m4jr0. All Rights Reserved.
# Use of this source code is governed by the MIT
# license that can be found in the LICENSE file.

"""Generate and update the sandbox configuration from its typed blueprint."""

from __future__ import annotations

import argparse
from dataclasses import dataclass
from enum import Enum, auto, unique
import math
from pathlib import Path
import re
import shutil
import struct
import sys
from tempfile import NamedTemporaryFile
from typing import Optional, Union


CONFIG_NAME = "comet_config.cfg"
HEADER = r"""################################################################################
#    ___ ___  __  __ ___ _____                                                 #
#   / __/ _ \|  \/  | __|_   _|                                                #
#  | (_| (_) | |\/| | _|  | |                                                  #
#   \___\___/|_| _|_|___|_|_|_ _   _ ___    _ _____ ___ ___  _  _              #
#   / __/ _ \| \| | __|_ _/ __| | | | _ \  /_\_   _|_ _/ _ \| \| |             #
#  | (_| (_) | .` | _| | | (_ | |_| |   / / _ \| |  | | (_) | .` |             #
#   \___\___/|_|\_|_| |___\___|\___/|_|_\/_/ \_\_| |___\___/|_|\_|             #
#                                                                              #
################################################################################"""

Value = Union[bool, int, float, str]


class ValueType(Enum):
    BOOL = auto()
    U8 = auto()
    U16 = auto()
    U32 = auto()
    U64 = auto()
    S8 = auto()
    F32 = auto()
    F64 = auto()
    STR = auto()


@dataclass(frozen=True, eq=False)
class Property:
    kind: ValueType
    default: Value
    comment: str = ""


@unique
class Setting(Enum):
    # fmt: off
    APPLICATION_NAME = Property(ValueType.STR, "Application")
    APPLICATION_MAJOR_VERSION = Property(ValueType.U16, 0)
    APPLICATION_MINOR_VERSION = Property(ValueType.U16, 1)
    APPLICATION_PATCH_VERSION = Property(ValueType.U16, 0)
    CORE_MS_PER_UPDATE = Property(ValueType.F64, 16.66)
    CORE_FORCED_FIBER_WORKER_COUNT = Property(ValueType.U8, 0)
    CORE_FORCED_IO_WORKER_COUNT = Property(ValueType.U8, 0)
    CORE_LARGE_FIBER_COUNT = Property(ValueType.U16, 128)
    CORE_GIGANTIC_FIBER_COUNT = Property(ValueType.U16, 32)
    CORE_EXTERNAL_LIBRARY_FIBER_COUNT = Property(ValueType.U16, 32)
    CORE_JOB_COUNTER_COUNT = Property(ValueType.U16, 2048)
    CORE_JOB_QUEUE_COUNT = Property(ValueType.U16, 256)
    CORE_IS_MAIN_THREAD_WORKER_DISABLED = Property(ValueType.BOOL, False)
    CORE_TAGGED_HEAP_CAPACITY = Property(ValueType.U64, 4_294_967_296, "4 GiB.")
    CORE_FIBER_FRAME_ALLOCATOR_BASE_CAPACITY = Property(ValueType.U32, 4_194_304, "4 MiB.")
    CORE_IO_FRAME_ALLOCATOR_BASE_CAPACITY = Property(ValueType.U32, 4_194_304, "4 MiB.")
    CORE_TSTRING_ALLOCATOR_CAPACITY = Property(ValueType.U32, 134_217_728, "128 MiB.")
    EVENT_MAX_QUEUE_SIZE = Property(ValueType.U16, 200)
    RENDERING_DRIVER = Property(ValueType.STR, "vulkan")
    RENDERING_WINDOW_WIDTH = Property(ValueType.U16, 1920)
    RENDERING_WINDOW_HEIGHT = Property(ValueType.U16, 1080)
    RENDERING_CLEAR_COLOR_R = Property(ValueType.F32, 0.5)
    RENDERING_CLEAR_COLOR_G = Property(ValueType.F32, 0.5)
    RENDERING_CLEAR_COLOR_B = Property(ValueType.F32, 0.5)
    RENDERING_CLEAR_COLOR_A = Property(ValueType.F32, 1.0)
    RENDERING_IS_VSYNC = Property(ValueType.BOOL, True)
    RENDERING_IS_TRIPLE_BUFFERING = Property(ValueType.BOOL, True)
    RENDERING_FPS_CAP = Property(ValueType.U16, 0)
    RENDERING_ANTI_ALIASING = Property(ValueType.STR, "none")
    RENDERING_IS_SAMPLER_ANISOTROPY = Property(ValueType.BOOL, True)
    RENDERING_IS_SAMPLE_RATE_SHADING = Property(ValueType.BOOL, True)
    RENDERING_SHADOW_RESOLUTION = Property(ValueType.U16, 2048)
    RENDERING_SHADOW_DISTANCE = Property(ValueType.F32, 30.0)
    RENDERING_SHADOW_CASCADE_COUNT = Property(ValueType.U8, 4)
    RENDERING_SHADOW_CASCADE_LAMBDA = Property(ValueType.F32, 0.5)
    RENDERING_SHADOW_BIAS_CONSTANT = Property(ValueType.F32, 0.0005)
    RENDERING_SHADOW_BIAS_SLOPE = Property(ValueType.F32, 0.005)
    RENDERING_SHADOW_CASTER_EXTRUSION_FACTOR = Property(ValueType.F32, 4.0)
    RENDERING_SHADOW_RECEIVER_PAD_XY = Property(ValueType.F32, 2.0)
    RENDERING_SHADOW_RECEIVER_PAD_Z = Property(ValueType.F32, 5.0)
    RENDERING_SHADOW_CASCADE_BLEND_RATIO = Property(ValueType.F32, 0.10)
    RENDERING_SHADOW_PCF_RADIUS = Property(ValueType.F32, 1.0)
    RENDERING_SHADOW_PCF_SAMPLES = Property(ValueType.U8, 4)
    RENDERING_SHADOW_DEBUG_CASCADES = Property(ValueType.BOOL, False)
    RENDERING_SHADOW_DEBUG_SINGLE_CASCADE = Property(ValueType.S8, -1)
    RENDERING_SHADOW_DISABLE_BLENDING = Property(ValueType.BOOL, False)
    RENDERING_OPENGL_MAJOR_VERSION = Property(ValueType.U16, 4)
    RENDERING_OPENGL_MINOR_VERSION = Property(ValueType.U16, 6)
    RENDERING_VULKAN_VARIANT_VERSION = Property(ValueType.U16, 0)
    RENDERING_VULKAN_MAJOR_VERSION = Property(ValueType.U16, 1)
    RENDERING_VULKAN_MINOR_VERSION = Property(ValueType.U16, 2)
    RENDERING_VULKAN_PATCH_VERSION = Property(ValueType.U16, 0)
    RENDERING_VULKAN_MAX_FRAMES_IN_FLIGHT = Property(ValueType.U16, 2)
    RESOURCE_ROOT_PATH = Property(ValueType.STR, "resources")
    # fmt: on

    @property
    def key(self) -> str:
        return self.name.lower()

    @property
    def spec(self) -> Property:
        return self.value


@dataclass(frozen=True)
class Section:
    title: str
    settings: tuple[Setting, ...] = ()
    major: bool = False
    subsections: tuple[Section, ...] = ()


SECTIONS = (
    # fmt: off
    Section("APPLICATION", (
        Setting.APPLICATION_NAME,
        Setting.APPLICATION_MAJOR_VERSION,
        Setting.APPLICATION_MINOR_VERSION,
        Setting.APPLICATION_PATCH_VERSION,
    ), major=True),
    Section("CORE", (
        Setting.CORE_MS_PER_UPDATE,
        Setting.CORE_FORCED_FIBER_WORKER_COUNT,
        Setting.CORE_FORCED_IO_WORKER_COUNT,
        Setting.CORE_LARGE_FIBER_COUNT,
        Setting.CORE_GIGANTIC_FIBER_COUNT,
        Setting.CORE_EXTERNAL_LIBRARY_FIBER_COUNT,
        Setting.CORE_JOB_COUNTER_COUNT,
        Setting.CORE_JOB_QUEUE_COUNT,
        Setting.CORE_IS_MAIN_THREAD_WORKER_DISABLED,
        Setting.CORE_TAGGED_HEAP_CAPACITY,
        Setting.CORE_FIBER_FRAME_ALLOCATOR_BASE_CAPACITY,
        Setting.CORE_IO_FRAME_ALLOCATOR_BASE_CAPACITY,
        Setting.CORE_TSTRING_ALLOCATOR_CAPACITY,
    ), major=True),
    Section("EVENT", (
        Setting.EVENT_MAX_QUEUE_SIZE,
    ), major=True),
    Section("RENDERING", major=True, subsections=(
        Section("Common", (
            Setting.RENDERING_DRIVER,
            Setting.RENDERING_WINDOW_WIDTH,
            Setting.RENDERING_WINDOW_HEIGHT,
            Setting.RENDERING_CLEAR_COLOR_R,
            Setting.RENDERING_CLEAR_COLOR_G,
            Setting.RENDERING_CLEAR_COLOR_B,
            Setting.RENDERING_CLEAR_COLOR_A,
            Setting.RENDERING_IS_VSYNC,
            Setting.RENDERING_IS_TRIPLE_BUFFERING,
            Setting.RENDERING_FPS_CAP,
            Setting.RENDERING_ANTI_ALIASING,
            Setting.RENDERING_IS_SAMPLER_ANISOTROPY,
            Setting.RENDERING_IS_SAMPLE_RATE_SHADING,
        )),
        Section("Shadows", (
            Setting.RENDERING_SHADOW_RESOLUTION,
            Setting.RENDERING_SHADOW_DISTANCE,
            Setting.RENDERING_SHADOW_CASCADE_COUNT,
            Setting.RENDERING_SHADOW_CASCADE_LAMBDA,
            Setting.RENDERING_SHADOW_BIAS_CONSTANT,
            Setting.RENDERING_SHADOW_BIAS_SLOPE,
            Setting.RENDERING_SHADOW_CASTER_EXTRUSION_FACTOR,
            Setting.RENDERING_SHADOW_RECEIVER_PAD_XY,
            Setting.RENDERING_SHADOW_RECEIVER_PAD_Z,
            Setting.RENDERING_SHADOW_CASCADE_BLEND_RATIO,
            Setting.RENDERING_SHADOW_PCF_RADIUS,
            Setting.RENDERING_SHADOW_PCF_SAMPLES,
            Setting.RENDERING_SHADOW_DEBUG_CASCADES,
            Setting.RENDERING_SHADOW_DEBUG_SINGLE_CASCADE,
            Setting.RENDERING_SHADOW_DISABLE_BLENDING,
        )),
        Section("OpenGL", (
            Setting.RENDERING_OPENGL_MAJOR_VERSION,
            Setting.RENDERING_OPENGL_MINOR_VERSION,
        )),
        Section("Vulkan", (
            Setting.RENDERING_VULKAN_VARIANT_VERSION,
            Setting.RENDERING_VULKAN_MAJOR_VERSION,
            Setting.RENDERING_VULKAN_MINOR_VERSION,
            Setting.RENDERING_VULKAN_PATCH_VERSION,
            Setting.RENDERING_VULKAN_MAX_FRAMES_IN_FLIGHT,
        )),
    )),
    Section("RESOURCE", (
        Setting.RESOURCE_ROOT_PATH,
    ), major=True),
    # fmt: on
)


class Quality(Enum):
    HIGH = auto()
    MEDIUM = auto()
    LOW = auto()


QUALITY_OVERRIDES: dict[Quality, dict[Setting, Value]] = {
    # fmt: off
    Quality.HIGH: {
        Setting.RENDERING_ANTI_ALIASING: "msaa",
    },
    Quality.MEDIUM: {
        Setting.RENDERING_WINDOW_WIDTH: 1280,
        Setting.RENDERING_WINDOW_HEIGHT: 720,
        Setting.RENDERING_IS_SAMPLE_RATE_SHADING: False,
        Setting.RENDERING_SHADOW_RESOLUTION: 512,
        Setting.RENDERING_SHADOW_CASCADE_COUNT: 2,
    },
    Quality.LOW: {
        Setting.RENDERING_WINDOW_WIDTH: 800,
        Setting.RENDERING_WINDOW_HEIGHT: 600,
        Setting.RENDERING_IS_SAMPLER_ANISOTROPY: False,
        Setting.RENDERING_IS_SAMPLE_RATE_SHADING: False,
        Setting.RENDERING_SHADOW_RESOLUTION: 128,
        Setting.RENDERING_SHADOW_DISTANCE: 15.0,
        Setting.RENDERING_SHADOW_CASCADE_COUNT: 1,
        Setting.RENDERING_SHADOW_PCF_SAMPLES: 0,
        Setting.RENDERING_SHADOW_DISABLE_BLENDING: True,
    },
    # fmt: on
}

_INTEGER_LAYOUT = {
    # fmt: off
    ValueType.U8: (8, False),
    ValueType.U16: (16, False),
    ValueType.U32: (32, False),
    ValueType.U64: (64, False),
    ValueType.S8: (8, True),
    # fmt: on
}
_KEYS: dict[str, Setting] = {
    setting.key: setting for setting in Setting.__members__.values()
}

_ASSIGNMENT_LINE = re.compile(
    r"^(?P<prefix>[ \t]*(?P<key>[a-z0-9_]+)[ \t]*=[ \t]*)"
    r"[^#\r\n]*?(?P<suffix>[ \t]*(?:#[^\r\n]*)?)(?=\r?$)",
    re.MULTILINE,
)

_DECIMAL = re.compile(r"[+-]?[0-9]+")
_FLOAT = re.compile(
    r"[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?"
)


def _parse_bool(raw: str) -> bool:
    value = raw.lower()

    if value not in ("0", "1", "false", "true"):
        raise ValueError("expected true, false, 1, or 0")

    return value in ("1", "true")


def _parse_integer(kind: ValueType, raw: str) -> int:
    if _DECIMAL.fullmatch(raw) is None:
        raise ValueError("expected a decimal integer")

    bits, signed = _INTEGER_LAYOUT[kind]
    lower = -(1 << (bits - 1)) if signed else 0
    upper = (1 << (bits - int(signed))) - 1
    value = int(raw)

    if not lower <= value <= upper:
        raise ValueError(f"expected a value from {lower} to {upper}")

    return value


def _parse_float(kind: ValueType, raw: str) -> float:
    if _FLOAT.fullmatch(raw) is None:
        raise ValueError("expected a finite number")

    value = float(raw)

    if not math.isfinite(value):
        raise ValueError("expected a finite number")

    if kind is ValueType.F32:
        try:
            struct.pack("!f", value)
        except OverflowError as error:
            raise ValueError("outside the f32 range") from error

    return value


def _parse_text(raw: str) -> str:
    if not raw or any(c in raw for c in "#\r\n\0"):
        raise ValueError(
            "expected nonempty text without comments or line breaks"
        )

    if len(raw.encode("utf-8")) >= 256:
        raise ValueError("expected fewer than 256 UTF-8 bytes")

    return raw


def _parse_value(kind: ValueType, raw: str) -> Value:
    if kind is ValueType.BOOL:
        return _parse_bool(raw)

    if kind in _INTEGER_LAYOUT:
        return _parse_integer(kind, raw)

    if kind in (ValueType.F32, ValueType.F64):
        return _parse_float(kind, raw)

    if kind is ValueType.STR:
        return _parse_text(raw)

    raise ValueError(f"unsupported config value type: {kind.name}")


def parse_override(argument: str) -> tuple[Setting, Value]:
    key, separator, raw = argument.partition("=")

    if not separator:
        raise ValueError("expected KEY=VALUE")

    setting = _KEYS.get(key.strip())

    if setting is None:
        raise ValueError(f"unknown config key: {key.strip()}")

    try:
        return setting, _parse_value(setting.spec.kind, raw.strip())
    except ValueError as error:
        raise ValueError(f"{setting.key}: {error}") from error


def resolve_overrides(
    quality: Optional[Quality],
    explicit: dict[Setting, Value],
) -> dict[Setting, Value]:
    settings: dict[Setting, Value] = {}

    if quality is not None:
        settings = {
            key: key.spec.default
            for preset in QUALITY_OVERRIDES.values()
            for key in preset
        }

        settings.update(QUALITY_OVERRIDES[quality])

    settings.update(explicit)

    return settings


def _format_value(value: Value) -> str:
    return str(int(value)) if isinstance(value, bool) else str(value)


def _format_assignment(
    setting: Setting, overrides: dict[Setting, Value]
) -> str:
    value = overrides.get(setting, setting.spec.default)
    text = f"{setting.key} = {_format_value(value)}"
    return f"{text} # {setting.spec.comment}" if setting.spec.comment else text


def _render_section(section: Section, overrides: dict[Setting, Value]) -> str:
    heading = f"# {section.title}"

    if section.major:
        heading = (heading + " ").ljust(80, "#")

    lines = [
        heading,
        *(
            _format_assignment(setting, overrides)
            for setting in section.settings
        ),
    ]

    if section.subsections:
        lines.append(
            "\n\n".join(
                _render_section(group, overrides)
                for group in section.subsections
            )
        )

    return "\n".join(lines)


def render_config(overrides: dict[Setting, Value]) -> str:
    sections = [_render_section(section, overrides) for section in SECTIONS]
    return "\n\n".join([HEADER, *sections]).replace("\n", "\r\n")


def update_config(config: str, overrides: dict[Setting, Value]) -> str:
    remaining = set(overrides)

    def replace(match: re.Match[str]) -> str:
        setting = _KEYS.get(match["key"])

        if setting is None or setting not in overrides:
            return match[0]

        remaining.discard(setting)
        return f"{match['prefix']}{_format_value(overrides[setting])}{match['suffix']}"

    config = _ASSIGNMENT_LINE.sub(replace, config)

    if remaining:
        newline = "\r\n" if "\r\n" in config else "\n"

        if config and not config.endswith("\n"):
            config += newline

        config += newline.join(
            _format_assignment(key, overrides)
            for key in _KEYS.values()
            if key in remaining
        )

        config += newline

    return config


def _replace_config(path: Path, config: str) -> None:
    temporary: Optional[Path] = None

    try:
        with NamedTemporaryFile(dir=path.parent, delete=False) as file:
            temporary = Path(file.name)
            file.write(config.encode("utf-8"))
        shutil.copymode(path, temporary)
        temporary.replace(path)

    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def write_config(directory: Path, overrides: dict[Setting, Value]) -> None:
    """Create a new file, or update only explicitly selected settings in an existing one."""
    path = directory / CONFIG_NAME
    directory.mkdir(parents=True, exist_ok=True)

    if not overrides and (path.exists() or path.is_symlink()):
        print(f"Comet: keeping {path}")
        return

    if path.is_symlink():
        raise RuntimeError(f"Refusing to overwrite symlink: {path}")

    try:
        with path.open("xb") as file:
            file.write(render_config(overrides).encode("utf-8"))
    except FileExistsError:
        if not overrides:
            print(f"Comet: keeping {path}")
            return

        try:
            existing = path.read_bytes().decode("utf-8")
        except UnicodeError as error:
            raise RuntimeError(f"Expected UTF-8 config at {path}") from error

        updated = update_config(existing, overrides)

        if updated != existing:
            _replace_config(path, updated)

    print(f"Comet: config at {path}")


def _config_override(argument: str) -> tuple[Setting, Value]:
    try:
        return parse_override(argument)
    except ValueError as error:
        raise argparse.ArgumentTypeError(str(error)) from error


def add_quality_arguments(parser: argparse.ArgumentParser) -> None:
    parser.add_argument(
        "--quality",
        type=str.lower,
        choices=[name.lower() for name in Quality.__members__],
        help="apply a graphics preset",
    )
    parser.add_argument(
        "--set",
        dest="overrides",
        action="append",
        type=_config_override,
        default=[],
        metavar="KEY=VALUE",
        help="override one setting (repeatable)",
    )


def write_config_from_args(directory: Path, args: argparse.Namespace) -> None:
    quality = Quality[args.quality.upper()] if args.quality else None
    overrides = resolve_overrides(quality, dict(args.overrides))
    write_config(directory.expanduser(), overrides)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    add_quality_arguments(parser)

    parser.add_argument(
        "--output-dir",
        type=Path,
        default=Path("."),
        metavar="PATH",
        help="config directory (default: current directory)",
    )

    args = parser.parse_args()

    try:
        write_config_from_args(args.output_dir, args)
    except (OSError, RuntimeError) as error:
        sys.exit(f"Comet: {error}")


if __name__ == "__main__":
    main()
