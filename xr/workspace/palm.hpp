// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include "panel/placement.hpp"
#include "sensitivity.hpp"
#include <cstdint>

namespace ptb {

// Fingers in order from index to little. A curled fingertip may be hidden.
using FingerTips = std::array<std::optional<XrVector3f>, 4>;
std::optional<XrPosef> palmGrip(XrVector3f wrist, XrVector3f index, XrVector3f little);
std::optional<Hand::PalmSample> samplePalm(XrVector3f wrist,
    const std::array<XrVector3f, 4>& knuckles, const FingerTips& tips);
std::optional<Hand::PalmSample> sampleLegacyPalm(XrPosef palm, XrVector3f wrist,
    const std::array<XrVector3f, 4>& knuckles, const FingerTips& tips);

// Filter the pointing direction only. Wrist and fingertip translations
// stay on the original samples for fast taps and immediate release.
class PointingFilter {
public:
    void update(Input& in, float dt, const Sensitivity& settings = {});
private:
    std::array<std::optional<XrVector3f>, 2> previous_{};
    std::array<bool, 2> spread_{};
};

class PalmGrab {
public:
    // True reserves this frame, including release, from ordinary pinch actions.
    bool update(const Input& in, float dt, Placement& board, Placement* media, bool mediaFront,
                bool legacy = false, bool retainTap = false, const Sensitivity& settings = {});
    void cancel() { *this = {}; }
    bool uncertain() const { return gap_ > 0; }
    bool sameLayout(const Placement& board) const;
    int owner() const { return owner_; }
    bool mediaActive() const { return media_; }
    bool holding() const { return holding_; }
    bool swiping() const { return paired_ && holding_; }
    bool armed() const { return dwell_ >= dwell; }
    bool canGrab() const { return spread_ && armed(); }
    std::optional<XrPosef> pointer() const { return pointer_; }
    XrVector3f rawContact() const { return rawContact_; }

private:
    static constexpr float dwell = .12f;
    int owner_ = -1;
    bool media_ = false, holding_ = false, legacy_ = false, paired_ = false, spread_ = false;
    float dwell_ = 0, transition_ = 0, gap_ = 0;
    int slot_ = -1;
    std::uint32_t layout_ = 0;
    XrPosef handStart_{}, panelStart_{}, filteredGrip_{};
    XrQuaternionf align_{};
    float halfRoll_ = 0;
    void turn(Placement& target, XrQuaternionf delta, XrVector3f eye, const Sensitivity& settings);
    XrQuaternionf swipeView_{};
    XrVector3f swipeStart_{}, swipeTip_{};
    void startSwipe(Placement& target, XrVector3f tip, const XrPosef& head);
    void swipe(Placement& target, XrVector3f tip, XrVector3f eye, float dt, float gain);
    std::optional<XrPosef> pointer_;
    XrVector3f rawContact_{};
};

} // namespace ptb
