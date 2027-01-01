// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "vulkan.hpp"
#include "panel.hpp"

#include <algorithm>
#include <cstring>
#include <vector>

namespace ptb::detail {
namespace {

void require(VkResult result, const char* operation) {
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string(operation) + " (Vulkan " + std::to_string(result) + ")");
}

template<typename T>
T load(XrInstance instance, const char* name) {
    PFN_xrVoidFunction function{};
    check(xrGetInstanceProcAddr(instance, name, &function), name);
    if (!function) throw std::runtime_error(std::string("Missing ") + name);
    return reinterpret_cast<T>(function);
}

} // namespace

XrGraphicsBindingVulkan2KHR Vulkan::open(XrInstance xr, XrSystemId system) {
    auto requirements = load<PFN_xrGetVulkanGraphicsRequirements2KHR>(xr, "xrGetVulkanGraphicsRequirements2KHR");
    auto createInstance = load<PFN_xrCreateVulkanInstanceKHR>(xr, "xrCreateVulkanInstanceKHR");
    auto getDevice = load<PFN_xrGetVulkanGraphicsDevice2KHR>(xr, "xrGetVulkanGraphicsDevice2KHR");
    auto createDevice = load<PFN_xrCreateVulkanDeviceKHR>(xr, "xrCreateVulkanDeviceKHR");

    XrGraphicsRequirementsVulkan2KHR versions{XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN2_KHR};
    check(requirements(xr, system, &versions), "Query Vulkan requirements");
    const auto minimum = versions.minApiVersionSupported;
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "Past the Bezel";
    app.apiVersion = VK_MAKE_API_VERSION(0, XR_VERSION_MAJOR(minimum), XR_VERSION_MINOR(minimum), 0);
    VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    info.pApplicationInfo = &app;
    XrVulkanInstanceCreateInfoKHR request{XR_TYPE_VULKAN_INSTANCE_CREATE_INFO_KHR};
    request.systemId = system;
    request.pfnGetInstanceProcAddr = vkGetInstanceProcAddr;
    request.vulkanCreateInfo = &info;
    VkResult result{};
    check(createInstance(xr, &request, &instance, &result), "OpenXR Vulkan instance");
    require(result, "Create Vulkan instance");

    VkPhysicalDevice gpu{};
    XrVulkanGraphicsDeviceGetInfoKHR select{XR_TYPE_VULKAN_GRAPHICS_DEVICE_GET_INFO_KHR};
    select.systemId = system;
    select.vulkanInstance = instance;
    check(getDevice(xr, &select, &gpu), "Find runtime GPU");
    std::uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, families.data());
    std::uint32_t family = 0;
    while (family < count && !(families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT)) ++family;
    if (family == count) throw std::runtime_error("No graphics queue on the runtime GPU");

    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queues{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queues.queueFamilyIndex = family;
    queues.queueCount = 1;
    queues.pQueuePriorities = &priority;
    VkDeviceCreateInfo deviceInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    deviceInfo.queueCreateInfoCount = 1;
    deviceInfo.pQueueCreateInfos = &queues;
    XrVulkanDeviceCreateInfoKHR deviceRequest{XR_TYPE_VULKAN_DEVICE_CREATE_INFO_KHR};
    deviceRequest.systemId = system;
    deviceRequest.pfnGetInstanceProcAddr = vkGetInstanceProcAddr;
    deviceRequest.vulkanPhysicalDevice = gpu;
    deviceRequest.vulkanCreateInfo = &deviceInfo;
    check(createDevice(xr, &deviceRequest, &device, &result), "OpenXR Vulkan device");
    require(result, "Create Vulkan device");
    vkGetDeviceQueue(device, family, 0, &queue);
    allocate(gpu, family);

    XrGraphicsBindingVulkan2KHR binding{XR_TYPE_GRAPHICS_BINDING_VULKAN2_KHR};
    binding.instance = instance;
    binding.physicalDevice = gpu;
    binding.device = device;
    binding.queueFamilyIndex = family;
    return binding;
}

void Vulkan::allocate(VkPhysicalDevice gpu, std::uint32_t family) {
    VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    poolInfo.queueFamilyIndex = family;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    require(vkCreateCommandPool(device, &poolInfo, nullptr, &pool), "Create command pool");
    VkCommandBufferAllocateInfo commands{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    commands.commandPool = pool;
    commands.commandBufferCount = 1;
    commands.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    require(vkAllocateCommandBuffers(device, &commands, &command), "Allocate command buffer");

    VkBufferCreateInfo buffer{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    buffer.size = Panel::bytes;
    buffer.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    buffer.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    require(vkCreateBuffer(device, &buffer, nullptr, &staging), "Create upload buffer");

    VkMemoryRequirements needs{};
    vkGetBufferMemoryRequirements(device, staging, &needs);
    VkPhysicalDeviceMemoryProperties properties{};
    vkGetPhysicalDeviceMemoryProperties(gpu, &properties);
    constexpr auto access = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = needs.size;
    for (std::uint32_t i = 0; i < properties.memoryTypeCount; ++i) {
        if ((needs.memoryTypeBits & (1u << i)) &&
            (properties.memoryTypes[i].propertyFlags & access) == access) {
            alloc.memoryTypeIndex = i;
            require(vkAllocateMemory(device, &alloc, nullptr, &memory), "Allocate upload memory");
            require(vkBindBufferMemory(device, staging, memory, 0), "Bind upload buffer");
            require(vkMapMemory(device, memory, 0, Panel::bytes, 0, &mapped), "Map upload buffer");
            return;
        }
    }
    throw std::runtime_error("No coherent staging memory on the runtime GPU");
}

void Vulkan::upload(VkImage image, VkFormat format, std::span<const std::uint8_t> rgba) {
    std::memcpy(mapped, rgba.data(), rgba.size());
    if (format == VK_FORMAT_B8G8R8A8_SRGB) {
        auto* pixel = static_cast<std::uint8_t*>(mapped);
        for (std::size_t i = 0; i < rgba.size(); i += 4) std::swap(pixel[i], pixel[i + 2]);
    }

    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    require(vkBeginCommandBuffer(command, &begin), "Begin panel upload");
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    // Every upload replaces the entire previous image.
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {Panel::width, Panel::height, 1};
    vkCmdCopyBufferToImage(command, staging, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);

    // Hand a color swapchain image back in the layout required by OpenXR.
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
    require(vkEndCommandBuffer(command), "End panel upload");
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &command;
    require(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE), "Submit panel upload");
    require(vkQueueWaitIdle(queue), "Finish panel upload");
}

void Vulkan::drain() const {
    if (device) vkDeviceWaitIdle(device);
}

Vulkan::~Vulkan() {
    if (mapped) vkUnmapMemory(device, memory);
    if (staging) vkDestroyBuffer(device, staging, nullptr);
    if (memory) vkFreeMemory(device, memory, nullptr);
    if (pool) vkDestroyCommandPool(device, pool, nullptr);
    if (device) vkDestroyDevice(device, nullptr);
    if (instance) vkDestroyInstance(instance, nullptr);
}

} // namespace ptb::detail
