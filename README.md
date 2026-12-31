# OpenBHD Renderer

[![Build and test](https://github.com/OpenBHD/OpenBHD-Renderer/actions/workflows/build.yml/badge.svg)](https://github.com/OpenBHD/OpenBHD-Renderer/actions/workflows/build.yml)
[![Nightly](https://github.com/OpenBHD/OpenBHD-Renderer/actions/workflows/nightly.yml/badge.svg?branch=master)](https://github.com/OpenBHD/OpenBHD-Renderer/actions/workflows/nightly.yml)

Vulkan rendering for [OpenBHD](https://github.com/OpenBHD/OpenBHD) and the original *Delta Force: Black Hawk Down* and *Team Sabre*. You need your own copy of the game.

## Choose your client

| Client | How to start |
| --- | --- |
| OpenBHD x64 on Windows or Linux | [Build the client](https://github.com/OpenBHD/OpenBHD#build-on-windows) with this checkout beside it. Both platforms use the same in-process Vulkan renderer. |
| Original 32-bit game on Windows or Wine | [Set up the Retail DXVK bridge](BRIDGE.md) in a separate copy of the game. Keep the DXVK libraries and 64-bit worker together. |

The native renderer draws terrain, models, water, particles and weapon optics. The Retail DXVK bridge applies widescreen corrections, anti-aliasing, shadows and lighting to the existing scene.

## Development builds

The [experimental nightly](https://github.com/OpenBHD/OpenBHD-Renderer/actions/workflows/nightly.yml) contains the Retail DXVK bridge. Sign in to GitHub, choose a run with a successful **build** job and download the artifact. Extract it and run `sha256sum -c SHA256SUMS` before unpacking the bridge. Artifacts expire after 14 days.

OpenBHD players can use the [client nightlies](https://github.com/OpenBHD/OpenBHD/actions/workflows/nightly.yml), which already include native Vulkan support.

## Developer guides

- [Native backend](NATIVE.md) covers shader generation, integration and GPU tests.
- [Retail DXVK bridge](BRIDGE.md) covers building, running, resolution settings and HUD placement.
- [Docker build](DOCKER.md) produces the bridge without a local toolchain.
- [Validation and profiling](QA.md) records tested hardware, known limits and reproduction steps.

## License

Original code uses the [MIT license](LICENSE). Keep the bundled notices for [SMAA](shaders/smaa/LICENSE.txt) and DXVK when redistributing builds. GPT 6.3 Astra and other AI models assisted with code and documentation.
