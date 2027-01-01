// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "panel/card.hpp"
#include "panel/panel.hpp"

#include <android/log.h>
#include <android_native_app_glue.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <cstring>
#include <exception>
#include <optional>

namespace {
// Only query after the Android loader has received the VM and context.
// Advertising an extension says nothing about a particular codec yet.
void reportSurfaceSupport() {
    const char* name = XR_KHR_ANDROID_SURFACE_SWAPCHAIN_EXTENSION_NAME;
    std::uint32_t count = 0;
    if (XR_FAILED(xrEnumerateInstanceExtensionProperties(nullptr, 0, &count, nullptr))) {
        __android_log_print(ANDROID_LOG_WARN, "PastTheBezel", "%s query failed", name);
        return;
    }
    std::vector<XrExtensionProperties> extensions(count, XrExtensionProperties{XR_TYPE_EXTENSION_PROPERTIES});
    if (XR_FAILED(xrEnumerateInstanceExtensionProperties(nullptr, count, &count, extensions.data()))) {
        __android_log_print(ANDROID_LOG_WARN, "PastTheBezel", "%s query failed", name);
        return;
    }
    bool supported = false;
    for (const auto& extension : extensions) {
        if (std::strcmp(extension.extensionName, name) == 0) supported = true;
    }
    __android_log_print(ANDROID_LOG_INFO, "PastTheBezel", "%s %s", name,
                        supported ? "available" : "unavailable");
}

void receiveEvent(android_app* app, int timeout) {
    android_poll_source* source = nullptr;
    ALooper_pollOnce(timeout, nullptr, nullptr, reinterpret_cast<void**>(&source));
    if (source) source->process(app, source);
}

void showCard(android_app* app) {
    std::optional<ptb::Panel> panel;
    auto card = ptb::testCard();
    int delay = -1;
    while (!app->destroyRequested) {
        receiveEvent(app, delay);
        if (app->destroyRequested) return;
        if (!panel) {
            if (app->activityState != APP_CMD_RESUME || !app->window) continue;
            panel.emplace(app->activity->vm, app->activity->clazz);
            reportSurfaceSupport();
        }

        // OpenXR has its own lifecycle. Keep servicing it while Android
        // changes focus so STOPPING can complete and no stale session is reused.
        switch (panel->poll()) {
        case ptb::Panel::State::finished:
            return;
        case ptb::Panel::State::waiting:
            delay = 10;
            break;
        case ptb::Panel::State::running:
            delay = 0;
            if (panel->present(card)) card.clear();
            break;
        }
    }
}
} // namespace

extern "C" void android_main(android_app* app) {
    auto* vm = app->activity->vm;
    JNIEnv* env = nullptr;
    if (vm->AttachCurrentThread(&env, nullptr) == 0) {
        try {
            showCard(app);
        } catch (const std::exception& error) {
            __android_log_print(ANDROID_LOG_ERROR, "PastTheBezel", "%s", error.what());
        }
        vm->DetachCurrentThread();
    } else {
        __android_log_print(ANDROID_LOG_ERROR, "PastTheBezel", "Cannot attach the OpenXR thread");
    }
    if (!app->destroyRequested) ANativeActivity_finish(app->activity);
    // NativeActivity's UI thread waits for glue acknowledgements on shutdown.
    while (!app->destroyRequested) receiveEvent(app, -1);
}
