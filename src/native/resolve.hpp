#pragma once
#include "fullscreen.hpp"

namespace obhd {
// The scene is rendered at an integer multiple of the chosen size.
// Average in linear light before the HUD or desktop scaling is applied.
class Resolve {
    SDL_GPUDevice *device;
    SDL_GPUGraphicsPipeline *pipeline;
    SDL_GPUSampler *sampler;
    SDL_GPUTexture *target = nullptr;
    int width = 0, height = 0;

  public:
    explicit Resolve(SDL_GPUDevice *gpu) : device(gpu) {
        pipeline = fullscreen(device, SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, spirv::resolve,
                              sizeof(spirv::resolve), 1);
        SDL_GPUSamplerCreateInfo info{};
        sampler = SDL_CreateGPUSampler(device, &info);
        if (!sampler) {
            SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
            throw std::runtime_error(SDL_GetError());
        }
    }
    ~Resolve() {
        if (target)
            SDL_ReleaseGPUTexture(device, target);
        SDL_ReleaseGPUSampler(device, sampler);
        SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
    }
    Resolve(const Resolve &) = delete;
    Resolve &operator=(const Resolve &) = delete;
    SDL_GPUTexture *draw(SDL_GPUTexture *source, int w, int h, int side) {
        if (!source || w < 1 || h < 1 || side < 2 || side > 4 || w > 7680 / side || h > 4320 / side)
            throw std::invalid_argument("Invalid supersample pass");
        if (width != w || height != h) {
            SDL_GPUTextureCreateInfo info{};
            info.type = SDL_GPU_TEXTURETYPE_2D;
            info.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
            info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
            info.width = w;
            info.height = h;
            info.layer_count_or_depth = info.num_levels = 1;
            auto next = checkFullscreen(SDL_CreateGPUTexture(device, &info), "Create resolve target");
            if (target)
                SDL_ReleaseGPUTexture(device, target);
            target = next;
            width = w;
            height = h;
        }
        auto cmd = checkFullscreen(SDL_AcquireGPUCommandBuffer(device), "Acquire resolve commands");
        const Sint32 params[4] = {side, 0, 0, 0};
        SDL_PushGPUFragmentUniformData(cmd, 0, params, sizeof(params));
        SDL_GPUColorTargetInfo out{};
        out.texture = target;
        out.load_op = SDL_GPU_LOADOP_DONT_CARE;
        out.store_op = SDL_GPU_STOREOP_STORE;
        auto pass = SDL_BeginGPURenderPass(cmd, &out, 1, nullptr);
        if (!pass) {
            SDL_CancelGPUCommandBuffer(cmd);
            throw std::runtime_error(SDL_GetError());
        }
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        SDL_GPUTextureSamplerBinding image{source, sampler};
        SDL_BindGPUFragmentSamplers(pass, 0, &image, 1);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
        checkFullscreen(SDL_SubmitGPUCommandBuffer(cmd), "Resolve supersampled scene");
        return target;
    }
};
} // namespace obhd
