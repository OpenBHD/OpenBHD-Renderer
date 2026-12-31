#include "geometry.hpp"
#include "occlusion.hpp"
#include "obhd_spirv.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <string>

namespace obhd {
namespace {
constexpr auto colorFormat = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
constexpr auto visibilityFormat = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;
constexpr auto depthFormat = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;

template<class T>
T require(T result, const char *operation) {
    if (!result)
        throw std::runtime_error(std::string(operation) + ": " + SDL_GetError());
    return result;
}

SDL_GPUShader *shader(SDL_GPUDevice *device, SDL_GPUShaderStage stage,
                      const Uint8 *bytes, size_t size) {
    SDL_GPUShaderCreateInfo info{};
    info.code = bytes;
    info.code_size = size;
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    info.entrypoint = "main";
    info.num_uniform_buffers = 1;
    if (stage == SDL_GPU_SHADERSTAGE_FRAGMENT) {
        info.num_samplers = 1;
        info.num_storage_buffers = 4;
    }
    return require(SDL_CreateGPUShader(device, &info), "Create mesh shader");
}

struct Transfer {
    SDL_GPUDevice *device;
    SDL_GPUTransferBuffer *buffer = nullptr;
    Uint32 capacity = 0;
    ~Transfer() {
        if (buffer) SDL_ReleaseGPUTransferBuffer(device, buffer);
    }

    void reserve(Uint32 size, SDL_GPUTransferBufferUsage usage) {
        if (size <= capacity) return;
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = usage;
        info.size = size;
        auto next = require(SDL_CreateGPUTransferBuffer(device, &info), "Create mesh staging");
        if (buffer) SDL_ReleaseGPUTransferBuffer(device, buffer);
        buffer = next;
        capacity = size;
    }

    Uint8 *map(bool cycle = false) const {
        return static_cast<Uint8 *>(require(SDL_MapGPUTransferBuffer(device, buffer, cycle),
                                             "Map mesh staging"));
    }
};

struct Buffer {
    SDL_GPUDevice *device;
    SDL_GPUBuffer *buffer = nullptr;
    Uint32 capacity = 0;
    ~Buffer() {
        if (buffer) SDL_ReleaseGPUBuffer(device, buffer);
    }

    void reserve(Uint32 size, SDL_GPUBufferUsageFlags usage) {
        if (size <= capacity) return;
        SDL_GPUBufferCreateInfo info{};
        info.usage = usage;
        info.size = size;
        auto next = require(SDL_CreateGPUBuffer(device, &info), "Create mesh buffer");
        if (buffer) SDL_ReleaseGPUBuffer(device, buffer);
        buffer = next;
        capacity = size;
    }

    void write(SDL_GPUCopyPass *pass, const Transfer &source, Uint32 offset, Uint32 bytes) {
        SDL_GPUTransferBufferLocation from{source.buffer, offset};
        SDL_GPUBufferRegion to{buffer, 0, bytes};
        SDL_UploadToGPUBuffer(pass, &from, &to, false);
    }
};

// Vertex uploads fluctuate as objects enter and leave the frustum.
Uint32 reserveBytes(size_t size) {
    constexpr size_t page = 1024 * 1024;
    if (size > UINT32_MAX - page)
        throw std::length_error("Mesh pass exceeds GPU transfer limits");
    return Uint32((size + page - 1) / page * page);
}

struct Targets {
    SDL_GPUDevice *device;
    SDL_GPUTexture *color = nullptr, *visibility = nullptr, *terrain = nullptr, *depth = nullptr;
    Uint32 width = 0, height = 0;
    SDL_GPUTexture *scratch = nullptr, *copy = nullptr;
    SDL_GPUTexture *extra(SDL_GPUTexture *&slot) {
        if (slot) return slot;
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.width = width;
        info.height = height;
        info.layer_count_or_depth = info.num_levels = 1;
        info.format = colorFormat;
        info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        slot = require(SDL_CreateGPUTexture(device, &info), "Allocate post-process image");
        return slot;
    }
    void exchange(Targets &other) {
        std::swap(color, other.color);
        std::swap(visibility, other.visibility);
        std::swap(terrain, other.terrain);
        std::swap(depth, other.depth);
        std::swap(scratch, other.scratch);
        std::swap(copy, other.copy);
        std::swap(width, other.width);
        std::swap(height, other.height);
    }

    ~Targets() {
        for (auto image : {color, visibility, terrain, depth, scratch, copy})
            if (image) SDL_ReleaseGPUTexture(device, image);
    }

    void resize(Uint32 w, Uint32 h) {
        if (w == width && h == height) return;
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.width = w;
        info.height = h;
        info.layer_count_or_depth = info.num_levels = 1;
        auto make = [&](SDL_GPUTexture *&image, SDL_GPUTextureFormat format,
                        SDL_GPUTextureUsageFlags usage) {
            info.format = format;
            info.usage = usage;
            auto next = require(SDL_CreateGPUTexture(device, &info), "Create mesh target");
            if (image) SDL_ReleaseGPUTexture(device, image);
            image = next;
        };
        if (scratch) SDL_ReleaseGPUTexture(device, scratch);
        if (copy) SDL_ReleaseGPUTexture(device, copy);
        scratch = copy = nullptr;
        width = height = 0;
        make(color, colorFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
        make(visibility, visibilityFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
        make(terrain, visibilityFormat, SDL_GPU_TEXTUREUSAGE_SAMPLER);
        make(depth, depthFormat, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
        width = info.width;
        height = info.height;
    }
};
} // namespace

struct Geometry::State {
    SDL_GPUDevice *device;
    Targets targets;
    Transfer upload, download;
    std::unique_ptr<Occlusion> ao;
    SDL_GPUTexture *current = nullptr;
    Buffer mesh, materials[4];
    struct Layer {
        Targets targets;
        std::unique_ptr<Occlusion> ao;
        SDL_GPUTexture *current = nullptr;
        explicit Layer(SDL_GPUDevice *device) : targets{device} {}
    };
    std::unique_ptr<Layer> layers[4];
    unsigned level = 0;
    void exchange(unsigned i) {
        if (!layers[i]) layers[i] = std::make_unique<Layer>(device);
        auto &other = *layers[i];
        targets.exchange(other.targets);
        ao.swap(other.ao);
        std::swap(current, other.current);
    }
    SDL_GPUShader *vert = nullptr, *frag = nullptr;
    SDL_GPUGraphicsPipeline *pipeline = nullptr;
    SDL_GPUSampler *nearest = nullptr;
    uint64_t savedRevision = 0;
    size_t savedCount = SIZE_MAX;

    explicit State(SDL_GPUDevice *dev)
        : device(dev), targets{dev}, upload{dev}, download{dev}, mesh{dev}, materials{{dev},{dev},{dev},{dev}} {}

    ~State() {
        if (nearest) SDL_ReleaseGPUSampler(device, nearest);
        if (pipeline) SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
        if (frag) SDL_ReleaseGPUShader(device, frag);
        if (vert) SDL_ReleaseGPUShader(device, vert);
    }

    void render(SDL_GPUCommandBuffer *cmd, Uint32 w, Uint32 h, const Camera &camera,
                Uint32 vertices, Step step) {
        SDL_GPUColorTargetInfo outputs[2]{};
        outputs[0].texture = current;
        outputs[1].texture = targets.visibility;
        for (auto &target : outputs) {
            target.load_op = SDL_GPU_LOADOP_LOAD;
            target.store_op = SDL_GPU_STOREOP_STORE;
        }
        SDL_GPUDepthStencilTargetInfo depth{};
        depth.texture = targets.depth;
        depth.load_op = step == Step::Continue ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
        depth.store_op = SDL_GPU_STOREOP_STORE;
        depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        SDL_PushGPUVertexUniformData(cmd, 0, &camera, sizeof(camera));
        SDL_PushGPUFragmentUniformData(cmd, 0, &camera, sizeof(camera));
        auto pass = require(SDL_BeginGPURenderPass(cmd, outputs, 2, &depth), "Begin mesh pass");
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        SDL_GPUViewport view{0, 0, float(w), float(h), 0, 1};
        SDL_SetGPUViewport(pass, &view);
        SDL_Rect rect{0, 0, int(w), int(h)};
        SDL_SetGPUScissor(pass, &rect);
        SDL_GPUBufferBinding binding{mesh.buffer, 0};
        SDL_BindGPUVertexBuffers(pass, 0, &binding, 1);
        SDL_GPUTextureSamplerBinding sample{targets.terrain, nearest};
        SDL_BindGPUFragmentSamplers(pass, 0, &sample, 1);
        SDL_GPUBuffer *pages[4]{};
        for (int page = 0; page < 4; ++page)
            pages[page] = materials[page].buffer ? materials[page].buffer : materials[0].buffer;
        SDL_BindGPUFragmentStorageBuffers(pass, 0, pages, 4);
        SDL_DrawGPUPrimitives(pass, vertices, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
    }
};

Geometry::Geometry(SDL_GPUDevice *device)
    : state(std::make_unique<State>(require(device, "Missing Vulkan device"))) {
    static_assert(SDL_BYTEORDER == SDL_LIL_ENDIAN && sizeof(Camera) == 64 && sizeof(MeshVertex) == 40);
    auto &s = *state;
    s.vert = shader(device, SDL_GPU_SHADERSTAGE_VERTEX, spirv::mesh_vertex, sizeof(spirv::mesh_vertex));
    s.frag = shader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, spirv::mesh_fragment, sizeof(spirv::mesh_fragment));
    SDL_GPUVertexBufferDescription buffer{0, sizeof(MeshVertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
    SDL_GPUVertexAttribute attributes[] = {
        {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(MeshVertex, position)},
        {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(MeshVertex, uv)},
        {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(MeshVertex, normal)},
        {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_UINT, offsetof(MeshVertex, color)},
        {4, 0, SDL_GPU_VERTEXELEMENTFORMAT_UINT, offsetof(MeshVertex, material)}
    };
    SDL_GPUColorTargetDescription outputs[2]{};
    outputs[0].format = colorFormat;
    outputs[1].format = visibilityFormat;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = s.vert;
    info.fragment_shader = s.frag;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.vertex_input_state = {&buffer, 1, attributes, 5};
    info.depth_stencil_state.enable_depth_test = true;
    info.depth_stencil_state.enable_depth_write = true;
    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_GREATER;
    info.target_info.color_target_descriptions = outputs;
    info.target_info.num_color_targets = 2;
    info.target_info.has_depth_stencil_target = true;
    info.target_info.depth_stencil_format = depthFormat;
    s.pipeline = require(SDL_CreateGPUGraphicsPipeline(device, &info), "Create mesh pipeline");
    SDL_GPUSamplerCreateInfo sampler{};
    sampler.min_filter = sampler.mag_filter = SDL_GPU_FILTER_NEAREST;
    s.nearest = require(SDL_CreateGPUSampler(device, &sampler), "Create terrain depth sampler");
}

Geometry::~Geometry() = default;

void Geometry::record(const uint32_t *pixels, const float *depth, int width, int height, const Camera &camera,
                    const std::vector<MeshVertex> &vertices, const std::vector<uint32_t> &texels,
                    uint64_t revision, Step step) {
    if (!pixels || !depth || width <= 0 || height <= 0 || width > 16384 || height > 16384 ||
        vertices.size() % 3 != 0 || texels.size() > maxWords)
        throw std::invalid_argument("Invalid mesh pass");
    if (vertices.empty() && step == Step::Continue) return;

    auto &s = *state;
    const auto w = Uint32(width), h = Uint32(height);
    const Uint32 plane = w * h * 4;
    const size_t vertexBytes = vertices.size() * sizeof(MeshVertex);
    const size_t texelBytes = std::max<size_t>(16, texels.size() * sizeof(uint32_t));
    const bool changed = s.savedRevision != revision || s.savedCount != texels.size();

    bool start = step == Step::Start;
    bool clear = step != Step::Continue;
    if (!start && (!s.current || s.targets.width != w || s.targets.height != h))
        throw std::invalid_argument("Mismatched mesh pass");
    s.targets.resize(w, h);
    if (start) s.current = s.targets.color;
    const Uint32 vertexOffset = (start + clear) * plane;
    if (vertexBytes) s.mesh.reserve(reserveBytes(vertexBytes), SDL_GPU_BUFFERUSAGE_VERTEX);
    s.upload.reserve(reserveBytes(vertexOffset + vertexBytes), SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD);

    Transfer textureUpload{s.device};
    if (changed) {
        s.savedCount = SIZE_MAX;
        for (size_t off = 0; off < texelBytes; off += pageBytes) {
            const size_t bytes = std::min<size_t>(texelBytes - off, pageBytes);
            s.materials[off / pageBytes].reserve(reserveBytes(bytes), SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ);
        }
        textureUpload.reserve(Uint32(texelBytes), SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD);
        auto data = textureUpload.map();
        if (texelBytes == 16) std::memset(data, 0, 16);
        if (!texels.empty()) std::memcpy(data, texels.data(), texels.size() * sizeof(uint32_t));
        SDL_UnmapGPUTransferBuffer(s.device, textureUpload.buffer);
    }

    auto dst = s.upload.map(true);
    if (start) std::memcpy(dst, pixels, plane);
    if (clear) std::memcpy(dst + (start ? plane : 0), depth, plane);
    if (vertexBytes) std::memcpy(dst + vertexOffset, vertices.data(), vertexBytes);
    SDL_UnmapGPUTransferBuffer(s.device, s.upload.buffer);

    SDL_GPUTextureRegion color{s.targets.color, 0, 0, 0, 0, 0, w, h, 1};
    SDL_GPUTextureRegion visibility{s.targets.visibility, 0, 0, 0, 0, 0, w, h, 1};
    SDL_GPUTextureRegion terrain{s.targets.terrain, 0, 0, 0, 0, 0, w, h, 1};
    SDL_GPUTextureTransferInfo rgb{s.upload.buffer, 0, w, h};
    SDL_GPUTextureTransferInfo z{s.upload.buffer, start ? plane : 0, w, h};
    auto cmd = require(SDL_AcquireGPUCommandBuffer(s.device), "Acquire mesh commands");
    try {
        auto copy = require(SDL_BeginGPUCopyPass(cmd), "Begin mesh upload");
        if (vertexBytes) s.mesh.write(copy, s.upload, vertexOffset, Uint32(vertexBytes));
        if (changed) {
            for (size_t off = 0; off < texelBytes; off += pageBytes) {
                const size_t bytes = std::min<size_t>(texelBytes - off, pageBytes);
                s.materials[off / pageBytes].write(copy, textureUpload, Uint32(off), Uint32(bytes));
            }
        }
        if (start) SDL_UploadToGPUTexture(copy, &rgb, &color, false);
        // Read terrain independently so rejected fragments preserve both background planes.
        if (clear) SDL_UploadToGPUTexture(copy, &z, &terrain, false);
        if (clear) SDL_UploadToGPUTexture(copy, &z, &visibility, false);
        SDL_EndGPUCopyPass(copy);

        if (vertexBytes) s.render(cmd, w, h, camera, Uint32(vertices.size()), step);
    } catch (...) {
        SDL_CancelGPUCommandBuffer(cmd);
        throw;
    }
    require(SDL_SubmitGPUCommandBuffer(cmd), "Submit mesh pass");
    s.savedRevision = revision;
    s.savedCount = texels.size();
}

SDL_GPUTexture *Geometry::image() const { return state->current; }

SDL_GPUTexture *Geometry::visibility() const { return state->targets.visibility; }

void Geometry::prepare(int width, int height) {
    if (width <= 0 || height <= 0 || width > 16384 || height > 16384)
        throw std::invalid_argument("Invalid camera size");
    state->targets.resize(width, height);
    state->current = state->targets.color;
}

void Geometry::pushCamera() {
    auto &s = *state;
    if (s.level >= 4) throw std::logic_error("Invalid secondary camera");
    s.exchange(s.level);
    ++s.level;
    s.current = nullptr;
}

SDL_GPUTexture *Geometry::popCamera() {
    auto &s = *state;
    if (!s.level || !s.current) throw std::logic_error("Missing camera image");
    auto result = s.current;
    s.exchange(--s.level);
    return result;
}

SDL_GPUTexture *Geometry::alternate() {
    auto &s = *state;
    if (!s.current) throw std::logic_error("Missing frame for composition");
    auto scratch = s.targets.extra(s.targets.scratch);
    s.current = s.current == scratch ? s.targets.color : scratch;
    return s.current;
}

SDL_GPUTexture *Geometry::snapshot() {
    auto &s = *state;
    if (!s.current) throw std::logic_error("Missing scene for optic");
    auto texture = s.targets.extra(s.targets.copy);
    SDL_GPUTextureLocation from{}, to{};
    from.texture = s.current;
    to.texture = texture;
    auto cmd = require(SDL_AcquireGPUCommandBuffer(s.device), "Acquire snapshot commands");
    auto pass = SDL_BeginGPUCopyPass(cmd);
    if (!pass) {
        SDL_CancelGPUCommandBuffer(cmd);
        throw std::runtime_error(SDL_GetError());
    }
    SDL_CopyGPUTextureToTexture(pass, &from, &to, s.targets.width, s.targets.height, 1, true);
    SDL_EndGPUCopyPass(pass);
    require(SDL_SubmitGPUCommandBuffer(cmd), "Copy scene for optic");
    return texture;
}

void Geometry::shade(float focal, float horizon) {
    auto &s = *state;
    if (!s.current || s.current != s.targets.color)
        throw std::logic_error("Occlusion needs an unshaded scene");
    if (!s.ao) s.ao = std::make_unique<Occlusion>(s.device);
    auto cmd = require(SDL_AcquireGPUCommandBuffer(s.device), "Acquire occlusion commands");
    try {
        s.current = s.ao->draw(cmd, s.current, s.targets.visibility, s.targets.width, s.targets.height,
                               focal, horizon);
    } catch (...) {
        SDL_CancelGPUCommandBuffer(cmd);
        throw;
    }
    require(SDL_SubmitGPUCommandBuffer(cmd), "Submit occlusion");
}

void Geometry::read(uint32_t *pixels, float *depth, int width, int height) {
    auto &s = *state;
    const Uint32 w = s.targets.width, h = s.targets.height;
    if (!s.current || !pixels || !depth || int(w) != width || int(h) != height)
        throw std::invalid_argument("Mismatched readback");
    const Uint32 plane = w * h * 4;
    s.download.reserve(plane * 2, SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD);
    SDL_GPUTextureRegion color{s.current, 0, 0, 0, 0, 0, w, h, 1};
    SDL_GPUTextureRegion visibility{s.targets.visibility, 0, 0, 0, 0, 0, w, h, 1};
    SDL_GPUTextureTransferInfo rgb{s.download.buffer, 0, w, h};
    SDL_GPUTextureTransferInfo z{s.download.buffer, plane, w, h};
    auto cmd = require(SDL_AcquireGPUCommandBuffer(s.device), "Acquire readback commands");
    try {
        auto copy = require(SDL_BeginGPUCopyPass(cmd), "Begin mesh readback");
        SDL_DownloadFromGPUTexture(copy, &color, &rgb);
        SDL_DownloadFromGPUTexture(copy, &visibility, &z);
        SDL_EndGPUCopyPass(copy);
    } catch (...) {
        SDL_CancelGPUCommandBuffer(cmd);
        throw;
    }

    // The next software effect samples this pass immediately. No concurrent
    // users of these attachments or staging buffers remain after this fence.
    auto fence = require(SDL_SubmitGPUCommandBufferAndAcquireFence(cmd), "Submit mesh commands");
    bool completed = SDL_WaitForGPUFences(s.device, true, &fence, 1);
    SDL_ReleaseGPUFence(s.device, fence);
    require(completed, "Wait for mesh readback");
    auto src = s.download.map();
    std::memcpy(pixels, src, plane);
    std::memcpy(depth, src + plane, plane);
    SDL_UnmapGPUTransferBuffer(s.device, s.download.buffer);
}

void Geometry::draw(uint32_t *pixels, float *depth, int width, int height, const Camera &camera,
                    const std::vector<MeshVertex> &vertices, const std::vector<uint32_t> &texels,
                    uint64_t revision) {
    record(pixels, depth, width, height, camera, vertices, texels, revision, Step::Start);
    if (!vertices.empty()) read(pixels, depth, width, height);
}
} // namespace obhd
