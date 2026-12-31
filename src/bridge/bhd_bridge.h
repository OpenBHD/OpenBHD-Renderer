#pragma once
#include "../dxvk/dxvk_instance.h"
#include "../dxvk/dxvk_fence.h"
#include <cstring>

namespace dxvk {
// No process-local pointers in the wire format. Only the producer writes the
// camera. Auto-reset events hand off the single packet in each direction.
namespace bhd {
struct Packet {
    uint64_t request, reply, color, depth, sequence;
    uint32_t width, height, format, depthFormat, index, status;
    uint8_t uuid[VK_UUID_SIZE];
    uint8_t camera[112];
};
static_assert(sizeof(Packet) == 192);
struct Handle {
    HANDLE h = nullptr;
    Handle() = default;
    explicit Handle(HANDLE v) : h(v) {}
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
    ~Handle() {
        if (h && h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
    }
    uint64_t id() const { return uintptr_t(h); }
};
struct Mapping {
    Packet *p = nullptr;
    ~Mapping() {
        if (p)
            UnmapViewOfFile(p);
    }
    bool open(HANDLE h) {
        p = static_cast<Packet *>(MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Packet)));
        return p != nullptr;
    }
};
struct Pair {
    Rc<DxvkImage> color, depth;
    static Rc<DxvkImage> make(DxvkDevice *device, Packet &p, bool z, HANDLE imported) {
        DxvkImageCreateInfo info = {};
        info.extent = {p.width, p.height, 1};
        info.mipLevels = info.numLayers = 1;
        info.sampleCount = VK_SAMPLE_COUNT_1_BIT;
        info.format = VkFormat(z ? p.depthFormat : p.format);
        info.usage =
            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
            VK_IMAGE_USAGE_SAMPLED_BIT |
            (z ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
        info.stages = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        info.access = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        info.layout = VK_IMAGE_LAYOUT_GENERAL;
        info.sharing.mode = imported ? DxvkSharedHandleMode::Import : DxvkSharedHandleMode::Export;
        info.sharing.type = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
        info.sharing.handle = imported ? imported : INVALID_HANDLE_VALUE;
        DxvkFormatQuery query = {};
        query.format = info.format;
        query.type = VK_IMAGE_TYPE_2D;
        query.tiling = info.tiling;
        query.usage = info.usage;
        query.handleType = info.sharing.type;
        auto limits = device->getFormatLimits(query);
        constexpr auto needed =
            VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT | VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT;
        if (!device->features().khrExternalMemoryWin32 || !limits ||
            (limits->externalFeatures & needed) != needed)
            throw DxvkError("BHD Vulkan: cannot share this attachment format");
        return device->createImage(info, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    }
    // The two logical devices use the same physical GPU but different queues.
    void transfer(DxvkDevice *dev, DxvkContext *ctx, bool release) {
        if (release) {
            ctx->releaseExternalResource(color, VK_IMAGE_LAYOUT_GENERAL);
            ctx->releaseExternalResource(depth, VK_IMAGE_LAYOUT_GENERAL);
        }
        auto cmd = ctx->beginExternalRendering();
        VkImageMemoryBarrier2 barriers[2] = {};
        unsigned i = 0;
        for (auto image : {color, depth}) {
            auto &b = barriers[i++];
            b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
            b.srcStageMask = b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
            b.srcAccessMask = b.dstAccessMask =
                VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT;
            b.srcQueueFamilyIndex = dev->queues().graphics.queueFamily;
            b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_EXTERNAL;
            if (!release)
                std::swap(b.srcQueueFamilyIndex, b.dstQueueFamilyIndex);
            b.oldLayout = b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
            b.image = image->handle();
            b.subresourceRange = image->getAvailableSubresources();
            cmd->track(image, DxvkAccess::Write);
        }
        VkDependencyInfo dep = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.imageMemoryBarrierCount = 2;
        dep.pImageMemoryBarriers = barriers;
        cmd->cmdPipelineBarrier(DxvkCmdBuffer::ExecBuffer, &dep);
        if (!release) {
            ctx->acquireExternalResource(color, VK_IMAGE_LAYOUT_GENERAL);
            ctx->acquireExternalResource(depth, VK_IMAGE_LAYOUT_GENERAL);
        }
    }
};
// Each process waits for its own GPU submission. Wine may expose opaque
// Win32 semaphore export while rejecting import. Never put a foreign
// unsignalled semaphore into the game queue if the other process dies.
inline bool completed(DxvkDevice *dev, const Rc<DxvkFence> &fence, uint64_t value) {
    auto vk = dev->vkd();
    VkSemaphore semaphore = fence->handle();
    VkSemaphoreWaitInfo wait = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};
    wait.semaphoreCount = 1;
    wait.pSemaphores = &semaphore;
    wait.pValues = &value;
    return vk->vkWaitSemaphores(vk->device(), &wait, 5000000000ull) == VK_SUCCESS;
}
#ifdef _WIN64
static HANDLE duplicate(HANDLE process, uint64_t id) {
    HANDLE result = nullptr;
    if (!DuplicateHandle(process, HANDLE(uintptr_t(id)), GetCurrentProcess(), &result, 0, FALSE,
                         DUPLICATE_SAME_ACCESS))
        throw DxvkError("BHD Vulkan: could not duplicate shared handle");
    return result;
}
extern "C" __declspec(dllexport) int BhdWorker(DWORD pid, uintptr_t section) {
    try {
        Handle parent(OpenProcess(PROCESS_DUP_HANDLE | SYNCHRONIZE, FALSE, pid));
        Handle shared(duplicate(parent.h, section));
        Mapping mapping;
        if (!mapping.open(shared.h))
            return 6;
        auto &p = *mapping.p;
        Handle request(duplicate(parent.h, p.request)), reply(duplicate(parent.h, p.reply));

        Rc<DxvkInstance> instance = new DxvkInstance(DxvkInstanceFlag::ClientApiIsD3D9);
        Rc<DxvkDevice> dev;
        for (unsigned i = 0; i < instance->adapterCount(); ++i) {
            auto a = instance->enumAdapters(i);
            if (!memcmp(p.uuid, a->info().deviceUuid, VK_UUID_SIZE)) {
                dev = a->createDevice();
                break;
            }
        }
        if (!dev)
            return 7;
        auto fence = dev->createFence({0});
        auto ctx = dev->createContext();
        ctx->beginRecording(dev->createCommandList());
        Pair slots[2];
        BhdScene scene(dev.ptr());
        HANDLE events[] = {parent.h, request.h};
        p.status = 1;
        SetEvent(reply.h);
        while (WaitForMultipleObjects(2, events, FALSE, INFINITE) == WAIT_OBJECT_0 + 1) {
            if (p.index >= 2)
                break;
            auto &slot = slots[p.index];
            if (p.color) {
                Handle color(duplicate(parent.h, p.color)), depth(duplicate(parent.h, p.depth));
                slot.color = Pair::make(dev.ptr(), p, false, color.h);
                slot.depth = Pair::make(dev.ptr(), p, true, depth.h);
                p.status = 1;
                SetEvent(reply.h);
                continue;
            }
            BhdScene::Camera camera;
            std::memcpy(&camera, p.camera, sizeof(camera));

            slot.transfer(dev.ptr(), ctx.ptr(), false);
            scene.draw(ctx.ptr(), slot.color, slot.depth, camera);
            slot.transfer(dev.ptr(), ctx.ptr(), true);
            ctx->signalFence(fence, p.sequence + 1);
            ctx->endFrame();
            ctx->flushCommandList(nullptr, 0);
            if (!completed(dev.ptr(), fence, p.sequence + 1) || !scene.available())
                return 9;
            p.status = 1;
            SetEvent(reply.h);
        }
        dev->waitForIdle();
        return 0;
    } catch (const DxvkError &e) {
        Logger::err(e.message());
        return 8;
    }
}
#else
class Bridge {
    Handle section, request, reply, worker;
    Mapping mapping;
    Rc<DxvkFence> fence;
    Pair slots[2];
    uint64_t sequence = 0;
    bool disabled = false;
    bool receive() {
        HANDLE handles[] = {worker.h, reply.h};
        return WaitForMultipleObjects(2, handles, FALSE, 15000) == WAIT_OBJECT_0 + 1 &&
               mapping.p->status == 1;
    }
    bool send() {
        mapping.p->status = 0;
        return SetEvent(request.h) && receive();
    }
    bool start(DxvkDevice *dev) {
        if (std::getenv("BHD_LOCAL"))
            return false;
        wchar_t path[MAX_PATH];
        DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
        if (!n || n >= MAX_PATH)
            return false;
        auto slash = wcsrchr(path, L'\\');
        if (!slash)
            return false;
        std::wstring exe = std::wstring(path, slash + 1) + L"BHDRender64.exe";
        if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES)
            return false;
        section.h = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                       sizeof(Packet), nullptr);
        request.h = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        reply.h = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!section.h || !request.h || !reply.h || !mapping.open(section.h))
            return false;
        fence = dev->createFence({0});
        auto &p = *mapping.p;
        memcpy(p.uuid, dev->properties().vk11.deviceUUID, VK_UUID_SIZE);
        p.request = request.id();
        p.reply = reply.id();
        std::wstring cmd = L"\"" + exe + L"\" " + std::to_wstring(GetCurrentProcessId()) + L" " +
                           std::to_wstring(section.id());
        STARTUPINFOW si = {};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi = {};
        if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                            nullptr, nullptr, &si, &pi))
            return false;
        CloseHandle(pi.hThread);
        worker.h = pi.hProcess;
        return receive();
    }
    bool run(DxvkDevice *dev, DxvkContext *ctx, const Rc<DxvkImage> &color,
             const Rc<DxvkImage> &depth, const BhdScene::Camera &camera) {
        if (!worker.h && !start(dev))
            return false;
        auto &p = *mapping.p;
        auto extent = color->info().extent;
        p.index = extent.width != unsigned(camera.width);
        auto &slot = slots[p.index];
        if (!slot.color || slot.color->info().extent != extent ||
            slot.color->info().format != color->info().format ||
            slot.depth->info().format != depth->info().format) {
            p.width = extent.width;
            p.height = extent.height;
            p.format = color->info().format;
            p.depthFormat = depth->info().format;
            slot.color = Pair::make(dev, p, false, nullptr);
            slot.depth = Pair::make(dev, p, true, nullptr);
            Handle c(slot.color->sharedHandle()), z(slot.depth->sharedHandle());
            if (!c.h || !z.h || c.h == INVALID_HANDLE_VALUE || z.h == INVALID_HANDLE_VALUE)
                return false;
            p.color = c.id();
            p.depth = z.id();
            if (!send())
                return false;
            Logger::info(str::format("BHD Vulkan: x64 worker connected ", p.width, "x", p.height));
        }
        VkImageSubresourceLayers rgb = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        VkImageSubresourceLayers ds = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
        ctx->copyImage(slot.color, rgb, {}, color, rgb, {}, extent);
        ctx->copyImage(slot.depth, ds, {}, depth, ds, {}, extent);
        slot.transfer(dev, ctx, true);
        p.color = 0;
        p.sequence = sequence + 1;
        memcpy(p.camera, &camera, sizeof(camera));
        ctx->signalFence(fence, p.sequence);
        ctx->flushCommandList(nullptr, 0);
        if (!completed(dev, fence, p.sequence) || !send())
            return false;
        sequence += 2;

        slot.transfer(dev, ctx, false);
        ctx->copyImage(color, rgb, {}, slot.color, rgb, {}, extent);
        return true;
    }

  public:
    ~Bridge() {
        if (worker.h) {
            mapping.p->index = 2;
            SetEvent(request.h);
            WaitForSingleObject(worker.h, 3000);
        }
    }
    bool draw(DxvkDevice *dev, DxvkContext *ctx, const Rc<DxvkImage> &color,
              const Rc<DxvkImage> &depth, const BhdScene::Camera &camera) {
        if (disabled || color->info().sampleCount != VK_SAMPLE_COUNT_1_BIT ||
            depth->info().sampleCount != VK_SAMPLE_COUNT_1_BIT)
            return false;
        try {
            if (run(dev, ctx, color, depth, camera))
                return true;
        } catch (const DxvkError &e) {
            Logger::warn(e.message());
        }
        disabled = true;
        Logger::warn("BHD Vulkan: using in-process renderer");
        return false;
    }
};
#endif
} // namespace bhd
class BhdRenderer : public BhdScene {
#ifndef _WIN64
    bhd::Bridge bridge;
#endif
    DxvkDevice *gpu;

  public:
    explicit BhdRenderer(DxvkDevice *dev) : BhdScene(dev), gpu(dev) {}
    void render(DxvkContext *ctx, const Rc<DxvkImage> &color, const Rc<DxvkImage> &depth,
                Camera camera) {
#ifndef _WIN64
        if (bridge.draw(gpu, ctx, color, depth, camera))
            return;
#endif
        draw(ctx, color, depth, camera);
    }
};
} // namespace dxvk
