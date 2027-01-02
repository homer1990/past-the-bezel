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

// One target, one hand, one event per stroke. Measure the index against
// the rigid part of the hand. A rigid wrist rotation cannot open a finger.
class Poke {
    using Vec = XrVector3f;
    static Vec delta(Vec a, Vec b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
    static float dot(Vec a, Vec b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
    static float length(Vec v) { return std::sqrt(dot(v,v)); }
    static Vec direction(XrQuaternionf q) {
        return {-2*(q.x*q.z + q.w*q.y), -2*(q.y*q.z - q.w*q.x), 2*(q.x*q.x + q.y*q.y)-1};
    }
    struct Angles { float bend, pitch; };
    static std::optional<Angles> angles(Vec wrist, Vec knuckle, Vec tip) {
        const Vec base = delta(knuckle,wrist), index = delta(tip,knuckle);
        const float a = length(base), b = length(index);
        if (!(a >= .025f && a <= .16f && b >= .015f && b <= .16f)) return {};
        // The included angle is invariant under translation and rigid roll.
        // Pitch here is hand elevation in the room, not forearm flexion.
        return Angles{std::acos(std::clamp(dot(base,index)/(a*b),-1.f,1.f)),
                      std::atan2(base.y, std::hypot(base.x,base.z))};
    }
    static constexpr float rad = .01745329252f;

    // Scale the required stroke and its release together. Keep tracking,
    // settling, noise and target checks independent of the preference.
    static float motionScale(float sensitivity) {
        return std::isfinite(sensitivity) ? 1.f/std::sqrt(std::clamp(sensitivity,.5f,2.f)) : 1.f;
    }

public:
    void cancel() { *this = {}; }
    bool preparing() const { return curl_.has_value(); }
    bool returning() const { return curl_ && curl_->returned; }

    // A straight point can be followed by a short curl and release. While
    // the finger bends its ray can sweep across an entire row. Keep the
    // settled target visible, then re-pick it before allowing a click.
    bool holdCurl(int hand, XrPosef aim, Vec wrist, Vec knuckle, float dt, float sensitivity = 1.f) {
        if (!armed_ || !start_ || hand != hand_) return false;
        const auto pose = angles(wrist,knuckle,aim.position);
        if (!pose || !(dt > 0 && dt <= .05f)) {
            cancel();
            return false;
        }
        const auto ray = direction(aim.orientation);
        const auto shift = delta(wrist,wrist_);
        const float flex = pose->bend - start_->bend;
        if (!curl_ && flex < 2*rad) return false;
        // Bound time and sideways travel even when a vertical excursion
        // temporarily points at another icon. A fist leaves the point pose.
        const float sideways = axis_.x*ray.z - axis_.z*ray.x;
        if (std::abs(sideways) > .16f || dot(ray,axis_) < .50f ||
            length(shift) > .10f || std::hypot(shift.x,shift.z) > .075f) {
            cancel();
            return false;
        }
        if (!curl_) curl_.emplace();
        auto& c = *curl_;
        // Require consecutive samples. Two isolated noisy frames on
        // the trailing edge of a press must not create another click.
        if (flex >= 6*rad) ++c.bent;
        else if (c.bent < 2) c.bent = 0;
        if (flex < 1.5f*rad && c.bent < 2) {
            curl_.reset();
            return false;
        }
        c.time += dt;
        if (c.time > .70f) {
            cancel();
            return false;
        }
        if (flex > c.peak) {
            c.peak = flex;
            c.pitch = pose->pitch;
            c.height = wrist.y;
            c.returnTime = 0;
        }
        if (c.peak-flex > 2*rad) c.returnTime += dt;
        // A distinct flex-and-return also works with a stationary wrist.
        // Smaller movements need corroboration from the hand dipping.
        const float scale = motionScale(sensitivity);
        const bool dip = c.pitch-pose->pitch >= 3*rad*scale || c.height-wrist.y >= .004f*scale;
        c.returned = c.bent >= 2 && c.peak >= (dip ? 9 : 16)*rad*scale && flex <= .35f*c.peak &&
                     c.time >= .065f && c.returnTime >= .025f && dot(ray,axis_) > .994f;
        if (flex < 1.5f*rad && c.peak < 9*rad*scale) {
            curl_.reset();
            return false;
        }
        return true;
    }

    // Let a dip finish over a narrow gutter. A different actual target,
    // a new hand or a tracking gap still cancels the stroke in Workspace.
    bool retain(int hand, XrPosef aim, Vec wrist, std::optional<Vec> knuckle = {}) const {
        if (curl_ || !armed_ || pressed_ || hand != hand_ || elapsed_ > .22f) return false;
        const Vec movement = delta(wrist,wrist_);
        if (knuckle || start_) {
            if (!knuckle || !start_) return false;
            const auto pose = angles(wrist,*knuckle,aim.position);
            return pose && length(movement) < .045f &&
                start_->bend - pose->bend > 2*rad &&
                (start_->pitch - pose->pitch > rad || movement.y < -.002f) &&
                dot(direction(aim.orientation),axis_) > .985f;
        }
        return movement.y <= -.003f && length(movement) < .055f &&
            length(delta(aim.position,wrist)) > reach_+.0015f &&
            dot(direction(aim.orientation),axis_) > .994f;
    }

    bool update(int hand, XrPosef aim, Vec wrist, Vec contact, float dt,
                std::optional<Vec> localReference = {}, bool snapped = false,
                std::optional<Vec> knuckle = {}, float sensitivity = 1.f) {
        const auto tip = aim.position;
        const auto q = aim.orientation;
        const Vec ray = direction(q);
        const Vec target = delta(contact,tip);
        const float range = length(target), reach = length(delta(tip,wrist));
        const Vec reference = localReference.value_or(contact);
        const auto pose = knuckle ? angles(wrist,*knuckle,tip) : std::nullopt;
        const bool stroke = snapped && retain(hand,aim,wrist,knuckle);
        if (hand < 0 || hand > 1 || !(dt > 0 && dt <= .06f) ||
            (knuckle && !pose) ||
            !(std::abs(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w-1) < .01f &&
              dot(ray,target) > (stroke && pose ? .975f : snapped ? .987f : .995f)*range &&
              reach >= .055f && reach <= .27f && std::isfinite(length(reference)))) {
            cancel();
            return false;
        }
        auto anchor = [&] {
            hand_ = hand;
            tip_ = tip;
            wrist_ = wrist;
            reach_ = reach;
            start_ = pose;
            contact_ = reference;
            axis_ = ray;
            elapsed_ = 0;
            steps_ = 0;
        };
        if (hand_ != hand || pose.has_value() != start_.has_value()) {
            cancel();
            anchor();
            return false;
        }
        // Workspace invalidates us before this call on a different target,
        // hand, layout or tracking gap. Require a real snap on the return.
        if (curl_) {
            const bool clicked = snapped && curl_->returned;
            if (clicked) {
                // Keep the original axis through fast repeats. Re-anchoring
                // on the trailing edge can walk the target into the next row.
                curl_.reset();
                pressed_ = true;
                elapsed_ = 0;
                steps_ = 0;
            } else cancel();
            return clicked;
        }

        const Vec finger = delta(tip,tip_), arm = delta(wrist,wrist_);
        const float extension = reach - reach_, down = -arm.y;
        const float opening = pose ? start_->bend - pose->bend : 0;
        const float dip = pose ? start_->pitch - pose->pitch : 0;
        const float scale = motionScale(sensitivity);
        if (pressed_) {
            // Track overshoot. Both a relaxed finger and a raised wrist are
            // needed before another tap. No repeat timer on a held pose.
            reach_ = std::max(reach_,reach);
            wrist_.y = std::min(wrist_.y,wrist.y);
            if (pose) {
                start_->bend = std::min(start_->bend,pose->bend);
                start_->pitch = std::min(start_->pitch,pose->pitch);
            }
            const bool relaxed = pose ? (opening < -4*rad*scale && (dip < -2*rad*scale || down < -.003f*scale))
                                      : (extension <= -.005f*scale && down <= -.006f*scale);
            if (relaxed) {
                pressed_ = false;
                anchor();
            }
            return false;
        }

        const float drift = .018f + std::min(.15f,(snapped ? .085f : .04f)*range);
        if (dot(ray,axis_) < (stroke && pose ? .985f : snapped ? .994f : .995f) ||
            length(delta(reference,contact_)) > drift ||
            std::hypot(arm.x,arm.z) > .035f || std::abs(down) > .055f ||
            length(finger) > .065f || std::abs(extension) > .04f) {
            cancel();
            return false;
        }
        if (!armed_) {
            if (length(finger) > .008f || length(arm) > .008f ||
                (pose && snapped && std::abs(opening) > 4*rad)) anchor();
            // A briefly crossed control must not become the source of
            // a new tap during a curl. Match the growing ring on Reach.
            else if ((elapsed_ += dt) >= (pose && snapped ? .12f : .07f)) {
                armed_ = true;
                anchor();
            }
            return false;
        }
        // Follow recovery back to the relaxed pose. Never integrate offsets.
        if (pose ? (opening < -2*rad || (!snapped && dip < -3*rad && down < .002f))
                 : (extension <= -.002f || down < -.003f)) {
            anchor(); // Follow the return stroke to its relaxed pose.
            return false;
        }
        if (pose ? (opening < 2*rad && dip < 1.5f*rad && down < .002f)
                 : (extension < .002f && down < .003f)) {
            elapsed_ = 0;
            steps_ = 0;
            return false;
        }
        // Reject one-frame jumps, slow drift and a rigid forward punch.
        elapsed_ += dt;
        ++steps_;
        // With a measured knuckle, even a small arc gives a useful signal.
        // The two-point fallback supports inputs that have no knuckle data.
        const bool complete = pose ? (opening >= 7*rad*scale && (dip >= 3.5f*rad*scale || down >= .005f*scale))
                                   : (extension >= .007f*scale && down >= .009f*scale);
        if (elapsed_ > .23f || (steps_ == 1 && complete)) {
            cancel();
            return false;
        }
        if (complete && elapsed_ >= .03f && (pose || dot(delta(finger,arm),axis_) >= .004f)) {
            pressed_ = true;
            anchor();
            return true;
        }
        return false;
    }

private:
    struct Curl {
        float time = 0, returnTime = 0, peak = 0, pitch = 0, height = 0;
        int bent = 0;
        bool returned = false;
    };
    std::optional<Curl> curl_;
    int hand_ = -1;
    Vec tip_{}, wrist_{}, contact_{}, axis_{};
    std::optional<Angles> start_;
    bool armed_ = false, pressed_ = false;
    float elapsed_ = 0, reach_ = 0;
    int steps_ = 0;
};

} // namespace ptb
