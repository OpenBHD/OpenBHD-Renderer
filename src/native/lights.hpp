#pragma once
#include "obhd_spirv.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace obhd {
// Camera coordinates, RGB packed as 0xRRGGBB. Zero width denotes a fire pool.
// A nonzero axis selects the tripod reflector instead of a cylindrical lamp.
struct Light {
    float x, y, z, radius, power, width, height;
    uint32_t rgb;
    float axisX = 0, axisY = 0, axisZ = 0;
};

class Lights {
    struct Source {
        float camera[4], center[4], axis[4], tint[4];
    };
    struct Draw {
        SDL_Rect bounds;
        Source source;
    };
    std::vector<Draw> batch;
    SDL_GPUDevice *device;
    SDL_GPUGraphicsPipeline *pipeline = nullptr;
    SDL_GPUSampler *sampler = nullptr;
    SDL_GPUTexture *albedo = nullptr;
    int width = 0, height = 0;

    template<typename T>
    static T checked(T value, const char *operation) {
        if (!value) throw std::runtime_error(std::string(operation) + ": " + SDL_GetError());
        return value;
    }

    void resize(int w, int h) {
        if (w == width && h == height) return;
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = w;
        info.height = h;
        info.layer_count_or_depth = info.num_levels = 1;
        auto next = checked(SDL_CreateGPUTexture(device, &info), "Create light input");
        if (albedo) SDL_ReleaseGPUTexture(device, albedo);
        albedo = next;
        width = w;
        height = h;
    }

    void append(const Light &l, int w, int h, float focal, float horizon) {
        if (!(l.power > 0 && l.radius > 0 && l.z > -l.radius && l.width >= 0) ||
            !std::isfinite(l.x+l.y+l.z+l.radius+l.power+l.width+l.height+l.axisX+l.axisY+l.axisZ))
            return;
        // Project the enclosing box, preserving lights that straddle the near plane.
        float nearScale = focal / std::max(.035f, l.z - l.radius);
        float farScale = focal / (l.z + l.radius);
        auto bound = [&](float origin, float v) {
            return origin + v * (v < 0 ? nearScale : farScale);
        };
        float left = bound(.5f*w, l.x - l.radius), right = -bound(-.5f*w, -l.x - l.radius);
        float top = bound(horizon, l.y - (l.width ? l.height : l.radius));
        float bottom = -bound(-horizon, -l.y - l.radius);
        if (l.width && l.z > .035f) {
            float x = .5f*w + focal*l.x/l.z, y = horizon + focal*l.y/l.z;
            float glow = std::max(2.f, focal*l.width*8/l.z);
            left = std::min(left, x - glow);
            right = std::max(right, x + glow + 1);
            top = std::min(top, y - glow);
            bottom = std::max(bottom, y + glow + 1);
        }
        int x0 = int(std::clamp(left, 0.f, float(w)));
        int x1 = int(std::ceil(std::clamp(right, 0.f, float(w))));
        int y0 = int(std::clamp(top, 0.f, float(h)));
        int y1 = int(std::ceil(std::clamp(bottom, 0.f, float(h))));
        if (x1 <= x0 || y1 <= y0) return;
        auto channel = [&](int shift) { return float((l.rgb >> shift) & 255)/255.f; };
        batch.push_back({{x0, y0, x1-x0, y1-y0},
                         {{.5f*w, horizon, focal, l.power},
                          {l.x, l.y, l.z, l.radius},
                          {l.axisX, l.axisY, l.axisZ, l.width},
                          {channel(16), channel(8), channel(0), l.height}}});
    }

public:
    explicit Lights(SDL_GPUDevice *gpu) : device(gpu) {
        if (!device) throw std::invalid_argument("Missing light device");
        SDL_GPUShaderCreateInfo shader{};
        shader.code = spirv::vertex;
        shader.code_size = sizeof(spirv::vertex);
        shader.format = SDL_GPU_SHADERFORMAT_SPIRV;
        shader.stage = SDL_GPU_SHADERSTAGE_VERTEX;
        shader.entrypoint = "main";
        auto vertex = checked(SDL_CreateGPUShader(device, &shader), "Create light vertex shader");
        shader.code = spirv::light;
        shader.code_size = sizeof(spirv::light);
        shader.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
        shader.num_uniform_buffers = 1;
        shader.num_samplers = 2;
        auto fragment = SDL_CreateGPUShader(device, &shader);
        if (!fragment) {
            SDL_ReleaseGPUShader(device, vertex);
            throw std::runtime_error(std::string("Create light fragment shader: ") + SDL_GetError());
        }
        SDL_GPUColorTargetDescription target{};
        target.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
        auto &blend = target.blend_state;
        blend.enable_blend = true;
        blend.src_color_blendfactor = blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        blend.src_alpha_blendfactor = blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        blend.color_blend_op = blend.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = vertex;
        info.fragment_shader = fragment;
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.target_info.color_target_descriptions = &target;
        info.target_info.num_color_targets = 1;
        pipeline = SDL_CreateGPUGraphicsPipeline(device, &info);
        SDL_ReleaseGPUShader(device, vertex);
        SDL_ReleaseGPUShader(device, fragment);
        checked(pipeline, "Create light pipeline");
        SDL_GPUSamplerCreateInfo sample{};
        sampler = SDL_CreateGPUSampler(device, &sample);
        if (!sampler) {
            SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
            throw std::runtime_error(std::string("Create light sampler: ") + SDL_GetError());
        }
    }
    ~Lights() {
        if (albedo) SDL_ReleaseGPUTexture(device, albedo);
        SDL_ReleaseGPUSampler(device, sampler);
        SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
    }
    Lights(const Lights &) = delete;
    Lights &operator=(const Lights &) = delete;

    void draw(SDL_GPUTexture *color, SDL_GPUTexture *depth, int w, int h, float focal, float horizon,
              const std::vector<Light> &lights) {
        if (lights.empty()) return;
        if (!color || !depth || w <= 0 || h <= 0 || !(focal > 0) || !std::isfinite(focal+horizon))
            throw std::invalid_argument("Invalid light targets");
        batch.clear();
        for (const auto &light : lights) append(light, w, h, focal, horizon);
        if (batch.empty()) return;
        resize(w, h);
        auto cmd = checked(SDL_AcquireGPUCommandBuffer(device), "Acquire light command buffer");
        try {
            // Read one immutable scene snapshot so overlapping pools add without
            // amplifying one another or reading the active color attachment.
            auto copy = checked(SDL_BeginGPUCopyPass(cmd), "Begin light transfer");
            SDL_GPUTextureLocation src{}, dst{};
            src.texture = color;
            dst.texture = albedo;
            SDL_CopyGPUTextureToTexture(copy, &src, &dst, w, h, 1, true);
            SDL_EndGPUCopyPass(copy);
            SDL_GPUColorTargetInfo target{};
            target.texture = color;
            target.load_op = SDL_GPU_LOADOP_LOAD;
            target.store_op = SDL_GPU_STOREOP_STORE;
            auto pass = checked(SDL_BeginGPURenderPass(cmd, &target, 1, nullptr), "Begin light pass");
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            SDL_GPUTextureSamplerBinding samples[] = {{depth, sampler}, {albedo, sampler}};
            SDL_BindGPUFragmentSamplers(pass, 0, samples, 2);
            for (const auto &draw : batch) {
                SDL_SetGPUScissor(pass, &draw.bounds);
                SDL_PushGPUFragmentUniformData(cmd, 0, &draw.source, sizeof(Source));
                SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
            }
            SDL_EndGPURenderPass(pass);
        } catch (...) {
            SDL_CancelGPUCommandBuffer(cmd);
            throw;
        }
        checked(SDL_SubmitGPUCommandBuffer(cmd), "Submit lights");
    }
};
} // namespace obhd
