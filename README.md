# Comet Game Engine

## Description

The **Comet Game Engine** is an experimental project that I'm developing in my free time to explore and learn about game engine programming in a practical, hands-on way.

At the moment, the engine includes a custom fiber-based job system, a frame-centric architecture, multiple rendering backends, skeletal animation, and a first real lighting pipeline with dynamic lights, shadow mapping, and a small environment manager for day/night debugging.

### Useful Links

* [**Quick Overview**](docs/QUICK_OVERVIEW.md): Short technical presentation of **Comet**. How it works, what it does, and why I built it. _If you only read one thing, make it this one!_
* [Development Notes](docs/DEV_NOTES.md): Code style, TODO format, and development conventions.
* [Asset Credits](docs/ASSET_CREDITS.md): Attributions for all third-party assets.
* [Resources & Inspirations](docs/REFERENCES.md): Talks, books, and articles that inspired **Comet** (and me) along the way. _I was kidding above: **this** is the real gold. You'll learn a lot!_

## Build the project

The project is written in C++20 and tested with **MSVC** on Windows and **GCC** on Linux. You'll need Git, Python 3.8 or newer for the helper scripts, and CMake 4.2 or newer. Since Comet is in active development, you may need to install additional system packages.

**[Vcpkg](https://github.com/microsoft/vcpkg)** handles the C++ dependencies.

### Quick start

Clone the repo and run `prepare` from its root. It builds Comet, sets up the sandbox config, and compiles the assets so you can run it right away.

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

For more options, pass `--help` to `scripts/comet.py` or any of the standalone scripts: `comet_build.py`, `comet_config.py`, and `comet_assets.py`.

For Prism syntax highlighting, run `python3 scripts/comet.py prism install <editor>` (see [Prism's README](src/tool/prism/README.md#editor-support)).

### With Visual Studio 2026

Install **Desktop development with C++** and **C++ CMake tools for Windows** via the Visual Studio Installer. Open the cloned repo as a folder and select a Windows CMake preset.

### With Visual Studio Code

Install the **[C/C++](https://marketplace.visualstudio.com/items?itemName=ms-vscode.cpptools)** and **[CMake Tools](https://marketplace.visualstudio.com/items?itemName=ms-vscode.cmake-tools)** extensions. Open the repo, run **CMake: Select Configure Preset**, then **CMake: Configure**, and select `comet_sandbox` as the launch target.

### With CLion

Open the repo and use **Load CMake Presets** if the project profiles aren't listed. Select the imported profile for your platform instead of the plain **Debug** profile.

If you launch from an IDE, run `prepare` once with the same preset and use its build directory as the working directory for `comet_sandbox`.

### With CMake only

To build without the Python scripts, run these from the repo root:

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug
```

Use `windows-debug` on Windows. Note that these commands build the code only: use the quick start to also set up the sandbox.

## Current Features

* Custom fiber-based job system
* Frame-centric engine architecture
* Archetype-based ECS
* Vulkan and OpenGL rendering backends
* Skeletal animation
* Directional, spot, and point lights
* Shadow mapping for directional and spot lights
* Small environment manager for day/night and lighting debugging
* Debug UI and profiling tools

## Current Goals

* Animation blending
* Skyboxes
* Basic physics system
* Remove GLM and STL in favor of custom math
* UI system
* Scripting system
* ECS iteration improvements
* Generic resource system
* Support transparency
* Add occlusion culling
* Add point light shadow maps

## External Libraries

**Comet** tries to minimize dependencies, but a few key libraries are used to speed up development and handle platform details.

### Engine

- [GLFW](https://www.glfw.org/): windowing and input abstraction
- [GLAD](https://github.com/Dav1dde/glad): OpenGL loader
- [Vulkan Memory Allocator (VMA)](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator): Vulkan memory management
- [GLM](https://github.com/g-truc/glm): temporary math library (planned to be replaced by custom math types)
- [Dear ImGui](https://github.com/ocornut/imgui): debug UI and profiling tools
- [lz4](https://github.com/lz4/lz4): resource compression

### Asset compiler

- [Assimp](https://github.com/assimp/assimp): model importing
- [stb](https://github.com/nothings/stb): texture loading
- [JSON for Modern C++ (nlohmann)](https://github.com/nlohmann/json): asset metadata
- [Shaderc](https://github.com/google/shaderc): shader compilation

### Tests

- [Catch2](https://github.com/catchorg/Catch2): C++ tests

## License

This project is under the [MIT license](LICENSE).
