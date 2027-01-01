// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include <jni.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

namespace {
constexpr auto container = XR_EXT_SPATIAL_CONTAINER_EXTENSION_NAME;
constexpr auto selfRendering = XR_EXT_SPATIAL_CONTAINER_SELF_RENDERING_EXTENSION_NAME;
std::mutex probeMutex;
jobject application = nullptr;

std::string unknown(const std::string& reason) {
    return std::string("OpenXR extension status unknown.\n") + reason +
           "\n" + container + " unknown\n" + selfRendering + " unknown\nExtension count unknown";
}

std::string failed(const char* operation, XrResult result) {
    // xrResultToString requires an instance. This probe only uses global functions.
    return unknown(std::string(operation) + " failed (OpenXR " + std::to_string(result) + ").");
}

std::string initialize(JNIEnv* env, jobject activity) {
    if (application) return {};
    JavaVM* vm = nullptr;
    if (!activity || env->GetJavaVM(&vm) != JNI_OK || !vm) return unknown("Android context unavailable.");

    PFN_xrVoidFunction function{};
    const auto lookup = xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR", &function);
    if (lookup != XR_SUCCESS) return failed("Loader lookup", lookup);
    if (!function) return unknown("Android loader initialization unavailable.");

    // Keep only the application context across refreshes and activity recreation.
    const auto cls = env->GetObjectClass(activity);
    const auto method = cls ? env->GetMethodID(cls, "getApplicationContext", "()Landroid/content/Context;") : nullptr;
    const auto context = method ? env->CallObjectMethod(activity, method) : nullptr;
    if (env->ExceptionCheck() || !context) {
        env->ExceptionClear();
        return unknown("Cannot obtain the Android application context.");
    }
    const auto reference = env->NewGlobalRef(context);
    if (!reference) return unknown("Cannot retain the Android application context.");
    const XrLoaderInitInfoAndroidKHR info{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR, nullptr, vm, reference};
    const auto result = reinterpret_cast<PFN_xrInitializeLoaderKHR>(function)(
        reinterpret_cast<const XrLoaderInitInfoBaseHeaderKHR*>(&info));
    if (result != XR_SUCCESS) {
        env->DeleteGlobalRef(reference);
        return failed("Android loader initialization", result);
    }
    application = reference;
    return {};
}

std::string report(std::vector<XrExtensionProperties>& extensions) {
    // NewStringUTF accepts ASCII. Reject truncated or malformed names before
    // using C string operations or declaring either extension absent.
    for (const auto& extension : extensions) {
        const auto& name = extension.extensionName;
        const auto end = std::find(std::begin(name), std::end(name), '\0');
        if (end == std::begin(name) || end == std::end(name) ||
            !std::all_of(std::begin(name), end, [](char c) { return c >= '!' && c <= '~'; }))
            return unknown("The runtime returned an invalid extension name.");
    }
    std::sort(extensions.begin(), extensions.end(), [](const auto& a, const auto& b) {
        return std::strcmp(a.extensionName, b.extensionName) < 0;
    });

    int found = 0;
    std::string details;
    for (const auto target : {container, selfRendering}) {
        const auto match = std::find_if(extensions.begin(), extensions.end(), [target](const auto& e) {
            return std::strcmp(e.extensionName, target) == 0;
        });
        details += "\n";
        details += target;
        if (match == extensions.end()) {
            details += " not advertised";
        } else {
            ++found;
            details += " advertised v" + std::to_string(match->extensionVersion);
        }
    }

    details += "\n\nAll advertised extensions (" + std::to_string(extensions.size()) + ")";
    for (const auto& e : extensions) {
        details += "\n";
        details += e.extensionName;
        details += " v" + std::to_string(e.extensionVersion);
    }
    return std::to_string(found) + " of 2 spatial container extensions advertised." + details;
}

std::string inspect(JNIEnv* env, jobject activity) {
    std::lock_guard lock(probeMutex);
    if (auto error = initialize(env, activity); !error.empty()) return error;

    // A loader may discover another extension between count and fill.
    for (int attempt = 0; attempt < 3; ++attempt) {
        std::uint32_t count = 0;
        auto result = xrEnumerateInstanceExtensionProperties(nullptr, 0, &count, nullptr);
        if (result != XR_SUCCESS) return failed("Extension count", result);
        if (count > 65536) return unknown("Invalid extension count.");
        std::vector<XrExtensionProperties> extensions(count, {XR_TYPE_EXTENSION_PROPERTIES, nullptr, {}, 0});
        if (count) {
            const auto capacity = count;
            result = xrEnumerateInstanceExtensionProperties(nullptr, capacity, &count, extensions.data());
            if (result == XR_ERROR_SIZE_INSUFFICIENT) continue;
            if (result != XR_SUCCESS) return failed("Extension enumeration", result);
            if (count > capacity) continue;
            extensions.resize(count);
        }
        return report(extensions);
    }
    return unknown("Extension list changed during enumeration. Try again.");
}
} // namespace

extern "C" JNIEXPORT jstring JNICALL
Java_io_github_homer1990_pastthebezel_home_HomeActivity_inspectRuntime(JNIEnv* env, jclass, jobject activity) {
    try {
        const auto text = inspect(env, activity);
        return env->ExceptionCheck() ? nullptr : env->NewStringUTF(text.c_str());
    } catch (...) {
        return env->NewStringUTF("OpenXR extension status unknown.\nNative probe failed.");
    }
}

extern "C" JNIEXPORT void JNICALL JNI_OnUnload(JavaVM* vm, void*) {
    JNIEnv* env = nullptr;
    if (application && vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_OK) {
        env->DeleteGlobalRef(application);
        application = nullptr;
    }
}
