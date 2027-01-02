// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <openxr/openxr.h>
#include <algorithm>
#include <cmath>
#include <optional>

namespace ptb {

// Feed only a pointing hand over a selectable target. All positions are
// LOCAL metres. Cancel on a miss, target change or loss of the pointing pose.
class Poke {
    using Vec = XrVector3f;
    static Vec delta(Vec a, Vec b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
    static float dot(Vec a, Vec b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
    static float length(Vec v) { return std::sqrt(dot(v,v)); }

public:
    void cancel() { *this = {}; }

    bool update(int hand, XrPosef aim, Vec wrist, Vec contact, float dt,
                std::optional<Vec> localReference = {}) {
        const auto tip = aim.position;
        const auto q = aim.orientation;
        const Vec ray{-2*(q.x*q.z + q.w*q.y), -2*(q.y*q.z - q.w*q.x), 2*(q.x*q.x + q.y*q.y)-1};
        const Vec target = delta(contact, tip);
        const float range = length(target);
        if (hand < 0 || hand > 1 || !(dt > 0 && dt <= .06f) ||
            !(std::abs(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w - 1) < .01f &&
              dot(ray,target) > .995f*range) ||
            !std::isfinite(length(wrist))) {
            cancel();
            return false;
        }
        // Compare aim on a fixed plane in the window, not the changing
        // depth of a curved surface. Travel still comes from real joints.
        const Vec reference = localReference.value_or(contact);
        auto anchor = [&] {
            hand_ = hand;
            tip_ = tip;
            wrist_ = wrist;
            contact_ = reference;
            axis_ = ray;
            elapsed_ = 0;
        };
        if (hand_ != hand) {
            cancel();
            anchor();
            return false;
        }

        // Measure the whole stroke on its initial axis. A wandering cursor
        // or a finger straightening on a motionless wrist cannot press.
        const Vec finger = delta(tip,tip_), arm = delta(wrist,wrist_);
        const float f = dot(finger,axis_), w = dot(arm,axis_);
        if (pressed_) {
            if (f > 0 && w > 0) { // Track overshoot after the click.
                tip_ = tip;
                wrist_ = wrist;
            } else if (f <= -.017f && w <= -.017f) {
                pressed_ = false;
                repeat_ = true;
                anchor();
            }
            return false;
        }
        auto sideways = [](Vec d, float forward) {
            return dot(d,d) - forward*forward > .020f*.020f;
        };
        // A little angular jitter spans more of a distant window. The
        // physical stroke and sideways tolerance stay in hand space.
        const float drift = .018f + std::min(.15f, .04f*range);
        if (dot(ray,axis_) < .995f || length(delta(reference,contact_)) > drift ||
            sideways(finger,f) || sideways(arm,w) || std::abs(f-w) > .014f ||
            std::max(f,w) > .095f) {
            cancel();
            return false;
        }
        elapsed_ += dt;
        if (!armed_) {
            if (length(finger) > .008f || length(arm) > .008f) anchor();
            else if (elapsed_ >= .07f) {
                armed_ = true;
                anchor();
            }
            return false;
        }
        // Rearm at the furthest point of the pullback. Repeated taps
        // require no second dwell, even with the arm nearly extended.
        if (f < -.001f && w < -.001f) anchor();
        else if (std::max(f,w) < .005f) elapsed_ = 0;
        else if (elapsed_ > .21f) cancel(); // Slow drift is not a tap.
        else if (f >= (repeat_ ? .016f : .029f) && w >= (repeat_ ? .014f : .023f)) {
            pressed_ = true;
            anchor();
            return true;
        }
        return false;
    }

private:
    int hand_ = -1;
    Vec tip_{}, wrist_{}, contact_{}, axis_{};
    bool armed_ = false, pressed_ = false, repeat_ = false;
    float elapsed_ = 0;
};

} // namespace ptb
