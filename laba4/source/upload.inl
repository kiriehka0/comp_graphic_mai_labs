#pragma once

// Одноразовые команды для загрузки ресурсов при запуске.
template<class Record>
void submitUpload(Record record) {
    VkCommandPool pool{};
    VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    poolInfo.queueFamilyIndex = context.graphics_queue_index;
    check(vkCreateCommandPool(context.device, &poolInfo, nullptr, &pool), "create upload command pool");
    try {
        VkCommandBuffer cmd{};
        VkCommandBufferAllocateInfo allocation{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocation.commandPool = pool;
        allocation.commandBufferCount = 1;
        check(vkAllocateCommandBuffers(context.device, &allocation, &cmd), "allocate upload command buffer");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(cmd, &begin), "begin upload");
        record(cmd);
        check(vkEndCommandBuffer(cmd), "end upload");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cmd;
        check(vkQueueSubmit(context.graphics_queue, 1, &submit, VK_NULL_HANDLE), "submit upload");
        check(vkQueueWaitIdle(context.graphics_queue), "wait for upload");
    } catch (...) {
        vkDestroyCommandPool(context.device, pool, nullptr);
        throw;
    }
    vkDestroyCommandPool(context.device, pool, nullptr);
}

// Память CPU нужна только временному буферу. Постоянный буфер читается GPU.
void uploadGeometry(Buffer& destination, const void* data, VkDeviceSize bytes,
                    VkBufferUsageFlags usage, VkAccessFlags readAccess) {
    Buffer staging;
    createBuffer(staging, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    try {
        upload(staging, data, bytes);
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = bytes;
        info.usage = usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        VmaAllocationCreateInfo memory{};
        memory.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        memory.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        check(vmaCreateBuffer(context.allocator, &info, &memory, &destination.handle,
                              &destination.allocation, nullptr), "create device-local geometry buffer");
        submitUpload([&](VkCommandBuffer cmd) {
            VkBufferCopy copy{0, 0, bytes};
            vkCmdCopyBuffer(cmd, staging.handle, destination.handle, 1, &copy);
            VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = readAccess;
            barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.buffer = destination.handle;
            barrier.size = VK_WHOLE_SIZE;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                                 0, 0, nullptr, 1, &barrier, 0, nullptr);
        });
    } catch (...) {
        vmaDestroyBuffer(context.allocator, staging.handle, staging.allocation);
        throw;
    }
    vmaDestroyBuffer(context.allocator, staging.handle, staging.allocation);
}

void imageBarrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
                  VkImageLayout oldLayout, VkImageLayout newLayout,
                  VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage,
                  VkAccessFlags srcAccess, VkAccessFlags dstAccess) {
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcAccessMask = srcAccess;
    barrier.dstAccessMask = dstAccess;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = {aspect, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}
