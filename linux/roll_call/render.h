#pragma once
#include <memory>
#include <vulkan/vulkan.h>

namespace roll_call {
struct Frame;
void Prepare(std::shared_ptr<Frame>&, VkPhysicalDevice, VkDevice, VkCommandBuffer, VkRenderPass, unsigned, unsigned);
void Composite(const std::shared_ptr<Frame>&, VkCommandBuffer);
}
