// Standalone, asset-local Vulkan readback. Run inside a prepared test data
// directory. Does not write frames, audio, game saves or imported content.
#include "render.h"
#include "xbe_roll_call_audio.h"
#include "core/log.h"
#include <cassert>
#include <set>
#include <iostream>

void logx::Write(Level,const char* fmt,...) {
    va_list ap;
    va_start(ap,fmt); vfprintf(stderr,fmt,ap); va_end(ap);
    fputc('\n',stderr);
}

static void require(VkResult value) { assert(value==VK_SUCCESS); }

int main() {
    using namespace roll_call;
    if (Installed().empty()) return 77;
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion=VK_API_VERSION_1_2;
    VkInstanceCreateInfo ii{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ii.pApplicationInfo=&app;
    VkInstance instance{};
    require(vkCreateInstance(&ii,nullptr,&instance));
    uint32_t n=0;
    require(vkEnumeratePhysicalDevices(instance,&n,nullptr));
    assert(n);
    std::vector<VkPhysicalDevice> devices(n);
    require(vkEnumeratePhysicalDevices(instance,&n,devices.data()));
    auto physical=devices.front();
    vkGetPhysicalDeviceQueueFamilyProperties(physical,&n,nullptr);
    std::vector<VkQueueFamilyProperties> families(n);
    vkGetPhysicalDeviceQueueFamilyProperties(physical,&n,families.data());
    uint32_t family=0;
    while (family<n && !(families[family].queueFlags&VK_QUEUE_GRAPHICS_BIT)) ++family;
    assert(family<n);
    float priority=1;
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qi.queueFamilyIndex=family; qi.queueCount=1; qi.pQueuePriorities=&priority;
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    di.queueCreateInfoCount=1; di.pQueueCreateInfos=&qi;
    VkDevice device{};
    require(vkCreateDevice(physical,&di,nullptr,&device));
    VkQueue queue{};
    vkGetDeviceQueue(device,family,0,&queue);
    auto memory=[&](VkMemoryRequirements req, unsigned flags){
        VkPhysicalDeviceMemoryProperties mp;
        vkGetPhysicalDeviceMemoryProperties(physical,&mp);
        unsigned i=0;
        while (i<mp.memoryTypeCount && (!(req.memoryTypeBits & (1u<<i)) ||
               (mp.memoryTypes[i].propertyFlags & flags)!=flags)) ++i;
        assert(i<mp.memoryTypeCount);
        VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        mi.allocationSize=req.size; mi.memoryTypeIndex=i;
        VkDeviceMemory result{};
        require(vkAllocateMemory(device,&mi,nullptr,&result));
        return result;
    };
    constexpr unsigned w=320,h=180,bytes=w*h*4;
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType=VK_IMAGE_TYPE_2D; ci.format=VK_FORMAT_B8G8R8A8_UNORM;
    ci.extent={w,h,1}; ci.mipLevels=ci.arrayLayers=1;
    ci.samples=VK_SAMPLE_COUNT_1_BIT; ci.usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    VkImage image{};
    require(vkCreateImage(device,&ci,nullptr,&image));
    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(device,image,&req);
    auto imem=memory(req,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    require(vkBindImageMemory(device,image,imem,0));
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image=image; vi.viewType=VK_IMAGE_VIEW_TYPE_2D; vi.format=ci.format; vi.subresourceRange={1,0,1,0,1};
    VkImageView view{};
    require(vkCreateImageView(device,&vi,nullptr,&view));
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size=bytes; bi.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VkBuffer buffer{};
    require(vkCreateBuffer(device,&bi,nullptr,&buffer));
    vkGetBufferMemoryRequirements(device,buffer,&req);
    auto mem=memory(req,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    require(vkBindBufferMemory(device,buffer,mem,0));
    VkAttachmentDescription attachment{};
    attachment.format=ci.format; attachment.samples=VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    attachment.finalLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    VkAttachmentReference ref{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sp{};
    sp.colorAttachmentCount=1; sp.pColorAttachments=&ref;
    VkSubpassDependency dep{0,VK_SUBPASS_EXTERNAL,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT};
    VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rp.attachmentCount=1; rp.pAttachments=&attachment; rp.subpassCount=1; rp.pSubpasses=&sp;
    rp.dependencyCount=1; rp.pDependencies=&dep;
    VkRenderPass pass{};
    require(vkCreateRenderPass(device,&rp,nullptr,&pass));
    VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fi.width=w; fi.height=h; fi.layers=1; fi.attachmentCount=1; fi.pAttachments=&view; fi.renderPass=pass;
    VkFramebuffer fb{};
    require(vkCreateFramebuffer(device,&fi,nullptr,&fb));
    VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pi.queueFamilyIndex=family;
    VkCommandPool pool{};
    require(vkCreateCommandPool(device,&pi,nullptr,&pool));
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool=pool; ai.commandBufferCount=1;
    VkCommandBuffer cmd{};
    require(vkAllocateCommandBuffers(device,&ai,&cmd));
    std::shared_ptr<Frame> frame;
    auto render=[&](){
        require(vkResetCommandPool(device,pool,0));
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        require(vkBeginCommandBuffer(cmd,&begin));
        Prepare(frame,physical,device,cmd,pass,w,h);
        assert(!render_error && frame);
        VkRenderPassBeginInfo draw{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        draw.renderPass=pass; draw.framebuffer=fb; draw.renderArea.extent={w,h};
        vkCmdBeginRenderPass(cmd,&draw,VK_SUBPASS_CONTENTS_INLINE);
        Composite(frame,cmd);
        vkCmdEndRenderPass(cmd);
        VkBufferImageCopy copy{};
        copy.imageExtent={w,h,1}; copy.imageSubresource={1,0,0,1};
        vkCmdCopyImageToBuffer(cmd,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,buffer,1,&copy);
        require(vkEndCommandBuffer(cmd));
        VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        info.commandBufferCount=1; info.pCommandBuffers=&cmd;
        require(vkQueueSubmit(queue,1,&info,VK_NULL_HANDLE));
        require(vkQueueWaitIdle(queue));
        void* data{};
        require(vkMapMemory(device,mem,0,VK_WHOLE_SIZE,0,&data));
        auto pixels=static_cast<uint32_t*>(data);
        std::set<uint32_t> colors(pixels,pixels+w*h);
        std::vector<uint32_t> result(pixels,pixels+w*h);
        vkUnmapMemory(device,mem);
        std::cout<<" colors="<<colors.size()<<std::flush;
        assert(colors.size()>2);
        return result;
    };
    auto audible=[](){
        float samples[960]{};
        bool signal=false;
        for(int i=0;i<60;++i){
            music::Mix(samples,480,2);
            for(float sample:samples) { assert(std::isfinite(sample)); signal|=std::fabs(sample)>.0001f; }
        }
        return signal;
    };
    for(const auto& entry:Installed()) {
        std::cout << entry.path << std::flush;
        auto dir=std::filesystem::path(entry.path).parent_path();
        assert(Open(entry));
        assert(music::LoadSounds(dir/"sounds.rcpcm"));
        assert(music::Begin(entry.may ? std::filesystem::path{} : dir/"menu.wav"));
        assert(audible()==!entry.may);
        assert(music::LoadOpening(entry));
        music::Explore(true);
        music::Fire(1);
        assert(audible());
        music::Pause(true); assert(!audible()); music::End();
        auto normal=render();
        assert(normal==render());
        if (active->cine.active || active->cine.ending) {
            active->cine.active=active->cine.ending=false;
            normal=render();
        }
        auto& events=active->game.events;
        if(events.ThermalAvailable()) {
            events.thermal=true; events.visor=1;
            assert(events.ThermalActive());
            assert(normal!=render());
        }
        std::cout<<" audio=pass\n";
        active.reset(); frame.reset();
    }
    vkDestroyCommandPool(device,pool,nullptr);
    vkDestroyFramebuffer(device,fb,nullptr);
    vkDestroyRenderPass(device,pass,nullptr);
    vkDestroyBuffer(device,buffer,nullptr); vkFreeMemory(device,mem,nullptr);
    vkDestroyImageView(device,view,nullptr); vkDestroyImage(device,image,nullptr); vkFreeMemory(device,imem,nullptr);
    vkDestroyDevice(device,nullptr);
    vkDestroyInstance(instance,nullptr);
}
