// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "room_sampler.hpp"

#include <vector>

namespace ptb::detail {
namespace {
constexpr std::uint32_t code[]{
#include "orbit.comp.inc"
};
constexpr VkDeviceSize bytes = 2 * RoomSampler::side * RoomSampler::side * sizeof(float);
constexpr auto format = VK_FORMAT_D16_UNORM;

bool supported(const XrGraphicsBindingVulkan2KHR& binding) {
    std::uint32_t count{};
    vkGetPhysicalDeviceQueueFamilyProperties(binding.physicalDevice, &count, nullptr);
    if (binding.queueFamilyIndex >= count) return false;
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(binding.physicalDevice, &count, families.data());
    const auto& family = families[binding.queueFamilyIndex];
    if (binding.queueIndex >= family.queueCount || !(family.queueFlags & VK_QUEUE_COMPUTE_BIT))
        return false;
    VkFormatProperties props{};
    vkGetPhysicalDeviceFormatProperties(binding.physicalDevice, format, &props);
    return props.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
}
} // namespace

struct RoomSampler::Impl {
    VkDevice device{};
    VkBuffer buffer{};
    VkDeviceMemory memory{};
    void* mapped{};
    VkSampler sampler{};
    VkDescriptorSetLayout layout{};
    VkDescriptorPool pool{};
    VkDescriptorSet set{};
    VkPipelineLayout pipelineLayout{};
    VkPipeline pipeline{};
    struct View { VkImage image; VkImageView view; };
    std::vector<View> views;
    VkImage bound{};

    ~Impl() {
        vkDestroyPipeline(device, pipeline, nullptr);
        vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
        vkDestroyDescriptorPool(device, pool, nullptr);
        vkDestroyDescriptorSetLayout(device, layout, nullptr);
        for (auto v : views) vkDestroyImageView(device, v.view, nullptr);
        vkDestroySampler(device, sampler, nullptr);
        if (mapped) vkUnmapMemory(device, memory);
        vkDestroyBuffer(device, buffer, nullptr);
        vkFreeMemory(device, memory, nullptr);
    }

    bool openBuffer(VkPhysicalDevice gpu) {
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = bytes;
        info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        if (vkCreateBuffer(device, &info, nullptr, &buffer) != VK_SUCCESS) return false;
        VkMemoryRequirements needs{};
        vkGetBufferMemoryRequirements(device, buffer, &needs);
        VkPhysicalDeviceMemoryProperties props{};
        vkGetPhysicalDeviceMemoryProperties(gpu, &props);
        constexpr auto flags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        for (std::uint32_t i = 0; i < props.memoryTypeCount; ++i) {
            if (!(needs.memoryTypeBits & (1u << i)) ||
                (props.memoryTypes[i].propertyFlags & flags) != flags) continue;
            VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            alloc.allocationSize = needs.size;
            alloc.memoryTypeIndex = i;
            return vkAllocateMemory(device, &alloc, nullptr, &memory) == VK_SUCCESS &&
                   vkBindBufferMemory(device, buffer, memory, 0) == VK_SUCCESS &&
                   vkMapMemory(device, memory, 0, bytes, 0, &mapped) == VK_SUCCESS;
        }
        return false;
    }

    bool openPipeline() {
        VkSamplerCreateInfo sample{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sample.magFilter = sample.minFilter = VK_FILTER_NEAREST;
        sample.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        sample.addressModeU = sample.addressModeV = sample.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        if (vkCreateSampler(device, &sample, nullptr, &sampler) != VK_SUCCESS) return false;

        constexpr auto imageType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        constexpr auto bufferType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        const VkDescriptorSetLayoutBinding bindings[]{
            {0, imageType, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
            {1, bufferType, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
        VkDescriptorSetLayoutCreateInfo desc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        desc.bindingCount = 2;
        desc.pBindings = bindings;
        if (vkCreateDescriptorSetLayout(device, &desc, nullptr, &layout) != VK_SUCCESS) return false;
        const VkDescriptorPoolSize sizes[]{{imageType, 1}, {bufferType, 1}};
        VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        poolInfo.maxSets = 1;
        poolInfo.poolSizeCount = 2;
        poolInfo.pPoolSizes = sizes;
        if (vkCreateDescriptorPool(device, &poolInfo, nullptr, &pool) != VK_SUCCESS) return false;
        VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        alloc.descriptorPool = pool;
        alloc.descriptorSetCount = 1;
        alloc.pSetLayouts = &layout;
        if (vkAllocateDescriptorSets(device, &alloc, &set) != VK_SUCCESS) return false;
        const VkDescriptorBufferInfo output{buffer, 0, bytes};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = set;
        write.dstBinding = 1;
        write.descriptorCount = 1;
        write.descriptorType = bufferType;
        write.pBufferInfo = &output;
        vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);

        VkPipelineLayoutCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        info.setLayoutCount = 1;
        info.pSetLayouts = &layout;
        if (vkCreatePipelineLayout(device, &info, nullptr, &pipelineLayout) != VK_SUCCESS) return false;
        VkShaderModuleCreateInfo shader{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        shader.codeSize = sizeof(code);
        shader.pCode = code;
        VkComputePipelineCreateInfo compute{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        compute.layout = pipelineLayout;
        compute.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        compute.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        compute.stage.pName = "main";
        if (vkCreateShaderModule(device, &shader, nullptr, &compute.stage.module) != VK_SUCCESS) return false;
        const auto status = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &compute, nullptr, &pipeline);
        vkDestroyShaderModule(device, compute.stage.module, nullptr);
        return status == VK_SUCCESS;
    }

    // The provider cycles through a fixed swapchain. Cache one view per
    // image, reusing the descriptor set after the renderer's fence wait.
    bool bind(VkImage image) {
        if (bound == image) return true;
        VkImageView view{};
        for (auto v : views) if (v.image == image) view = v.view;
        if (!view) {
            VkImageViewCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            info.image = image;
            info.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
            info.format = format;
            info.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 2};
            views.push_back({image, {}});
            if (vkCreateImageView(device, &info, nullptr, &views.back().view) != VK_SUCCESS) return false;
            view = views.back().view;
        }
        const VkDescriptorImageInfo input{sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = set;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &input;
        vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
        bound = image;
        return true;
    }
};

RoomSampler::RoomSampler() = default;
RoomSampler::~RoomSampler() = default;

void RoomSampler::init(const XrGraphicsBindingVulkan2KHR& binding) noexcept {
    binding_ = binding;
}

bool RoomSampler::record(VkCommandBuffer command, VkImage image) noexcept {
    if (!command || !image || !binding_.device || !binding_.physicalDevice) return false;
    // Unsupported queues or resource failures disable only depth sampling.
    // Leave the command buffer untouched unless all resources are ready.
    try {
        if (!impl) {
            if (!supported(binding_)) {
                binding_ = {};
                return false;
            }
            impl = std::make_unique<Impl>();
            impl->device = binding_.device;
            if (!impl->openBuffer(binding_.physicalDevice) || !impl->openPipeline()) {
                impl.reset();
                binding_ = {};
                return false;
            }
        }
        if (!impl->bind(image)) {
            impl.reset();
            binding_ = {};
            return false;
        }
    } catch (...) {
        impl.reset();
        binding_ = {};
        return false;
    }
    vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, impl->pipeline);
    vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE, impl->pipelineLayout,
                            0, 1, &impl->set, 0, nullptr);
    static_assert(side % 8 == 0);
    vkCmdDispatch(command, side / 8, side / 8, 2);
    VkBufferMemoryBarrier ready{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
    ready.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    ready.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    ready.srcQueueFamilyIndex = ready.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    ready.buffer = impl->buffer;
    ready.size = bytes;
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                         0, 0, nullptr, 1, &ready, 0, nullptr);
    return true;
}

const float* RoomSampler::values() const noexcept {
    return impl ? static_cast<const float*>(impl->mapped) : nullptr;
}

} // namespace ptb::detail
