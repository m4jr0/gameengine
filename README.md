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

### Quick Start: Build and Run

Once you've cloned the repo and installed the prerequisites, `prepare` is the one I use for a fresh checkout. Run it from the repository root. It configures CMake if needed, builds **Comet** (including `comet_assetc`), creates the sandbox config if it's missing, and exports the binary resources. No separate asset or config command needed.

**Linux:**

```sh
python3 scripts/comet.py prepare --preset linux-release
cd build/linux-release
./comet_sandbox
```

**Windows (PowerShell):**

```powershell
py -3 scripts/comet.py prepare --preset windows-release
cd build/windows-release
.\comet_sandbox.exe
```

If your Release build needs OpenGL, add `--set rendering_driver=opengl` to the `prepare` command.

On a laptop with integrated graphics, add `--quality low` to the `prepare` command for a lighter starting point. Without `--quality` or `--set`, `prepare` leaves an existing config alone. With no `--preset`, it uses your platform's Debug preset. Use `--parallel 3` if you want to limit the number of build jobs.

The local CMake presets can bootstrap vcpkg, but `prepare` doesn't install system tools or download source assets. It reads `assets/` by default; pass `--asset-root PATH` if your source assets are elsewhere.

You can still run the steps separately through `comet.py`: `build` compiles the code, `config` sets up the sandbox config, and `assets` builds and runs the asset compiler. They all use the same preset and build directory as the IDE.

The build, config, and asset scripts also run directly:

```sh
python3 scripts/comet_build.py --preset linux-release --parallel 3
python3 scripts/comet_config.py --output-dir build/linux-release --quality low
python3 scripts/comet_assets.py --preset linux-release
```

The standalone config script writes to your current directory unless you pass `--output-dir`. It doesn't need CMake, a build, or the other scripts.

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

### GitHub Actions

The [Comet builds workflow](.github/workflows/builds.yml) runs all six combinations on every push to `master`: GCC and MSVC, each in Debug, DebugRelease, and Release. Each job builds the full project, exports the sandbox resources, then runs the foundation, engine, and asset compiler smoke tests with CTest. It doesn't open a graphical window.

Pushes to `dev` don't start CI. When you're ready to merge, use **Actions → Comet builds → Run workflow → dev**, or run this after pushing `dev`:

```sh
gh workflow run builds.yml --ref dev
```

GitHub only enables manual dispatch once this workflow is on the default branch. Before that first merge, push to a pre-merge branch named for the commit you want to test:

```sh
git push origin "dev:refs/heads/ci/pre-merge-$(git rev-parse --short dev)"
```

Wait for all six jobs on that commit before merging. CI caps the build at three parallel jobs to leave room for memory-heavy C++ compilation. For local builds, `--parallel` is optional.

### With an IDE

* **CLion:** Open the repo root. Under **Settings → Build, Execution, Deployment → CMake**, enable the imported **Linux Debug** or **Windows Debug** profile and disable the plain **Debug** profile. If the preset isn't listed, use **Find Action → Load CMake Presets**. Use the project preset so CMake gets the vcpkg settings. See [CLion's CMake presets guide](https://www.jetbrains.com/help/clion/cmake-presets.html).
* **Visual Studio 2026:** Open the repo as a folder and select the Windows preset.
* **Visual Studio Code:** Install the **C/C++** and **CMake Tools** extensions, then select the matching configure and build presets. The sandbox target is `comet_sandbox`.

### Sandbox and Assets

If you used `prepare`, these steps are already done. If you built directly with CMake or an IDE, use the same `--preset` for the config and assets:

```sh
python3 scripts/comet.py config --preset linux-debug
```

The script generates `comet_config.cfg` from a typed blueprint and keeps the original ASCII header and sections. A fresh config without a quality preset uses the C++ defaults (1920×1080, Vulkan, no AA, 2048px shadow maps). CMake doesn't touch the generated file, and neither does a later `config` or `prepare` unless you ask for a change.

```sh
python3 scripts/comet.py config --preset linux-release --quality low
```

| Quality | Graphics settings |
| --- | --- |
| `high` | 1920×1080, MSAA with per-sample shading and four 2048px shadow cascades. |
| `medium` | 1280×720, no AA or per-sample shading, and two 512px shadow cascades. |
| `low` | 800×600, no AA or anisotropic filtering, and one 128px shadow cascade without extra PCF taps. |

Changing quality only updates preset-controlled settings. Use `--set KEY=VALUE` for individual overrides (repeat it as needed); explicit values win over the preset. Both options work with `prepare` too. Use `config --output-dir PATH` to generate a standalone config instead of writing to the preset's build folder. No rebuild or asset export is needed to change the config.

```sh
python3 scripts/comet.py config --preset linux-release --quality low --set rendering_driver=opengl --set rendering_window_width=640
```

To refresh just the binary resources, use:

```sh
python3 scripts/comet.py assets --preset linux-debug
```

By default, the script reads `assets/` in place. If you keep the source assets somewhere else, pass `--asset-root /path/to/assets`. The script doesn't download anything yet. It builds just `comet_assetc` by default, then runs it to write `resources/` and `asset_metadata/` inside the preset's build directory. Pass `--no-build` to the standalone script or `comet.py assets` to reuse an already-built compiler for that preset. `prepare` already builds the compiler with the rest of the project, so it doesn't build it again during export. Rerun it after editing an asset or its sidecar files. There's nothing generated to commit.

### Clean Generated Assets

If you delete or rename source assets, remove the old exports before running the exporter again:

```sh
python3 scripts/comet_assets.py --preset linux-debug --clean
python3 scripts/comet_assets.py --preset linux-debug --no-build
```

You can also use `python3 scripts/comet.py assets --preset linux-debug --clean`. The clean command only removes `resources/` and `asset_metadata/` for the selected preset. It doesn't build or re-export, and it leaves source assets, executables, and the preset’s `comet_config.cfg` alone. Omit `--no-build` on the second command if you haven't built `comet_assetc` yet.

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
