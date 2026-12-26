// Keep player-specific button strips separate from the original Xbox texture.
VkImageView VulkanBackend::BindPrompt(unsigned id, unsigned variant, unsigned player,
                                      const TextureDesc& d, bool hd) {
    if (id != 1 || variant > 3) variant = 0;
    TrialPromptInput input;
    if (!TrialPromptSnapshot(id, input, variant, player)) return VK_NULL_HANDLE;
    auto& slot = prompts_[input.controller ? 3 : variant >= 2 ? variant + 2 : variant ? 2 : id - 1];
    const auto now = std::chrono::steady_clock::now();
    const bool missing = !slot.texture.res.Valid() || slot.hd != hd;
    if (missing || (!uc_pc_prompts::Equal(slot.input, input) &&
                    (id == 1 || input.held != slot.input.held || now - slot.updated >= std::chrono::milliseconds(33)))) {
        std::vector<uint8_t> pixels;
        unsigned width = 0, height = 0;
        const auto* raw = static_cast<const uint8_t*>(kernel::HostPtr(d.data));
        if (!TrialPromptArtwork(id, raw, input, pixels, width, height, hd) ||
            !width || !height || pixels.size() != size_t(width) * height * 4) return VK_NULL_HANDLE;
        if (!UploadReplacement(slot.texture, d, {width, height, {&pixels, 1}}, slot.texture.repl + 1)) {
            if (slot.texture.res.Valid()) DeferDestroyImage(slot.texture.res);
            slot.texture = {};
            return VK_NULL_HANDLE;
        }
        slot.input = input;
        slot.hd = hd;
        slot.updated = now;
    }
    return slot.texture.res.SampleView();
}
