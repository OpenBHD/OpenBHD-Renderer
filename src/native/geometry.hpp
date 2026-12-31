#pragma once

#include <cstdint>
#include <memory>
#include <vector>

struct SDL_GPUDevice;
struct SDL_GPUTexture;

namespace obhd {
struct MeshVertex {
    float position[3];
    float uv[2];
    float normal[3];
    uint32_t color, material;
};

struct Camera {
    float lens[4], gain[4], haze[4], sun[4];
};

// Borrows the presenter's Vulkan device. Draw and destroy on the same thread.
// The caller must change revision whenever texels change, including map loads.
class Geometry {
    struct State;
    std::unique_ptr<State> state;

public:
    // Four pages fit the Vulkan minimum limits for fragment storage
    // descriptors and buffer range, including missions with 2K uniforms.
    static constexpr uint32_t pageBytes = 128u * 1024 * 1024;
    static constexpr uint32_t maxWords = 4 * (pageBytes / sizeof(uint32_t));
    explicit Geometry(SDL_GPUDevice *device);
    ~Geometry();
    Geometry(const Geometry &) = delete;
    Geometry &operator=(const Geometry &) = delete;

    // A frame can span many mesh buffers. Continue preserves depth. Foreground
    // resets depth but keeps the world color under the first-person model.
    enum class Step { Start, Landscape, Continue, Foreground };
    void record(const uint32_t *pixels, const float *depth, int width, int height, const Camera &camera,
                const std::vector<MeshVertex> &vertices, const std::vector<uint32_t> &texels,
                uint64_t revision, Step step);
    // Secondary cameras share material buffers but never their attachments.
    void prepare(int width, int height);
    void pushCamera();
    SDL_GPUTexture *popCamera();
    SDL_GPUTexture *alternate();
    SDL_GPUTexture *snapshot();
    void shade(float focal, float horizon);
    SDL_GPUTexture *image() const;
    SDL_GPUTexture *visibility() const;
    void read(uint32_t *pixels, float *depth, int width, int height);

    // In-place BGRA and reciprocal depth, tightly packed, top row first.
    void draw(uint32_t *pixels, float *depth, int width, int height, const Camera &camera,
              const std::vector<MeshVertex> &vertices, const std::vector<uint32_t> &texels,
              uint64_t revision);
};
} // namespace obhd
