// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include "panel/placement.hpp"

namespace ptb {

// Four tracked fingers ordered from index to little finger.
std::optional<Hand::PalmSample> samplePalm(XrPosef palm, XrVector3f wrist,
    const std::array<XrVector3f, 4>& knuckles, const std::array<XrVector3f, 4>& tips);

class PalmGrab {
public:
    // True reserves this frame, including release, from ordinary pinch actions.
    bool update(const Input& in, float dt, Placement& board, Placement* media, bool mediaFront);
    void cancel() { *this = {}; }
    bool mediaActive() const { return media_; }
    bool holding() const { return holding_; }
    std::optional<XrPosef> pointer() const { return pointer_; }

private:
    int owner_ = -1;
    bool media_ = false, holding_ = false;
    float dwell_ = 0, transition_ = 0;
    XrPosef handStart_{}, panelStart_{};
    std::optional<XrPosef> pointer_;
};

} // namespace ptb
