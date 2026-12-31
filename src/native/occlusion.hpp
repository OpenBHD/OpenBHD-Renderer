#pragma once
#include "fullscreen.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <stdexcept>
#include <string>

namespace obhd {
// Borrow the presenter's device and the caller's command buffer. No fence or
// CPU transfer is needed between the geometry pass and the contact shadows.
class Occlusion {
    static constexpr auto gridFormat = SDL_GPU_TEXTUREFORMAT_R32G32_FLOAT;
    static constexpr auto colorFormat = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
    SDL_GPUDevice *device;
    SDL_GPUSampler *sampler = nullptr;
    SDL_GPUGraphicsPipeline *estimate = nullptr, *apply = nullptr;
    SDL_GPUTexture *grid = nullptr, *result = nullptr;
    int width = 0, height = 0;

    template<class T>
    static T checked(T value, const char *operation) {
        if (!value)
            throw std::runtime_error(std::string(operation) + ": " + SDL_GetError());
        return value;
    }

    void resize(int w, int h, int stride) {
        if (width == w && height == h) return;
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        info.layer_count_or_depth = info.num_levels = 1;
        info.format = gridFormat;
        info.width = (w + stride - 1) / stride;
        info.height = (h + stride - 1) / stride;
        auto taps = checked(SDL_CreateGPUTexture(device, &info), "Allocate AO taps");
        info.format = colorFormat;
        info.width = w;
        info.height = h;
        auto output = SDL_CreateGPUTexture(device, &info);
        if (!output) {
            SDL_ReleaseGPUTexture(device, taps);
            throw std::runtime_error(std::string("Allocate AO output: ") + SDL_GetError());
        }
        if (grid) SDL_ReleaseGPUTexture(device, grid);
        if (result) SDL_ReleaseGPUTexture(device, result);
        grid = taps;
        result = output;
        width = w;
        height = h;
    }

    void release() {
        if (grid) SDL_ReleaseGPUTexture(device, grid);
        if (result) SDL_ReleaseGPUTexture(device, result);
        if (estimate) SDL_ReleaseGPUGraphicsPipeline(device, estimate);
        if (apply) SDL_ReleaseGPUGraphicsPipeline(device, apply);
        if (sampler) SDL_ReleaseGPUSampler(device, sampler);
    }

public:
    explicit Occlusion(SDL_GPUDevice *gpu) : device(gpu) {
        if (!device) throw std::invalid_argument("Missing AO device");
        try {
            SDL_GPUSamplerCreateInfo info{};
            info.address_mode_u = info.address_mode_v = info.address_mode_w =
                SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
            sampler = checked(SDL_CreateGPUSampler(device, &info), "Create AO sampler");
            estimate = fullscreen(device, gridFormat, spirv::ao, sizeof(spirv::ao), 1);
            apply = fullscreen(device, colorFormat, spirv::ao_apply, sizeof(spirv::ao_apply), 3);
        } catch (...) {
            release();
            throw;
        }
    }
    ~Occlusion() { release(); }
    Occlusion(const Occlusion &) = delete;
    Occlusion &operator=(const Occlusion &) = delete;

    // Inputs are BGRA8 and R32F reciprocal forward depth. The returned texture
    // is borrowed until the next draw. The source depth is never modified.
    SDL_GPUTexture *draw(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *color,
                         SDL_GPUTexture *depth, int w, int h, float focal, float horizon) {
        if (!cmd || !color || !depth || color == result || w > 16384 || h > 16384)
            throw std::invalid_argument("Invalid AO inputs");
        if (w < 4 || h < 4 || !(focal > 0)) return color;
        int stride = std::clamp((h + 329) / 330, 2, 5);
        resize(w, h, stride);
        struct Params {
            float focal, horizon;
            Sint32 stride, padding;
        } params{focal, horizon, stride, 0};
        auto render = [&](SDL_GPUGraphicsPipeline *pipe, SDL_GPUTexture *target,
                          SDL_GPUTextureSamplerBinding *bindings, Uint32 count) {
            SDL_PushGPUFragmentUniformData(cmd, 0, &params, sizeof(params));
            SDL_GPUColorTargetInfo attachment{};
            attachment.texture = target;
            attachment.load_op = SDL_GPU_LOADOP_DONT_CARE;
            attachment.store_op = SDL_GPU_STOREOP_STORE;
            attachment.cycle = true;
            auto pass = checked(SDL_BeginGPURenderPass(cmd, &attachment, 1, nullptr), "Begin AO pass");
            SDL_BindGPUGraphicsPipeline(pass, pipe);
            SDL_BindGPUFragmentSamplers(pass, 0, bindings, count);
            SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
            SDL_EndGPURenderPass(pass);
        };
        SDL_GPUTextureSamplerBinding inputs[] = {{color, sampler}, {depth, sampler}, {grid, sampler}};
        render(estimate, grid, inputs + 1, 1);
        render(apply, result, inputs, 3);
        return result;
    }
};
} // namespace obhd
