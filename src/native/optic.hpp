#pragma once
#include "fullscreen.hpp"

namespace obhd {
class Optic {
    SDL_GPUDevice *device;
    SDL_GPUGraphicsPipeline *pipeline;
    SDL_GPUSampler *sampler;

  public:
    explicit Optic(SDL_GPUDevice *gpu) : device(gpu) {
        pipeline = fullscreen(device, SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, spirv::optic,
                              sizeof(spirv::optic), 1);
        SDL_GPUSamplerCreateInfo info{};
        sampler = SDL_CreateGPUSampler(device, &info);
        if (!sampler) {
            SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
            throw std::runtime_error(SDL_GetError());
        }
    }
    ~Optic() {
        SDL_ReleaseGPUSampler(device, sampler);
        SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
    }
    Optic(const Optic &) = delete;
    Optic &operator=(const Optic &) = delete;
    void draw(SDL_GPUTexture *destination, SDL_GPUTexture *view, int x, int y, float radius, float dot) {
        if (!destination || !view || destination == view)
            throw std::invalid_argument("Invalid lens surfaces");
        struct Aperture {
            Sint32 x, y;
            float radius, dot;
        } aperture{x, y, radius, dot};
        auto cmd = checkFullscreen(SDL_AcquireGPUCommandBuffer(device), "Acquire optic commands");
        SDL_PushGPUFragmentUniformData(cmd, 0, &aperture, sizeof(aperture));
        SDL_GPUColorTargetInfo out{};
        out.texture = destination;
        out.load_op = SDL_GPU_LOADOP_LOAD;
        out.store_op = SDL_GPU_STOREOP_STORE;
        auto pass = SDL_BeginGPURenderPass(cmd, &out, 1, nullptr);
        if (!pass) {
            SDL_CancelGPUCommandBuffer(cmd);
            throw std::runtime_error(SDL_GetError());
        }
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        SDL_GPUTextureSamplerBinding image{view, sampler};
        SDL_BindGPUFragmentSamplers(pass, 0, &image, 1);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
        checkFullscreen(SDL_SubmitGPUCommandBuffer(cmd), "Submit optic");
    }
};
} // namespace obhd
