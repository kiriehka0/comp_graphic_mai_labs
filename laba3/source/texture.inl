struct Texture {
    VkImage image{};
    VmaAllocation allocation{};
    VkImageView view{};
    VkSampler sampler{};
};
Texture albedoTexture;

void createTexture(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    const auto length = input.tellg();
    if (length <= 0 || length > 64 * 1024 * 1024)
        throw std::runtime_error("Cannot read assets/sphere.png next to the executable");
    std::vector<stbi_uc> png(static_cast<size_t>(length));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(png.data()), length))
        throw std::runtime_error("Cannot read complete PNG");

    int width{}, height{};
    using Pixels = std::unique_ptr<stbi_uc, decltype(&stbi_image_free)>;
    Pixels pixels(stbi_load_from_memory(png.data(), static_cast<int>(png.size()), &width, &height,
                                       nullptr, STBI_rgb_alpha), &stbi_image_free);
    if (!pixels) throw std::runtime_error("stb_image could not decode sphere.png");
    const VkDeviceSize bytes = VkDeviceSize(width) * height * 4;
    Buffer staging;
    createBuffer(staging, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    try {
        upload(staging, pixels.get(), bytes);
        VkImageCreateInfo image{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        image.imageType = VK_IMAGE_TYPE_2D;
        image.format = VK_FORMAT_R8G8B8A8_SRGB;
        image.extent = {uint32_t(width), uint32_t(height), 1};
        image.mipLevels = image.arrayLayers = 1;
        image.samples = VK_SAMPLE_COUNT_1_BIT;
        image.tiling = VK_IMAGE_TILING_OPTIMAL;
        image.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        VmaAllocationCreateInfo memory{};
        memory.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        memory.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        check(vmaCreateImage(context.allocator, &image, &memory,
                             &albedoTexture.image, &albedoTexture.allocation, nullptr), "create texture image");

        submitUpload([&](VkCommandBuffer cmd) {
            imageBarrier(cmd, albedoTexture.image, VK_IMAGE_ASPECT_COLOR_BIT,
                         VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                         VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, VK_ACCESS_TRANSFER_WRITE_BIT);
            VkBufferImageCopy copy{};
            copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            copy.imageExtent = image.extent;
            vkCmdCopyBufferToImage(cmd, staging.handle, albedoTexture.image,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
            imageBarrier(cmd, albedoTexture.image, VK_IMAGE_ASPECT_COLOR_BIT,
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
        });
    } catch (...) {
        vmaDestroyBuffer(context.allocator, staging.handle, staging.allocation);
        throw;
    }
    vmaDestroyBuffer(context.allocator, staging.handle, staging.allocation);

    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = albedoTexture.image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = VK_FORMAT_R8G8B8A8_SRGB;
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    check(vkCreateImageView(context.device, &view, nullptr, &albedoTexture.view), "create texture view");

    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
    sampler.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    check(vkCreateSampler(context.device, &sampler, nullptr, &albedoTexture.sampler), "create texture sampler");
}

void destroyTexture() {
    vkDestroySampler(context.device, albedoTexture.sampler, nullptr);
    vkDestroyImageView(context.device, albedoTexture.view, nullptr);
    if (albedoTexture.image)
        vmaDestroyImage(context.allocator, albedoTexture.image, albedoTexture.allocation);
}
