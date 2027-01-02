// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "clip.hpp"
#if defined(PTB_ORBIT) && !defined(PTB_RELAY)
#include "motion.hpp"
#endif
#include "panel/card.hpp"
#include "panel/panel.hpp"

#include <android/log.h>
#include <android/native_window_jni.h>
#include <android_native_app_glue.h>
#include <optional>
#include <stdexcept>

namespace {
constexpr auto tag = "PastTheBezel";

#ifndef PTB_RELAY
// One decoder and one Surface per visible interval. A failed video path
// leaves the independent Vulkan card available for the rest of the launch.
class Playback {
public:
    Playback(JNIEnv* env, ptb::Panel& panel) : env_(env), panel_(panel) {}
    ~Playback() { stop(); }
    Playback(const Playback&) = delete;
    Playback& operator=(const Playback&) = delete;

    void present(android_app* app) {
        const bool visible = panel_.visible() && app->activityState == APP_CMD_RESUME && app->window;
        if (!visible) stop();
        if (needsCard_) {
            needsCard_ = !panel_.present(card_);
            return;
        }
        if (!visible) {
            panel_.present();
            return;
        }
#ifdef PTB_ORBIT
        // Use the same stereo render pass as the launcher so a tracked
        // hand can also occlude the moving picture. A device that refuses
        // CPU-readable decoder output can still play the Surface version.
        if (!surfaceOnly_) {
            std::span<const std::uint8_t> pixels;
            try {
                if (!motion_) motion_.emplace(app->activity->assetManager);
                pixels = motion_->poll(panel_.paused());
            } catch (const std::exception& error) {
                __android_log_print(ANDROID_LOG_WARN, tag, "Motion surface fallback: %s", error.what());
                motion_.reset();
                surfaceOnly_ = true;
                needsCard_ = !panel_.present(card_);
                return;
            }
            if (panel_.present(pixels) && !pixels.empty()) motion_->submitted();
            return;
        }
#endif
        if (update(app)) panel_.presentSurface();
        else panel_.present();
    }

private:
    bool update(android_app* app) {
        if (failed_) return false;
        try {
            if (!clip_) {
                if (env_->PushLocalFrame(8) != JNI_OK) throw std::runtime_error("Cannot create JNI frame");
                localFrame_ = true;
                auto surface = static_cast<jobject>(panel_.openSurface());
                window_ = ANativeWindow_fromSurface(env_, surface);
                if (!window_ || env_->ExceptionCheck()) throw std::runtime_error("Cannot open native video window");
                clip_.emplace(app->activity->assetManager, window_);
            }
            if (ready_ && panel_.paused()) {
                clip_->pause();
                return true; // Keep submitting the last surface image.
            }
            if (clip_->tick() && !ready_) {
                __android_log_print(ANDROID_LOG_INFO, tag, "First H.264 frame released to the OpenXR surface");
                ready_ = true;
            }
        } catch (const std::exception& error) {
            if (env_->ExceptionCheck()) env_->ExceptionClear();
            __android_log_print(ANDROID_LOG_WARN, tag, "Static card fallback: %s", error.what());
            stop();
            failed_ = true;
        }
        return ready_;
    }

public:
    void stop() noexcept {
#ifdef PTB_ORBIT
        // A decoded frame replaced the static card in the same texture.
        if (motion_) needsCard_ = true;
        motion_.reset();
#endif
        clip_.reset();
        if (window_) ANativeWindow_release(window_);
        window_ = nullptr;
        panel_.closeSurface();
        if (localFrame_) env_->PopLocalFrame(nullptr);
        localFrame_ = ready_ = false;
    }

private:
    JNIEnv* env_;
    ptb::Panel& panel_;
    const std::vector<std::uint8_t> card_ = ptb::testCard();
    bool needsCard_ = true;
    ANativeWindow* window_{};
    std::optional<ptb::Clip> clip_;
#ifdef PTB_ORBIT
    std::optional<ptb::Motion> motion_;
    bool surfaceOnly_ = false;
#endif
    bool localFrame_ = false;
    bool ready_ = false;
    bool failed_ = false;
};

#endif

void receiveEvent(android_app* app, int timeout) {
    android_poll_source* source = nullptr;
    ALooper_pollOnce(timeout, nullptr, nullptr, reinterpret_cast<void**>(&source));
    if (source) source->process(app, source);
}

bool showPanel(android_app* app, [[maybe_unused]] JNIEnv* env) {
    while (!app->destroyRequested && (app->activityState != APP_CMD_RESUME || !app->window))
        receiveEvent(app, -1);
    if (app->destroyRequested) return false;

    ptb::Panel panel(app->activity->vm, app->activity->clazz);
#ifdef PTB_RELAY
    panel.startRelay(app->activity->internalDataPath);
#else
    // Reverse destruction order also stops the decoder before xrEndSession
    // on errors and when NativeActivity is destroyed without a STOPPING event.
    Playback video(env, panel);
#endif
    int delay = 0;
    while (!app->destroyRequested) {
        receiveEvent(app, delay);
        if (app->destroyRequested) return false;
        panel.setResumed(app->activityState == APP_CMD_RESUME && app->window);
        switch (panel.poll()) {
        case ptb::Panel::State::finished:
            return false;
        case ptb::Panel::State::waiting:
#if defined(PTB_ORBIT) && !defined(PTB_RELAY)
            // STOPPING can arrive without a last invisible frame.
            // Release both decoder paths before poll ends the session.
            video.stop();
#endif
            delay = 10;
            break;
        case ptb::Panel::State::running:
            delay = 0;
#ifdef PTB_RELAY
            panel.present();
#else
            video.present(app);
            if (panel.requestedHome()) return true;
#endif
            break;
        }
    }
    return false;
}

// Return to Home only after the decoder and session have closed.
void returnToPanel(android_app* app, JNIEnv* env) {
    auto activity = app->activity->clazz;
    jclass cls = env->GetObjectClass(activity);
    if (cls) {
        jmethodID method = env->GetMethodID(cls, "returnToPanel", "()V");
        if (method) env->CallVoidMethod(activity, method);
        env->DeleteLocalRef(cls);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        __android_log_print(ANDROID_LOG_WARN, tag, "Cannot reopen the Home panel");
    }
}
} // namespace

extern "C" void android_main(android_app* app) {
    auto* vm = app->activity->vm;
    JNIEnv* env = nullptr;
    if (vm->AttachCurrentThread(&env, nullptr) == JNI_OK) {
        try {
            if (showPanel(app, env)) returnToPanel(app, env);
        } catch (const std::exception& error) {
            __android_log_print(ANDROID_LOG_ERROR, tag, "%s", error.what());
        }
        vm->DetachCurrentThread();
    } else {
        __android_log_print(ANDROID_LOG_ERROR, tag, "Cannot attach the OpenXR thread");
    }
    if (!app->destroyRequested) ANativeActivity_finish(app->activity);
    // NativeActivity's UI thread waits for glue acknowledgements on shutdown.
    while (!app->destroyRequested) receiveEvent(app, -1);
}
