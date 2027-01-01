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
    bool optical = false;
    // The hand ray aims at the grab point. The palm supplies wrist rotation.
    std::optional<XrQuaternionf> rotation;
    std::optional<XrVector3f> palm;
};

struct Input {
    std::array<Hand, 2> hands{};
    std::optional<XrPosef> head;
    bool toolbar = true;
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
    bool optical() const { return optical_; }
    bool requestedHome() const { return requestedHome_; }
    std::optional<XrPosef> cursor() const;
    static constexpr float stripHeight = 96.f / 1280;
    float stripY() const { return -height()/2 - (0.015f + stripHeight/2) * width_; }

private:
    // The grab point is a fraction of panel width/height relative to the
    // centre. Keeping it on the controller ray avoids snapping the window.
    enum class Target { panel, center, pause, home };
    struct Hit { float u, v, distance; Target target; };
    std::optional<Hit> hit(const XrPosef& aim, bool toolbar) const;
    void recenter(const XrPosef& head);
    void scaleFromHands(const Input& input, bool secondPressed);
    void adjust(XrVector2f stick, float dt, const std::optional<XrPosef>& head);
    XrQuaternionf orientation_{0, 0, 0, 1};
    float width_ = 1.3f;
    XrVector3f position_{0, 0, -1.5f};
    std::optional<Hit> point_;
    XrQuaternionf gripOffset_{0, 0, 0, 1};
    float scaleRatio_ = 0;
    bool optical_ = false;
    bool requestedHome_ = false;
    std::array<bool, 2> opticalSource_{};
    int owner_ = -1;
    int preferred_ = 1;
    bool paused_ = false;
    std::array<bool, 2> armed_{};
};

} // namespace ptb
