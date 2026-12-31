#pragma once
#include "obhd_spirv.hpp"
#include <SDL3/SDL.h>
#include <stdexcept>
#include <string>

namespace obhd {
template <class T> T checkFullscreen(T value, const char *operation) {
    if (!value)
        throw std::runtime_error(std::string(operation) + ": " + SDL_GetError());
    return value;
}

inline SDL_GPUGraphicsPipeline *fullscreen(SDL_GPUDevice *device, SDL_GPUTextureFormat format,
                                           const Uint8 *code, size_t bytes, Uint32 samplers,
                                           SDL_GPUTextureFormat secondary = SDL_GPU_TEXTUREFORMAT_INVALID) {
    SDL_GPUShaderCreateInfo shader{};
    shader.code = spirv::vertex;
    shader.code_size = sizeof(spirv::vertex);
    shader.format = SDL_GPU_SHADERFORMAT_SPIRV;
    shader.stage = SDL_GPU_SHADERSTAGE_VERTEX;
    shader.entrypoint = "main";
    auto vertex =
        checkFullscreen(SDL_CreateGPUShader(device, &shader), "Create fullscreen vertex shader");
    shader.code = code;
    shader.code_size = bytes;
    shader.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
    shader.num_samplers = samplers;
    shader.num_uniform_buffers = 1;
    auto fragment = SDL_CreateGPUShader(device, &shader);
    if (!fragment) {
        SDL_ReleaseGPUShader(device, vertex);
        throw std::runtime_error(std::string("Create fullscreen fragment shader: ") + SDL_GetError());
    }
    SDL_GPUColorTargetDescription color[2]{};
    color[0].format = format;
    color[1].format = secondary;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vertex;
    info.fragment_shader = fragment;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.target_info.color_target_descriptions = color;
    info.target_info.num_color_targets = secondary == SDL_GPU_TEXTUREFORMAT_INVALID ? 1 : 2;
    auto value = SDL_CreateGPUGraphicsPipeline(device, &info);
    SDL_ReleaseGPUShader(device, vertex);
    SDL_ReleaseGPUShader(device, fragment);
    return checkFullscreen(value, "Create fullscreen pipeline");
}

} // namespace obhd
