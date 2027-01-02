// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifdef PTB_ORBIT
#include "orbit_renderer.hpp"
#include "panel.hpp"
#include "room_sampler.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <optional>
#include <utility>
#include <vector>

namespace ptb::detail {
namespace {

constexpr auto stereo = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
constexpr XrPosef world{{0,0,0,1}, {}};
constexpr VkExtent2D mediaExtent{Panel::width, Panel::height};
constexpr VkExtent2D atlasExtent{2 * Panel::width, 2 * Panel::height};

VkExtent2D eyeResolution(const XrViewConfigurationView* config, bool high) {
    const auto& a = config[0];
    const auto& b = config[1];
    const auto w = std::min(a.recommendedImageRectWidth, b.recommendedImageRectWidth);
    const auto h = std::min(a.recommendedImageRectHeight, b.recommendedImageRectHeight);
    const auto maxW = std::min(a.maxImageRectWidth, b.maxImageRectWidth);
    const auto maxH = std::min(a.maxImageRectHeight, b.maxImageRectHeight);
    if (!high || !w || !h || maxW <= w || maxH <= h) return {w,h};
    const float scale = std::clamp(std::min({float(maxW)/w, float(maxH)/h,
                                            2560.f / std::max(w,h)}), 1.f, 1.25f);
    return {std::min(maxW, std::uint32_t(w * scale)), std::min(maxH, std::uint32_t(h * scale))};
}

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

struct Texture {
    Image image;
    Buffer staging;
    VkExtent2D size{};
    VkDescriptorSet set{};
    bool dirty = false, ready = false;
};

struct Target {
    VkImageView view{};
    VkFramebuffer framebuffer{};
};

// Keep only the projection data associated with the submitted compute
// dispatch. Never carry the borrowed image or its extension pointers forward.
struct PendingDepth {
    XrSpace space;
    XrTime time;
    std::array<DepthView,2> views;
    float nearZ, farZ;
};

// Draw inside the panel's original bounds, in its own local metres. The
// open centre leaves passthrough and other windows visible through it.
void outline(std::vector<OrbitVertex>& mesh, float width, float height, XrVector3f color) {
    const float w = width/2, h = height/2;
    const float unit = std::min(width, height*16/9);
    const float line = .005f*unit, grip = .014f*unit, length = .065f*unit;
    auto rect = [&](float x, float y, float dx, float dy) {
        for (int i : {0, 2, 1, 1, 2, 3})
            mesh.push_back({x+(i%2)*dx, y+(i/2)*dy, 0, -1, 0, color.x, color.y, color.z});
    };
    for (float s : {-1.f, 1.f}) {
        rect(-w,s*h,width,-s*line);
        rect(s*w,-h,-s*line,height);
        rect(-length/2,s*h,length,-s*grip);
        rect(s*w,-length/2,-s*grip,length);
        for (float t : {-1.f, 1.f}) {
            rect(s*w,t*h,-s*length,-t*grip);
            rect(s*w,t*h,-s*grip,-t*length);
        }
    }
}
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
    VkSampler sampler{};
    VkPipelineLayout pipelineLayout{};
    VkPipeline pipeline{};
    VkShaderModule vert{}, frag{};
    VkFormat depthFormat = VK_FORMAT_D16_UNORM;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    std::uint32_t mipLevels = 1;
    Image depth, multisample;
    Texture atlas, media, controls;
    Buffer mesh, dynamic;
    std::vector<OrbitVertex> geometry;
    std::vector<std::array<Target,2>> targets;
    std::uint32_t vertexCount{};
    RoomSampler roomSampler;
    std::optional<PendingDepth> pendingDepth;
    RoomDepth previous{};
    bool depthReady = false;

    ~Impl();
    VkDeviceMemory allocate(VkMemoryRequirements needs, VkMemoryPropertyFlags flags);
    void create(Buffer& dst, VkDeviceSize size, VkBufferUsageFlags usage);
    void release(Buffer& dst);
    VkImageView view(VkImage image, VkFormat format, VkImageAspectFlags aspect, unsigned eye = 0, unsigned levels = 1);
    void create(Image& dst, VkExtent2D size, VkFormat format, VkImageUsageFlags usage,
                VkImageAspectFlags aspect);
    void openTargets(XrInstance instance, XrSystemId system, VkFormat format);
    void openTexture();
    void openPipeline();
    void stage(Texture& texture, std::span<const std::uint8_t> pixels);
    void upload(Texture& texture);
    bool render(unsigned index, const XrView* eyes, const XrPosef& pose, float width,
                const OrbitLayers& layers);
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
    for (auto image : {depth, multisample, atlas.image, media.image, controls.image}) {
        vkDestroyImageView(device, image.view, nullptr);
        vkDestroyImage(device, image.image, nullptr);
        vkFreeMemory(device, image.memory, nullptr);
    }
    release(mesh);
    release(dynamic);
    for (Texture* t : {&atlas, &media, &controls}) release(t->staging);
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
                                      unsigned eye, unsigned levels) {
    VkImageViewCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    info.image = image;
    info.format = format;
    info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    info.subresourceRange = {aspect, 0, levels, eye, 1};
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
    const bool transient = usage & VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT;
    image.mipLevels = transient ? 1 : mipLevels;
    image.arrayLayers = 1;
    image.samples = transient ? samples : VK_SAMPLE_COUNT_1_BIT;
    image.usage = usage;
    require(vkCreateImage(device, &image, nullptr, &dst.image), "Create launcher image");
    VkMemoryRequirements needs{};
    vkGetImageMemoryRequirements(device, dst.image, &needs);
    // Transient multisample buffers can stay in tile memory on mobile GPUs.
    VkMemoryPropertyFlags flags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    if (transient) {
        for (unsigned i = 0; i < properties.memoryTypeCount; ++i) {
            const auto lazy = flags | VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT;
            if ((needs.memoryTypeBits & (1u << i)) &&
                (properties.memoryTypes[i].propertyFlags & lazy) == lazy) {
                flags = lazy;
                break;
            }
        }
    }
    dst.memory = allocate(needs, flags);
    require(vkBindImageMemory(device, dst.image, dst.memory, 0), "Bind launcher image");
    dst.view = view(dst.image, format, aspect, 0, image.mipLevels);
}

void OrbitRenderer::Impl::openTargets(XrInstance instance, XrSystemId system, VkFormat format) {
    XrViewConfigurationView config[2]{{XR_TYPE_VIEW_CONFIGURATION_VIEW}, {XR_TYPE_VIEW_CONFIGURATION_VIEW}};
    std::uint32_t count = 0;
    check(xrEnumerateViewConfigurationViews(instance, system, stereo, 2, &count, config),
          "Read eye resolutions");
    if (count != 2) throw std::runtime_error("Orbit needs two eyes");
    extent = eyeResolution(config, true);
    XrSwapchainCreateInfo swap{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    swap.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    swap.width = extent.width;
    swap.height = extent.height;
    swap.format = format;
    swap.sampleCount = swap.faceCount = swap.mipCount = 1;
    swap.arraySize = 2;
    auto result = xrCreateSwapchain(session, &swap, &chain);
    const auto base = eyeResolution(config, false);
    if (XR_FAILED(result) && (extent.width != base.width || extent.height != base.height)) {
        chain = XR_NULL_HANDLE;
        extent = base;
        swap.width = extent.width;
        swap.height = extent.height;
        result = xrCreateSwapchain(session, &swap, &chain);
    }
    check(result, "Create stereo launcher swapchain");
    check(xrEnumerateSwapchainImages(chain, 0, &count, nullptr), "Count stereo images");
    if (!count) throw std::runtime_error("Empty stereo swapchain");
    std::vector<XrSwapchainImageVulkan2KHR> images(count, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN2_KHR});
    check(xrEnumerateSwapchainImages(chain, count, &count,
        reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())), "Get stereo images");

    // Clear to transparent black to leave room passthrough visible between icons.
    const bool resolve = samples != VK_SAMPLE_COUNT_1_BIT;
    VkAttachmentDescription attachments[3]{};
    for (auto& a : attachments) {
        a.samples = samples;
        a.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        a.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        a.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    }
    attachments[0].format = format;
    attachments[0].storeOp = resolve ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachments[1].format = depthFormat;
    attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    attachments[2] = attachments[0];
    attachments[2].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[2].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[2].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkAttachmentReference resolved{2, attachments[2].finalLayout};
    VkAttachmentReference color{0, attachments[0].finalLayout};
    VkAttachmentReference z{1, attachments[1].finalLayout};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color;
    if (resolve) subpass.pResolveAttachments = &resolved;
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
    info.attachmentCount = resolve ? 3 : 2;
    info.pAttachments = attachments;
    info.subpassCount = info.dependencyCount = 1;
    info.pSubpasses = &subpass;
    info.pDependencies = &sync;
    require(vkCreateRenderPass(device, &info, nullptr, &pass), "Create stereo pass");
    create(depth, extent, depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
           VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    if (resolve) create(multisample, extent, format, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                        VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    targets.resize(count);
    for (unsigned i = 0; i < count; ++i) {
        for (unsigned eye = 0; eye < 2; ++eye) {
            auto& dst = targets[i][eye];
            dst.view = view(images[i].image, format, VK_IMAGE_ASPECT_COLOR_BIT, eye);
            VkImageView pair[]{resolve ? multisample.view : dst.view, depth.view, dst.view};
            VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            fb.renderPass = pass;
            fb.attachmentCount = info.attachmentCount;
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
    VkSamplerCreateInfo sample{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sample.minFilter = sample.magFilter = VK_FILTER_LINEAR;
    sample.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sample.maxLod = float(mipLevels-1);
    sample.addressModeU = sample.addressModeV = sample.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    require(vkCreateSampler(device, &sample, nullptr, &sampler), "Create launcher sampler");
    constexpr auto type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    VkDescriptorSetLayoutBinding binding{0, type, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo bindings{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    bindings.bindingCount = 1;
    bindings.pBindings = &binding;
    require(vkCreateDescriptorSetLayout(device, &bindings, nullptr, &layout), "Create launcher layout");
    VkDescriptorPoolSize size{type, 3};
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.maxSets = 3;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &size;
    require(vkCreateDescriptorPool(device, &poolInfo, nullptr, &descriptors), "Create launcher descriptors");
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = descriptors;
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &layout;
    for (Texture* t : {&atlas, &media, &controls}) {
        t->size = (t == &atlas) ? atlasExtent : mediaExtent;
        create(t->image, t->size, VK_FORMAT_R8G8B8A8_UNORM,
               VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
               (mipLevels > 1 ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0), VK_IMAGE_ASPECT_COLOR_BIT);
        create(t->staging, t->size.width * t->size.height * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        require(vkAllocateDescriptorSets(device, &alloc, &t->set), "Allocate surface descriptor");
        VkDescriptorImageInfo image{sampler, t->image.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = t->set;
        write.descriptorCount = 1;
        write.descriptorType = type;
        write.pImageInfo = &image;
        vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
    }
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
    samples.rasterizationSamples = this->samples;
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

void OrbitRenderer::Impl::stage(Texture& texture, std::span<const std::uint8_t> pixels) {
    if (pixels.empty()) return;
    if (pixels.size() != texture.staging.capacity)
        throw std::invalid_argument("Invalid Orbit texture length");
    std::memcpy(texture.staging.data, pixels.data(), pixels.size());
    texture.dirty = true;
}

void OrbitRenderer::Impl::upload(Texture& texture) {
    if (!texture.dirty) return;
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = texture.image.image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mipLevels, 0, 1};
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {texture.size.width, texture.size.height, 1};
    vkCmdCopyBufferToImage(command, texture.staging.buffer, barrier.image, barrier.newLayout, 1, &copy);
    // Average each 2x2 footprint once on upload. Adjacent levels blend
    // continuously as the user turns their head or tilts a window.
    barrier.subresourceRange.levelCount = 1;
    std::int32_t w = int(texture.size.width), h = int(texture.size.height);
    for (std::uint32_t i = 0; i < mipLevels; ++i) {
        barrier.subresourceRange.baseMipLevel = i;
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        if (i + 1 < mipLevels) {
            barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 0, 0, nullptr, 0, nullptr, 1, &barrier);
            VkImageBlit blit{};
            blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1};
            blit.srcOffsets[1] = {w,h,1};
            w /= 2;
            h /= 2;
            blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i+1, 0, 1};
            blit.dstOffsets[1] = {w,h,1};
            vkCmdBlitImage(command, barrier.image, barrier.newLayout, barrier.image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
            barrier.oldLayout = barrier.newLayout;
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
        }
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);
    }
    texture.dirty = false;
    texture.ready = true;
}

bool OrbitRenderer::Impl::render(unsigned index, const XrView* eyes, const XrPosef& pose, float width,
                                 const OrbitLayers& layers) {
    // Hands change every frame. Leave the (much larger) launcher vertex buffer alone.
    geometry.assign(layers.hands.begin(), layers.hands.end());
    auto append = [&](const XrCompositionLayerQuad& q, bool hint) {
        const auto rect = q.subImage.imageRect;
        for (int corner : {0, 2, 1, 1, 2, 3}) {
            const int x = corner % 2, y = corner / 2;
            const float u = (rect.offset.x + x * rect.extent.width) / float(Panel::width);
            const float v = (rect.offset.y + y * rect.extent.height) / float(Panel::height);
            geometry.push_back({(x-.5f)*q.size.width, (.5f-y)*q.size.height, 0,
                                u + (hint ? 2.f : 0.f), v, 1, 1, 1});
        }
    };
    const auto offset = [&] { return static_cast<std::uint32_t>(geometry.size()); };
    const auto boardStart = offset();
    if (layers.outlineBoard) outline(geometry, width, width*9/16, {.18f,1.f,.92f});
    const auto movieStart = offset();
    if (layers.outlineMedia) {
        const auto size = layers.outlineMedia->size;
        outline(geometry, size.width, size.height, {1.f,.74f,.22f});
    } else if (layers.media) append(*layers.media, false);
    const auto hintStart = offset();
    for (auto& hint : layers.hints) append(hint, true);
    if (!geometry.empty()) {
        auto bytes = geometry.size() * sizeof(OrbitVertex);
        if (bytes > dynamic.capacity) {
            release(dynamic);
            create(dynamic, std::max<VkDeviceSize>(bytes, 256 * 1024), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        }
        std::memcpy(dynamic.data, geometry.data(), bytes);
    }

    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    require(vkBeginCommandBuffer(command, &begin), "Begin launcher draw");
    upload(atlas);
    upload(media);
    upload(controls);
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
        auto draw = [&](Texture& t, Buffer& b, XrPosef placement, float w,
                        std::uint32_t start, std::uint32_t count) {
            // Do not display a mirrored window after the user walks behind it.
            if (&t == &media) {
                const auto q = placement.orientation;
                const auto p = placement.position;
                const auto e = eyes[eye].pose.position;
                const float facing = (e.x-p.x)*2*(q.x*q.z+q.w*q.y) +
                                     (e.y-p.y)*2*(q.y*q.z-q.w*q.x) +
                                     (e.z-p.z)*(1-2*(q.x*q.x+q.y*q.y));
                if (facing <= 0) return;
            }
            const VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(command, 0, 1, &b.buffer, &offset);
            vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout,
                                    0, 1, &t.set, 0, nullptr);
            const auto params = transform(eyes[eye], placement, w);
            vkCmdPushConstants(command, pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(params), &params);
            vkCmdDraw(command, count, 1, start, 0);
        };
        // One metre per unit for mask and quads, logical pixels for the launcher.
        if (boardStart) draw(atlas, dynamic, world, Panel::width, 0, boardStart);
        auto drawMovie = [&] {
            if (layers.outlineMedia)
                draw(atlas, dynamic, layers.outlineMedia->pose, Panel::width, movieStart, hintStart-movieStart);
            else if (layers.media && media.ready)
                draw(media, dynamic, layers.media->pose, Panel::width, movieStart, 6);
        };
        if (!layers.mediaFront) drawMovie();
        if (layers.outlineBoard)
            draw(atlas, dynamic, pose, Panel::width, boardStart, movieStart-boardStart);
        else draw(atlas, mesh, pose, width, 0, vertexCount);
        if (layers.mediaFront) drawMovie();
        auto first = hintStart;
        for (const auto& hint : layers.hints) {
            if (controls.ready) draw(controls, dynamic, hint.pose, Panel::width, first, 6);
            first += 6;
        }
        vkCmdEndRenderPass(command);
    }
    const bool sampled = layers.depth && roomSampler.record(command, layers.depth->image);
    require(vkEndCommandBuffer(command), "End launcher draw");
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &command;
    require(vkResetFences(device, 1, &ready), "Reset launcher fence");
    require(vkQueueSubmit(queue, 1, &submit, ready), "Submit launcher draw");
    return sampled;
}

OrbitRenderer::OrbitRenderer() = default;
OrbitRenderer::~OrbitRenderer() = default;

const RoomDepth* OrbitRenderer::previousDepth() const {
    return impl && impl->depthReady ? &impl->previous : nullptr;
}

void OrbitRenderer::open(const XrGraphicsBindingVulkan2KHR& binding, XrInstance instance,
                         XrSystemId system, XrSession session, VkFormat format) {
    impl = std::make_unique<Impl>();
    auto& p = *impl;
    p.session = session;
    p.device = binding.device;
    p.roomSampler.init(binding);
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
    VkFormatProperties formatProps{};
    vkGetPhysicalDeviceFormatProperties(binding.physicalDevice, VK_FORMAT_D32_SFLOAT, &formatProps);
    if (formatProps.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)
        p.depthFormat = VK_FORMAT_D32_SFLOAT;
    auto supported = [&](VkFormat f, VkImageUsageFlags use) -> VkSampleCountFlags {
        VkImageFormatProperties limits{};
        if (vkGetPhysicalDeviceImageFormatProperties(binding.physicalDevice, f, VK_IMAGE_TYPE_2D,
                VK_IMAGE_TILING_OPTIMAL, use | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT, 0,
                &limits) != VK_SUCCESS) return VK_SAMPLE_COUNT_1_BIT;
        return limits.sampleCounts;
    };
    const auto both = supported(format, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) &
                      supported(p.depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
    if (both & VK_SAMPLE_COUNT_4_BIT) p.samples = VK_SAMPLE_COUNT_4_BIT;
    else if (both & VK_SAMPLE_COUNT_2_BIT) p.samples = VK_SAMPLE_COUNT_2_BIT;
    vkGetPhysicalDeviceFormatProperties(binding.physicalDevice, VK_FORMAT_R8G8B8A8_UNORM, &formatProps);
    constexpr auto blit = VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT |
                          VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    if ((formatProps.optimalTilingFeatures & blit) == blit) p.mipLevels = 5;
    p.openTargets(instance, system, format);
    p.openTexture();
    p.openPipeline();
}

const XrCompositionLayerProjection* OrbitRenderer::draw(
        XrSpace local, XrTime time, XrPosef pose, float width,
        std::span<const OrbitVertex> vertices, std::span<const std::uint8_t> atlas,
        const OrbitLayers& layers) {
    auto& p = *impl;
    p.depthReady = false;
    require(vkWaitForFences(p.device, 1, &p.ready, VK_TRUE, UINT64_MAX), "Wait for launcher");
    const auto prior = std::exchange(p.pendingDepth, std::nullopt);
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
    p.stage(p.atlas, atlas);
    p.stage(p.media, layers.pixels);
    p.stage(p.controls, layers.hintPixels);
    if (!p.vertexCount || (!p.atlas.dirty && !p.atlas.ready)) return nullptr;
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

    // Copy before reusing the GPU buffer. The previous submission's
    // existing fence also covers its compute-to-host memory barrier.
    const bool fresh = prior && prior->space == local && time > prior->time &&
        static_cast<std::uint64_t>(time) - static_cast<std::uint64_t>(prior->time) <= 100'000'000;
    if (fresh) {
        p.previous.views = prior->views;
        p.previous.nearZ = prior->nearZ;
        p.previous.farZ = prior->farZ;
        static_assert(2*RoomSampler::side*RoomSampler::side == std::tuple_size_v<decltype(p.previous.samples)>);
        std::copy_n(p.roomSampler.values(), p.previous.samples.size(), p.previous.samples.begin());
    }

    std::uint32_t index = 0;
    XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    check(xrAcquireSwapchainImage(p.chain, &acquire, &index), "Acquire stereo image");
    XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wait.timeout = XR_INFINITE_DURATION;
    check(xrWaitSwapchainImage(p.chain, &wait), "Wait for stereo image");
    XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    try {
        if (p.render(index, eyes, pose, width, layers)) {
            const auto& d = layers.depth->depth;
            PendingDepth next{local, time, {}, d.nearZ, d.farZ};
            for (int i=0; i<2; ++i) next.views[i] = {d.views[i].pose, d.views[i].fov};
            p.pendingDepth = next;
        }
    } catch (...) {
        xrReleaseSwapchainImage(p.chain, &release);
        throw;
    }
    // Queue ownership is shared with OpenXR. Fence reuse of our resources
    // next frame, without stalling here for both eye images to finish.
    check(xrReleaseSwapchainImage(p.chain, &release), "Release stereo image");
    p.layer.space = local;
    p.depthReady = fresh;
    return &p.layer;
}
} // namespace ptb::detail
#endif
