#pragma once
#include "obhd_spirv.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace obhd {
struct Sprite {
    const uint32_t *pixels;
    int width, height;
    float x, y, z, cs, sn, size, opacity, softness;
    uint32_t tint;
    bool additive;
};

// One instance per sprite and one copy of each source image in the batch.
// The caller retains the images until draw returns, including on map changes.
class Sprites {
    struct Instance {
        float center[4], basis[4];
        Uint32 image[4];
    };
    struct Buffer {
        SDL_GPUBuffer *handle = nullptr;
        Uint32 capacity = 0;
    };
    SDL_GPUDevice *device;
    SDL_GPUGraphicsPipeline *pipeline = nullptr;
    SDL_GPUSampler *sampler = nullptr;
    SDL_GPUTransferBuffer *staging = nullptr;
    Uint32 capacity = 0;
    Buffer instances, images;
    std::vector<Instance> quads;
    std::vector<Uint32> atlas;

    template<typename T>
    static T checked(T value, const char *operation) {
        if (!value)
            throw std::runtime_error(std::string(operation) + ": " + SDL_GetError());
        return value;
    }

    void reserve(Buffer &buffer, Uint32 bytes, SDL_GPUBufferUsageFlags usage) {
        if (bytes <= buffer.capacity) return;
        SDL_GPUBufferCreateInfo info{};
        info.size = (std::max)(bytes, buffer.capacity * 2);
        info.usage = usage;
        auto next = checked(SDL_CreateGPUBuffer(device, &info), "Create sprite buffer");
        if (buffer.handle) SDL_ReleaseGPUBuffer(device, buffer.handle);
        buffer = {next, info.size};
    }

    void stage(Uint32 vertices, Uint32 pixels) {
        reserve(instances, vertices, SDL_GPU_BUFFERUSAGE_VERTEX);
        reserve(images, pixels, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
        if (vertices + pixels > capacity) {
            SDL_GPUTransferBufferCreateInfo info{};
            info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            info.size = instances.capacity + images.capacity;
            auto next = checked(SDL_CreateGPUTransferBuffer(device, &info), "Create sprite transfer");
            if (staging) SDL_ReleaseGPUTransferBuffer(device, staging);
            staging = next;
            capacity = info.size;
        }
        auto dst = static_cast<Uint8 *>(checked(SDL_MapGPUTransferBuffer(device, staging, true),
                                                "Map sprite transfer"));
        std::memcpy(dst, quads.data(), vertices);
        std::memcpy(dst + vertices, atlas.data(), pixels);
        SDL_UnmapGPUTransferBuffer(device, staging);
    }

    void pack(const std::vector<Sprite> &sprites) {
        quads.clear();
        atlas.clear();
        struct Image {
            Uint32 offset;
            int width, height;
        };
        std::unordered_map<const uint32_t *, Image> offsets;
        for (const auto &s : sprites) {
            if (!s.pixels || s.width < 1 || s.height < 1 || s.width > 256 || s.height > 256 ||
                !(s.opacity > 0 && s.z > 0 && s.size > 0) ||
                !std::isfinite(s.x + s.y + s.z + s.cs + s.sn + s.size + s.opacity + s.softness))
                continue;
            auto [entry, inserted] = offsets.try_emplace(s.pixels, Image{Uint32(atlas.size()), s.width, s.height});
            auto count = Uint32(s.width * s.height);
            if (inserted) {
                if (atlas.size() + count > 32u * 1024 * 1024)
                    throw std::length_error("Sprite textures exceed 128 MiB");
                atlas.insert(atlas.end(), s.pixels, s.pixels + count);
            } else if (entry->second.width != s.width || entry->second.height != s.height) {
                throw std::invalid_argument("Inconsistent sprite image dimensions");
            }
            if (quads.size() >= 1024u * 1024) throw std::length_error("Too many sprites");
            quads.push_back({{s.x, s.y, s.z, s.size}, {s.cs, s.sn, s.opacity, s.softness},
                             {entry->second.offset, Uint32(s.width), Uint32(s.height),
                              (s.tint & 0xffffffu) | (s.additive ? 0x80000000u : 0u)}});
        }
    }

    void initialize() {
        SDL_GPUShaderCreateInfo shader{};
        shader.code = spirv::sprite_vertex;
        shader.code_size = sizeof(spirv::sprite_vertex);
        shader.format = SDL_GPU_SHADERFORMAT_SPIRV;
        shader.stage = SDL_GPU_SHADERSTAGE_VERTEX;
        shader.entrypoint = "main";
        shader.num_uniform_buffers = 1;
        auto vertex = checked(SDL_CreateGPUShader(device, &shader), "Create sprite vertex shader");
        shader.code = spirv::sprite_fragment;
        shader.code_size = sizeof(spirv::sprite_fragment);
        shader.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
        shader.num_uniform_buffers = 0;
        shader.num_samplers = shader.num_storage_buffers = 1;
        auto fragment = SDL_CreateGPUShader(device, &shader);
        if (!fragment) {
            SDL_ReleaseGPUShader(device, vertex);
            throw std::runtime_error(std::string("Create sprite fragment shader: ") + SDL_GetError());
        }
        SDL_GPUVertexBufferDescription buffer{0, sizeof(Instance), SDL_GPU_VERTEXINPUTRATE_INSTANCE, 0};
        SDL_GPUVertexAttribute attributes[] = {
            {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 0},
            {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 16},
            {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_UINT4, 32}};
        SDL_GPUColorTargetDescription target{};
        target.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
        auto &blend = target.blend_state;
        blend.enable_blend = true;
        blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        blend.src_alpha_blendfactor = blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
        blend.color_blend_op = blend.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = vertex;
        info.fragment_shader = fragment;
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
        info.vertex_input_state.vertex_buffer_descriptions = &buffer;
        info.vertex_input_state.num_vertex_buffers = 1;
        info.vertex_input_state.vertex_attributes = attributes;
        info.vertex_input_state.num_vertex_attributes = 3;
        info.target_info.color_target_descriptions = &target;
        info.target_info.num_color_targets = 1;
        pipeline = SDL_CreateGPUGraphicsPipeline(device, &info);
        SDL_ReleaseGPUShader(device, vertex);
        SDL_ReleaseGPUShader(device, fragment);
        checked(pipeline, "Create sprite pipeline");
    }

public:
    explicit Sprites(SDL_GPUDevice *gpu) : device(gpu) {
        if (!device) throw std::invalid_argument("Missing sprite device");
        initialize();
        SDL_GPUSamplerCreateInfo info{};
        info.address_mode_u = info.address_mode_v = info.address_mode_w =
            SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler = SDL_CreateGPUSampler(device, &info);
        if (!sampler) {
            SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
            throw std::runtime_error(std::string("Create sprite sampler: ") + SDL_GetError());
        }
    }
    ~Sprites() {
        if (staging) SDL_ReleaseGPUTransferBuffer(device, staging);
        if (instances.handle) SDL_ReleaseGPUBuffer(device, instances.handle);
        if (images.handle) SDL_ReleaseGPUBuffer(device, images.handle);
        SDL_ReleaseGPUSampler(device, sampler);
        SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
    }
    Sprites(const Sprites &) = delete;
    Sprites &operator=(const Sprites &) = delete;

    void draw(SDL_GPUTexture *color, SDL_GPUTexture *depth, int w, int h,
              const std::vector<Sprite> &sprites) {
        if (sprites.empty()) return;
        if (!color || !depth || w <= 0 || h <= 0)
            throw std::invalid_argument("Invalid sprite targets");
        pack(sprites);
        if (quads.empty()) return;
        auto vertices = Uint32(quads.size() * sizeof(Instance));
        auto pixels = Uint32(atlas.size() * sizeof(Uint32));
        stage(vertices, pixels);
        auto cmd = checked(SDL_AcquireGPUCommandBuffer(device), "Acquire sprite command buffer");
        try {
            auto copy = checked(SDL_BeginGPUCopyPass(cmd), "Begin sprite transfer");
            SDL_GPUTransferBufferLocation source{staging, 0};
            SDL_GPUBufferRegion quadsRegion{instances.handle, 0, vertices};
            SDL_GPUBufferRegion imageRegion{images.handle, 0, pixels};
            SDL_UploadToGPUBuffer(copy, &source, &quadsRegion, true);
            source.offset = vertices;
            SDL_UploadToGPUBuffer(copy, &source, &imageRegion, true);
            SDL_EndGPUCopyPass(copy);

            float scale[4] = {2.f / w, -2.f / h, 0, 0};
            SDL_PushGPUVertexUniformData(cmd, 0, scale, sizeof(scale));
            SDL_GPUColorTargetInfo target{};
            target.texture = color;
            target.load_op = SDL_GPU_LOADOP_LOAD;
            target.store_op = SDL_GPU_STOREOP_STORE;
            auto pass = checked(SDL_BeginGPURenderPass(cmd, &target, 1, nullptr), "Begin sprite pass");
            SDL_BindGPUGraphicsPipeline(pass, pipeline);
            SDL_GPUBufferBinding binding{instances.handle, 0};
            SDL_BindGPUVertexBuffers(pass, 0, &binding, 1);
            SDL_GPUTextureSamplerBinding sample{depth, sampler};
            SDL_BindGPUFragmentSamplers(pass, 0, &sample, 1);
            SDL_BindGPUFragmentStorageBuffers(pass, 0, &images.handle, 1);
            SDL_DrawGPUPrimitives(pass, 4, Uint32(quads.size()), 0, 0);
            SDL_EndGPURenderPass(pass);
        } catch (...) {
            SDL_CancelGPUCommandBuffer(cmd);
            throw;
        }
        checked(SDL_SubmitGPUCommandBuffer(cmd), "Submit sprites");
    }
};
} // namespace obhd
