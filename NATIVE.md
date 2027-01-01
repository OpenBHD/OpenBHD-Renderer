# Native Vulkan backend

Build the [OpenBHD client](https://github.com/OpenBHD/OpenBHD#build-on-windows) to play. The instructions below cover standalone development and testing.

Windows and Linux share an SDL3 GPU device interface and the same Vulkan shaders. The native client sends camera-space triangles and visible terrain samples to the GPU. It still prepares geometry, terrain coverage, shadow samples, wave fields and HUD artwork on the CPU.

The GPU shades the sky, terrain and meshes. Color and depth stay on the device through contact shadows, lights, reflections, spray, particles, camera roll, weapon sights and night vision. Magnified optics have a separate camera. The presenter composites a premultiplied HUD over the scene and keeps text out of the Enhanced filter. CPU captures use an explicit readback.

Enhanced mesh shading uses the mission haze color for sky light and a warmer ground reflection. Ambient occlusion affects indirect light. Bright highlights roll off before the SDR color target, and the shader filters imported normal, roughness, metal and occlusion maps across texture seams. Classic materials retain nearest sampling.

Use SDL3 development files, a Vulkan driver, glslangValidator, Python 3 and a C++17 compiler. Generate the shaders from this checkout before compiling the client.

```sh
sh tools/native_shaders.sh build/native
g++ -std=c++17 -Ibuild/native -Isrc/native $(pkg-config --cflags sdl3) \
    -c src/native/presenter.cpp src/native/geometry.cpp
```

Link both objects with the client and `pkg-config --libs sdl3`. Create an `obhd::Presenter` for the SDL window on the window thread. Pass the scene texture and a tightly packed BGRA overlay to `draw` and destroy the presenter before the window. Device creation and submission failures throw exceptions so the client can choose a fallback.

Run `sh tests/native_scene.sh` to exercise nested cameras, depth, optics and supersampling with an offscreen Vulkan device. This test uses synthetic geometry and needs no game files.

For swapchain checks on Linux with TigerVNC, X11 development files and a DRI3-capable driver, run `sh tests/native_gpu.sh`. It opens a private display, checks the presented pixels in both modes and resizes the window and source texture. A second test checks occlusion, alpha cutouts, texture cache updates and target resizing. The test uses immediate presentation on Mesa. It does not measure display latency.
