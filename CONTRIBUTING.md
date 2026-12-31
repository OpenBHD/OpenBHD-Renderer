# Contributing to OpenBHD Renderer

Start a branch from `master`. Identify the client in the issue and pull request. OpenBHD x64 links the [native backend](NATIVE.md). The original game uses the [Retail DXVK bridge](BRIDGE.md).

## Where to start

- Add a viewport or HUD regression to `tests/wide.cpp`. Check 4:3 and ultrawide dimensions before changing bridge code.
- Reproduce a depth, transparency or scope error with synthetic triangles in `tests/native_scene.cpp`. Keep the expected pixel values independent of the implementation.
- For a texture bug, extend `tests/test_materials.py` with a check for the affected tile. Regenerate the atlas from source.
- For a timing issue, record the GPU, driver and resolution. Follow the [matched benchmark procedure](QA.md#reproduce) and include frame counts and percentiles.

## Local checks

Run from the checkout root. The first test covers materials, timing data and HUD math. The second needs an offscreen Vulkan device. Neither requires game data.

```sh
sudo apt install g++ python3-numpy pkg-config glslang-tools libsdl3-dev mesa-vulkan-drivers
sh test.sh
sh tests/native_scene.sh
```

If temporary executables fail with `Permission denied`, set `TMPDIR` to a private directory on a filesystem that allows execution.

For bridge changes, also install the [cross compiler dependencies](BRIDGE.md#build-the-retail-dxvk-bridge-on-linux) and run `sh build.sh dist`. For presenter changes, see the [private display tests](NATIVE.md). A software Vulkan driver is useful for correctness checks. Identify that driver in your results and measure performance separately on hardware.

## Pull requests and agent work

Start with a failing synthetic case. Agents should work in a scratch directory for captures and builds. Keep retail archives, extracted models, generated shaders, DLLs and private logs out of Git. Preserve third-party license notices.

For visible changes, compare the same camera, mission, resolution and graphics preset. Include a matched pair and state which backend you tested. Run `git diff --check`, use a short Conventional Commit title and record the commands, results and untested platforms. Follow [SECURITY.md](SECURITY.md) for private reports.
