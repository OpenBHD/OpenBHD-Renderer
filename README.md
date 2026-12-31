# OpenBHD Renderer

[![Build and test](https://github.com/OpenBHD/OpenBHD-Renderer/actions/workflows/build.yml/badge.svg)](https://github.com/OpenBHD/OpenBHD-Renderer/actions/workflows/build.yml)

The Windows bridge adds Vulkan rendering to the original Windows versions of *Delta Force: Black Hawk Down* and *Team Sabre*. The game stays 32-bit. A modified [DXVK 3.2.1](https://github.com/doitsujin/dxvk/tree/v3.2.1) bridge shares color and depth images with a separate 64-bit worker on the same GPU. The [OpenBHD engine](https://github.com/OpenBHD/OpenBHD) uses its own in-process Vulkan backend on Windows and Linux. It does not load DXVK or start a worker.

The Windows bridge supports ultrawide displays, 4K, HUD alignment, SMAA, contact shadows, ambient occlusion and bloom. It estimates materials from the image and applies generated normal and roughness maps. Lighting uses a floating-point buffer with SDR output. Surface identification can be wrong and highlights clipped by the game stay clipped.

## Docker and nightly builds

[Build with Docker](DOCKER.md) or download a [nightly build](https://github.com/OpenBHD/OpenBHD-Renderer/actions/workflows/nightly.yml). Sign in to GitHub, open the latest run with a successful **build** job and download the artifact. Extract it and verify the files with `sha256sum -c SHA256SUMS`.

The nightly job checks `master` daily. Changes to the build container or nightly workflow trigger an immediate check. A commit that already built successfully is skipped. Failed builds retry on the next check. Artifacts expire after 14 days.

## Native x64 renderer

Windows and Linux share an SDL3 GPU device interface and the same Vulkan shaders. The native client sends camera-space triangles and visible terrain samples to the GPU. It still prepares geometry, terrain coverage, shadow samples, wave fields and HUD artwork on the CPU.

The GPU shades the sky, terrain and meshes. Color and depth stay on the device through contact shadows, lights, reflections, spray, particles, camera roll, weapon sights and night vision. Magnified optics have a separate camera. The presenter composites a premultiplied HUD over the scene and keeps text out of the Enhanced filter. CPU captures use an explicit readback.

Use SDL3 development files, a Vulkan driver, glslangValidator, Python 3 and a C++17 compiler. Generate the shaders from this checkout before compiling the client.

```sh
sh tools/native_shaders.sh build/native
g++ -std=c++17 -Ibuild/native -Isrc/native $(pkg-config --cflags sdl3) \
    -c src/native/presenter.cpp src/native/geometry.cpp
```

Link both objects with the client and `pkg-config --libs sdl3`. Create an `obhd::Presenter` for the SDL window on the window thread. Pass the scene texture and a tightly packed BGRA overlay to `draw` and destroy the presenter before the window. Device creation and submission failures throw exceptions so the client can choose a fallback.

Run `sh tests/native_scene.sh` to exercise nested cameras, depth, optics and supersampling with an offscreen Vulkan device. This test uses synthetic geometry and needs no game files.

For swapchain checks on Linux with TigerVNC, X11 development files and a DRI3-capable driver, run `sh tests/native_gpu.sh`. It opens a private display, checks the presented pixels in both modes and resizes the window and source texture. A second test checks occlusion, alpha cutouts, texture cache updates and target resizing. The test uses immediate presentation on Mesa. It does not measure display latency.

## Build the Windows bridge on Linux

Use a 64-bit host with both MinGW-w64 POSIX toolchains. On Ubuntu 26.04 run

```sh
sudo apt install git ca-certificates curl g++ g++-mingw-w64-i686-posix g++-mingw-w64-x86-64-posix hwdata meson ninja-build glslang-tools python3-numpy
git clone https://github.com/OpenBHD/OpenBHD-Renderer.git
cd OpenBHD-Renderer
sh test.sh
sh build.sh dist
```

The build fetches pinned DXVK and SMAA sources, generates the material atlas, compiles both targets and checks their architectures and exports. No game files are required to build. Set `BHD_JOBS=2` on hosts with limited memory.

## Run

Use your own installation, a [compatible Vulkan driver](https://github.com/doitsujin/dxvk/wiki/Driver-support) and 64-bit Windows or Wine with support for both CPU architectures. For the [OpenBHD Launcher](https://github.com/OpenBHD/OpenBHD-Launcher), set `BHD_DXVK` to the absolute path of the built `dist` directory **when building the launcher**.

To test independently, make a disposable copy of the installed game in a fresh directory. Copy the contents of `dist` beside `dfbhd.exe` in the copy. Keep the worker and bridge from the same build. Never replace DLLs in your original installation. For 16× filtering, add `d3d9.samplerAnisotropy = 16` to the copy's `dxvk.conf`.

From the copied game directory under Wine run

```sh
BHD_WIDTH=1920 BHD_HEIGHT=1080 WINEDLLOVERRIDES="d3d8,d3d9=n" wine dfbhd.exe
```

On Windows use Command Prompt in the copied directory.

```bat
set BHD_WIDTH=1920
set BHD_HEIGHT=1080
dfbhd.exe
```

Omit both dimensions to keep the game's resolution. Look for `x64 worker connected` in the DXVK log. If GPU sharing fails, the bridge attempts the same passes locally. Set `BHD_LOCAL=1` to test that path. Exit and launch the untouched original installation to return to DirectX 8.

## Widescreen and anti-aliasing

Set `BHD_WIDTH` and `BHD_HEIGHT` together. The bridge accepts widths from 1024 to 5120 and heights from 720 to 2160 with aspect ratios between 1:1 and 4:1. Choose a mode supported by your display. Ultrawide modes expand the horizontal field of view. The original game still decides which objects to draw.

By default the status panel and radar sit near the display edges. To bring them and the tactical inset closer on a wide monitor, set `BHD_HUD=16:9` before launching. The scene keeps its full width. Omit the variable to restore the edge positions.

SMAA uses color differences to find edges, including boundaries with similar brightness. Each camera samples its own image. The renderer skips shading unused space below the scope and skips weight searches on pixels without edges.

## Source layout

| Directory | Contents |
| --- | --- |
| [src/native](src/native) | Vulkan scene passes and presentation for Windows and Linux |
| [src/bridge](src/bridge) | Draw detection, widescreen transforms, shared images and Vulkan passes |
| [src/worker](src/worker) | Windows entry point for the 64-bit worker |
| [shaders](shaders) | Lighting, surface detail, tone mapping and SMAA |
| [tools](tools) | DXVK integration, material generation, packaging and frame timing |
| [tests](tests) | HUD, material, profiling and shader checks |

## Testing and license

[Validation and profiling](QA.md) covers historical Wine results and reproduction steps. Native Windows and other GPUs still need verification. When reporting issues include your driver, resolution, game version and whether the worker connected. Do not attach game files.

GPT 6.3 Astra and other AI models assisted with code and documentation. Original project code uses the [MIT license](LICENSE). Keep the bundled upstream notices with redistributed builds. [SMAA](shaders/smaa/LICENSE.txt) and DXVK retain their own licenses.
