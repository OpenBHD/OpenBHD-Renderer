#pragma once
#include "fullscreen.hpp"
#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace obhd {
// Preserve the world's sky before foreground rendering clears its depth.
// Two low-resolution grids alternate through three highlight blur passes.
class Night {
    static constexpr auto scalar = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;
    SDL_GPUDevice *device;
    SDL_GPUSampler *sampler = nullptr;
    SDL_GPUGraphicsPipeline *insert = nullptr, *blur = nullptr, *finish = nullptr;
    SDL_GPUTexture *world = nullptr, *grid = nullptr, *temp = nullptr;
    int width = 0, height = 0, stride = 0;
    bool ready = false;

    void freeImages() {
        for (auto img : {world, grid, temp})
            if (img) SDL_ReleaseGPUTexture(device, img);
        world = grid = temp = nullptr;
        width = height = 0;
    }

    void resize(int w, int h) {
        if (w == width && h == height) return;
        freeImages();
        stride = std::max(2, h / 80);
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = scalar;
        info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.layer_count_or_depth = info.num_levels = 1;
        info.width = w;
        info.height = h;
        world = checkFullscreen(SDL_CreateGPUTexture(device, &info), "Create night sky mask");
        info.width = (w + stride - 1) / stride + 2;
        info.height = (h + stride - 1) / stride + 2;
        grid = checkFullscreen(SDL_CreateGPUTexture(device, &info), "Create glow grid");
        temp = checkFullscreen(SDL_CreateGPUTexture(device, &info), "Create glow scratch");
        width = w;
        height = h;
    }

    void release() {
        freeImages();
        for (auto pipeline : {insert, blur, finish})
            if (pipeline) SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
        if (sampler) SDL_ReleaseGPUSampler(device, sampler);
    }

    void render(SDL_GPUCommandBuffer *cmd, SDL_GPUGraphicsPipeline *pipeline, SDL_GPUTexture *dst,
                std::initializer_list<SDL_GPUTexture *> inputs, const void *params) {
        SDL_PushGPUFragmentUniformData(cmd, 0, params, 16);
        SDL_GPUColorTargetInfo out{};
        out.texture = dst;
        out.load_op = pipeline == insert ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_DONT_CARE;
        out.cycle = pipeline != insert;
        out.store_op = SDL_GPU_STOREOP_STORE;
        auto pass = SDL_BeginGPURenderPass(cmd, &out, 1, nullptr);
        if (!pass) {
            SDL_CancelGPUCommandBuffer(cmd);
            throw std::runtime_error(SDL_GetError());
        }
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        SDL_GPUTextureSamplerBinding bindings[4]{};
        Uint32 count = 0;
        for (auto image : inputs) bindings[count++] = {image, sampler};
        SDL_BindGPUFragmentSamplers(pass, 0, bindings, count);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
    }

public:
    explicit Night(SDL_GPUDevice *gpu) : device(gpu) {
        if (!device) throw std::invalid_argument("Missing night vision device");
        try {
            SDL_GPUSamplerCreateInfo info{};
            sampler = checkFullscreen(SDL_CreateGPUSampler(device, &info), "Create night sampler");
            insert = fullscreen(device, scalar, spirv::night_lens, sizeof(spirv::night_lens), 1);
            blur = fullscreen(device, scalar, spirv::night_glow, sizeof(spirv::night_glow), 1);
            finish = fullscreen(device, SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM,
                                spirv::night, sizeof(spirv::night), 4);
        } catch (...) {
            release();
            throw;
        }
    }
    ~Night() { release(); }
    Night(const Night &) = delete;
    Night &operator=(const Night &) = delete;

    void remember(SDL_GPUTexture *worldVisibility, int w, int h) {
        ready = false;
        if (!worldVisibility || w <= 0 || h <= 0 || w > 16384 || h > 16384)
            throw std::invalid_argument("Invalid night world");
        resize(w, h);
        auto cmd = checkFullscreen(SDL_AcquireGPUCommandBuffer(device), "Acquire night mask commands");
        auto copy = SDL_BeginGPUCopyPass(cmd);
        if (!copy) {
            SDL_CancelGPUCommandBuffer(cmd);
            throw std::runtime_error(SDL_GetError());
        }
        SDL_GPUTextureLocation src{}, dst{};
        src.texture = worldVisibility;
        dst.texture = world;
        SDL_CopyGPUTextureToTexture(copy, &src, &dst, w, h, 1, true);
        SDL_EndGPUCopyPass(copy);
        checkFullscreen(SDL_SubmitGPUCommandBuffer(cmd), "Submit night mask");
        ready = true;
    }

    void lens(SDL_GPUTexture *lensVisibility, int x, int y, float radius) {
        if (!ready || !lensVisibility || !(radius > 0) || !std::isfinite(radius))
            throw std::invalid_argument("Invalid night lens");
        struct Aperture {
            Sint32 x, y;
            float radius, padding;
        } aperture{x, y, radius, 0};
        auto cmd = checkFullscreen(SDL_AcquireGPUCommandBuffer(device), "Acquire night lens commands");
        render(cmd, insert, world, {lensVisibility}, &aperture);
        checkFullscreen(SDL_SubmitGPUCommandBuffer(cmd), "Submit night lens");
    }

    void draw(SDL_GPUTexture *dst, SDL_GPUTexture *src, SDL_GPUTexture *viewmodelVisibility,
              int w, int h) {
        if (!ready || !dst || !src || !viewmodelVisibility || dst == src ||
            dst == viewmodelVisibility || w != width || h != height)
            throw std::invalid_argument("Invalid night surfaces");
        auto cmd = checkFullscreen(SDL_AcquireGPUCommandBuffer(device), "Acquire night commands");
        Sint32 block[4] = {stride}, filter[4]{};
        render(cmd, blur, grid, {src}, block);
        render(cmd, blur, temp, {grid}, filter);
        render(cmd, blur, grid, {temp}, filter);
        render(cmd, blur, temp, {grid}, filter);
        render(cmd, finish, dst, {src, world, viewmodelVisibility, temp}, block);
        checkFullscreen(SDL_SubmitGPUCommandBuffer(cmd), "Submit night vision");
        ready = false;
    }
};
} // namespace obhd
