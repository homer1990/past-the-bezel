// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifdef XR_USE_PLATFORM_ANDROID
#include "passthrough.hpp"

#include <android/log.h>
#include <stdexcept>
#include <string>

namespace ptb::detail {
namespace {
constexpr auto tag = "PastTheBezel";

template<typename T>
void resolve(XrInstance instance, T& target, const char* name) {
    PFN_xrVoidFunction function{};
    if (xrGetInstanceProcAddr(instance, name, &function) != XR_SUCCESS || !function)
        throw std::runtime_error(std::string("Missing ") + name);
    target = reinterpret_cast<T>(function);
}
} // namespace

void Passthrough::open(XrInstance instance, XrSystemId system, XrSession session) {
    if (feature_) throw std::logic_error("Passthrough already open");
    // Basic reconstruction works with all revisions of XR_FB_passthrough.
    XrSystemPassthroughPropertiesFB support{XR_TYPE_SYSTEM_PASSTHROUGH_PROPERTIES_FB, nullptr, XR_FALSE};
    XrSystemProperties props{};
    props.type = XR_TYPE_SYSTEM_PROPERTIES;
    props.next = &support;
    if (xrGetSystemProperties(instance, system, &props) != XR_SUCCESS || !support.supportsPassthrough)
        throw std::runtime_error("No system passthrough support");

    resolve(instance, create_, "xrCreatePassthroughFB");
    resolve(instance, destroy_, "xrDestroyPassthroughFB");
    resolve(instance, start_, "xrPassthroughStartFB");
    resolve(instance, pause_, "xrPassthroughPauseFB");
    resolve(instance, createLayer_, "xrCreatePassthroughLayerFB");
    resolve(instance, destroyLayer_, "xrDestroyPassthroughLayerFB");
    resolve(instance, resumeLayer_, "xrPassthroughLayerResumeFB");
    resolve(instance, pauseLayer_, "xrPassthroughLayerPauseFB");
    create(session);
}

void Passthrough::create(XrSession session) {
    // Start both handles paused. Visibility and app lifecycle drive setRunning.
    const XrPassthroughCreateInfoFB info{XR_TYPE_PASSTHROUGH_CREATE_INFO_FB, nullptr, 0};
    auto result = create_(session, &info, &feature_);
    if (XR_FAILED(result)) feature_ = XR_NULL_HANDLE;
    if (result != XR_SUCCESS || !feature_) {
        close();
        throw std::runtime_error("Create passthrough (OpenXR " + std::to_string(result) + ")");
    }
    const XrPassthroughLayerCreateInfoFB layerInfo{XR_TYPE_PASSTHROUGH_LAYER_CREATE_INFO_FB, nullptr,
        feature_, 0, XR_PASSTHROUGH_LAYER_PURPOSE_RECONSTRUCTION_FB};
    result = createLayer_(session, &layerInfo, &composition_.layerHandle);
    if (XR_FAILED(result)) composition_.layerHandle = XR_NULL_HANDLE;
    if (result != XR_SUCCESS || !composition_.layerHandle) {
        close();
        throw std::runtime_error("Create passthrough layer (OpenXR " + std::to_string(result) + ")");
    }
    session_ = session;
}

void Passthrough::setRunning(bool enabled) noexcept {
    if (!feature_) return;
    requested_ = enabled;
    if (running_ == enabled || (enabled && interrupted_)) return;
    const auto layer = composition_.layerHandle;
    auto result = enabled ? start_(feature_) : pauseLayer_(layer);
    if (result == XR_SUCCESS) result = enabled ? resumeLayer_(layer) : pause_(feature_);
    if (result != XR_SUCCESS) {
        __android_log_print(ANDROID_LOG_WARN, tag, "Passthrough %s failed (OpenXR %d)",
                            enabled ? "start" : "pause", static_cast<int>(result));
        close();
        return;
    }
    running_ = enabled;
}

void Passthrough::event(const XrEventDataBuffer& event) noexcept {
    if (!feature_ || event.type != XR_TYPE_EVENT_DATA_PASSTHROUGH_STATE_CHANGED_FB) return;
    const auto flags = reinterpret_cast<const XrEventDataPassthroughStateChangedFB&>(event).flags;
    if (flags & XR_PASSTHROUGH_STATE_CHANGED_NON_RECOVERABLE_ERROR_BIT_FB) {
        __android_log_print(ANDROID_LOG_WARN, tag, "Passthrough unavailable for this session");
        close();
    } else if (flags & XR_PASSTHROUGH_STATE_CHANGED_REINIT_REQUIRED_BIT_FB) {
        // The runtime permits only one feature at a time on this session.
        const auto session = session_;
        const bool enabled = requested_;
        close();
        try {
            create(session);
            setRunning(enabled);
        } catch (const std::exception& error) {
            __android_log_print(ANDROID_LOG_WARN, tag, "Passthrough restart failed: %s", error.what());
        }
    } else if (flags & XR_PASSTHROUGH_STATE_CHANGED_RECOVERABLE_ERROR_BIT_FB) {
        interrupted_ = true;
    } else if (flags & XR_PASSTHROUGH_STATE_CHANGED_RESTORED_ERROR_BIT_FB) {
        interrupted_ = false;
        setRunning(requested_);
    }
}

void Passthrough::close() noexcept {
    if (composition_.layerHandle) destroyLayer_(composition_.layerHandle);
    if (feature_) destroy_(feature_);
    composition_.layerHandle = XR_NULL_HANDLE;
    feature_ = XR_NULL_HANDLE;
    session_ = XR_NULL_HANDLE;
    requested_ = running_ = interrupted_ = false;
}

} // namespace ptb::detail
#endif
