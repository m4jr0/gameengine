# Comet performance experiments
       
These are opt-in switches for comparing the same sandbox workload. With
the switches unset, the normal configuration, shading and worker behavior
are unchanged. Both Vulkan and OpenGL support the rendering experiments.

## Build and run

The forward shaders changed, so build **and re-export the assets** on this
branch. From the repository root:

```sh
python3 scripts/comet.py prepare --preset linux-release --parallel 2
cd build/linux-release
```

Keep the renderer, window size, camera, VSync and shadow settings fixed
between runs. Let the scene finish loading before comparing the numbers.
Run the same two settings more than once if they are close.

### 1. MSAA and sample shading

These three runs use the same scene and material code:

```sh
COMET_PERF_REPORT=1 COMET_PERF_GPU_TIMERS=1 COMET_PERF_AA=off ./comet_sandbox
COMET_PERF_REPORT=1 COMET_PERF_GPU_TIMERS=1 COMET_PERF_AA=msaa ./comet_sandbox
COMET_PERF_REPORT=1 COMET_PERF_GPU_TIMERS=1 COMET_PERF_AA=msaa-sample ./comet_sandbox
```

`off` requests single-sample rendering, `msaa` requests the backend's
normal MSAA mode without sample-rate shading, and `msaa-sample` also
requests sample-rate shading. The effective sample count and feature
support are still up to the backend and device. An unset switch uses
`comet_config.cfg` as before.

### 2. Isolate forward shading and time the GPU passes

Pick one AA setting for all three runs. Here, all three use single-sample
rendering:

```sh
COMET_PERF_REPORT=1 COMET_PERF_GPU_TIMERS=1 COMET_PERF_AA=off COMET_PERF_SHADING=full ./comet_sandbox
COMET_PERF_REPORT=1 COMET_PERF_GPU_TIMERS=1 COMET_PERF_AA=off COMET_PERF_SHADING=sun ./comet_sandbox
COMET_PERF_REPORT=1 COMET_PERF_GPU_TIMERS=1 COMET_PERF_AA=off COMET_PERF_SHADING=simple ./comet_sandbox
```

- `full`: normal shading.
- `sun`: skip non-directional lights in the forward shader, keeping the
  normal material shading and directional shadows.
- `simple`: also skip normal and specular work. This keeps base color,
  alpha cutouts, ambient and directional diffuse lighting, and directional
  shadow sampling. It does not remove existing shadow passes.

GPU timers report averages for forward culling, shadow culling,
offscreen views (including shadow maps), and scene views (including the
world draw). Results are read from earlier submissions without forcing a
GPU wait. They are reported in batches and at normal shutdown when samples
are available. The measurements do not include presentation; do not treat
their sum as total frame time. `COMET_PERF_REPORT=1` separately prints
render update cadence, not a count of displayed frames.

### 3. Let idle fiber workers park

Compare the same rendering settings with the switch unset and with it on:

```sh
COMET_PERF_REPORT=1 COMET_PERF_AA=off ./comet_sandbox
COMET_PERF_REPORT=1 COMET_PERF_AA=off COMET_PERF_IDLE_WAIT=1 ./comet_sandbox
```

With the experiment on, a fiber worker that finds no work briefly spins,
then waits on a condition variable. New jobs and shutdown can wake it;
a 1 ms timed fallback covers existing scheduler maintenance and work
that becomes ready without a new submission. The OpenGL main-thread
queue and I/O scheduling are unchanged. Compare process CPU usage and
frame cadence separately. Less idle CPU usage is a win even if average
FPS does not move.

## Release Vulkan prerequisite

The experiment branch also carries a separate presentation fix. In
builds without ImGui, the Vulkan world pass now transitions the final
color or MSAA resolve image to the presentation layout. The existing
ImGui build still presents after its overlay pass.
