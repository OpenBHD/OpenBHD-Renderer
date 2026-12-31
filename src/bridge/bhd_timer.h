#pragma once
namespace dxvk {
// Optional command-stream measurements. Never wait for a timestamp or
// overwrite an in-flight pair. This object belongs to the DXVK CS thread.
struct BhdTimer {
    static constexpr uint32_t slots = 24;
    DxvkDevice *device;
    VkQueryPool pool = VK_NULL_HANDLE;
    FILE *file = nullptr;
    uint32_t index = 0;
    uint32_t frame[slots] = {};
    bool busy[slots] = {};
    explicit BhdTimer(DxvkDevice *dev) : device(dev) {
        if (!std::getenv("BHD_PROFILE") || std::getenv("BHD_BYPASS"))
            return;
        if (!device->properties().core.properties.limits.timestampComputeAndGraphics)
            return;
        VkQueryPoolCreateInfo info = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        info.queryType = VK_QUERY_TYPE_TIMESTAMP;
        info.queryCount = 2 * slots;
        auto vk = device->vkd();
        if (vk->vkCreateQueryPool(vk->device(), &info, nullptr, &pool) != VK_SUCCESS)
            pool = VK_NULL_HANDLE;
    }
    bool start(const Rc<DxvkCommandList> &cmd, uint32_t number) {
        if (!pool)
            return false;
        if (!file) {
            // The active renderer alone opens the log. Leave the worker's
            // measurements intact when switching to local rendering.
            file = std::fopen("bhd-gpu.csv", "a");
            if (!file)
                return false;
        }
        auto vk = device->vkd();
        if (busy[index]) {
            uint64_t values[2] = {};
            if (vk->vkGetQueryPoolResults(vk->device(), pool, 2 * index, 2, sizeof(values), values,
                                          sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) != VK_SUCCESS)
                return false;
            double period = device->properties().core.properties.limits.timestampPeriod;
            fprintf(file, "gpu,%u,%.6f\n", frame[index], (values[1] - values[0]) * period * 1e-6);
            if (!(number % 120))
                fflush(file);
        }
        vk->vkResetQueryPool(vk->device(), pool, index * 2, 2);
        frame[index] = number;
        busy[index] = true;
        cmd->cmdWriteTimestamp(DxvkCmdBuffer::ExecBuffer, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                               pool, index * 2);
        return true;
    }
    void stop(const Rc<DxvkCommandList> &cmd) {
        cmd->cmdWriteTimestamp(DxvkCmdBuffer::ExecBuffer, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                               pool, index * 2 + 1);
        index = (index + 1) % slots;
    }
    ~BhdTimer() {
        if (file)
            fclose(file);
        auto vk = device->vkd();
        if (pool)
            vk->vkDestroyQueryPool(vk->device(), pool, nullptr);
    }
};
} // namespace dxvk
