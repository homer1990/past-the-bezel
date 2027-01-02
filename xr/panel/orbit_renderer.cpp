// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifdef PTB_ORBIT
#include "orbit_renderer.hpp"
#include "panel.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

namespace ptb::detail {
namespace {

constexpr auto stereo = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
constexpr auto depthFormat = VK_FORMAT_D16_UNORM;
constexpr std::uint32_t vertexCode[]{
#include "orbit.vert.inc"
};
constexpr std::uint32_t fragmentCode[]{
#include "orbit.frag.inc"
};

void require(VkResult result, const char* operation) {
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string(operation) + " (Vulkan " + std::to_string(result) + ")");
}

struct EyeTransform {
    XrQuaternionf orientation, eyeInverse;
    float offsetScale[4], projection[4];
};

EyeTransform transform(const XrView& eye, const XrPosef& pose, float width) {
    const auto& q = eye.pose.orientation;
    const auto& p = eye.pose.position;
    const float l = std::tan(eye.fov.angleLeft), r = std::tan(eye.fov.angleRight);
    const float t = std::tan(eye.fov.angleUp), b = std::tan(eye.fov.angleDown);
    return {pose.orientation, {-q.x, -q.y, -q.z, q.w},
            {pose.position.x-p.x, pose.position.y-p.y, pose.position.z-p.z, width/Panel::width},
            {2/(r-l), 2/(b-t), -(r+l)/(r-l), -(b+t)/(b-t)}};
}

struct Image {
    VkImage image{};
    VkImageView view{};
    VkDeviceMemory memory{};
};

struct Buffer {
    VkBuffer buffer{};
    VkDeviceMemory memory{};
    void* data{};
    VkDeviceSize capacity{};
};

struct Target {
    VkImageView view{};
    VkFramebuffer framebuffer{};
};
} // namespace

struct OrbitRenderer::Impl {
    XrSession session{};
    XrSwapchain chain{};
    XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    XrCompositionLayerProjectionView views[2]{};
    VkDevice device{};
    VkPhysicalDeviceMemoryProperties properties{};
    VkQueue queue{};
    VkCommandPool pool{};
    VkCommandBuffer command{};
    VkFence ready{};
    VkExtent2D extent{};
    VkRenderPass pass{};
    VkDescriptorSetLayout layout{};
    VkDescriptorPool descriptors{};
    VkDescriptorSet set{};
    VkSampler sampler{};
    VkPipelineLayout pipelineLayout{};
    VkPipeline pipeline{};
    VkShaderModule vert{}, frag{};
    Image depth, texture;
    Buffer mesh, staging;
    std::vector<std::array<Target,2>> targets;
    std::uint32_t vertexCount{};
    bool dirty = false, textured = false;

    ~Impl();
    VkDeviceMemory allocate(VkMemoryRequirements needs, VkMemoryPropertyFlags flags);
    void create(Buffer& dst, VkDeviceSize size, VkBufferUsageFlags usage);
    void release(Buffer& dst);
    VkImageView view(VkImage image, VkFormat format, VkImageAspectFlags aspect, unsigned eye = 0);
    void create(Image& dst, VkExtent2D size, VkFormat format, VkImageUsageFlags usage,
                VkImageAspectFlags aspect);
    void openTargets(XrInstance instance, XrSystemId system, VkFormat format);
    void openTexture();
    void openPipeline();
    void upload();
    void render(unsigned index, const XrView* eyes, const XrPosef& pose, float width);
};

OrbitRenderer::Impl::~Impl() {
    if (!device) return;
    if (queue) vkQueueWaitIdle(queue);
    vkDestroyFence(device, ready, nullptr);
    vkDestroyCommandPool(device, pool, nullptr);
    vkDestroyPipeline(device, pipeline, nullptr);
    vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
    vkDestroyShaderModule(device, vert, nullptr);
    vkDestroyShaderModule(device, frag, nullptr);
    vkDestroyDescriptorPool(device, descriptors, nullptr);
    vkDestroyDescriptorSetLayout(device, layout, nullptr);
    vkDestroySampler(device, sampler, nullptr);
    for (auto& pair : targets) {
        for (auto& target : pair) {
            vkDestroyFramebuffer(device, target.framebuffer, nullptr);
            vkDestroyImageView(device, target.view, nullptr);
        }
    }
    vkDestroyRenderPass(device, pass, nullptr);
    for (auto image : {depth, texture}) {
        vkDestroyImageView(device, image.view, nullptr);
        vkDestroyImage(device, image.image, nullptr);
        vkFreeMemory(device, image.memory, nullptr);
    }
    release(mesh);
    release(staging);
    if (chain) xrDestroySwapchain(chain);
}

VkDeviceMemory OrbitRenderer::Impl::allocate(VkMemoryRequirements needs, VkMemoryPropertyFlags flags) {
    for (unsigned i = 0; i < properties.memoryTypeCount; ++i) {
        if ((needs.memoryTypeBits & (1u << i)) &&
            (properties.memoryTypes[i].propertyFlags & flags) == flags) {
            VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            info.allocationSize = needs.size;
            info.memoryTypeIndex = i;
            VkDeviceMemory memory{};
            require(vkAllocateMemory(device, &info, nullptr, &memory), "Allocate launcher memory");
            return memory;
        }
    }
    throw std::runtime_error("No suitable memory for launcher");
}

void OrbitRenderer::Impl::release(Buffer& dst) {
    if (dst.data) vkUnmapMemory(device, dst.memory);
    vkDestroyBuffer(device, dst.buffer, nullptr);
    vkFreeMemory(device, dst.memory, nullptr);
    dst = {};
}

void OrbitRenderer::Impl::create(Buffer& dst, VkDeviceSize size, VkBufferUsageFlags usage) {
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = dst.capacity = size;
    info.usage = usage;
    require(vkCreateBuffer(device, &info, nullptr, &dst.buffer), "Create launcher buffer");
    VkMemoryRequirements needs{};
    vkGetBufferMemoryRequirements(device, dst.buffer, &needs);
    dst.memory = allocate(needs, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    require(vkBindBufferMemory(device, dst.buffer, dst.memory, 0), "Bind launcher memory");
    require(vkMapMemory(device, dst.memory, 0, size, 0, &dst.data), "Map launcher memory");
}

VkImageView OrbitRenderer::Impl::view(VkImage image, VkFormat format, VkImageAspectFlags aspect,
                                      unsigned eye) {
    VkImageViewCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    info.image = image;
    info.format = format;
    info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    info.subresourceRange = {aspect, 0, 1, eye, 1};
    VkImageView result{};
    require(vkCreateImageView(device, &info, nullptr, &result), "Create launcher image view");
    return result;
}

void OrbitRenderer::Impl::create(Image& dst, VkExtent2D size, VkFormat format,
                                 VkImageUsageFlags usage, VkImageAspectFlags aspect) {
    VkImageCreateInfo image{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    image.imageType = VK_IMAGE_TYPE_2D;
    image.format = format;
    image.extent = {size.width, size.height, 1};
    image.mipLevels = image.arrayLayers = 1;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.usage = usage;
    require(vkCreateImage(device, &image, nullptr, &dst.image), "Create launcher image");
    VkMemoryRequirements needs{};
    vkGetImageMemoryRequirements(device, dst.image, &needs);
    dst.memory = allocate(needs, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    require(vkBindImageMemory(device, dst.image, dst.memory, 0), "Bind launcher image");
    dst.view = view(dst.image, format, aspect);
}

void OrbitRenderer::Impl::openTargets(XrInstance instance, XrSystemId system, VkFormat format) {
    XrViewConfigurationView config[2]{{XR_TYPE_VIEW_CONFIGURATION_VIEW}, {XR_TYPE_VIEW_CONFIGURATION_VIEW}};
    std::uint32_t count = 0;
    check(xrEnumerateViewConfigurationViews(instance, system, stereo, 2, &count, config),
          "Read eye resolutions");
    if (count != 2) throw std::runtime_error("Orbit needs two eyes");
    extent = {std::min(config[0].recommendedImageRectWidth, config[1].recommendedImageRectWidth),
              std::min(config[0].recommendedImageRectHeight, config[1].recommendedImageRectHeight)};
    XrSwapchainCreateInfo swap{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    swap.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    swap.width = extent.width;
    swap.height = extent.height;
    swap.format = format;
    swap.sampleCount = swap.faceCount = swap.mipCount = 1;
    swap.arraySize = 2;
    check(xrCreateSwapchain(session, &swap, &chain), "Create stereo launcher swapchain");
    check(xrEnumerateSwapchainImages(chain, 0, &count, nullptr), "Count stereo images");
    if (!count) throw std::runtime_error("Empty stereo swapchain");
    std::vector<XrSwapchainImageVulkan2KHR> images(count, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN2_KHR});
    check(xrEnumerateSwapchainImages(chain, count, &count,
        reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())), "Get stereo images");

    // Clear to transparent black to leave room passthrough visible between icons.
    VkAttachmentDescription attachments[2]{};
    for (auto& a : attachments) {
        a.samples = VK_SAMPLE_COUNT_1_BIT;
        a.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        a.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        a.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    }
    attachments[0].format = format;
    attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachments[1].format = depthFormat;
    attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    VkAttachmentReference color{0, attachments[0].finalLayout};
    VkAttachmentReference z{1, attachments[1].finalLayout};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color;
    subpass.pDepthStencilAttachment = &z;

    // One transient depth image is shared between consecutive eye passes.
    VkSubpassDependency sync{};
    sync.srcSubpass = VK_SUBPASS_EXTERNAL;
    sync.srcStageMask = sync.dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
        VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    sync.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    sync.dstAccessMask = sync.srcAccessMask | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                         VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
    VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    info.attachmentCount = 2;
    info.pAttachments = attachments;
    info.subpassCount = info.dependencyCount = 1;
    info.pSubpasses = &subpass;
    info.pDependencies = &sync;
    require(vkCreateRenderPass(device, &info, nullptr, &pass), "Create stereo pass");
    create(depth, extent, depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
           VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    targets.resize(count);
    for (unsigned i = 0; i < count; ++i) {
        for (unsigned eye = 0; eye < 2; ++eye) {
            auto& dst = targets[i][eye];
            dst.view = view(images[i].image, format, VK_IMAGE_ASPECT_COLOR_BIT, eye);
            VkImageView pair[]{dst.view, depth.view};
            VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            fb.renderPass = pass;
            fb.attachmentCount = 2;
            fb.pAttachments = pair;
            fb.width = extent.width;
            fb.height = extent.height;
            fb.layers = 1;
            require(vkCreateFramebuffer(device, &fb, nullptr, &dst.framebuffer), "Create eye framebuffer");
        }
    }
    for (unsigned eye = 0; eye < 2; ++eye) {
        auto& dst = views[eye];
        dst.type = XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW;
        dst.subImage.swapchain = chain;
        dst.subImage.imageArrayIndex = eye;
        dst.subImage.imageRect.extent = {int(extent.width), int(extent.height)};
    }
    layer.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    layer.viewCount = 2;
    layer.views = views;
}

void OrbitRenderer::Impl::openTexture() {
    create(texture, {Panel::width, Panel::height}, VK_FORMAT_R8G8B8A8_UNORM,
           VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    create(staging, Panel::bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    VkSamplerCreateInfo sample{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sample.minFilter = sample.magFilter = VK_FILTER_LINEAR;
    sample.addressModeU = sample.addressModeV = sample.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    require(vkCreateSampler(device, &sample, nullptr, &sampler), "Create launcher sampler");
    constexpr auto type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    VkDescriptorSetLayoutBinding binding{0, type, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo bindings{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    bindings.bindingCount = 1;
    bindings.pBindings = &binding;
    require(vkCreateDescriptorSetLayout(device, &bindings, nullptr, &layout), "Create launcher layout");
    VkDescriptorPoolSize size{type, 1};
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.maxSets = poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &size;
    require(vkCreateDescriptorPool(device, &poolInfo, nullptr, &descriptors), "Create launcher descriptors");
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = descriptors;
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &layout;
    require(vkAllocateDescriptorSets(device, &alloc, &set), "Allocate launcher descriptors");
    VkDescriptorImageInfo image{sampler, texture.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = set;
    write.descriptorCount = 1;
    write.descriptorType = type;
    write.pImageInfo = &image;
    vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
}

void OrbitRenderer::Impl::openPipeline() {
    auto shader = [&](std::span<const std::uint32_t> code, VkShaderModule& module, VkShaderStageFlagBits stage) {
        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize = code.size_bytes();
        info.pCode = code.data();
        require(vkCreateShaderModule(device, &info, nullptr, &module), "Create launcher shader");
        VkPipelineShaderStageCreateInfo out{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        out.stage = stage;
        out.module = module;
        out.pName = "main";
        return out;
    };
    VkPipelineShaderStageCreateInfo stages[]{shader(vertexCode, vert, VK_SHADER_STAGE_VERTEX_BIT),
                                             shader(fragmentCode, frag, VK_SHADER_STAGE_FRAGMENT_BIT)};
    VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(EyeTransform)};
    VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layoutInfo.setLayoutCount = layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pSetLayouts = &layout;
    layoutInfo.pPushConstantRanges = &range;
    require(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &pipelineLayout), "Create launcher pipeline layout");

    VkVertexInputBindingDescription binding{0, sizeof(OrbitVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attributes[]{
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(OrbitVertex, x)},
        {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(OrbitVertex, u)},
        {2, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(OrbitVertex, r)}};
    VkPipelineVertexInputStateCreateInfo inputs{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    inputs.vertexBindingDescriptionCount = 1;
    inputs.pVertexBindingDescriptions = &binding;
    inputs.vertexAttributeDescriptionCount = 3;
    inputs.pVertexAttributeDescriptions = attributes;
    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkViewport viewport{0, 0, float(extent.width), float(extent.height), 0, 1};
    VkRect2D rect{{}, extent};
    VkPipelineViewportStateCreateInfo region{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    region.viewportCount = region.scissorCount = 1;
    region.pViewports = &viewport;
    region.pScissors = &rect;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depthTest{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depthTest.depthTestEnable = depthTest.depthWriteEnable = VK_TRUE;
    depthTest.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VkPipelineColorBlendAttachmentState output{};
    // Premultiplied icon edges blend into their solid 3D housing.
    output.blendEnable = VK_TRUE;
    output.srcColorBlendFactor = output.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    output.dstColorBlendFactor = output.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    output.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                            VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo color{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    color.attachmentCount = 1;
    color.pAttachments = &output;
    VkGraphicsPipelineCreateInfo p{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    p.stageCount = 2;
    p.pStages = stages;
    p.pVertexInputState = &inputs;
    p.pInputAssemblyState = &assembly;
    p.pViewportState = &region;
    p.pRasterizationState = &raster;
    p.pMultisampleState = &samples;
    p.pDepthStencilState = &depthTest;
    p.pColorBlendState = &color;
    p.layout = pipelineLayout;
    p.renderPass = pass;
    require(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &p, nullptr, &pipeline), "Create launcher pipeline");
}

void OrbitRenderer::Impl::upload() {
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = texture.image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {Panel::width, Panel::height, 1};
    vkCmdCopyBufferToImage(command, staging.buffer, texture.image, barrier.newLayout, 1, &copy);
    barrier.oldLayout = barrier.newLayout;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
    dirty = false;
    textured = true;
}

void OrbitRenderer::Impl::render(unsigned index, const XrView* eyes, const XrPosef& pose, float width) {
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    require(vkBeginCommandBuffer(command, &begin), "Begin launcher draw");
    if (dirty) upload();
    VkClearValue clear[2]{};
    clear[1].depthStencil.depth = 1;
    VkRenderPassBeginInfo render{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    render.renderPass = pass;
    render.renderArea.extent = extent;
    render.clearValueCount = 2;
    render.pClearValues = clear;
    for (unsigned eye = 0; eye < 2; ++eye) {
        views[eye].pose = eyes[eye].pose;
        views[eye].fov = eyes[eye].fov;
        render.framebuffer = targets.at(index)[eye].framebuffer;
        vkCmdBeginRenderPass(command, &render, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, 1, &set, 0, nullptr);
        const VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(command, 0, 1, &mesh.buffer, &offset);
        const auto params = transform(eyes[eye], pose, width);
        vkCmdPushConstants(command, pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(params), &params);
        vkCmdDraw(command, vertexCount, 1, 0, 0);
        vkCmdEndRenderPass(command);
    }
    require(vkEndCommandBuffer(command), "End launcher draw");
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &command;
    require(vkResetFences(device, 1, &ready), "Reset launcher fence");
    require(vkQueueSubmit(queue, 1, &submit, ready), "Submit launcher draw");
}

OrbitRenderer::OrbitRenderer() = default;
OrbitRenderer::~OrbitRenderer() = default;

void OrbitRenderer::open(const XrGraphicsBindingVulkan2KHR& binding, XrInstance instance,
                         XrSystemId system, XrSession session, VkFormat format) {
    impl = std::make_unique<Impl>();
    auto& p = *impl;
    p.session = session;
    p.device = binding.device;
    vkGetPhysicalDeviceMemoryProperties(binding.physicalDevice, &p.properties);
    vkGetDeviceQueue(p.device, binding.queueFamilyIndex, binding.queueIndex, &p.queue);
    VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool.queueFamilyIndex = binding.queueFamilyIndex;
    require(vkCreateCommandPool(p.device, &pool, nullptr, &p.pool), "Create launcher command pool");
    VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    alloc.commandPool = p.pool;
    alloc.commandBufferCount = 1;
    alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    require(vkAllocateCommandBuffers(p.device, &alloc, &p.command), "Allocate launcher commands");
    VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    require(vkCreateFence(p.device, &fence, nullptr, &p.ready), "Create launcher fence");
    p.openTargets(instance, system, format);
    p.openTexture();
    p.openPipeline();
}

const XrCompositionLayerProjection* OrbitRenderer::draw(
        XrSpace local, XrTime time, XrPosef pose, float width,
        std::span<const OrbitVertex> vertices, std::span<const std::uint8_t> atlas) {
    auto& p = *impl;
    require(vkWaitForFences(p.device, 1, &p.ready, VK_TRUE, UINT64_MAX), "Wait for launcher");
    if (!vertices.empty()) {
        if (vertices.size() % 3 || vertices.size() > UINT32_MAX)
            throw std::invalid_argument("Invalid Orbit triangle list");
        if (vertices.size_bytes() > p.mesh.capacity) {
            p.release(p.mesh);
            p.create(p.mesh, vertices.size_bytes(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        }
        std::memcpy(p.mesh.data, vertices.data(), vertices.size_bytes());
        p.vertexCount = static_cast<std::uint32_t>(vertices.size());
    }
    if (!atlas.empty()) {
        if (atlas.size() != Panel::bytes) throw std::invalid_argument("Invalid Orbit atlas");
        std::memcpy(p.staging.data, atlas.data(), Panel::bytes);
        p.dirty = true;
    }
    if (!p.vertexCount || (!p.dirty && !p.textured)) return nullptr;
    XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO};
    locate.viewConfigurationType = stereo;
    locate.displayTime = time;
    locate.space = local;
    XrViewState state{XR_TYPE_VIEW_STATE};
    XrView eyes[2]{{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
    std::uint32_t count = 0;
    check(xrLocateViews(p.session, &locate, &state, 2, &count, eyes), "Locate launcher eyes");
    constexpr auto valid = XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT;
    if (count != 2 || (state.viewStateFlags & valid) != valid) return nullptr;

    std::uint32_t index = 0;
    XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    check(xrAcquireSwapchainImage(p.chain, &acquire, &index), "Acquire stereo image");
    XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wait.timeout = XR_INFINITE_DURATION;
    check(xrWaitSwapchainImage(p.chain, &wait), "Wait for stereo image");
    XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    try {
        p.render(index, eyes, pose, width);
    } catch (...) {
        xrReleaseSwapchainImage(p.chain, &release);
        throw;
    }
    // Queue ownership is shared with OpenXR. Fence reuse of our resources
    // next frame, without stalling here for both eye images to finish.
    check(xrReleaseSwapchainImage(p.chain, &release), "Release stereo image");
    p.layer.space = local;
    return &p.layer;
}
} // namespace ptb::detail
#endif
