#pragma once
#include "obhd_spirv.hpp"
#include <SDL3/SDL.h>
#include <cstring>
#include <stdexcept>
#include <string>

namespace obhd {
// The simulation supplies two RGBA32_UINT texels per pixel. A texture avoids
// the Vulkan storage buffer range limit at 4K. Keep floats as raw bits so
// reciprocal depth can be compared exactly, including at the shoreline.
class Water {
    SDL_GPUDevice *device;
    SDL_GPUGraphicsPipeline *pipeline = nullptr;
    SDL_GPUSampler *sampler = nullptr;
    SDL_GPUTexture *waves = nullptr;
    SDL_GPUTransferBuffer *staging = nullptr;
    Uint32 width = 0, height = 0;

    template<class T>
    static T checked(T value, const char *operation) {
        if (!value)
            throw std::runtime_error(std::string(operation) + ": " + SDL_GetError());
        return value;
    }

    void initialize() {
        SDL_GPUShaderCreateInfo shader{};
        shader.code = spirv::vertex;
        shader.code_size = sizeof(spirv::vertex);
        shader.format = SDL_GPU_SHADERFORMAT_SPIRV;
        shader.stage = SDL_GPU_SHADERSTAGE_VERTEX;
        shader.entrypoint = "main";
        auto vertex = checked(SDL_CreateGPUShader(device, &shader), "Create water vertex shader");
        shader.code = spirv::water;
        shader.code_size = sizeof(spirv::water);
        shader.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
        shader.num_samplers = 4;
        auto fragment = SDL_CreateGPUShader(device, &shader);
        if (!fragment) {
            SDL_ReleaseGPUShader(device, vertex);
            throw std::runtime_error(std::string("Create water fragment shader: ") + SDL_GetError());
        }
        SDL_GPUColorTargetDescription target{};
        target.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = vertex;
        info.fragment_shader = fragment;
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.target_info.color_target_descriptions = &target;
        info.target_info.num_color_targets = 1;
        pipeline = SDL_CreateGPUGraphicsPipeline(device, &info);
        SDL_ReleaseGPUShader(device, vertex);
        SDL_ReleaseGPUShader(device, fragment);
        checked(pipeline, "Create water pipeline");
    }

    void resize(Uint32 w, Uint32 h, Uint32 bytes) {
        if (w == width && h == height) return;
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.format = SDL_GPU_TEXTUREFORMAT_R32G32B32A32_UINT;
        info.width = 2 * w;
        info.height = h;
        info.layer_count_or_depth = info.num_levels = 1;
        auto next = checked(SDL_CreateGPUTexture(device, &info), "Allocate wave texture");
        SDL_GPUTransferBufferCreateInfo buffer{};
        buffer.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        buffer.size = bytes;
        auto upload = SDL_CreateGPUTransferBuffer(device, &buffer);
        if (!upload) {
            SDL_ReleaseGPUTexture(device, next);
            throw std::runtime_error(std::string("Allocate wave staging: ") + SDL_GetError());
        }
        if (waves) SDL_ReleaseGPUTexture(device, waves);
        if (staging) SDL_ReleaseGPUTransferBuffer(device, staging);
        waves = next;
        staging = upload;
        width = w;
        height = h;
    }

public:
    explicit Water(SDL_GPUDevice *gpu) : device(gpu) {
        if (!device) throw std::invalid_argument("Missing water device");
        initialize();
        SDL_GPUSamplerCreateInfo info{};
        info.address_mode_u = info.address_mode_v = info.address_mode_w =
            SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler = SDL_CreateGPUSampler(device, &info);
        if (!sampler) {
            SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
            throw std::runtime_error(std::string("Create water sampler: ") + SDL_GetError());
        }
    }
    ~Water() {
        if (waves) SDL_ReleaseGPUTexture(device, waves);
        if (staging) SDL_ReleaseGPUTransferBuffer(device, staging);
        SDL_ReleaseGPUSampler(device, sampler);
        SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
    }
    Water(const Water &) = delete;
    Water &operator=(const Water &) = delete;

    void draw(SDL_GPUTexture *destination, SDL_GPUTexture *color, SDL_GPUTexture *depth,
              SDL_GPUTexture *reflection, int w, int h, const void *field) {
        if (!destination || !color || !depth || !reflection || !field || destination == color ||
            destination == depth || destination == reflection || w <= 0 || h <= 0 ||
            w > 8192 || h > 16384 || Uint64(w) * h * 32 > 0xffffffffu)
            throw std::invalid_argument("Invalid water inputs");
        Uint32 bytes = Uint32(w) * h * 32;
        resize(w, h, bytes);
        auto dst = checked(SDL_MapGPUTransferBuffer(device, staging, true), "Map wave staging");
        std::memcpy(dst, field, bytes);
        SDL_UnmapGPUTransferBuffer(device, staging);
        auto cmd = checked(SDL_AcquireGPUCommandBuffer(device), "Acquire water command buffer");
        try {
            auto copy = checked(SDL_BeginGPUCopyPass(cmd), "Begin wave transfer");
            SDL_GPUTextureTransferInfo from{staging, 0, 2 * width, height};
            SDL_GPUTextureRegion to{waves, 0, 0, 0, 0, 0, 2 * width, height, 1};
            SDL_UploadToGPUTexture(copy, &from, &to, true);
            SDL_EndGPUCopyPass(copy);

            SDL_GPUColorTargetInfo target{};
            target.texture = destination;
            target.load_op = SDL_GPU_LOADOP_DONT_CARE;
            target.store_op = SDL_GPU_STOREOP_STORE;
            target.cycle = true;
            auto pass = checked(SDL_BeginGPURenderPass(cmd, &target, 1, nullptr), "Begin water pass");
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            SDL_GPUTextureSamplerBinding inputs[] = {
                {color, sampler}, {depth, sampler}, {reflection, sampler}, {waves, sampler}};
            SDL_BindGPUFragmentSamplers(pass, 0, inputs, 4);
            SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
            SDL_EndGPURenderPass(pass);
        } catch (...) {
            SDL_CancelGPUCommandBuffer(cmd);
            throw;
        }
        checked(SDL_SubmitGPUCommandBuffer(cmd), "Submit water");
    }
};
} // namespace obhd
