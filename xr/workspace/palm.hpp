// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include "panel/placement.hpp"

namespace ptb {

// Fingers in order from index to little. A curled fingertip may be hidden.
using FingerTips = std::array<std::optional<XrVector3f>, 4>;
std::optional<Hand::PalmSample> samplePalm(XrVector3f wrist,
    const std::array<XrVector3f, 4>& knuckles, const FingerTips& tips);
std::optional<Hand::PalmSample> sampleLegacyPalm(XrPosef palm, XrVector3f wrist,
    const std::array<XrVector3f, 4>& knuckles, const FingerTips& tips);

class PalmGrab {
public:
    // True reserves this frame, including release, from ordinary pinch actions.
    bool update(const Input& in, float dt, Placement& board, Placement* media, bool mediaFront,
                bool legacy = false);
    void cancel() { *this = {}; }
    int owner() const { return owner_; }
    bool mediaActive() const { return media_; }
    bool holding() const { return holding_; }
    bool armed() const { return dwell_ >= dwell; }
    std::optional<XrPosef> pointer() const { return pointer_; }

private:
    static constexpr float dwell = .12f;
    int owner_ = -1;
    bool media_ = false, holding_ = false, legacy_ = false;
    float dwell_ = 0, transition_ = 0;
    XrPosef handStart_{}, panelStart_{};
    XrQuaternionf align_{};
    std::optional<XrPosef> pointer_;
};

} // namespace ptb
