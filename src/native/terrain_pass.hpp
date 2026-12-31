#pragma once
#include "fullscreen.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace obhd {
// Flags in the high byte: wet, relief, enhanced, classic and visible.
// Slope and projected shadow are two unsigned normalized 16-bit values.
struct GroundPixel {
    uint32_t colorFlags;
    float distance, footprint;
    uint32_t slopeShadow;
};
struct GroundLight {
    float gain[3], density, land[3], repeat, haze[3], focal, x, y, east, north;
};
struct GroundMip {
    int width;
    const float *data;
};
static_assert(sizeof(GroundPixel) == 16 && sizeof(GroundLight) == 64);

class Ground {
    SDL_GPUDevice *device;
    SDL_GPUGraphicsPipeline *pipeline;
    SDL_GPUSampler *sampler;
    SDL_GPUTexture *pixels = nullptr, *detail = nullptr;
    SDL_GPUTransferBuffer *staging = nullptr;
    Uint32 capacity = 0;
    int width = 0, height = 0, mipWidth = 0;
    uint64_t cached = 0;
    bool valid = false;

    void allocate(SDL_GPUTexture *&texture, SDL_GPUTextureFormat format, int w, int h, int levels) {
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.format = format;
        info.width = w;
        info.height = h;
        info.layer_count_or_depth = 1;
        info.num_levels = levels;
        auto next = checkFullscreen(SDL_CreateGPUTexture(device, &info), "Create terrain texture");
        if (texture) SDL_ReleaseGPUTexture(device, texture);
        texture = next;
    }

    void stage(const void *field, Uint32 bytes, const std::vector<GroundMip> &levels, bool change) {
        Uint32 needed = bytes;
        if (change) {
            if (levels.empty()) needed += sizeof(float);
            for (auto &level : levels) needed += level.width * level.width * sizeof(float);
        }
        if (capacity < needed) {
            SDL_GPUTransferBufferCreateInfo info{};
            info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            info.size = needed;
            auto next = checkFullscreen(SDL_CreateGPUTransferBuffer(device, &info),
                                        "Allocate terrain staging");
            if (staging) SDL_ReleaseGPUTransferBuffer(device, staging);
            staging = next;
            capacity = needed;
        }
        auto dst = static_cast<Uint8 *>(checkFullscreen(SDL_MapGPUTransferBuffer(device, staging, true),
                                                        "Map terrain staging"));
        std::memcpy(dst, field, bytes);
        if (change) {
            if (levels.empty()) std::memset(dst + bytes, 0, sizeof(float));
            for (auto &level : levels) {
                Uint32 count = level.width * level.width * sizeof(float);
                std::memcpy(dst + bytes, level.data, count);
                bytes += count;
            }
        }
        SDL_UnmapGPUTransferBuffer(device, staging);
    }

public:
    explicit Ground(SDL_GPUDevice *gpu) : device(gpu) {
        if (!device) throw std::invalid_argument("Missing terrain device");
        pipeline = fullscreen(device, SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM,
                              spirv::terrain, sizeof(spirv::terrain), 2);
        SDL_GPUSamplerCreateInfo info{};
        info.max_lod = 12;
        sampler = SDL_CreateGPUSampler(device, &info);
        if (!sampler) {
            SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
            throw std::runtime_error(SDL_GetError());
        }
    }
    ~Ground() {
        if (staging) SDL_ReleaseGPUTransferBuffer(device, staging);
        if (pixels) SDL_ReleaseGPUTexture(device, pixels);
        if (detail) SDL_ReleaseGPUTexture(device, detail);
        SDL_ReleaseGPUSampler(device, sampler);
        SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
    }
    Ground(const Ground &) = delete;
    Ground &operator=(const Ground &) = delete;

    // Field is tightly packed GroundPixel data in raster order. Change revision
    // when switching maps or replacing detail texels, including preset changes.
    void draw(SDL_GPUTexture *dst, int w, int h, const void *field, const GroundLight &light,
              const std::vector<GroundMip> &levels, uint64_t revision) {
        if (!dst || !field || w <= 0 || h <= 0 || w > 16384 || h > 16384 ||
            w*h > 64*1024*1024 || !(light.focal > 0) || levels.size() > 12)
            throw std::invalid_argument("Invalid terrain view");
        int size = levels.empty() ? 1 : levels.front().width;
        if (size <= 0 || size > 2048 || (size & (size-1)))
            throw std::invalid_argument("Invalid terrain detail width");
        int expected = size;
        for (auto &level : levels) {
            if (!level.data || level.width != expected || expected == 0)
                throw std::invalid_argument("Invalid terrain mip level");
            expected /= 2;
        }
        if (w != width || h != height) {
            allocate(pixels, SDL_GPU_TEXTUREFORMAT_R32G32B32A32_UINT, w, h, 1);
            width = w;
            height = h;
        }
        bool change = !valid || revision != cached || mipWidth != size;
        if (change) {
            valid = false;
            allocate(detail, SDL_GPU_TEXTUREFORMAT_R32_FLOAT, size, size,
                     std::max(1, int(levels.size())));
            mipWidth = size;
        }
        Uint32 bytes = Uint32(w*h) * sizeof(GroundPixel);
        stage(field, bytes, levels, change);
        auto cmd = checkFullscreen(SDL_AcquireGPUCommandBuffer(device), "Acquire terrain commands");
        auto copy = SDL_BeginGPUCopyPass(cmd);
        if (!copy) {
            SDL_CancelGPUCommandBuffer(cmd);
            throw std::runtime_error(SDL_GetError());
        }
        SDL_GPUTextureTransferInfo from{staging, 0, Uint32(w), Uint32(h)};
        SDL_GPUTextureRegion to{pixels, 0, 0, 0, 0, 0, Uint32(w), Uint32(h), 1};
        SDL_UploadToGPUTexture(copy, &from, &to, true);
        if (change) {
            Uint32 side = size;
            for (Uint32 i = 0; i < std::max(1u, Uint32(levels.size())); ++i) {
                from = {staging, bytes, side, side};
                to = {detail, i, 0, 0, 0, 0, side, side, 1};
                SDL_UploadToGPUTexture(copy, &from, &to, false);
                bytes += side * side * sizeof(float);
                side /= 2;
            }
        }
        SDL_EndGPUCopyPass(copy);
        SDL_PushGPUFragmentUniformData(cmd, 0, &light, sizeof(light));
        SDL_GPUColorTargetInfo out{};
        out.texture = dst;
        out.load_op = SDL_GPU_LOADOP_LOAD;
        out.store_op = SDL_GPU_STOREOP_STORE;
        auto pass = SDL_BeginGPURenderPass(cmd, &out, 1, nullptr);
        if (!pass) {
            SDL_CancelGPUCommandBuffer(cmd);
            throw std::runtime_error(SDL_GetError());
        }
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        SDL_GPUTextureSamplerBinding inputs[] = {{pixels, sampler}, {detail, sampler}};
        SDL_BindGPUFragmentSamplers(pass, 0, inputs, 2);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
        checkFullscreen(SDL_SubmitGPUCommandBuffer(cmd), "Submit terrain");
        cached = revision;
        valid = true;
    }
};
} // namespace obhd
