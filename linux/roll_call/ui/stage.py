"""Native Roll Call controls, preferences and menu atlas for the Vulkan host."""


def once(text, anchor, replacement):
    if text.count(anchor) != 1:
        raise ValueError(f"Unexpected Roll Call UI source around {anchor!r}")
    return text.replace(anchor, replacement)


def adapt(ui, common, emit, guide=False):
    source = (common / "xbe_roll_call_ui.inc").read_text()
    source = once(source, 'path=L"roll-call-options.cfg"', 'path="roll-call-options.cfg"')
    first = source.index("        const std::wstring temp=")
    last = source.index("\n    }\n};", first)
    source = source[:first] + """
        std::string temp=std::string(path)+".XXXXXX";
        const int fd=mkstemp(temp.data());
        if(fd<0)return false;
        size_t at=0;
        while(at<bytes.size()){
            const auto n=write(fd,bytes.data()+at,bytes.size()-at);
            if(n<0&&errno==EINTR)continue;
            if(n<=0)break;
            at+=size_t(n);
        }
        const bool saved=at==bytes.size()&&fsync(fd)==0;
        if(close(fd)==0&&saved&&std::rename(temp.c_str(),path)==0)return true;
        unlink(temp.c_str());
        return false;""" + source[last:]
    if not guide:
        source = once(source, "&&!TrialOnlineGuideOpen()", "")
        source = once(source, "if(!TrialOnlineGuideOpen())ImGui::SetMouseCursor", "ImGui::SetMouseCursor")
    emit("xbe_roll_call_ui.inc", source)
    return "#include <cerrno>\n#include <unistd.h>\n" + ui


def vulkan(text):
    # The menu callback can upload either atlas. Record transfers before the
    # swapchain pass, then submit the resulting ImGui draws inside that pass.
    text = once(text, "class VulkanBackend final : public Backend {\npublic:", """
class VulkanBackend;
thread_local VulkanBackend* ui_owner = nullptr;
class VulkanBackend final : public Backend {
    struct Atlas {
        ImageRes image;
        VkDescriptorSet descriptor = VK_NULL_HANDLE;
    } atlases_[2];
    uint64_t UploadUiImage(Atlas&, const uint8_t*, uint32_t);
    bool ui_ready_ = false;
    void PrepareUi();
public:
    uint64_t RollCallMenuTexture(const uint8_t*, size_t, uint64_t);""")
    text = once(text, "void VulkanBackend::RenderUi(VkCommandBuffer cmd) {", """
#include "roll_call/ui/atlas.inc"
void VulkanBackend::PrepareUi() {
    ui_ready_ = false;""")
    text = once(text, "    if (app::kGame.ui) app::kGame.ui(fps_);", """
    ui_owner = this;
    if (app::kGame.ui) app::kGame.ui(fps_);
    ui_owner = nullptr;""")
    text = once(text, "    ImGui::Render();", """    ImGui::Render();
    ui_ready_ = true;
#endif
}
void VulkanBackend::RenderUi(VkCommandBuffer cmd) {
#ifdef XBE_VK_IMGUI
    if (!ui_ready_) return;
    std::lock_guard lock(app::UiLock());""")
    text = once(text, "    bi.renderPass = swapPass_; bi.framebuffer = fb;",
                "    PrepareUi();\n    bi.renderPass = swapPass_; bi.framebuffer = fb;")
    text = once(text, "    textures_.clear();", """    textures_.clear();
    for (auto& atlas : atlases_) {
        if (atlas.descriptor) vkFreeDescriptorSets(device_, imguiPool_, 1, &atlas.descriptor);
        DestroyImage(atlas.image);
    }""")
    return text + """
uint64_t TrialRollCallMenuTexture(const uint8_t* rgba, size_t bytes, uint64_t revision) {
    return gpu::ui_owner ? gpu::ui_owner->RollCallMenuTexture(rgba, bytes, revision) : 0;
}
"""
