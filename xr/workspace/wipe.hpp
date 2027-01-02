// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include "panel/placement.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace ptb {

// Reserve an upright hand facing out for wiping. The knuckles point
// toward the target during an ordinary open-hand reach.
inline bool wipePose(const Hand& h, XrVector3f eye) {
    if (!h.wipeKnuckle || !h.legacyPalm || !h.palmSample ||
        h.legacyPalm->shape != Hand::PalmSample::spread ||
        h.wipeKnuckle->y < h.palmSample->grip.position.y + .025f) return false;
    const auto& palm = h.legacyPalm->aim;
    const auto q = palm.orientation;
    const auto p = palm.position;
    const float x = p.x-eye.x, y = p.y-eye.y, z = p.z-eye.z;
    const float outward = -2*(q.x*q.z+q.w*q.y)*x - 2*(q.y*q.z-q.w*q.x)*y
        + (2*(q.x*q.x+q.y*q.y)-1)*z;
    return outward >= .55f * std::hypot(x,y,z);
}

// The caller selects the panel and supplies consecutive open-hand samples.
// Cancel on hand loss or a change of target. LOCAL space is in metres, Y up.
class Wipe {
    using Vec = XrVector3f;
    using Joints = std::array<Vec, 3>;
    static Vec delta(Vec a, Vec b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
    static float length(Vec v) { return std::hypot(v.x,v.y,v.z); }
    static float dot(XrQuaternionf a, XrQuaternionf b) {
        return a.x*b.x + a.y*b.y + a.z*b.z + a.w*b.w;
    }

public:
    void cancel() { *this = {}; }
    bool armed() const { return armed_; }

    bool update(int hand, XrPosef palmAim, Vec wrist, Vec knuckle, float dt, float sensitivity = 1.f) {
        const Joints now{palmAim.position, wrist, knuckle};
        const auto q = palmAim.orientation;
        if (hand < 0 || hand > 1 || !(dt > 0 && dt <= .06f) ||
            !(std::abs(dot(q,q)-1) < .02f) ||
            !std::all_of(now.begin(), now.end(), [](Vec v) { return std::isfinite(length(v)); })) {
            cancel();
            return false;
        }
        auto start = [&] {
            cancel();
            hand_ = hand;
            initial_ = previous_ = now;
            orientation_ = q;
        };
        if (hand != hand_) {
            start();
            return false;
        }

        const float turn = std::abs(dot(q,orientation_)); // q and -q represent the same pose
        Joints travel{};
        for (int i=0; i<3; ++i) {
            travel[i] = delta(now[i],initial_[i]);
            if (length(delta(now[i],previous_[i])) > .012f + 2.7f*dt) {
                start(); // A single tracking jump cannot close a window.
                return false;
            }
        }
        previous_ = now;
        if (!armed_) {
            if (turn < .985f || std::any_of(travel.begin(), travel.end(),
                    [](Vec v) { return length(v) > .018f; })) {
                start();
            } else if ((elapsed_ += dt) >= .12f) {
                start();
                armed_ = true;
            }
            return false;
        }

        // Compare every joint with the original pose. A pivot at the wrist
        // or a diagonal sweep should never accumulate a downward stroke.
        const float down = -travel[0].y;
        const float sideways = std::min(.09f, .035f + .3f*std::max(0.f,down));
        if (turn < .955f || down < furthest_ - .03f ||
            std::any_of(travel.begin(), travel.end(), [&](Vec v) {
                return std::hypot(v.x,v.z) > sideways || length(delta(v,travel[0])) > .04f;
            })) {
            start();
            return false;
        }
        furthest_ = std::max(furthest_, down);
        if (furthest_ < .012f) return false; // Allow an indefinite quiet hold.
        elapsed_ += dt;
        if (elapsed_ > .5001f) {
            start();
            return false;
        }
        // Even at maximum sensitivity require about 13 cm of palm travel
        // with both the wrist and knuckle following the same stroke.
        const float scale = std::isfinite(sensitivity) ? 1.f/std::sqrt(std::clamp(sensitivity,.5f,2.f)) : 1.f;
        if (down < .18f*scale || -travel[1].y < .16f*scale || -travel[2].y < .16f*scale) return false;
        const bool deliberate = elapsed_ >= .07f;
        cancel();
        return deliberate;
    }

private:
    int hand_ = -1;
    bool armed_ = false;
    Joints initial_{}, previous_{};
    XrQuaternionf orientation_{};
    float elapsed_ = 0, furthest_ = 0;
};

} // namespace ptb
