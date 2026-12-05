# Comet Vulkan upload probe

A standalone control for the texture-upload path that reported
`VK_ERROR_DEVICE_LOST` in the sandbox. It stages a generated 64×64 RGBA8 sRGB
texture, copies it to an optimal-tiled image on the graphics queue, optionally
generates the mip chain with linear blits, transitions the image for sampling,
and waits on a fence. A separate submission reads back the last mip and checks
its pixels. Core and synchronization validation are enabled for each run.

This intentionally avoids windows, shaders, shadows, MSAA, assets, Comet's
scheduler, and VMA. It does **not** call Comet's texture handler. A pass here
narrows the problem but does not clear the engine's upload code or rule out a
driver issue triggered by a larger texture or by other work in flight.

## Build and run on Linux

You need a C++20 compiler, CMake, Vulkan development files, a CPU Vulkan driver
(such as lavapipe), and the Khronos validation layer. On Debian/Ubuntu/Mint the
relevant Vulkan packages are `libvulkan-dev`, `mesa-vulkan-drivers`, and
`vulkan-validationlayers`. No vcpkg or asset export is needed.

From the repo root:

```sh
cmake -S tools/vulkan-upload-probe -B build/vulkan-upload-probe
cmake --build build/vulkan-upload-probe
build/vulkan-upload-probe/comet_vulkan_upload_probe --list
build/vulkan-upload-probe/comet_vulkan_upload_probe
build/vulkan-upload-probe/comet_vulkan_upload_probe --mips
```

The two test commands default to **CPU Vulkan only** and fail without submitting
anything if no CPU Vulkan device is available. Compare the copy-only run and
the mipmap run. A successful test prints `PASS` and exits with status zero;
validation errors, a readback mismatch, or a Vulkan error fail the test.
`--list` only enumerates devices and does not submit work.

## Optional hardware comparison

`--device INDEX` overrides CPU-only selection. Use the Intel device's index as
reported by `--list` and confirm the printed device name. If you choose to try
hardware, save your work first and start with **one** copy-only run. Only try
`--mips` if that passes. If either freezes or loses the device, stop and keep
the output; don't retry the full sandbox. The five-second fence timeout is a
diagnostic limit, not protection against a system-wide GPU hang.
