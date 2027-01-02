// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include "palm.hpp"
#include <cmath>

namespace ptb {

// One instance per hand. Only the shape classification has memory. All
// positions and directions used by calibration and pokes are fresh samples.
class ReachSample {
    using Vec = XrVector3f;
    using Sample = Hand::PalmSample;
    bool pointing_ = false;

public:
    void cancel() { pointing_ = false; }

    // Omit a tip when either member of that knuckle/tip pair is missing.
    // Only a complete knuckle frame can start a grip or sustain a twist.
    std::optional<Sample> update(Vec wrist, const std::array<Vec,4>& knuckles,
                                 const FingerTips& tips, bool complete, bool indexTracked) {
        const bool continuing = pointing_;
        pointing_ = false;
        auto full = complete ? samplePalm(wrist, knuckles, tips) : std::nullopt;
        if (full && full->shape == Sample::fist) return full;
        auto obscured = [&] {
            if (full) full->shape = Sample::obscured;
            return full;
        };
        if (!tips[0] || !indexTracked) return obscured();
        if (full && full->shape == Sample::point) {
            pointing_ = true;
            full->indexKnuckle = knuckles[0];
            return full;
        }

        auto distance = [&](Vec p) {
            return std::hypot(p.x-wrist.x, p.y-wrist.y, p.z-wrist.z);
        };
        const float base = distance(knuckles[0]);
        if (!(base >= .025f)) return obscured();
        int known = 0, bent = 0;
        for (int i=1; i<4; ++i) {
            if (!tips[i]) continue;
            const float length = distance(knuckles[i]);
            if (!(length >= .025f)) continue;
            ++known;
            bent += distance(*tips[i]) < (continuing ? 1.40f : 1.33f) * length;
        }
        if (known < 2) return obscured();
        // A small variation around the original entry thresholds should
        // not switch a pointing hand back to the runtime pinch cursor.
        if (bent < 2 || !(distance(*tips[0]) > (continuing ? 1.27f : 1.36f) * base))
            return full;

        // Aim -Z down the index, even when e.g. the little knuckle (needed
        // for roll) is missing. Keep the true wrist for remote poke travel.
        const auto tip = *tips[0], k = knuckles[0];
        const float x = tip.x-k.x, y = tip.y-k.y, z = tip.z-k.z;
        const float length = std::hypot(x,y,z);
        if (!(length > .01f && std::isfinite(length))) return obscured();
        const float w = length-z;
        const float norm = std::hypot(x,y,w);
        const XrQuaternionf ray = norm > 1e-6f ? XrQuaternionf{y/norm,-x/norm,0,w/norm}
                                               : XrQuaternionf{1,0,0,0};
        const XrPosef grip = full ? full->grip : XrPosef{{0,0,0,1},wrist};
        pointing_ = true;
        return Sample{Sample::point, {ray,tip}, grip, k};
    }
};

} // namespace ptb
