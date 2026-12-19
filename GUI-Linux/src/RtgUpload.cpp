// This file is part of vAmiga for Linux
// Licensed under the GNU General Public License v3 or later

#include "RtgUpload.h"

#if QT_CONFIG(vulkan) && __has_include(<vulkan/vulkan.h>)

#include <QVulkanDeviceFunctions>
#include <QVulkanFunctions>
#include <QVulkanInstance>
#include <atomic>
#include <vector>

using namespace vamiga;

namespace {

class VulkanUpload final : public RtgUpload {

    VkDevice device = VK_NULL_HANDLE;
    QVulkanDeviceFunctions *vk = nullptr;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkEvent done = VK_NULL_HANDLE;

    // Set from the moment the picture is requested until the GPU has signaled the event
    mutable std::atomic<bool> claimed = false;

public:

    ~VulkanUpload() override
    {
        if (!device) return;

        // The GPU may still be busy with the previous picture
        vk->vkDeviceWaitIdle(device);
        vk->vkDestroyEvent(device, done, nullptr);
        vk->vkDestroyBuffer(device, buffer, nullptr);
        vk->vkFreeMemory(device, memory, nullptr);
    }

    bool init(const QRhiVulkanNativeHandles &handles, isize bytes)
    {
        if (!handles.inst || !handles.dev || !handles.physDev) return false;
        device = handles.dev;
        vk = handles.inst->deviceFunctions(device);

        VkBufferCreateInfo info = {};
        info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        info.size = VkDeviceSize(bytes);
        info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        if (vk->vkCreateBuffer(device, &info, nullptr, &buffer) != VK_SUCCESS) return false;

        VkMemoryRequirements needs;
        vk->vkGetBufferMemoryRequirements(device, buffer, &needs);
        VkPhysicalDeviceMemoryProperties types;
        handles.inst->functions()->vkGetPhysicalDeviceMemoryProperties(handles.physDev, &types);

        // Cached memory is best, because the emulator has to read it if the renderer is replaced
        constexpr VkMemoryPropertyFlags coherent = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        for (const auto wanted : { coherent | VK_MEMORY_PROPERTY_HOST_CACHED_BIT, coherent }) {
            for (uint32_t i = 0; i < types.memoryTypeCount && !memory; i++) {

                if (!(needs.memoryTypeBits >> i & 1) || (types.memoryTypes[i].propertyFlags & wanted) != wanted) continue;
                VkMemoryAllocateInfo allocation = {};
                allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
                allocation.allocationSize = needs.size;
                allocation.memoryTypeIndex = i;
                if (vk->vkAllocateMemory(device, &allocation, nullptr, &memory) != VK_SUCCESS) memory = VK_NULL_HANDLE;
            }
        }
        if (!memory || vk->vkBindBufferMemory(device, buffer, memory, 0) != VK_SUCCESS) return false;

        void *mapped = nullptr;
        if (vk->vkMapMemory(device, memory, 0, VK_WHOLE_SIZE, 0, &mapped) != VK_SUCCESS) return false;

        VkEventCreateInfo event = {};
        event.sType = VK_STRUCTURE_TYPE_EVENT_CREATE_INFO;
        if (vk->vkCreateEvent(device, &event, nullptr, &done) != VK_SUCCESS) return false;

        ptr = static_cast<u8 *>(mapped);
        size = bytes;
        return true;
    }

    bool busy() const override
    {
        if (!claimed) return false;
        if (vk->vkGetEventStatus(device, done) != VK_EVENT_SET) return true;
        claimed = false;
        return false;
    }

    // The previous commands have been completed, because the memory isn't busy
    void claim() override
    {
        vk->vkResetEvent(device, done);
        claimed = true;
    }

    void release() override { claimed = false; }

    void record(QRhiCommandBuffer *cb, QRhiTexture *texture, int bytesPerTexel, const RtgFrame &frame) override
    {
        const auto native = texture->nativeTexture();
        const auto image = VkImage(native.object);
        const auto width = uint32_t(texture->pixelSize().width());
        const isize pitch = frame.mode.pitch;
        const bool regular = pitch >= frame.rowBytes && pitch % bytesPerTexel == 0;

        std::vector<VkBufferImageCopy> regions;
        const auto add = [&](isize addr, int row, int count) {
            VkBufferImageCopy region = {};
            region.bufferOffset = VkDeviceSize(addr - addr % bytesPerTexel);
            region.bufferRowLength = regular ? uint32_t(pitch / bytesPerTexel) : 0;
            region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            region.imageOffset = { 0, row, 0 };
            region.imageExtent = { width, uint32_t(count), 1 };
            regions.push_back(region);
        };
        for (const auto &[first, count, addr] : frame.changes) {
            if (regular) { add(addr, first, count); continue; }
            for (int i = 0; i < count; i++) add(addr + i * pitch, first + i, 1);
        }

        cb->beginExternal();
        const auto *handles = static_cast<const QRhiVulkanCommandBufferNativeHandles *>(cb->nativeHandles());
        const VkCommandBuffer commands = handles->commandBuffer;

        // Wait until the previous picture has been converted
        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        barrier.oldLayout = frame.fresh ? VK_IMAGE_LAYOUT_UNDEFINED : VkImageLayout(native.layout);
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vk->vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);

        if (frame.fresh) {

            // Rows outside the video memory are black
            const VkClearColorValue black = {};
            vk->vkCmdClearColorImage(commands, image, barrier.newLayout, &black, 1, &barrier.subresourceRange);
            barrier.oldLayout = barrier.newLayout;
            vk->vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                     0, 0, nullptr, 0, nullptr, 1, &barrier);
        }

        vk->vkCmdCopyBufferToImage(commands, buffer, image, barrier.newLayout, uint32_t(regions.size()), regions.data());
        vk->vkCmdSetEvent(commands, done, VK_PIPELINE_STAGE_TRANSFER_BIT);

        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vk->vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                 0, 0, nullptr, 0, nullptr, 1, &barrier);
        cb->endExternal();

        texture->setNativeLayout(barrier.newLayout);
    }
};

}

std::unique_ptr<RtgUpload>
RtgUpload::create(QRhi *rhi, isize size)
{
    if (rhi->backend() != QRhi::Vulkan) return nullptr;

    auto result = std::make_unique<VulkanUpload>();
    if (!result->init(*static_cast<const QRhiVulkanNativeHandles *>(rhi->nativeHandles()), size)) return nullptr;
    return result;
}

#else

std::unique_ptr<RtgUpload> RtgUpload::create(QRhi *, vamiga::isize) { return nullptr; }

#endif
