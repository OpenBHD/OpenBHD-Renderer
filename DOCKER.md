# Build OpenBHD Renderer with Docker

From the renderer checkout, run Docker Buildx with an x64 Linux builder. Docker Desktop users should select Linux containers.

```sh
docker buildx build --platform linux/amd64 -f Dockerfile.build --output type=local,dest=dist .
```

Ubuntu 26.04 runs the renderer tests before compiling the Windows bridge and worker. The build downloads DXVK and SMAA sources, checks the pinned revision and hashes, and verifies the exported binaries. It needs network access but no GPU or game files.

The local export contains `d3d8.dll`, `d3d9.dll`, `BHDRender64.exe`, `BHDRender64.dll` and `DXVK-LICENSE.txt`. Keep them together. To embed this build in the launcher, point `BHD_DXVK` at the absolute path to the output folder.

The native Linux client compiles the Vulkan presenter from this checkout as part of its own build. It does not load the Windows DLLs.

Use a new output folder for a clean export. Add `--build-arg BHD_JOBS=2` before the final dot to reduce compiler memory use. The default is four jobs. Add new build inputs to the allowlist in `.dockerignore`.
