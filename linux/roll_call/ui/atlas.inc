// The two approved imports are immutable during a session. Separate descriptor
// sets keep earlier frames valid while changing editions, even in one frame.
uint64_t VulkanBackend::RollCallMenuTexture(const uint8_t* rgba, size_t bytes, uint64_t revision) {
    if (!rgba || bytes != 1024u * 1024u * 4u || revision < 1 || revision > 2 || !imguiPool_) return 0;
    auto& atlas = atlases_[revision - 1];
    if (atlas.descriptor) return reinterpret_cast<uint64_t>(atlas.descriptor);
    return UploadUiImage(atlas, rgba, 1024);
}

uint64_t VulkanBackend::UploadUiImage(Atlas& atlas, const uint8_t* rgba, uint32_t side) {
    const size_t bytes = size_t(side) * side * 4;
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    const auto sampler = GetSampler(si);
    if (!sampler) return 0;
    const auto staging = UploadAlloc(bytes, 16);
    if (!staging.cpu) return 0;
    auto& image = atlas.image;
    image = CreateImage(side, side, VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                        VK_IMAGE_ASPECT_COLOR_BIT, 1, VK_IMAGE_TYPE_2D, 1);
    if (!image.Valid() || !image.SampleView()) {
        DestroyImage(image);
        return 0;
    }
    atlas.descriptor = ImGui_ImplVulkan_AddTexture(sampler, image.SampleView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    if (!atlas.descriptor) {
        DestroyImage(image);
        return 0;
    }
    std::memcpy(staging.cpu, rgba, bytes);
    Transition(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy copy{};
    copy.bufferOffset = staging.off;
    copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy.imageSubresource.layerCount = 1;
    copy.imageExtent = {side, side, 1};
    vkCmdCopyBufferToImage(Cmd(), staging.buffer, image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    Transition(image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    return reinterpret_cast<uint64_t>(atlas.descriptor);
}
