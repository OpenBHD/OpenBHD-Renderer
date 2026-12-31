# OpenBHD Renderer

[![Build and test](https://github.com/OpenBHD/OpenBHD-Renderer/actions/workflows/build.yml/badge.svg)](https://github.com/OpenBHD/OpenBHD-Renderer/actions/workflows/build.yml)

A Vulkan renderer for the original Windows versions of *Delta Force: Black Hawk Down* and *Team Sabre*. The game stays 32-bit. A modified [DXVK 3.2.1](https://github.com/doitsujin/dxvk/tree/v3.2.1) bridge shares color and depth images with a separate 64-bit worker on the same GPU. The [OpenBHD engine](https://github.com/OpenBHD/OpenBHD) has its own rendering path.

The renderer supports ultrawide displays, 4K, HUD alignment, SMAA, contact shadows, ambient occlusion and bloom. It estimates materials from the image and applies generated normal and roughness maps. Lighting uses a floating-point buffer with SDR output. Surface identification can be wrong and highlights clipped by the game stay clipped.

## Build on Linux

Use a 64-bit host with both MinGW-w64 POSIX toolchains. On Ubuntu 24.04 run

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

## Testing and license

[Validation and profiling](QA.md) covers historical Wine results and reproduction steps. Native Windows and other GPUs still need verification. When reporting issues include your driver, resolution, game version and whether the worker connected. Do not attach game files.

GPT 6.3 Astra and other AI models assisted with code and documentation. Original project code uses the [MIT license](LICENSE). Keep the bundled upstream notices with redistributed builds. [SMAA](smaa/LICENSE.txt) and DXVK retain their own licenses.
