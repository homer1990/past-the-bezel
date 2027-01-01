// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <android/asset_manager.h>
#include <android/native_window.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <chrono>
#include <memory>

namespace ptb {

// The caller keeps the surface alive and destroys the clip on pause or loss of visibility.
class Clip final {
public:
    Clip(AAssetManager* assets, ANativeWindow* surface);
    ~Clip();
    Clip(const Clip&) = delete;
    Clip& operator=(const Clip&) = delete;

    // Called on the XR thread. True only when a new image was released to the surface.
    bool tick();
    // Hold the last output and restart the watchdog and pacing on resume.
    void pause() { nextFrame_ = deadline_ = {}; }

private:
    void feed();

    std::unique_ptr<AMediaExtractor, decltype(&AMediaExtractor_delete)> extractor_{
        AMediaExtractor_new(), AMediaExtractor_delete};
    std::unique_ptr<AMediaCodec, decltype(&AMediaCodec_delete)> codec_{nullptr, AMediaCodec_delete};
    using Clock = std::chrono::steady_clock;
    Clock::time_point nextFrame_{}, deadline_{};
    bool draining_ = false;
    bool decoded_ = false;
};

} // namespace ptb
