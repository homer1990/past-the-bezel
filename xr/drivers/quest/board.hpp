// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include "workspace/workspace.hpp"

#include <jni.h>
#include <cstdint>
#include <span>
#include <vector>

namespace ptb::detail {

// Runs on the attached OpenXR thread. NativeActivity owns the Activity reference.
class Board final : public Launcher {
public:
    void open(void* vm, void* activity);
    Command select(int x, int y) override;
    std::span<const std::uint8_t> changes(bool room, bool media, bool follow, XrTime time,
                                          bool orbit = false, GrabMode mode = GrabMode::pinch,
                                          AimDisplay aim = AimDisplay::idle);
#ifdef PTB_RELAY
    std::span<const std::uint8_t> relayStatus(int status);
#endif
    std::uint32_t page() const { return page_; }
#ifdef PTB_ORBIT
    bool spatialDataAllowed();
    Sensitivity sensitivity() const override { return settings_; }
#endif
private:
    JNIEnv* env_{};
    jobject activity_{};
    jmethodID select_{}, changed_{}, draw_{};
    std::vector<std::uint8_t> pixels_;
    bool dirty_ = true, room_{}, media_{}, follow_{};
    bool orbit_{};
    GrabMode mode_{};
    AimDisplay aim_{};
    std::uint32_t page_{};
#ifdef PTB_ORBIT
    jmethodID drawOrbit_{}, sensitivity_{};
    Sensitivity settings_;
    void readSensitivity();
    std::vector<std::uint8_t> stereo_;
#endif
#ifdef PTB_RELAY
    jmethodID status_{};
#endif
    XrTime nextCheck_{};
    void require(bool ok, const char* message);
};
} // namespace ptb::detail
