#include "geometry.hpp"
#include "resolve.hpp"
#include "scene_passes.hpp"
#include "sky_pass.hpp"
#include "terrain_pass.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <memory>
#include <vector>

using namespace obhd;

// Use generated planes and triangles so this test runs without game archives.
static void verify(SDL_GPUDevice *device) {
    Geometry mesh(device);
    Optic optic(device);
    Resolve resolve(device);
    Sprites particles(device);
    SkyPass sky(device);
    Ground ground(device);
    Water water(device);
    Lights light(device);
    Bank bank(device);
    Submerged underwater(device);
    Night night(device);
    for (int w : {640, 362, 800}) {
        const int h = 360;
        const int i = (h / 4) * w + w / 2;
        std::vector<uint32_t> pixels(w * h, 0x112233);
        std::vector<float> depth(w * h, 0);
        Camera camera{{float(w), float(h), 180, 180}, {1, 1, 1, 0}, {}, {}};
        auto draw = [&](float z, uint32_t rgb, Geometry::Step step) {
            std::vector<MeshVertex> vertices;
            for (auto v : {std::pair<float, float>{-1, -1}, {1, -1}, {0, 0}})
                vertices.push_back({{v.first * z, v.second * z, z}, {}, {}, rgb, 0});
            mesh.record(pixels.data(), depth.data(), w, h, camera, vertices, {}, 0, step);
        };
        draw(2, 0xff0000, Geometry::Step::Start);
        draw(4, 0x00ff00, Geometry::Step::Continue);
        mesh.shade(180, 180);
        auto view = mesh.snapshot();
        // The camera pair must survive nested offscreen work and resizing.
        mesh.pushCamera();
        mesh.record(pixels.data(), depth.data(), 80, 64, {}, {}, {}, 0, Geometry::Step::Start);
        mesh.pushCamera();
        mesh.record(pixels.data(), depth.data(), 40, 32, {}, {}, {}, 0, Geometry::Step::Start);
        assert(mesh.popCamera());
        assert(mesh.popCamera());
        draw(4, 0x00ff00, Geometry::Step::Foreground);
        optic.draw(mesh.image(), view, w / 2, h / 4, 18, 2);
        auto downsampled = resolve.draw(mesh.image(), w / 2, h / 2, 2);
        assert(downsampled);
        // There is one explicit test download after all dependent passes.
        mesh.read(pixels.data(), depth.data(), w, h);
        assert((pixels[i] & 0xffffff) == 0xf42213);
        assert((pixels[i + 6] & 0xffffff) == 0xff0000);
        assert((pixels[i + 24] & 0xffffff) == 0x00ff00);
        assert(depth[i] == .25f && depth.back() == 0);
        assert((pixels.back() & 0xffffff) == 0x112233);
        std::printf("Vulkan scene %dx%d passed\n", w, h);
    }
}

// Exercise a non-power-of-two AO map on a diffuse sheet. Each texel
// covers 60 pixels. The centre texel is dark, the two ends are white.
static void lighting(SDL_GPUDevice *device) {
    Geometry mesh(device);
    constexpr int w = 180, h = 60;
    std::vector<uint32_t> pixels(w*h), data(31);
    std::vector<float> depth(w*h);
    Camera camera{{w, h, 90, 30}, {1, 1, 1, 0}, {}, {0, 0, -1, 0}};
    std::vector<MeshVertex> vertices;
    for (int corner : {0, 1, 2, 1, 3, 2}) {
        float u = float(corner & 1), v = float(corner >> 1);
        vertices.push_back({{2*u - 1, (2*v - 1)/3, 1}, {u, v}, {0, 0, -1}, 0, 1});
    }
    data[1] = data[11] = data[12] = 1;
    data[5] = 0x3f800000; // roughness 1
    data[8] = 15;
    data[13] = 14;
    data[14] = 0xffffc080;
    data[15] = data[26] = 1;
    data[25] = 3;
    data[27] = 28;
    data[28] = data[30] = 0xffffffff;
    for (int sun : {0, 1}) {
        camera.sun[3] = float(sun);
        std::fill(depth.begin(), depth.end(), 0.f);
        mesh.draw(pixels.data(), depth.data(), w, h, camera, vertices, data, 1);
        auto red = [&](int x) { return (pixels[30*w+x] >> 16) & 255; };
        std::printf("Sun %d red %u %u %u %u %u\n", sun, red(0), red(30), red(60), red(90), red(150));
        if (!sun) {
            assert(red(0) == red(30) && red(150) == red(30));
            assert(red(30) > red(60) && red(60) > red(90) && red(90) < 3);
        } else {
            assert(red(90) > 215); // Direct light remains in the cavity.
            assert(red(30) > red(90) && red(30) < 255);
        }
    }
}

int main() try {
    if (!SDL_Init(SDL_INIT_VIDEO))
        throw std::runtime_error(SDL_GetError());
    {
        std::unique_ptr<SDL_GPUDevice, decltype(&SDL_DestroyGPUDevice)> device(
            SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, "vulkan"), SDL_DestroyGPUDevice);
        if (!device)
            throw std::runtime_error(SDL_GetError());
        verify(device.get());
        lighting(device.get());
    }
    SDL_Quit();
} catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
