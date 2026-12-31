#pragma once
#include "fullscreen.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace obhd {
class Submerged {
    SDL_GPUDevice *device;
    SDL_GPUGraphicsPipeline *pipeline;
    SDL_GPUSampler *sampler;
    SDL_GPUTexture *waves = nullptr;
    SDL_GPUTransferBuffer *staging = nullptr;
    Uint32 width = 0, height = 0;

    void upload(Uint32 w, Uint32 h, const float *wave) {
        Uint32 bytes = w * h * sizeof(float);
        if (width != w || height != h) {
            SDL_GPUTextureCreateInfo info{};
            info.type = SDL_GPU_TEXTURETYPE_2D;
            info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
            info.format = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;
            info.width = w;
            info.height = h;
            info.layer_count_or_depth = info.num_levels = 1;
            auto next = checkFullscreen(SDL_CreateGPUTexture(device, &info), "Create underwater waves");
            SDL_GPUTransferBufferCreateInfo buffer{};
            buffer.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            buffer.size = bytes;
            auto src = SDL_CreateGPUTransferBuffer(device, &buffer);
            if (!src) {
                SDL_ReleaseGPUTexture(device, next);
                throw std::runtime_error(SDL_GetError());
            }
            if (waves) SDL_ReleaseGPUTexture(device, waves);
            if (staging) SDL_ReleaseGPUTransferBuffer(device, staging);
            waves = next;
            staging = src;
            width = w;
            height = h;
        }
        auto dst = checkFullscreen(SDL_MapGPUTransferBuffer(device, staging, true), "Map underwater waves");
        std::memcpy(dst, wave, bytes);
        SDL_UnmapGPUTransferBuffer(device, staging);
    }

public:
    explicit Submerged(SDL_GPUDevice *gpu) : device(gpu) {
        if (!device) throw std::invalid_argument("Missing underwater device");
        pipeline = fullscreen(device, SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, spirv::submerged,
                              sizeof(spirv::submerged), 3);
        SDL_GPUSamplerCreateInfo info{};
        sampler = SDL_CreateGPUSampler(device, &info);
        if (!sampler) {
            SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
            throw std::runtime_error(SDL_GetError());
        }
    }
    ~Submerged() {
        if (waves) SDL_ReleaseGPUTexture(device, waves);
        if (staging) SDL_ReleaseGPUTransferBuffer(device, staging);
        SDL_ReleaseGPUSampler(device, sampler);
        SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
    }
    Submerged(const Submerged &) = delete;
    Submerged &operator=(const Submerged &) = delete;

    // Without a wave field only tint foreground pixels with positive depth.
    void draw(SDL_GPUTexture *dst, SDL_GPUTexture *color, SDL_GPUTexture *depth,
              int w, int h, float horizon, float focal, float amount, uint32_t fog, const float *wave) {
        if (!dst || !color || !depth || dst == color || dst == depth || color == depth ||
            w < 1 || h < 1 || w > 16384 || h > 16384 ||
            (wave && (!(focal > 0) || !(amount >= 0) || !std::isfinite(horizon + focal + amount))))
            throw std::invalid_argument("Invalid underwater view");
        if (wave) upload(w, h, wave);
        struct View {
            float horizon, focal, amount;
            Uint32 fog;
        } view{horizon, focal, wave ? amount : -1.f, fog};
        auto cmd = checkFullscreen(SDL_AcquireGPUCommandBuffer(device), "Acquire underwater commands");
        try {
            if (wave) {
                auto copy = checkFullscreen(SDL_BeginGPUCopyPass(cmd), "Begin underwater transfer");
                SDL_GPUTextureTransferInfo from{staging, 0, width, height};
                SDL_GPUTextureRegion to{waves, 0, 0, 0, 0, 0, width, height, 1};
                SDL_UploadToGPUTexture(copy, &from, &to, true);
                SDL_EndGPUCopyPass(copy);
            }
            SDL_PushGPUFragmentUniformData(cmd, 0, &view, sizeof(view));
            SDL_GPUColorTargetInfo out{};
            out.texture = dst;
            out.load_op = SDL_GPU_LOADOP_DONT_CARE;
            out.store_op = SDL_GPU_STOREOP_STORE;
            out.cycle = true;
            auto pass = checkFullscreen(SDL_BeginGPURenderPass(cmd, &out, 1, nullptr), "Begin underwater pass");
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            SDL_GPUTextureSamplerBinding inputs[] = {
                {color, sampler}, {depth, sampler}, {wave ? waves : depth, sampler}};
            SDL_BindGPUFragmentSamplers(pass, 0, inputs, 3);
            SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
            SDL_EndGPURenderPass(pass);
        } catch (...) {
            SDL_CancelGPUCommandBuffer(cmd);
            throw;
        }
        checkFullscreen(SDL_SubmitGPUCommandBuffer(cmd), "Submit underwater pass");
    }
};
} // namespace obhd
