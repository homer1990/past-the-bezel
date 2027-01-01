// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "panel.hpp"
#include "vulkan.hpp"

#include <algorithm>
#include <cstring>
#include <vector>

namespace ptb {
using detail::check;

namespace {
constexpr auto stereo = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
constexpr auto opaque = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;

template<class T, class Query>
std::vector<T> enumerate(Query query, T init, const char* operation) {
    std::uint32_t count = 0;
    check(query(0, &count, nullptr), operation);
    if (!count) throw std::runtime_error(std::string("Empty result for ") + operation);
    std::vector<T> values(count, init);
    check(query(count, &count, values.data()), operation);
    values.resize(count);
    return values;
}

} // namespace

struct Panel::Impl {
    XrInstance instance{};
    detail::Vulkan graphics;
    XrSession session{};
    XrSpace local{};
    XrSwapchain swapchain{};
    VkFormat format{};
    std::vector<XrSwapchainImageVulkan2KHR> images;
    State state = State::waiting;
    bool hasImage = false;

    void open(XrInstanceCreateInfo& info);
    void createSwapchain();
    void transfer(std::span<const std::uint8_t> rgba);
    ~Impl() {
        graphics.drain();
        if (swapchain) xrDestroySwapchain(swapchain);
        if (local) xrDestroySpace(local);
        if (session) xrDestroySession(session);
        if (instance) xrDestroyInstance(instance);
    }
};

#ifdef XR_USE_PLATFORM_ANDROID
Panel::Panel(void* vm, void* activity) : impl(std::make_unique<Impl>()) {
    // Android loaders need the VM before the first OpenXR instance exists.
    PFN_xrVoidFunction initialize{};
    check(xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR", &initialize),
          "Resolve Android loader initialization");
    if (!initialize) throw std::runtime_error("Missing Android loader initialization");
    const XrLoaderInitInfoAndroidKHR loader{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR, nullptr, vm, activity};
    check(reinterpret_cast<PFN_xrInitializeLoaderKHR>(initialize)(
              reinterpret_cast<const XrLoaderInitInfoBaseHeaderKHR*>(&loader)), "Initialize Android loader");
    const XrInstanceCreateInfoAndroidKHR platform{
        XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR, nullptr, vm, activity};
    const char* extensions[] = {XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME,
                                XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME};
    XrInstanceCreateInfo info{XR_TYPE_INSTANCE_CREATE_INFO};
    info.next = &platform;
    info.enabledExtensionCount = 2;
    info.enabledExtensionNames = extensions;
    impl->open(info);
}
#else
Panel::Panel() : impl(std::make_unique<Impl>()) {
    const char* extensions[] = {XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME};
    XrInstanceCreateInfo info{XR_TYPE_INSTANCE_CREATE_INFO};
    info.enabledExtensionCount = 1;
    info.enabledExtensionNames = extensions;
    impl->open(info);
}
#endif

Panel::~Panel() = default;

void Panel::Impl::open(XrInstanceCreateInfo& info) {
    std::strcpy(info.applicationInfo.applicationName, "Past the Bezel");
    info.applicationInfo.applicationVersion = 1;
    info.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
    check(xrCreateInstance(&info, &instance),
          "Start OpenXR. Check the active runtime and XR_KHR_vulkan_enable2 support");

    XrSystemGetInfo request{XR_TYPE_SYSTEM_GET_INFO};
    request.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrSystemId system{};
    check(xrGetSystem(instance, &request, &system), "Connect a headset to the active OpenXR runtime");
    const auto modes = enumerate([&](auto n, auto* count, XrEnvironmentBlendMode* out) {
        return xrEnumerateEnvironmentBlendModes(instance, system, stereo, n, count, out);
    }, XrEnvironmentBlendMode{}, "stereo blend modes");
    if (std::find(modes.begin(), modes.end(), opaque) == modes.end())
        throw std::runtime_error("This experiment requires opaque stereo VR");

    const auto binding = graphics.open(instance, system);
    XrSessionCreateInfo sessionInfo{XR_TYPE_SESSION_CREATE_INFO};
    sessionInfo.systemId = system;
    sessionInfo.next = &binding;
    check(xrCreateSession(instance, &sessionInfo, &session), "Create OpenXR session");
    XrReferenceSpaceCreateInfo spaceInfo{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    spaceInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    spaceInfo.poseInReferenceSpace.orientation.w = 1;
    check(xrCreateReferenceSpace(session, &spaceInfo, &local), "Create local space");
    createSwapchain();
}

void Panel::Impl::createSwapchain() {
    const auto formats = enumerate([&](auto n, auto* count, std::int64_t* out) {
        return xrEnumerateSwapchainFormats(session, n, count, out);
    }, std::int64_t{}, "swapchain formats");
    for (auto candidate : {VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_B8G8R8A8_SRGB}) {
        if (std::find(formats.begin(), formats.end(), candidate) != formats.end()) {
            format = candidate;
            break;
        }
    }
    if (format == VK_FORMAT_UNDEFINED) throw std::runtime_error("No RGBA or BGRA sRGB swapchain");

    XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    info.usageFlags = XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    info.format = format;
    info.sampleCount = info.faceCount = info.arraySize = info.mipCount = 1;
    info.width = width;
    info.height = height;
    check(xrCreateSwapchain(session, &info, &swapchain), "Create panel swapchain");
    images = enumerate([&](auto n, auto* count, XrSwapchainImageVulkan2KHR* out) {
        return xrEnumerateSwapchainImages(swapchain, n, count,
                                          reinterpret_cast<XrSwapchainImageBaseHeader*>(out));
    }, XrSwapchainImageVulkan2KHR{XR_TYPE_SWAPCHAIN_IMAGE_VULKAN2_KHR}, "swapchain images");
}

Panel::State Panel::poll() {
    auto& p = *impl;
    while (p.state != State::finished) {
        XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
        auto result = xrPollEvent(p.instance, &event);
        if (result == XR_EVENT_UNAVAILABLE) break;
        check(result, "Poll OpenXR events");
        if (event.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) return p.state = State::finished;
        if (event.type != XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) continue;
        const auto& change = reinterpret_cast<const XrEventDataSessionStateChanged&>(event);
        if (change.session != p.session) continue;
        switch (change.state) {
        case XR_SESSION_STATE_READY: {
            XrSessionBeginInfo begin{XR_TYPE_SESSION_BEGIN_INFO};
            begin.primaryViewConfigurationType = stereo;
            check(xrBeginSession(p.session, &begin), "Begin headset session");
            p.state = State::running;
            break;
        }
        case XR_SESSION_STATE_STOPPING:
            check(xrEndSession(p.session), "End headset session");
            // Another session requires fresh sharing consent.
            p.state = State::finished;
            break;
        case XR_SESSION_STATE_EXITING:
        case XR_SESSION_STATE_LOSS_PENDING:
            p.state = State::finished;
            break;
        default: break;
        }
    }
    return p.state;
}

void Panel::Impl::transfer(std::span<const std::uint8_t> rgba) {
    std::uint32_t index{};
    XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    check(xrAcquireSwapchainImage(swapchain, &acquire, &index), "Acquire panel image");
    XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wait.timeout = XR_INFINITE_DURATION;
    check(xrWaitSwapchainImage(swapchain, &wait), "Wait for panel image");
    graphics.upload(images.at(index).image, format, rgba);
    XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    check(xrReleaseSwapchainImage(swapchain, &release), "Release panel image");
    hasImage = true;
}

bool Panel::present(std::span<const std::uint8_t> rgba) {
    auto& p = *impl;
    if (p.state != State::running) throw std::logic_error("No running headset session");
    if (!rgba.empty() && rgba.size() != bytes) throw std::invalid_argument("Wrong RGBA frame size");
    XrFrameState frame{XR_TYPE_FRAME_STATE};
    XrFrameWaitInfo wait{XR_TYPE_FRAME_WAIT_INFO};
    check(xrWaitFrame(p.session, &wait, &frame), "Wait for display time");
    XrFrameBeginInfo begin{XR_TYPE_FRAME_BEGIN_INFO};
    check(xrBeginFrame(p.session, &begin), "Begin frame");

    const bool upload = frame.shouldRender && !rgba.empty();
    if (upload) p.transfer(rgba);
    XrCompositionLayerQuad quad{XR_TYPE_COMPOSITION_LAYER_QUAD};
    quad.space = p.local;
    quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    quad.subImage.swapchain = p.swapchain;
    quad.subImage.imageRect.extent = {width, height};
    quad.pose.orientation.w = 1;
    quad.pose.position.z = -1.5f;
    quad.size = {1.3f, 1.3f * height / width};
    const auto* layer = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&quad);
    XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
    end.displayTime = frame.predictedDisplayTime;
    end.environmentBlendMode = opaque;
    if (frame.shouldRender && p.hasImage) {
        end.layerCount = 1;
        end.layers = &layer;
    }
    check(xrEndFrame(p.session, &end), "Present panel");
    return upload;
}

} // namespace ptb
