#include "presenter.hpp"
#include "obhd_spirv.hpp"

#include <SDL3/SDL.h>
#include <cstring>
#include <stdexcept>
#include <string>

namespace obhd {
namespace {
template<class T>
T checked(T value, const char *operation) {
    if (!value)
        throw std::runtime_error(std::string(operation) + ": " + SDL_GetError());
    return value;
}

SDL_GPUShader *shader(SDL_GPUDevice *device, SDL_GPUShaderStage stage,
                      const Uint8 *bytes, size_t size) {
    SDL_GPUShaderCreateInfo info{};
    info.code = bytes;
    info.code_size = size;
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    info.entrypoint = "main";
    if (stage == SDL_GPU_SHADERSTAGE_FRAGMENT) {
        info.num_samplers = 2;
        info.num_uniform_buffers = 1;
    }
    return checked(SDL_CreateGPUShader(device, &info), "Create presentation shader");
}
} // namespace

struct Presenter::State {
    SDL_Window *window = nullptr;
    SDL_GPUDevice *device = nullptr;
    SDL_GPUShader *vert = nullptr, *frag = nullptr;
    SDL_GPUGraphicsPipeline *pipeline = nullptr;
    SDL_GPUSampler *sampler = nullptr;
    SDL_GPUTexture *frame = nullptr;
    SDL_GPUTransferBuffer *transfer = nullptr;
    Uint32 width = 0, height = 0;

    ~State() {
        if (!device) return;
        if (transfer) SDL_ReleaseGPUTransferBuffer(device, transfer);
        if (frame) SDL_ReleaseGPUTexture(device, frame);
        if (sampler) SDL_ReleaseGPUSampler(device, sampler);
        if (pipeline) SDL_ReleaseGPUGraphicsPipeline(device, pipeline);
        if (frag) SDL_ReleaseGPUShader(device, frag);
        if (vert) SDL_ReleaseGPUShader(device, vert);
        if (window) SDL_ReleaseWindowFromGPUDevice(device, window);
        SDL_DestroyGPUDevice(device);
    }

    void resize(Uint32 w, Uint32 h) {
        if (width == w && height == h) return;
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = w;
        info.height = h;
        info.layer_count_or_depth = info.num_levels = 1;
        auto image = checked(SDL_CreateGPUTexture(device, &info), "Create frame texture");
        SDL_GPUTransferBufferCreateInfo buffer{};
        buffer.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        buffer.size = w * h * 4;
        auto staging = SDL_CreateGPUTransferBuffer(device, &buffer);
        if (!staging) {
            SDL_ReleaseGPUTexture(device, image);
            throw std::runtime_error(std::string("Create upload buffer: ") + SDL_GetError());
        }
        if (transfer) SDL_ReleaseGPUTransferBuffer(device, transfer);
        if (frame) SDL_ReleaseGPUTexture(device, frame);
        transfer = staging;
        frame = image;
        width = w;
        height = h;
    }
};

Presenter::Presenter(SDL_Window *window) : state(std::make_unique<State>()) {
    static_assert(SDL_BYTEORDER == SDL_LIL_ENDIAN, "Frame uploads require BGRA byte order");
    if (!window) throw std::invalid_argument("Missing presentation window");
    auto &s = *state;
    s.device = checked(SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, "vulkan"),
                       "Create Vulkan device");
    checked(SDL_ClaimWindowForGPUDevice(s.device, window), "Claim Vulkan window");
    s.window = window;
    s.vert = shader(s.device, SDL_GPU_SHADERSTAGE_VERTEX, spirv::vertex, sizeof(spirv::vertex));
    s.frag = shader(s.device, SDL_GPU_SHADERSTAGE_FRAGMENT, spirv::fragment, sizeof(spirv::fragment));
    SDL_GPUColorTargetDescription color{};
    color.format = SDL_GetGPUSwapchainTextureFormat(s.device, window);
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = s.vert;
    info.fragment_shader = s.frag;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.target_info.color_target_descriptions = &color;
    info.target_info.num_color_targets = 1;
    s.pipeline = checked(SDL_CreateGPUGraphicsPipeline(s.device, &info), "Create Vulkan pipeline");
    SDL_GPUSamplerCreateInfo sampling{};
    sampling.address_mode_u = sampling.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampling.min_filter = sampling.mag_filter = SDL_GPU_FILTER_LINEAR;
    s.sampler = checked(SDL_CreateGPUSampler(s.device, &sampling), "Create presentation sampler");
}

Presenter::~Presenter() = default;
SDL_GPUDevice *Presenter::device() const { return state->device; }

void Presenter::draw(const uint32_t *pixels, int width, int height, bool enhanced, SDL_GPUTexture *scene) {
    if (!pixels || width <= 0 || height <= 0 || width > 16384 || height > 16384)
        throw std::invalid_argument("Invalid presentation frame");
    auto &s = *state;
    s.resize(width, height);
    // Cycle both resources so the previous frame may still be in flight.
    auto dst = checked(SDL_MapGPUTransferBuffer(s.device, s.transfer, true), "Map frame upload");
    std::memcpy(dst, pixels, size_t(width) * height * 4);
    SDL_UnmapGPUTransferBuffer(s.device, s.transfer);
    auto cmd = checked(SDL_AcquireGPUCommandBuffer(s.device), "Acquire Vulkan command buffer");
    SDL_GPUTexture *swap = nullptr;
    Uint32 w = 0, h = 0;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, s.window, &swap, &w, &h)) {
        std::string error = SDL_GetError();
        SDL_CancelGPUCommandBuffer(cmd);
        throw std::runtime_error("Acquire Vulkan image: " + error);
    }
    if (swap) {
        SDL_GPUTextureTransferInfo source{s.transfer, 0, s.width, s.height};
        SDL_GPUTextureRegion target{s.frame, 0, 0, 0, 0, 0, s.width, s.height, 1};
        auto copy = SDL_BeginGPUCopyPass(cmd);
        SDL_UploadToGPUTexture(copy, &source, &target, true);
        SDL_EndGPUCopyPass(copy);

        const float params[4] = {float(w), float(h), enhanced ? 1.f : 0.f, scene ? 1.f : 0.f};
        SDL_PushGPUFragmentUniformData(cmd, 0, params, sizeof(params));
        SDL_GPUColorTargetInfo out{};
        out.texture = swap;
        out.load_op = SDL_GPU_LOADOP_DONT_CARE;
        out.store_op = SDL_GPU_STOREOP_STORE;
        auto pass = SDL_BeginGPURenderPass(cmd, &out, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(pass, s.pipeline);
        SDL_GPUTextureSamplerBinding texture[]{{scene ? scene : s.frame, s.sampler}, {s.frame, s.sampler}};
        SDL_BindGPUFragmentSamplers(pass, 0, texture, 2);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
    }
    // Minimized windows may yield a null image. Always submit the command buffer.
    checked(SDL_SubmitGPUCommandBuffer(cmd), "Present Vulkan frame");
}
} // namespace obhd
