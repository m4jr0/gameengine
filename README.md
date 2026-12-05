# Comet Game Engine

## Description

The **Comet Game Engine** is an experimental project that I'm developing in my free time to explore and learn about game engine programming in a practical, hands-on way.

At the moment, the code includes a custom fiber-based job system, a frame-centric runtime, an archetype-based ECS, Vulkan and OpenGL rendering backends, skeletal animation, and dynamic lighting and shadows. **Comet** is still a place to try ideas, not a finished engine.

### Useful Links

* [**Quick Overview**](docs/QUICK_OVERVIEW.md): Short technical presentation of **Comet**. How it works, what it does, and why I built it. _If you only read one thing, make it this one!_
* [Development Notes](docs/DEV_NOTES.md): Code style, TODO format, and development conventions.
* [Asset Credits](docs/ASSET_CREDITS.md): Attributions for all third-party assets.
* [Resources & Inspirations](docs/REFERENCES.md): Talks, books, and articles that inspired **Comet** (and me) along the way. _I was kidding above: **this** is the real gold. You'll learn a lot!_

## Project Layout

**Comet** is written in C++20. The engine is split into CMake targets so the asset compiler doesn't have to pull in the whole engine:

| Target | What it's for |
| --- | --- |
| `comet_core` | Shared building blocks: containers, memory, jobs, filesystem, logging, and math. |
| `comet_data` | Resource formats and data shared by the engine and its tools. Depends on core. |
| `comet_runtime` | Entities, scenes, animation, frame packets, and runtime resource management. |
| `comet_platform` | Platform, window, and input integration. |
| `comet_render` | Vulkan and OpenGL rendering. |
| `comet_engine` | Brings the layers together and runs the engine loop. `comet` is the CMake target for consumers. |
| `comet_assetc` | Standalone asset compiler. Only links core and data among Comet's targets. |
| `comet_sandbox` | Playground for trying out the full engine. |

## Build the Project

The CMake presets cover Linux (**GCC** with Ninja) and Windows (**MSVC**). **[Vcpkg](https://github.com/microsoft/vcpkg)** handles the libraries in [`vcpkg.json`](vcpkg.json). The local presets bootstrap a project-local `.vcpkg` checkout if needed, so the first configure can take a while.

### Prerequisites

* Install Git, Python 3.8 or newer, and a C++20 compiler. The helper script uses only the Python standard library; vcpkg and CMake still handle C++ dependencies.
* **Linux:** Install GCC, Ninja, and CMake 3.21 or newer. For the full engine, install your distro's Wayland, X11, and OpenGL development packages. On Ubuntu and Linux Mint, those include `libwayland-dev`, `libxkbcommon-dev`, `xorg-dev`, and the OpenGL development headers. If GLFW can't find `wayland-scanner`, `libwayland-dev` pulls it in. See [GLFW's build guide](https://www.glfw.org/docs/3.4/compile.html#compile_deps).
* **Windows:** Install Visual Studio 2026 with **Desktop development with C++**, the MSVC v145 x64 toolset, and the **C++ CMake tools for Windows** component. The Windows presets require [CMake 4.2 or newer](https://cmake.org/cmake/help/v4.2/generator/Visual%20Studio%2018%202026.html).

### From the Command Line

Once you've cloned the repo, this builds **Comet** and prepares the sandbox in one go:

```sh
python3 scripts/comet.py prepare
```

On Windows use `py -3` instead of `python3`. The script defaults to your platform's Debug preset. Pass `--preset linux-release` or `--preset windows-release` for a Release build, or `--parallel 3` to limit the number of build jobs.

* `build` builds the code without exporting any assets.
* `assets` builds just the asset compiler target and refreshes the binary resources.
* `prepare` builds the code, creates a sandbox config if needed, and exports the assets. It's the one I use for a fresh checkout.

The script uses the same preset and build directory as the IDE. If you prefer to build directly with CMake, that's still an option.

### With CMake

Clone the repo, then configure and build from its root:

```sh
git clone https://github.com/m4jr0/gameengine.git
cd gameengine
cmake --preset linux-debug
cmake --build --preset linux-debug
ctest --test-dir build/linux-debug --output-on-failure
```

On Windows use `windows-debug` for both CMake commands and run `ctest --test-dir build/windows-debug -C Debug --output-on-failure`. For Release, pick the matching `*-release` preset and use `-C Release` on Windows.

For just the foundation, without the window and graphics stack, configure with `-DCOMET_BUILD_FOUNDATION_ONLY=ON`. Use a separate build directory if you switch between the full and foundation-only builds. For example, on Linux:

```sh
cmake --preset linux-debug -B build/foundation-debug -DCOMET_BUILD_FOUNDATION_ONLY=ON
cmake --build build/foundation-debug --target comet_assetc comet_foundation_tests
ctest --test-dir build/foundation-debug --output-on-failure
```

The [CI workflow](.github/workflows/builds.yml) builds the full engine, sandbox, tools, and tests with GCC and MSVC, in Debug and Release. It doesn't open a graphical window.

### With an IDE

* **CLion:** Open the repo root. Under **Settings → Build, Execution, Deployment → CMake**, enable the imported **Linux Debug** or **Windows Debug** profile and disable the plain **Debug** profile. If the preset isn't listed, use **Find Action → Load CMake Presets**. Use the project preset so CMake gets the vcpkg settings. See [CLion's CMake presets guide](https://www.jetbrains.com/help/clion/cmake-presets.html).
* **Visual Studio 2026:** Open the repo as a folder and select the Windows preset.
* **Visual Studio Code:** Install the **C/C++** and **CMake Tools** extensions, then select the matching configure and build presets. The sandbox target is `comet_sandbox`.

### Sandbox and Assets

If you built with CMake or an IDE, create the sandbox config separately:

```sh
python3 scripts/comet.py config --preset linux-debug
```

The script uses the checked-in `comet_config.cfg` as a template and writes the local file inside the selected build directory. CMake does not copy it, so reconfiguring and building won't overwrite it. Both `config` and `prepare` leave an existing file alone unless you pass `--quality`.

```sh
python3 scripts/comet.py config --preset linux-release --quality low
```

| Quality | Graphics settings |
| --- | --- |
| `default` / `high` | Same as the checked-in settings: 800×600, MSAA with per-sample shading, four shadow cascades. |
| `medium` | Keeps MSAA, disables per-sample shading, and uses two shadow cascades. |
| `low` | 400×300, no AA or anisotropic filtering, and one smaller, unfiltered shadow cascade. |

Changing quality only updates the settings controlled by these presets; it leaves your renderer choice, worker counts, and other local settings alone. No rebuild or asset export is needed. You can also pass `--quality` to `prepare` when setting up a build.

To refresh just the binary resources, use:

```sh
python3 scripts/comet.py assets
```

By default, the script reads `assets/` in place. If you keep the source assets somewhere else, pass `--asset-root /path/to/assets`. The script doesn't download anything yet. It builds and runs `comet_assetc`, writing `resources/` and `asset_metadata/` inside the preset's build directory. Rerun it after editing an asset or its sidecar files. There's nothing generated to commit. For a clean export after deleting or renaming assets, remove those two generated directories first.

Select `comet_sandbox` in your IDE and set its working directory to the preset's build directory (for example, `build/linux-debug`). That's where the sandbox looks for `comet_config.cfg` and `resources/`. Use the same working directory if you launch it from a terminal.

## Current Goals

* Animation blending and transitions
* Skyboxes and transparency
* Basic physics, a UI system, and scripting
* Reduce dependencies where it makes sense (GLM still backs some of Comet's math types)
* Improve ECS iteration and resource handling
* Occlusion culling and point light shadow maps

## External Libraries

**Comet** tries to minimize dependencies, but a few key libraries are used to speed up development and handle platform details:

* **Foundation:** [GLM](https://github.com/g-truc/glm) for math and [LZ4](https://github.com/lz4/lz4) for resource compression.
* **Engine:** [GLFW](https://www.glfw.org/) for windows and input, [GLAD](https://github.com/Dav1dde/glad) for OpenGL loading, [Vulkan Memory Allocator](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator) for Vulkan memory management, and [Dear ImGui](https://github.com/ocornut/imgui) for the debug UI.
* **Asset compiler:** [Assimp](https://github.com/assimp/assimp) for model import, [stb](https://github.com/nothings/stb) for textures, [nlohmann/json](https://github.com/nlohmann/json) for metadata, and [Shaderc](https://github.com/google/shaderc) for shaders.
* **Tests:** [Catch2](https://github.com/catchorg/Catch2).

## License

This project is under the [MIT license](LICENSE).
