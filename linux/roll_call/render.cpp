#include "render.h"
#include "core/log.h"
#include "gpu/spirv.h"
#include "xbe_roll_call.h"
#include <algorithm>
#include <stdexcept>
#include <unordered_map>

namespace roll_call {
#include "rc_scene.inc"

namespace {
constexpr char shader[] =
#include "rc_hlsl.inc"
;
void check(VkResult result) {
    if (result != VK_SUCCESS) throw std::runtime_error("Vulkan error " + std::to_string(result));
}
struct Device {
    VkDevice device{};
    VkPhysicalDeviceMemoryProperties memory{};
    VkPhysicalDeviceProperties properties{};
    VkDeviceMemory allocate(const VkMemoryRequirements& req, VkMemoryPropertyFlags flags) const {
        for (unsigned i = 0; i < memory.memoryTypeCount; ++i) {
            if (!(req.memoryTypeBits & (1u << i)) || (memory.memoryTypes[i].propertyFlags & flags) != flags)
                continue;
            VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            info.memoryTypeIndex = i;
            info.allocationSize = req.size;
            VkDeviceMemory result{};
            check(vkAllocateMemory(device, &info, nullptr, &result));
            return result;
        }
        throw std::runtime_error("No suitable Vulkan memory type");
    }
};

struct Buffer {
    VkDevice device{};
    VkBuffer buffer{};
    VkDeviceMemory memory{};
    void* data{};
    size_t size{};
    explicit operator bool() const { return buffer != VK_NULL_HANDLE; }
    Buffer() = default;
    Buffer(const Buffer&) = delete;
    ~Buffer() { clear(); }
    void clear() {
        if (data) vkUnmapMemory(device,memory);
        if (buffer) vkDestroyBuffer(device,buffer,nullptr);
        if (memory) vkFreeMemory(device,memory,nullptr);
        data = nullptr; buffer = {}; memory = {}; size = 0;
    }
    void fill(const Device& gpu, const void* src, size_t bytes, bool uniform = false) {
        if (!bytes) throw std::runtime_error("Empty scene buffer");
        if (size < bytes) {
            clear();
            device = gpu.device;
            VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
            info.size = bytes;
            info.usage = uniform ? VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT :
                VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
            check(vkCreateBuffer(device,&info,nullptr,&buffer));
            VkMemoryRequirements req{};
            vkGetBufferMemoryRequirements(device,buffer,&req);
            memory = gpu.allocate(req, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            check(vkBindBufferMemory(device,buffer,memory,0));
            check(vkMapMemory(device,memory,0,VK_WHOLE_SIZE,0,&data));
            size = bytes;
        }
        if (src) std::memcpy(data,src,bytes);
    }
};
struct Image {
    VkDevice device{};
    VkImage image{};
    VkImageView view{};
    VkDeviceMemory memory{};
    ~Image() {
        if (view) vkDestroyImageView(device,view,nullptr);
        if (image) vkDestroyImage(device,image,nullptr);
        if (memory) vkFreeMemory(device,memory,nullptr);
    }
    void create(const Device& gpu, unsigned w, unsigned h, VkFormat fmt, bool depth) {
        device = gpu.device;
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = fmt;
        info.extent = {w,h,1};
        info.mipLevels = info.arrayLayers = 1;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.usage = depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT :
                            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        check(vkCreateImage(device,&info,nullptr,&image));
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(device,image,&req);
        memory = gpu.allocate(req,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        check(vkBindImageMemory(device,image,memory,0));
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
        vi.subresourceRange = {depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        check(vkCreateImageView(device,&vi,nullptr,&view));
    }
};
constexpr VkFormat color_format = VK_FORMAT_B8G8R8A8_UNORM, depth_format = VK_FORMAT_D32_SFLOAT;

struct Mesh {
    Buffer vertex,index,atlas,motion;
};
struct Gpu : Device {
    unsigned w{},h{};
    uint64_t version{};
    VkRenderPass pass{}, output{};
    VkDescriptorSetLayout descriptors{};
    VkPipelineLayout layout{};
    VkPipeline pso[5]{}, particles{}, sprites[3]{}, post[2]{};
    std::unordered_map<std::string,VkShaderModule> modules;
    Buffer vertex,index,atlas,cinematic;
    Mesh actors,pistol,shield,scene,equipment[14];
    unsigned count[5]{},firstIndex[5]{},sceneCount[4]{};
    ~Gpu() {
        for (const auto& [name,module] : modules) if (module) vkDestroyShaderModule(device,module,nullptr);
        for (auto pipeline : pso) if (pipeline) vkDestroyPipeline(device,pipeline,nullptr);
        for (auto pipeline : sprites) if (pipeline) vkDestroyPipeline(device,pipeline,nullptr);
        if (particles) vkDestroyPipeline(device,particles,nullptr);
        for (auto pipeline : post) if (pipeline) vkDestroyPipeline(device,pipeline,nullptr);
        if (layout) vkDestroyPipelineLayout(device,layout,nullptr);
        if (descriptors) vkDestroyDescriptorSetLayout(device,descriptors,nullptr);
        if (pass) vkDestroyRenderPass(device,pass,nullptr);
    }
    bool Upload(Buffer& dest, const void* src, size_t bytes) {
        dest.fill(*this,src,bytes);
        return true;
    }
    bool Prepare(Mesh& mesh, const Models& model) {
        if (model.indices.empty()) return true;
        if (!model.motion.empty()) mesh.motion.fill(*this,model.motion.data(),model.motion.size()*2);
        mesh.vertex.fill(*this,model.vertices.data(),model.vertices.size()*sizeof(Vertex));
        mesh.index.fill(*this,model.indices.data(),model.indices.size()*4);
        mesh.atlas.fill(*this,model.atlas.data(),model.atlas.size());
        return true;
    }
    bool prepare_buffers(const Map& map) {
#include "rc_setup.inc"
    }
    VkShaderModule module(const char* name, bool fragment) {
        auto& handle = modules[name];
        if (handle) return handle;
        std::vector<uint32_t> words;
        std::string why;
        if (!gpu::CompileHlslToSpirv(shader,name,fragment,words,&why))
            throw std::runtime_error(std::string(name) + " shader failed: " + why);
        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize = words.size()*4; info.pCode = words.data();
        check(vkCreateShaderModule(device,&info,nullptr,&handle));
        return handle;
    }
    VkPipeline pipeline(const char* vs, const char* ps, int mode, bool mesh, bool output_pass = false) {
        VkPipelineShaderStageCreateInfo stages[2]{};
        for (unsigned i : {0u,1u}) {
            stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
            stages[i].pName = i ? ps : vs;
            stages[i].module = module(stages[i].pName, i != 0);
        }
        static_assert(sizeof(Vertex)==32);
        VkVertexInputBindingDescription bindings[] = {
            {0,32,VK_VERTEX_INPUT_RATE_VERTEX}, {1,32,VK_VERTEX_INPUT_RATE_VERTEX},
            {2,8,VK_VERTEX_INPUT_RATE_VERTEX}, {3,8,VK_VERTEX_INPUT_RATE_VERTEX}};
        VkVertexInputAttributeDescription attrs[] = {
            {0,0,VK_FORMAT_R32G32B32_SFLOAT,0}, {1,0,VK_FORMAT_R32G32_SFLOAT,12},
            {2,0,VK_FORMAT_R8G8B8A8_UNORM,20}, {3,0,VK_FORMAT_R16G16B16A16_UINT,24},
            {4,1,VK_FORMAT_R16G16B16A16_SINT,0}, {5,1,VK_FORMAT_R16G16B16A16_SINT,8},
            {6,1,VK_FORMAT_R16G16B16A16_SINT,16}, {7,1,VK_FORMAT_R16G16B16A16_SINT,24},
            {8,2,VK_FORMAT_R16G16B16A16_SINT,0}, {9,3,VK_FORMAT_R16G16B16A16_SINT,0}};
        VkPipelineVertexInputStateCreateInfo vertex_input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        if (mesh) {
            vertex_input.vertexBindingDescriptionCount = std::size(bindings);
            vertex_input.pVertexBindingDescriptions = bindings;
            vertex_input.vertexAttributeDescriptionCount = std::size(attrs);
            vertex_input.pVertexAttributeDescriptions = attrs;
        }
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo view{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        view.viewportCount = view.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.lineWidth = 1;
        if (mode == 4) { rs.depthBiasEnable = VK_TRUE; rs.depthBiasConstantFactor = -4; }
        VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        depth.depthTestEnable = !output_pass;
        depth.depthWriteEnable = mesh && mode == 0;
        depth.depthCompareOp = mesh && mode ? VK_COMPARE_OP_LESS_OR_EQUAL : VK_COMPARE_OP_LESS;
        VkPipelineColorBlendAttachmentState blend{};
        blend.colorWriteMask = 15;
        blend.blendEnable = mode != 0;
        blend.srcColorBlendFactor = mode == 4 ? VK_BLEND_FACTOR_DST_COLOR :
                                    mode == 5 ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_SRC_ALPHA;
        blend.dstColorBlendFactor = mode == 3 ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA : VK_BLEND_FACTOR_ONE;
        blend.colorBlendOp = mode == 2 ? VK_BLEND_OP_REVERSE_SUBTRACT : VK_BLEND_OP_ADD;
        blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        VkPipelineColorBlendStateCreateInfo color{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        color.attachmentCount = 1; color.pAttachments = &blend;
        VkDynamicState dynamic[] = {VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dyn.dynamicStateCount = 2; dyn.pDynamicStates = dynamic;
        VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pi.stageCount=2; pi.pStages=stages; pi.pVertexInputState=&vertex_input; pi.pInputAssemblyState=&ia;
        pi.pViewportState=&view; pi.pRasterizationState=&rs; pi.pMultisampleState=&samples;
        pi.pDepthStencilState=&depth; pi.pColorBlendState=&color; pi.pDynamicState=&dyn;
        pi.layout=layout; pi.renderPass=output_pass ? output : pass;
        VkPipeline result{};
        check(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&pi,nullptr,&result));
        return result;
    }
    void initialize(VkPhysicalDevice physical, VkDevice dev, VkRenderPass target, unsigned width, unsigned height) {
        version = revision; w = width; h = height; output = target; device = dev;
        vkGetPhysicalDeviceProperties(physical,&properties);
        vkGetPhysicalDeviceMemoryProperties(physical,&memory);
        VkAttachmentDescription a[2]{};
        for (int i : {0,1}) {
            a[i].format = i ? depth_format : color_format;
            a[i].samples = VK_SAMPLE_COUNT_1_BIT;
            a[i].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            a[i].storeOp = i ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
            a[i].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            a[i].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            a[i].finalLayout = i ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
        VkAttachmentReference color{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkAttachmentReference depth{1,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        VkSubpassDescription subpass{};
        subpass.colorAttachmentCount = 1; subpass.pColorAttachments=&color; subpass.pDepthStencilAttachment=&depth;
        VkSubpassDependency dep{0,VK_SUBPASS_EXTERNAL,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT};
        VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        rp.attachmentCount=2; rp.pAttachments=a; rp.subpassCount=1; rp.pSubpasses=&subpass;
        rp.dependencyCount=1; rp.pDependencies=&dep;
        check(vkCreateRenderPass(device,&rp,nullptr,&pass));
        // The shared SDK compiler maps b0, t0 and t1 to slots 0, 2 and 3.
        VkDescriptorSetLayoutBinding bindings[] = {
            {0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT},
            {2,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT},
            {3,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,1,VK_SHADER_STAGE_FRAGMENT_BIT}};
        VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        li.bindingCount=std::size(bindings); li.pBindings=bindings;
        check(vkCreateDescriptorSetLayout(device,&li,nullptr,&descriptors));
        VkPipelineLayoutCreateInfo layout_info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layout_info.setLayoutCount=1; layout_info.pSetLayouts=&descriptors;
        check(vkCreatePipelineLayout(device,&layout_info,nullptr,&layout));
        for (unsigned i=0; i<5; ++i) pso[i]=pipeline("VS","PS",i,true);
        particles=pipeline("Spray","Soft",3,false);
        sprites[0]=pipeline("Emit","SpritePS",3,false);
        sprites[1]=pipeline("Emit","SpritePS",1,false);
        sprites[2]=pipeline("Emit","SpritePS",5,false);
        post[0]=pipeline("Fullscreen","Copy",0,false,true);
        post[1]=pipeline("Fullscreen","Thermal",0,false,true);
        if (!prepare_buffers(*active)) throw std::runtime_error("Invalid scene geometry");
    }
};
}

// Only immutable meshes and pipelines are shared. The backend reuses each Frame
// after its fence retires, including its depth image, dynamic bodies and constants.
struct Frame {
    std::shared_ptr<Gpu> gpu;
    Image color,depth;
    VkFramebuffer target{};
    VkDescriptorPool pool{};
    VkCommandBuffer cmd{};
    const Buffer* atlas{};
    struct Page {
        Buffer data;
        std::unordered_map<VkBuffer,VkDescriptorSet> sets;
    };
    std::vector<std::unique_ptr<Page>> pages;
    unsigned stride{}, draws{};
    Buffer body_buffer;
    std::vector<Vertex> posed;
    std::array<float,56> state{};
    bool thermal{}, started{}, ready{};
    static constexpr unsigned per_page = 2048;

    explicit Frame(std::shared_ptr<Gpu> g) : gpu(std::move(g)) {}
    ~Frame() {
        if (pool) vkDestroyDescriptorPool(gpu->device,pool,nullptr);
        if (target) vkDestroyFramebuffer(gpu->device,target,nullptr);
    }
    void initialize() {
        color.create(*gpu,gpu->w,gpu->h,color_format,false);
        depth.create(*gpu,gpu->w,gpu->h,depth_format,true);
        VkImageView views[] = {color.view,depth.view};
        VkFramebufferCreateInfo info{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        info.renderPass=gpu->pass; info.attachmentCount=2; info.pAttachments=views;
        info.width=gpu->w; info.height=gpu->h; info.layers=1;
        check(vkCreateFramebuffer(gpu->device,&info,nullptr,&target));
        auto alignment=gpu->properties.limits.minUniformBufferOffsetAlignment;
        stride=unsigned((sizeof(state)+alignment-1)&~(alignment-1));
        VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,256},
            {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,256},{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,256}};
        VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pi.maxSets=256; pi.poolSizeCount=std::size(sizes); pi.pPoolSizes=sizes;
        check(vkCreateDescriptorPool(gpu->device,&pi,nullptr,&pool));
    }
    void viewport() const {
        VkViewport vp{0,float(gpu->h),float(gpu->w),-float(gpu->h),0,1};
        VkRect2D sc{{0,0},{gpu->w,gpu->h}};
        vkCmdSetViewport(cmd,0,1,&vp);
        vkCmdSetScissor(cmd,0,1,&sc);
    }
    void begin_pass() {
        VkClearValue clear[2]{};
        clear[0].color = thermal ? VkClearColorValue{{0,0,0,1}} : VkClearColorValue{{.39f,.47f,.55f,1}};
        clear[1].depthStencil.depth=1;
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        bi.renderPass=gpu->pass; bi.framebuffer=target; bi.renderArea.extent={gpu->w,gpu->h};
        bi.clearValueCount=2; bi.pClearValues=clear;
        vkCmdBeginRenderPass(cmd,&bi,VK_SUBPASS_CONTENTS_INLINE);
        started=true;
        viewport();
    }
    void clear_depth() {
        VkClearAttachment clear{};
        clear.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        clear.clearValue.depthStencil.depth=1;
        VkClearRect rect{{{0,0},{gpu->w,gpu->h}},0,1};
        vkCmdClearAttachments(cmd,1,&clear,1,&rect);
    }
    void pipeline(VkPipeline handle) { vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,handle); }
    void vertex_buffer(unsigned binding, const Buffer& source, VkDeviceSize offset=0) {
        if (!source || offset>=source.size) throw std::runtime_error("Invalid vertex offset");
        vkCmdBindVertexBuffers(cmd,binding,1,&source.buffer,&offset);
    }
    const Buffer* animated{};
    const Buffer* keys_buffer{};
    VkDeviceSize pose_start{}, key_start{}, key_stride{};
    void pose() { animated=nullptr; keys_buffer=nullptr; }
    void pose(const Buffer& motion, unsigned bytes, unsigned lane) {
        pose();
        if (!bytes) return;
        if ((uint64_t(lane)+1)*bytes > motion.size) throw std::runtime_error("Invalid animation lane");
        animated=&motion;
        pose_start=uint64_t(lane)*bytes;
    }
    void keys(const Buffer& motion, unsigned bytes, unsigned first) {
        if (!bytes || (uint64_t(first)+2)*bytes > motion.size) throw std::runtime_error("Invalid keyframe pair");
        keys_buffer=&motion;
        key_start=uint64_t(first)*bytes;
        key_stride=bytes;
    }
    const Buffer* vertices{};
    void bind_mesh(const Buffer& v, const Buffer& i, const Buffer& a) {
        vertices=&v; atlas=&a;
        vkCmdBindIndexBuffer(cmd,i.buffer,0,VK_INDEX_TYPE_UINT32);
    }
    void world() { bind_mesh(gpu->vertex,gpu->index,gpu->atlas); }
    void bind(const Mesh& m) { bind_mesh(m.vertex,m.index,m.atlas); }
    void streams() {
        // Inactive pose attributes are ignored by the shader. Bind the current
        // 32-byte mesh stream there, so every fetch remains in range.
        vertex_buffer(0,*vertices);
        vertex_buffer(1,animated ? *animated : *vertices,animated ? pose_start : 0);
        vertex_buffer(2,keys_buffer ? *keys_buffer : *vertices,keys_buffer ? key_start : 0);
        vertex_buffer(3,keys_buffer ? *keys_buffer : *vertices,keys_buffer ? key_start+key_stride : 0);
    }
    void constants(unsigned index,unsigned count,const float* source,unsigned offset) {
        unsigned start = index==0 ? 0 : index==2 ? 16 : 48;
        std::copy_n(source,count,state.begin()+start+offset);
    }
    void publish() {
        unsigned page=draws/per_page, offset=(draws%per_page)*stride;
        if (page>=pages.size()) {
            auto next=std::make_unique<Page>();
            next->data.fill(*gpu,nullptr,size_t(stride)*per_page,true);
            pages.push_back(std::move(next));
        }
        auto& current=*pages[page];
        auto& set=current.sets[atlas->buffer];
        if (!set) {
            VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            ai.descriptorPool=pool; ai.descriptorSetCount=1; ai.pSetLayouts=&gpu->descriptors;
            check(vkAllocateDescriptorSets(gpu->device,&ai,&set));
            VkDescriptorBufferInfo uniform{current.data.buffer,0,sizeof(state)}, pixels{atlas->buffer,0,atlas->size};
            VkDescriptorImageInfo image{VK_NULL_HANDLE,color.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet writes[]={
                {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,nullptr,set,0,0,1,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,nullptr,&uniform},
                {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,nullptr,set,2,0,1,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,nullptr,&pixels},
                {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,nullptr,set,3,0,1,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,&image}};
            vkUpdateDescriptorSets(gpu->device,std::size(writes),writes,0,nullptr);
        }
        std::memcpy(static_cast<char*>(current.data.data)+offset,state.data(),sizeof(state));
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,gpu->layout,0,1,&set,1,&offset);
        ++draws;
    }
    void indexed(unsigned count,unsigned instances,unsigned first,int base,unsigned start) {
        streams(); publish();
        vkCmdDrawIndexed(cmd,count,instances,first,base,start);
    }
    void draw(unsigned count,unsigned instances,unsigned first,unsigned start) {
        if (vertices == &body_buffer) streams();
        publish();
        vkCmdDraw(cmd,count,instances,first,start);
    }
#include "rc_body.inc"
};

void Prepare(std::shared_ptr<Frame>& frame, VkPhysicalDevice physical, VkDevice device, VkCommandBuffer cmd,
             VkRenderPass output,unsigned width,unsigned height) {
    static std::weak_ptr<Gpu> cache;
    if (!active || render_error || !width || !height) { frame.reset(); return; }
    try {
        auto gpu=cache.lock();
        if (!gpu || gpu->device!=device || gpu->version!=revision || gpu->output!=output ||
            gpu->w!=width || gpu->h!=height) {
            gpu=std::make_shared<Gpu>();
            gpu->initialize(physical,device,output,width,height);
            cache=gpu;
        }
        if (!frame || frame->gpu!=gpu) {
            frame=std::make_shared<Frame>(gpu);
            frame->initialize();
        }
        frame->cmd=cmd;
        frame->draws=0; frame->ready=false;
        frame->pose();
        if (!frame->record(*active,width,height)) throw std::runtime_error("Scene recording failed");
        frame->ready=true;
    } catch (const std::exception& e) {
        LOGE("Roll Call Vulkan: %s",e.what());
        render_error=true;
    }
    if (frame && frame->started) {
        vkCmdEndRenderPass(cmd);
        frame->started=false;
    }
}

void Composite(const std::shared_ptr<Frame>& frame, VkCommandBuffer cmd) {
    if (!frame || !frame->ready || render_error) return;
    frame->cmd=cmd;
    frame->viewport();
    frame->pipeline(frame->gpu->post[frame->thermal]);
    // The Xbox blit bound its own descriptors between these two passes.
    if (frame->draws) {
        auto set=frame->pages.front()->sets.begin()->second;
        uint32_t offset=0;
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,frame->gpu->layout,0,1,&set,1,&offset);
        vkCmdDraw(cmd,3,1,0,0);
    }
}
}
