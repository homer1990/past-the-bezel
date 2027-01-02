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

// Feed a pointing hand on one target. The finger extends relative to
// the wrist as the wrist dips. A rigid hand can never build extension.
class Poke {
    using Vec = XrVector3f;
    static Vec delta(Vec a, Vec b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
    static float dot(Vec a, Vec b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
    static float length(Vec v) { return std::sqrt(dot(v,v)); }
    static Vec direction(XrQuaternionf q) {
        return {-2*(q.x*q.z + q.w*q.y), -2*(q.y*q.z - q.w*q.x), 2*(q.x*q.x + q.y*q.y)-1};
    }

public:
    void cancel() { *this = {}; }

    // Let a dip finish over a narrow gutter. A different actual target,
    // a new hand or a tracking gap still cancels the stroke in Workspace.
    bool retain(int hand, XrPosef aim, Vec wrist) const {
        if (!armed_ || pressed_ || hand != hand_ || elapsed_ > .22f) return false;
        const Vec movement = delta(wrist,wrist_);
        return movement.y <= -.003f && length(movement) < .055f &&
            length(delta(aim.position,wrist)) > reach_+.0015f &&
            dot(direction(aim.orientation),axis_) > .994f;
    }

    bool update(int hand, XrPosef aim, Vec wrist, Vec contact, float dt,
                std::optional<Vec> localReference = {}, bool snapped = false) {
        const auto tip = aim.position;
        const auto q = aim.orientation;
        const Vec ray = direction(q);
        const Vec target = delta(contact,tip);
        const float range = length(target), reach = length(delta(tip,wrist));
        const Vec reference = localReference.value_or(contact);
        if (hand < 0 || hand > 1 || !(dt > 0 && dt <= .06f) ||
            !(std::abs(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w-1) < .01f &&
              dot(ray,target) > (snapped ? .987f : .995f)*range &&
              reach >= .055f && reach <= .27f && std::isfinite(length(reference)))) {
            cancel();
            return false;
        }
        auto anchor = [&] {
            hand_ = hand;
            tip_ = tip;
            wrist_ = wrist;
            reach_ = reach;
            contact_ = reference;
            axis_ = ray;
            elapsed_ = 0;
            steps_ = 0;
        };
        if (hand_ != hand) {
            cancel();
            anchor();
            return false;
        }

        const Vec finger = delta(tip,tip_), arm = delta(wrist,wrist_);
        const float extension = reach - reach_, down = -arm.y;
        if (pressed_) {
            // Track overshoot. Both a relaxed finger and a raised wrist are
            // needed before another tap. No repeat timer on a held pose.
            reach_ = std::max(reach_,reach);
            wrist_.y = std::min(wrist_.y,wrist.y);
            if (extension <= -.005f && down <= -.006f) {
                pressed_ = false;
                anchor();
            }
            return false;
        }

        const float drift = .018f + std::min(.15f,(snapped ? .085f : .04f)*range);
        if (dot(ray,axis_) < (snapped ? .994f : .995f) ||
            length(delta(reference,contact_)) > drift ||
            std::hypot(arm.x,arm.z) > .035f || std::abs(down) > .055f ||
            length(finger) > .065f || std::abs(extension) > .04f) {
            cancel();
            return false;
        }
        if (!armed_) {
            if (length(finger) > .008f || length(arm) > .008f) anchor();
            else if ((elapsed_ += dt) >= .07f) {
                armed_ = true;
                anchor();
            }
            return false;
        }
        if (extension <= -.002f || down < -.003f) {
            anchor(); // Follow the return stroke to its relaxed pose.
            return false;
        }
        if (extension < .002f && down < .003f) {
            elapsed_ = 0;
            steps_ = 0;
            return false;
        }
        // Reject one-frame jumps, slow drift and a rigid forward punch.
        elapsed_ += dt;
        ++steps_;
        if (elapsed_ > .23f || (steps_ == 1 && extension >= .007f && down >= .009f)) {
            cancel();
            return false;
        }
        if (extension >= .007f && down >= .009f && elapsed_ >= .03f &&
            dot(delta(finger,arm),axis_) >= .004f) {
            pressed_ = true;
            anchor();
            return true;
        }
        return false;
    }

private:
    int hand_ = -1;
    Vec tip_{}, wrist_{}, contact_{}, axis_{};
    bool armed_ = false, pressed_ = false;
    float elapsed_ = 0, reach_ = 0;
    int steps_ = 0;
};

} // namespace ptb
