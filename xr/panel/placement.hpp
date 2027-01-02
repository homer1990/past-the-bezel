// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#ifdef PTB_ORBIT
#include "workspace/sensitivity.hpp"
#endif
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
    // The rays choose points on the panel. Palm separation supplies depth and scale.
    std::optional<XrVector3f> palm;
    std::optional<XrVector3f> wrist, indexTip;
    // Independent of the pinch ray, which may disappear when making a fist.
    struct PalmSample {
        enum Shape { point, spread, open, curling, fist, obscured, pair } shape;
        XrPosef aim;  // -Z follows the index, paired fingers, arm or palm normal
        XrPosef grip; // Reach uses the wrist/knuckle frame, Palm uses its aim
        std::optional<XrVector3f> indexKnuckle{}; // Raw, independent of cursor filtering.
    };
    std::optional<PalmSample> palmSample, legacyPalm;
    // The other fingers must stay extended for a deliberate button pinch.
    bool buttonPinch = false;
    // Brief optical uncertainty. System gestures and explicit cancels never qualify.
    bool trackingGap = false;
    // Present only for an open hand with all fingers extended.
    std::optional<XrVector3f> wipeKnuckle;
};

struct Input {
    std::array<Hand, 2> hands{};
    std::optional<XrPosef> head;
    bool toolbar = true;
};

class OrbitScene;
class Placement {
public:
#ifdef PTB_ORBIT
    void setSensitivity(const Sensitivity& settings) { sensitivity_ = settings; }
#endif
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

    enum class Tool { rotate, tiltX, tiltY, size };
    struct Handle {
        Tool tool;
        float u, v; // panel fractions relative to centre
        bool engaged;
    };
    std::optional<Handle> handle() const { return handle_; }

    static constexpr float stripHeight = 96.f / 1280;
    float stripY() const { return -height()/2 - (0.015f + stripHeight/2) * width_; }

private:
    friend class Workspace;
    friend class PalmGrab;
    enum class Target { panel, center, pause, home };
    struct Hit {
        float u, v, distance;
        Target target;
#ifdef PTB_ORBIT
        std::optional<XrVector3f> contact{};
        int slot = -1;
        XrVector3f reference{}; // Local metres on a stable plane through the target
        int control = -1;
        std::optional<XrVector3f> snapPoint{};
        bool assisted = false;
#endif
    };
#ifdef PTB_ORBIT
    Sensitivity sensitivity_;
    float halfRoll_ = 0;
    const OrbitScene* orbit_ = nullptr;
    struct RoomState {
        bool outlined = false, initial = true;
        float blocked = 0, clear = 0, missing = 0, scale = 1;
    } room_;
    bool bringForward(XrVector3f head, bool keepRow = false);
    int cursorHand_ = 1; // May temporarily differ from the last deliberate input.
#endif
    std::optional<Hit> flatHit(const XrPosef& aim, bool toolbar) const;
    std::optional<Hit> hit(const XrPosef& aim, bool toolbar, int previousSlot = -1, bool snap = false) const;
    void recenter(const XrPosef& head);
    void moveHands(const Input& input, bool secondPressed);
    void adjust(XrVector2f stick, float dt, const std::optional<XrPosef>& head);
    XrQuaternionf orientation_{0, 0, 0, 1};
    float width_ = 1.3f;
    XrVector3f position_{0, 0, -1.5f};
    std::optional<Hit> point_;
    // Keep both starting points in LOCAL space. Turning or resizing the
    // panel must never rotate or scale the offset between them.
    XrVector3f grabCentre_{};
    XrVector3f grabPoint_{};
    XrQuaternionf gripOffset_{0, 0, 0, 1};
    // Values captured once at the second pinch. Never integrate tracking noise.
    std::optional<Handle> handle_;
    XrQuaternionf startOrientation_{0, 0, 0, 1};
    XrVector3f startSeparation_{};
    float startWidth_ = 0;
    float viewAngle_ = 0;
    bool optical_ = false;
    bool requestedHome_ = false;
    std::array<bool, 2> opticalSource_{};
    int owner_ = -1;
    int preferred_ = 1;
    bool paused_ = false;
    std::array<bool, 2> armed_{};
};

} // namespace ptb
