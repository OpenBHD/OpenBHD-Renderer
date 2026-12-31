#pragma once
#include "fullscreen.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace obhd {
class SkyPass {
    // Two 256-square cloud planes, each with nine mip levels.
    static constexpr Uint32 chain = (256 * 256 * 4 - 1) / 3;
    static constexpr Uint32 lines = (2 * chain + 255) / 256;
    SDL_GPUDevice *device;
    SDL_GPUGraphicsPipeline *pipeline = nullptr;
    SDL_GPUSampler *sampler = nullptr;
    SDL_GPUTransferBuffer *staging = nullptr;
    SDL_GPUTexture *rows = nullptr, *clouds = nullptr;
    Uint32 height = 0;
    std::vector<uint32_t> cached;
    bool ready = false;

    SDL_GPUTexture *texture(SDL_GPUTextureFormat format, Uint32 w, Uint32 h) {
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = format;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.layer_count_or_depth = info.num_levels = 1;
        info.width = w;
        info.height = h;
        return checkFullscreen(SDL_CreateGPUTexture(device, &info), "Create sky texture");
    }

    void reserve(Uint32 h) {
        if (h <= height) return;
        auto next = texture(SDL_GPU_TEXTUREFORMAT_R32G32B32A32_UINT, 4, h);
        SDL_GPUTransferBufferCreateInfo buffer{};
        buffer.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        buffer.size = h * 64 + lines * 1024;
        auto src = SDL_CreateGPUTransferBuffer(device, &buffer);
        if (!src) {
            SDL_ReleaseGPUTexture(device, next);
            throw std::runtime_error(SDL_GetError());
        }
        if (rows) SDL_ReleaseGPUTexture(device, rows);
        if (staging) SDL_ReleaseGPUTransferBuffer(device, staging);
        rows = next;
        staging = src;
        height = h;
    }

    void release() {
        if (staging) SDL_ReleaseGPUTransferBuffer(device, staging);
        if (rows) SDL_ReleaseGPUTexture(device, rows);
        if (clouds) SDL_ReleaseGPUTexture(device, clouds);
        if (sampler) SDL_ReleaseGPUSampler(device, sampler);
        if (pipeline) SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
    }

public:
    explicit SkyPass(SDL_GPUDevice *gpu) : device(gpu) {
        if (!device) throw std::invalid_argument("Missing sky device");
        try {
            pipeline = fullscreen(device, SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, spirv::sky,
                                  sizeof(spirv::sky), 2);
            SDL_GPUSamplerCreateInfo info{};
            sampler = checkFullscreen(SDL_CreateGPUSampler(device, &info), "Create sky sampler");
            clouds = texture(SDL_GPU_TEXTUREFORMAT_R32_UINT, 256, lines);
        } catch (...) {
            release();
            throw;
        }
    }
    ~SkyPass() { release(); }
    SkyPass(const SkyPass &) = delete;
    SkyPass &operator=(const SkyPass &) = delete;

    void draw(SDL_GPUTexture *dst, int w, int h, const std::vector<uint32_t> &words) {
        if (!dst || w < 1 || h < 1 || w > 16384 || h > 16384 || words.size() < size_t(h) * 16)
            throw std::invalid_argument("Invalid sky view");
        Uint32 count = Uint32(h) * 16;
        auto size = words.size() - count;
        if (size != 0 && size != chain && size != chain * 2)
            throw std::invalid_argument("Invalid sky mip count");
        reserve(h);
        auto mips = words.begin() + count;
        bool changed = !ready || size != cached.size() || !std::equal(mips, words.end(), cached.begin());
        if (changed) {
            ready = false;
            cached.assign(mips, words.end());
        }
        auto ptr = static_cast<Uint8 *>(checkFullscreen(SDL_MapGPUTransferBuffer(device, staging, true),
                                                        "Map sky staging"));
        std::memcpy(ptr, words.data(), count * 4);
        Uint32 cloudRows = (Uint32(size) + 255) / 256;
        if (changed && size) {
            std::memcpy(ptr + count * 4, cached.data(), size * 4);
            std::memset(ptr + words.size() * 4, 0, cloudRows * 1024 - size * 4);
        }
        SDL_UnmapGPUTransferBuffer(device, staging);

        auto cmd = checkFullscreen(SDL_AcquireGPUCommandBuffer(device), "Acquire sky commands");
        try {
            auto copy = checkFullscreen(SDL_BeginGPUCopyPass(cmd), "Begin sky transfer");
            SDL_GPUTextureTransferInfo from{staging, 0, 4, Uint32(h)};
            SDL_GPUTextureRegion to{rows, 0, 0, 0, 0, 0, 4, Uint32(h), 1};
            SDL_UploadToGPUTexture(copy, &from, &to, true);
            if (changed && size) {
                from = {staging, count * 4, 256, cloudRows};
                to = {clouds, 0, 0, 0, 0, 0, 256, cloudRows, 1};
                SDL_UploadToGPUTexture(copy, &from, &to, true);
            }
            SDL_EndGPUCopyPass(copy);
            Uint32 params[4] = {Uint32(size), 0, 0, 0};
            SDL_PushGPUFragmentUniformData(cmd, 0, params, sizeof(params));
            SDL_GPUColorTargetInfo out{};
            out.texture = dst;
            out.load_op = SDL_GPU_LOADOP_DONT_CARE;
            out.store_op = SDL_GPU_STOREOP_STORE;
            out.cycle = true;
            auto pass = checkFullscreen(SDL_BeginGPURenderPass(cmd, &out, 1, nullptr), "Begin sky pass");
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            SDL_GPUTextureSamplerBinding inputs[] = {{rows, sampler}, {clouds, sampler}};
            SDL_BindGPUFragmentSamplers(pass, 0, inputs, 2);
            SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
            SDL_EndGPURenderPass(pass);
        } catch (...) {
            SDL_CancelGPUCommandBuffer(cmd);
            throw;
        }
        checkFullscreen(SDL_SubmitGPUCommandBuffer(cmd), "Submit sky pass");
        ready = true;
    }
};
} // namespace obhd
