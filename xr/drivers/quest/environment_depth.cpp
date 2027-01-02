// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifdef XR_USE_PLATFORM_ANDROID
#include "environment_depth.hpp"

#include <android/log.h>
#include <jni.h>
#ifndef XR_USE_GRAPHICS_API_VULKAN
#define XR_USE_GRAPHICS_API_VULKAN
#endif
#include <openxr/openxr_platform.h>
#include <cmath>
#include <exception>
#include <numbers>

namespace ptb::detail {
namespace {
constexpr auto tag = "PastTheBezel";

template<typename T>
bool resolve(XrInstance instance, T& target, const char* name) {
    PFN_xrVoidFunction function{};
    if (xrGetInstanceProcAddr(instance, name, &function) != XR_SUCCESS || !function) return false;
    target = reinterpret_cast<T>(function);
    return true;
}

bool valid(const XrEnvironmentDepthImageViewMETA& eye) {
    constexpr float limit = std::numbers::pi_v<float> / 2;
    const auto& p = eye.pose.position;
    const auto& q = eye.pose.orientation;
    const auto& f = eye.fov;
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
           std::abs(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w - 1.f) < .02f &&
           f.angleLeft > -limit && f.angleRight < limit && f.angleRight > f.angleLeft &&
           f.angleDown > -limit && f.angleUp < limit && f.angleUp > f.angleDown;
}
} // namespace

bool EnvironmentDepth::open(XrInstance instance, XrSystemId system, XrSession session,
                            bool removeHands) noexcept {
    if (provider_) return available();
    auto fail = [&](const char* reason, XrResult result) {
        __android_log_print(ANDROID_LOG_WARN, tag, "Environment depth unavailable at %s (OpenXR %d)",
                            reason, static_cast<int>(result));
        close();
        return false;
    };
    XrSystemEnvironmentDepthPropertiesMETA support{XR_TYPE_SYSTEM_ENVIRONMENT_DEPTH_PROPERTIES_META,
                                                   nullptr, XR_FALSE, XR_FALSE};
    XrSystemProperties props{};
    props.type = XR_TYPE_SYSTEM_PROPERTIES;
    props.next = &support;
    auto result = xrGetSystemProperties(instance, system, &props);
    if (result != XR_SUCCESS) return fail("system properties", result);
    if (!support.supportsEnvironmentDepth) return fail("system support", XR_ERROR_FEATURE_UNSUPPORTED);

    PFN_xrCreateEnvironmentDepthProviderMETA create{};
    PFN_xrCreateEnvironmentDepthSwapchainMETA createChain{};
    PFN_xrGetEnvironmentDepthSwapchainStateMETA getState{};
    PFN_xrEnumerateEnvironmentDepthSwapchainImagesMETA enumerate{};
    if (!resolve(instance, create, "xrCreateEnvironmentDepthProviderMETA") ||
        !resolve(instance, destroy_, "xrDestroyEnvironmentDepthProviderMETA") ||
        !resolve(instance, start_, "xrStartEnvironmentDepthProviderMETA") ||
        !resolve(instance, stop_, "xrStopEnvironmentDepthProviderMETA") ||
        !resolve(instance, createChain, "xrCreateEnvironmentDepthSwapchainMETA") ||
        !resolve(instance, destroyChain_, "xrDestroyEnvironmentDepthSwapchainMETA") ||
        !resolve(instance, getState, "xrGetEnvironmentDepthSwapchainStateMETA") ||
        !resolve(instance, enumerate, "xrEnumerateEnvironmentDepthSwapchainImagesMETA") ||
        !resolve(instance, acquire_, "xrAcquireEnvironmentDepthImageMETA"))
        return fail("extension entry points", XR_ERROR_FUNCTION_UNSUPPORTED);

    const XrEnvironmentDepthProviderCreateInfoMETA providerInfo{
        XR_TYPE_ENVIRONMENT_DEPTH_PROVIDER_CREATE_INFO_META, nullptr, 0};
    result = create(session, &providerInfo, &provider_);
    if (XR_FAILED(result)) provider_ = XR_NULL_HANDLE;
    if (result != XR_SUCCESS || !provider_) return fail("create provider", result);
    // The tracked hand mesh already masks fingers. Avoid considering the
    // hand moving a window to be a wall when the runtime can separate them.
    PFN_xrSetEnvironmentDepthHandRemovalMETA setRemoval{};
    if (removeHands && support.supportsHandRemoval &&
        resolve(instance, setRemoval, "xrSetEnvironmentDepthHandRemovalMETA")) {
        const XrEnvironmentDepthHandRemovalSetInfoMETA info{
            XR_TYPE_ENVIRONMENT_DEPTH_HAND_REMOVAL_SET_INFO_META, nullptr, XR_TRUE};
        if (setRemoval(provider_, &info) != XR_SUCCESS)
            __android_log_print(ANDROID_LOG_WARN, tag, "Environment depth includes hands");
    }

    const XrEnvironmentDepthSwapchainCreateInfoMETA chainInfo{
        XR_TYPE_ENVIRONMENT_DEPTH_SWAPCHAIN_CREATE_INFO_META, nullptr, 0};
    result = createChain(provider_, &chainInfo, &chain_);
    if (XR_FAILED(result)) chain_ = XR_NULL_HANDLE;
    if (result != XR_SUCCESS || !chain_) return fail("create swapchain", result);
    XrEnvironmentDepthSwapchainStateMETA state{XR_TYPE_ENVIRONMENT_DEPTH_SWAPCHAIN_STATE_META, nullptr, 0, 0};
    result = getState(chain_, &state);
    if (result != XR_SUCCESS || !state.width || !state.height) return fail("swapchain size", result);
    width_ = state.width;
    height_ = state.height;

    std::uint32_t count{};
    result = enumerate(chain_, 0, &count, nullptr);
    if (result != XR_SUCCESS || !count) return fail("image count", result);
    try {
        std::vector<XrSwapchainImageVulkanKHR> buffers(count,
            XrSwapchainImageVulkanKHR{XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR, nullptr, VK_NULL_HANDLE});
        std::uint32_t written{};
        result = enumerate(chain_, count, &written, reinterpret_cast<XrSwapchainImageBaseHeader*>(buffers.data()));
        if (result != XR_SUCCESS || written != count) return fail("image enumeration", result);
        images_.reserve(count);
        for (const auto& buffer : buffers) {
            if (!buffer.image) return fail("invalid image", XR_ERROR_RUNTIME_FAILURE);
            images_.push_back(buffer.image);
        }
    } catch (const std::exception&) {
        return fail("image allocation", XR_ERROR_OUT_OF_MEMORY);
    }
    return true;
}

void EnvironmentDepth::setRunning(bool enabled) noexcept {
    if (!provider_ || running_ == enabled || (enabled && failed_)) return;
    const auto result = enabled ? start_(provider_) : stop_(provider_);
    running_ = enabled && result == XR_SUCCESS;
    received_ = false;
    if (result != XR_SUCCESS) {
        failed_ = true;
        __android_log_print(ANDROID_LOG_WARN, tag, "Environment depth %s failed (OpenXR %d)",
                            enabled ? "start" : "stop", static_cast<int>(result));
    }
}

std::optional<DepthFrame> EnvironmentDepth::acquire(XrSpace space, XrTime displayTime) noexcept {
    if (!running() || !space || displayTime <= 0) return {};
    const XrEnvironmentDepthImageAcquireInfoMETA info{
        XR_TYPE_ENVIRONMENT_DEPTH_IMAGE_ACQUIRE_INFO_META, nullptr, space, displayTime};
    XrEnvironmentDepthImageMETA frame{};
    frame.type = XR_TYPE_ENVIRONMENT_DEPTH_IMAGE_META;
    for (auto& view : frame.views) view.type = XR_TYPE_ENVIRONMENT_DEPTH_IMAGE_VIEW_META;
    const auto result = acquire_(provider_, &info, &frame);
    if (result == XR_ENVIRONMENT_DEPTH_NOT_AVAILABLE_META) return {};
    if (result != XR_SUCCESS || frame.swapchainIndex >= images_.size()) {
        // Keep the swapchain alive until all renderer views have retired.
        if (result == XR_SUCCESS)
            __android_log_print(ANDROID_LOG_WARN, tag, "Environment depth image index out of bounds");
        else
            __android_log_print(ANDROID_LOG_WARN, tag, "Environment depth acquire failed (OpenXR %d)",
                                static_cast<int>(result));
        failed_ = true;
        setRunning(false);
        return {};
    }
    // farZ below nearZ denotes an infinite projection in this extension.
    if (!(frame.nearZ > 0) || !std::isfinite(frame.nearZ) || std::isnan(frame.farZ) ||
        frame.nearZ == frame.farZ || !valid(frame.views[0]) || !valid(frame.views[1])) return {};
    if (!received_) {
        __android_log_print(ANDROID_LOG_INFO, tag, "Environment depth active (%u x %u)", width_, height_);
        received_ = true;
    }
    return DepthFrame{images_[frame.swapchainIndex], width_, height_, frame};
}

void EnvironmentDepth::close() noexcept {
    setRunning(false);
    images_.clear();
    if (chain_) destroyChain_(chain_);
    if (provider_) destroy_(provider_);
    chain_ = XR_NULL_HANDLE;
    provider_ = XR_NULL_HANDLE;
    failed_ = false;
}
} // namespace ptb::detail
#endif
