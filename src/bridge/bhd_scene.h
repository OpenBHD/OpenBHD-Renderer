#pragma once
#include <cstdlib>
#include <cstdio>
#include <chrono>
#include "bhd_timer.h"
#include <bhd_triangle.h>
#include <bhd_light.h>
#include <bhd_resolve.h>
#include <bhd_tone.h>
#include <bhd_edges.h>
#include <bhd_weights.h>
#include <bhd_blend.h>
#include "bhd_material.h"
#include "bhd_smaa.h"
#include <cstring>

namespace dxvk {
class BhdScene {
    using Clock = std::chrono::steady_clock;
    DxvkDevice *device;
    FILE *trace = nullptr;
    Clock::time_point last = Clock::now();
    BhdTimer timer;
    const DxvkPipelineLayout *layout = nullptr;
    VkPipeline lighting = VK_NULL_HANDLE, resolve = VK_NULL_HANDLE, tone = VK_NULL_HANDLE;
    VkPipeline edges = VK_NULL_HANDLE, weights = VK_NULL_HANDLE;
    std::unordered_map<VkFormat, VkPipeline> blend;
    Rc<DxvkImage> material, area, search;

    // Retain one set of full-resolution targets per main and combined PiP view.
    // LUTs and graphics pipelines are shared across resolutions.
    struct Targets {
        Rc<DxvkImage> scene, light, hdr, mapped, edges, weights;
        bool matches(VkFormat format, VkExtent3D size) const {
            return scene && scene->info().extent == size && scene->info().format == format;
        }
    } current, spare;
    bool warned = false;
    bool unavailable = false;

    static Rc<DxvkImageView> view(const Rc<DxvkImage> &image, bool target, bool depth = false) {
        DxvkImageViewKey key = {};
        key.viewType = VK_IMAGE_VIEW_TYPE_2D;
        key.format = image->info().format;
        key.aspects = depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
        key.mipCount = key.layerCount = 1;
        key.usage = target ? VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT : VK_IMAGE_USAGE_SAMPLED_BIT;
        key.layout = image->pickLayout(target ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
                                              : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        return image->createView(key);
    }

    Rc<DxvkImage> image(VkFormat format, VkExtent3D size, bool target, const char *name) {
        DxvkImageCreateInfo info = {};
        info.format = format;
        info.sampleCount = VK_SAMPLE_COUNT_1_BIT;
        info.extent = size;
        info.mipLevels = info.numLayers = 1;
        info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | (target ? VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT
                                                          : VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        info.stages = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                      (target ? VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
                              : VK_PIPELINE_STAGE_TRANSFER_BIT);
        info.access = VK_ACCESS_SHADER_READ_BIT | (target ? VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT
                                                          : VK_ACCESS_TRANSFER_WRITE_BIT);
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        info.debugName = name;
        return device->createImage(info, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    }

    template <typename T, size_t N>
    Rc<DxvkImage> upload(DxvkContext *ctx, DxvkStagingBuffer &staging, VkFormat format,
                         VkExtent3D size, const char *name, const T (&data)[N], size_t bytes = N) {
        static_assert(sizeof(T) == 1);
        auto texture = image(format, size, false, name);
        auto slice = staging.alloc(bytes);
        std::memcpy(slice.mapPtr(0), data, bytes);
        // DXVK aligns only subsequent mip and layer offsets. Rows stay tightly packed.
        ctx->uploadImage(texture, slice.buffer(), slice.offset(), 256, format);
        return texture;
    }

    template <size_t N> VkPipeline pipeline(VkFormat format, const uint32_t (&shader)[N]) {
        util::DxvkBuiltInGraphicsState state = {};
        state.vs = util::DxvkBuiltInShaderStage(bhd_triangle, nullptr);
        state.fs = util::DxvkBuiltInShaderStage(shader, nullptr);
        state.colorFormats[0] = format;
        return device->createBuiltInGraphicsPipeline(layout, state);
    }

    void prepare(DxvkContext *ctx, VkFormat format, VkExtent3D size) {
        constexpr auto rgba = VK_FORMAT_R8G8B8A8_UNORM;
        constexpr auto rg = VK_FORMAT_R8G8_UNORM;
        constexpr auto wide = VK_FORMAT_R16G16B16A16_SFLOAT;
        if (!layout) {
            DxvkDescriptorSetLayoutBinding bindings[] = {
                {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT},
                {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT},
                {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT},
                {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT}};
            layout = device->createBuiltInPipelineLayout(DxvkPipelineLayoutFlag::UsesSamplerHeap,
                                                         VK_SHADER_STAGE_FRAGMENT_BIT,
                                                         sizeof(Camera), 4, bindings);
            lighting = pipeline(rgba, bhd_light);
            resolve = pipeline(wide, bhd_resolve);
            tone = pipeline(rgba, bhd_tone);
            edges = pipeline(rg, bhd_edges);
            weights = pipeline(rgba, bhd_weights);
            static_assert(sizeof(bhdMaterial) == 1024 * 1024 * 4 + 1);
            static_assert(sizeof(areaTexBytes) == 160 * 560 * 2);
            static_assert(sizeof(searchTexBytes) == 64 * 16);
            DxvkStagingBuffer staging(Rc<DxvkDevice>(device), 256u * 1024u);
            material = upload(ctx, staging, rgba, {1024, 1024, 1}, "BHD terrain", bhdMaterial,
                              sizeof(bhdMaterial) - 1);
            area = upload(ctx, staging, rg, {160, 560, 1}, "SMAA area", areaTexBytes);
            search = upload(ctx, staging, VK_FORMAT_R8_UNORM, {64, 16, 1}, "SMAA search",
                            searchTexBytes);
        }
        if (!blend.count(format))
            blend.emplace(format, pipeline(format, bhd_blend));
        if (current.matches(format, size))
            return;
        if (spare.matches(format, size)) {
            std::swap(current, spare);
            return;
        }
        spare = std::move(current);
        current.scene = image(format, size, false, "BHD scene");
        current.light = image(rgba, {(size.width + 1) / 2, (size.height + 1) / 2, 1}, true,
                              "BHD indirect light");
        current.hdr = image(wide, size, true, "BHD HDR");
        current.mapped = image(rgba, size, true, "BHD tone mapped");
        current.edges = image(rg, size, true, "SMAA edges");
        current.weights = image(rgba, size, true, "SMAA weights");
        Logger::info(str::format("BHD Vulkan: depth lighting, HDR and SMAA 1x ", size.width, "x",
                                 size.height));
    }

  public:
    unsigned frames = 0;
    struct Camera {
        float sx, sy, projection, offset;
        int width, height;
        unsigned frame, padding;
        Matrix4 inverseView;
        Vector4 sun;
    } camera = {};
    static_assert(sizeof(Camera) == 112);
    unsigned draws = 0;
    bool needsGeometrySample() const { return draws < 24 || trace; }
    bool done = false;
    bool bypass = false;
    explicit BhdScene(DxvkDevice *dev) : device(dev), timer(dev) {
        if (std::getenv("BHD_PROFILE") && sizeof(void *) == 4) {
            trace = std::fopen("bhd-frames.csv", "w");
            if (auto log = std::fopen("bhd-gpu.csv", "w"))
                std::fclose(log);
            bypass = std::getenv("BHD_BYPASS") != nullptr;
        }
        Logger::info("BHD Vulkan scene renderer");
    }
    void begin() {
        if (trace) {
            auto now = Clock::now();
            double dt = std::chrono::duration<double, std::milli>(now - last).count();
            fprintf(trace, "frame,%u,%.4f,%u,%d\n", frames, dt, draws, int(done));
            if (!(frames % 120))
                fflush(trace);
            last = now;
        }
        draws = 0;
        frames++;
        done = false;
    }
    ~BhdScene() {
        if (trace)
            fclose(trace);
        auto vk = device->vkd();
        for (auto pipe : {lighting, resolve, tone, edges, weights})
            if (pipe)
                vk->vkDestroyPipeline(vk->device(), pipe, nullptr);
        for (auto &entry : blend)
            vk->vkDestroyPipeline(vk->device(), entry.second, nullptr);
    }

    bool available() const { return !unavailable; }
    void draw(DxvkContext *ctx, const Rc<DxvkImage> &color, const Rc<DxvkImage> &depth,
              Camera params) {
        if (unavailable)
            return;
        if (color->info().sampleCount != VK_SAMPLE_COUNT_1_BIT ||
            depth->info().sampleCount != VK_SAMPLE_COUNT_1_BIT ||
            !(depth->info().usage & VK_IMAGE_USAGE_SAMPLED_BIT)) {
            if (!warned)
                Logger::warn(
                    "BHD Vulkan: unsupported depth or multisampling, keeping original color");
            warned = true;
            return;
        }
        auto size = color->info().extent;
        try {
            prepare(ctx, color->info().format, size);
        } catch (const DxvkError &error) {
            Logger::err(str::format("BHD Vulkan: scene pass disabled. ", error.message()));
            unavailable = true;
            return;
        }
        VkImageSubresourceLayers layers = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        ctx->copyImage(current.scene, layers, {}, color, layers, {}, size);
        using View = Rc<DxvkImageView>;
        auto read = [&](const Rc<DxvkImage> &resource, bool depthOnly = false) {
            auto v = view(resource, false, depthOnly);
            ctx->releaseExternalResource(resource, v->getLayout());
            return v;
        };
        auto src = read(current.scene), z = read(depth, true);
        auto terrain = read(material), lut = read(area), lengths = read(search);
        auto dst = view(color, true);
        ctx->releaseExternalResource(color, dst->getLayout());
        struct Intermediate {
            Rc<DxvkImage> image;
            View writeView, readView;
        };
        auto output = [&](const Rc<DxvkImage> &target) {
            auto attachment = view(target, true);
            ctx->releaseExternalResource(target, attachment->getLayout());
            return Intermediate{target, attachment, view(target, false)};
        };
        auto low = output(current.light), hdr = output(current.hdr), sdr = output(current.mapped);
        auto lines = output(current.edges), factors = output(current.weights);
        auto cmd = ctx->beginExternalRendering();
        constexpr auto exec = DxvkCmdBuffer::ExecBuffer;
        auto pass = [&](VkPipeline pipe, const View &output, const View &first, const View &second,
                        const View &third) {
            auto extent = output->mipLevelExtent(0u);
            VkRect2D rect = {{0, 0}, {extent.width, extent.height}};
            VkRenderingAttachmentInfo attachment = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
            attachment.imageView = output->handle();
            attachment.imageLayout = output->getLayout();
            attachment.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            VkRenderingInfo info = {VK_STRUCTURE_TYPE_RENDERING_INFO};
            info.renderArea = rect;
            info.layerCount = info.colorAttachmentCount = 1;
            info.pColorAttachments = &attachment;
            cmd->cmdBeginRendering(exec, &info);
            VkViewport viewport = {0, 0, float(extent.width), float(extent.height), 0, 1};
            cmd->cmdSetViewport(1, &viewport);
            cmd->cmdSetScissor(1, &rect);
            DxvkDescriptorWrite inputs[4] = {};
            for (auto &i : inputs)
                i.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            inputs[0].descriptor = first->getDescriptor();
            inputs[1].descriptor = second->getDescriptor();
            inputs[2].descriptor = third->getDescriptor();
            inputs[3].descriptor = terrain->getDescriptor();
            cmd->cmdBindPipeline(exec, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
            cmd->bindResources(exec, layout, 4, inputs, sizeof(params), &params);
            cmd->cmdDraw(3, 1, 0, 0);
            cmd->cmdEndRendering(exec);
        };
        // The next pass samples each temporary attachment. Keep all six draws
        // on the same command buffer and transition each image only once.
        auto render = [&](VkPipeline pipeline, const Intermediate &out, const View &a,
                          const View &b, const View &c) {
            pass(pipeline, out.writeView, a, b, c);
            VkImageMemoryBarrier2 barrier = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
            barrier.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
            barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.oldLayout = out.writeView->getLayout();
            barrier.newLayout = out.readView->getLayout();
            barrier.image = out.image->handle();
            barrier.subresourceRange = out.image->getAvailableSubresources();
            VkDependencyInfo dep = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            dep.imageMemoryBarrierCount = 1;
            dep.pImageMemoryBarriers = &barrier;
            cmd->cmdPipelineBarrier(exec, &dep);
        };
        bool timing = timer.start(cmd, params.frame);
        render(lighting, low, src, z, src);
        render(resolve, hdr, src, z, low.readView);
        render(tone, sdr, hdr.readView, z, low.readView);
        render(edges, lines, sdr.readView, z, src);
        render(weights, factors, lines.readView, lut, lengths);
        pass(blend.at(color->info().format), dst, sdr.readView, factors.readView, src);
        if (timing)
            timer.stop(cmd);
        cmd->track(color, DxvkAccess::Write);
        for (auto *out : {&low, &hdr, &sdr, &lines, &factors}) {
            cmd->track(out->image, DxvkAccess::Write);
            ctx->acquireExternalResource(out->image, out->readView->getLayout());
        }
        ctx->acquireExternalResource(material, terrain->getLayout());
        ctx->acquireExternalResource(area, lut->getLayout());
        ctx->acquireExternalResource(search, lengths->getLayout());
        ctx->acquireExternalResource(current.scene, src->getLayout());
        ctx->acquireExternalResource(depth, z->getLayout());
        ctx->acquireExternalResource(color, dst->getLayout());
    }
};
} // namespace dxvk
