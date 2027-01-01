// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <openxr/openxr.h>
#include <array>
#include <optional>

namespace ptb {

// Coordinates are in OpenXR LOCAL space, in metres. Aiming is along -Z.
struct Hand {
    std::optional<XrPosef> aim;
    std::optional<float> grip;
    XrVector2f stick{};
    bool center = false;
    bool pause = false;
};

struct Input {
    std::array<Hand, 2> hands{};
    std::optional<XrPosef> head;
};

class Placement {
public:
    void update(const Input& input, float seconds);
    void cancelGrab();
    XrPosef pose() const;
    XrPosef offset(float x, float y, float z) const;
    float width() const { return width_; }
    float height() const { return width_ * 9 / 16; }
    bool grabbed() const { return owner_ >= 0; }
    bool paused() const { return paused_; }
    std::optional<XrPosef> cursor() const;

private:
    // The grab point is a fraction of panel width/height relative to the
    // centre. Keeping it on the controller ray avoids snapping the window.
    struct Hit { float u, v, distance; };
    std::optional<Hit> hit(const XrPosef& aim) const;
    void adjust(XrVector2f stick, float dt, const std::optional<XrPosef>& head);
    float yaw_ = 0;
    float width_ = 1.3f;
    XrVector3f position_{0, 0, -1.5f};
    std::optional<Hit> point_;
    float yawOffset_ = 0;
    int owner_ = -1;
    int preferred_ = 1;
    bool paused_ = false;
    std::array<bool, 2> armed_{};
};

} // namespace ptb
