# OpenBHD Renderer

[![Build and test](https://github.com/OpenBHD/OpenBHD-Renderer/actions/workflows/build.yml/badge.svg)](https://github.com/OpenBHD/OpenBHD-Renderer/actions/workflows/build.yml)
[![Nightly](https://github.com/OpenBHD/OpenBHD-Renderer/actions/workflows/nightly.yml/badge.svg?branch=master)](https://github.com/OpenBHD/OpenBHD-Renderer/actions/workflows/nightly.yml)

Vulkan rendering for [OpenBHD](https://github.com/OpenBHD/OpenBHD) and the original *Delta Force: Black Hawk Down* and *Team Sabre*. You need your own copy of the game.

## Choose your client

| Client | How to start |
| --- | --- |
| OpenBHD x64 on Windows or Linux | [Build the client](https://github.com/OpenBHD/OpenBHD#build-on-windows) with this checkout beside it. Both platforms use the same in-process Vulkan renderer. |
| Original 32-bit game on Windows or Wine | [Set up the Retail DXVK bridge](BRIDGE.md) in a separate copy of the game. Keep the DXVK libraries and 64-bit worker together. |

## Features

- The native backend renders terrain, models, water and particles on Vulkan. Magnified sights use a second camera.
- The presenter composites the HUD separately to keep text sharp in Enhanced mode.
- The Retail DXVK bridge adds widescreen HUD placement, SMAA, contact shadows and bloom to the original game. Its floating-point lighting pass outputs SDR.

[Contribute](CONTRIBUTING.md) · [Report a security issue](SECURITY.md)

## Development builds

The [experimental nightly](https://github.com/OpenBHD/OpenBHD-Renderer/actions/workflows/nightly.yml) contains the Retail DXVK bridge. Sign in to GitHub, choose a run with a successful **build** job and download the artifact. Artifacts expire after 14 days.

OpenBHD players can use the [client nightlies](https://github.com/OpenBHD/OpenBHD/actions/workflows/nightly.yml), which already include native Vulkan support.

### Verify a nightly

Choose a run where **build** and **attest** both succeeded. Extract the outer GitHub artifact ZIP into an empty directory. From there, use the [GitHub CLI](https://cli.github.com/manual/gh_attestation_verify) to verify SLSA build provenance for the checksum list and each package you intend to use. The workflow covers individual files inside the download. Leave the packages intact until verification succeeds.

```sh
gh attestation verify SHA256SUMS --repo OpenBHD/OpenBHD-Renderer
gh attestation verify OpenBHD-Renderer.zip --repo OpenBHD/OpenBHD-Renderer
```

Check that the workflow and commit match the run you selected. Stop if verification fails. On Linux, run `sha256sum -c SHA256SUMS` to check the complete set.

## Developer guides

- [Native backend](NATIVE.md) covers shader generation, integration and GPU tests.
- [Retail DXVK bridge](BRIDGE.md) covers building, running, resolution settings and HUD placement.
- [Docker build](DOCKER.md) produces the bridge without a local toolchain.
- [Validation and profiling](QA.md) records tested hardware, known limits and reproduction steps.

## License and legal notice

OpenBHD is an independent community project with no affiliation with or endorsement from the game's rights holders. Game names, trademarks and artwork belong to their respective owners. Supply your own game files and keep them out of contributions.

Original code uses the [MIT license](LICENSE). Keep the bundled notices for [SMAA](shaders/smaa/LICENSE.txt) and DXVK when redistributing builds. GPT 6.3 Astra and other AI models assisted with code and documentation.
