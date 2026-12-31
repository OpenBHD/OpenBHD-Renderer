#pragma once
#include "fullscreen.hpp"
#include <cmath>

namespace obhd {
// Rotate an overscanned world view before the foreground weapon and HUD.
class Bank {
    SDL_GPUDevice *device;
    SDL_GPUGraphicsPipeline *pipeline;
    SDL_GPUSampler *sampler;

public:
    explicit Bank(SDL_GPUDevice *gpu) : device(gpu) {
        if (!device) throw std::invalid_argument("Missing bank device");
        pipeline = fullscreen(device, SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, spirv::bank,
                              sizeof(spirv::bank), 2, SDL_GPU_TEXTUREFORMAT_R32_FLOAT);
        SDL_GPUSamplerCreateInfo info{};
        sampler = SDL_CreateGPUSampler(device, &info);
        if (!sampler) {
            SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
            throw std::runtime_error(SDL_GetError());
        }
    }
    ~Bank() {
        SDL_ReleaseGPUSampler(device, sampler);
        SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
    }
    Bank(const Bank &) = delete;
    Bank &operator=(const Bank &) = delete;

    void draw(SDL_GPUTexture *dstColor, SDL_GPUTexture *dstVisibility, SDL_GPUTexture *srcColor,
              SDL_GPUTexture *srcVisibility, int width, int height, double angle) {
        if (!dstColor || !dstVisibility || !srcColor || !srcVisibility ||
            dstColor == srcColor || dstVisibility == srcVisibility || dstColor == dstVisibility ||
            srcColor == srcVisibility || dstColor == srcVisibility || dstVisibility == srcColor ||
            width < 1 || height < 1 || !std::isfinite(angle))
            throw std::invalid_argument("Invalid bank view");
        float lens[4] = {.5f * width, .5f * height, float(std::cos(angle)), float(std::sin(angle))};
        auto cmd = checkFullscreen(SDL_AcquireGPUCommandBuffer(device), "Acquire bank commands");
        SDL_PushGPUFragmentUniformData(cmd, 0, lens, sizeof(lens));
        SDL_GPUColorTargetInfo targets[2]{};
        targets[0].texture = dstColor;
        targets[1].texture = dstVisibility;
        for (auto &out : targets) {
            out.load_op = SDL_GPU_LOADOP_DONT_CARE;
            out.store_op = SDL_GPU_STOREOP_STORE;
            out.cycle = true;
        }
        auto pass = SDL_BeginGPURenderPass(cmd, targets, 2, nullptr);
        if (!pass) {
            SDL_CancelGPUCommandBuffer(cmd);
            throw std::runtime_error(SDL_GetError());
        }
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        SDL_GPUTextureSamplerBinding inputs[] = {{srcColor, sampler}, {srcVisibility, sampler}};
        SDL_BindGPUFragmentSamplers(pass, 0, inputs, 2);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
        checkFullscreen(SDL_SubmitGPUCommandBuffer(cmd), "Submit bank view");
    }
};
} // namespace obhd
