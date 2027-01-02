// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "palm.hpp"

#include <algorithm>
#include <cmath>

namespace ptb {
namespace {
using Sample = Hand::PalmSample;

float distance(XrVector3f a, XrVector3f b) {
    return std::hypot(a.x-b.x, a.y-b.y, a.z-b.z);
}

XrQuaternionf compose(XrQuaternionf a, XrQuaternionf b) {
    const float x = a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y;
    const float y = a.w*b.y + a.y*b.w + a.z*b.x - a.x*b.z;
    const float z = a.w*b.z + a.z*b.w + a.x*b.y - a.y*b.x;
    const float w = a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z;
    const float norm = std::sqrt(x*x + y*y + z*z + w*w);
    return {x/norm, y/norm, z/norm, w/norm};
}
} // namespace

std::optional<Sample> samplePalm(XrPosef palm, XrVector3f wrist,
    const std::array<XrVector3f, 4>& knuckles, const std::array<XrVector3f, 4>& tips) {
    // Normalize each finger independently so a small hand can still arm.
    const float span = distance(knuckles[0], knuckles[3]);
    if (span < .02f) return {};
    bool spread = distance(tips[0], tips[3]) > 1.2f * span;
    bool fist = true;
    for (int i = 0; i < 4; ++i) {
        const float base = distance(wrist, knuckles[i]);
        if (base < .025f) return {};
        const float reach = distance(wrist, tips[i]) / base;
        spread &= reach > 1.4f;
        fist &= reach < 1.05f;
    }

    // OpenXR PALM +Y points out of the back of the hand. Turn the aim
    // ray (-Z) toward the palm surface (-Y), for either hand.
    constexpr float s = .70710678f;
    palm.orientation = compose(palm.orientation, {-s, 0, 0, s});
    return Sample{palm, spread ? Sample::spread : fist ? Sample::fist : Sample::curling};
}

bool PalmGrab::update(const Input& in, float dt, Placement& board, Placement* media, bool mediaFront) {
    constexpr float dwell = .18f;
    dt = std::clamp(dt, 0.f, .05f);
    if (owner_ < 0) {
        if (!in.head || board.grabbed() || (media && media->grabbed())) return false;
        for (int i : {1, 0}) {
            const auto& hand = in.hands[i];
            const auto& sample = hand.palmSample;
            if (!sample || sample->shape != Sample::spread || hand.center || hand.grip.value_or(0) > .35f)
                continue;
            const bool onBoard = board.flatHit(sample->aim, false).has_value();
            const bool onMedia = media && media->flatHit(sample->aim, false);
            if (!onBoard && !onMedia) continue;
            media_ = onMedia && (!onBoard || mediaFront);
            owner_ = i;
            break;
        }
        if (owner_ < 0) return false;
    }

    // Closing a hand can look like several simultaneous pinches. Require
    // fresh neutral samples on both panels before accepting clicks again.
    board.cancelGrab();
    if (media) media->cancelGrab();
    const auto& sample = in.hands[owner_].palmSample;
    if (!sample || !in.head || (media_ && !media)) {
        cancel();
        return true;
    }
    auto& target = media_ ? *media : board;
    const auto& hand = sample->aim;
    const float z = media_ ? .002f : .12f * target.width();
    if (!holding_) {
        const auto hit = target.flatHit(hand, false);
        if (!hit) {
            cancel();
            return true;
        }
        if (sample->shape == Sample::spread) {
            transition_ = 0;
            dwell_ += dt;
            if (dwell_ >= dwell)
                pointer_ = target.offset(hit->u * target.width(), hit->v * target.height(), z);
            return true;
        }
        transition_ += dt;
        if (dwell_ < dwell || transition_ > .55f) {
            cancel();
            return true;
        }
        if (sample->shape != Sample::fist) return true;
        handStart_ = hand;
        panelStart_ = target.pose();
        holding_ = true;
    }

    if (sample->shape != Sample::fist) {
        // Freeze during release. Tolerate a momentary partial curl.
        transition_ += dt;
        if (sample->shape == Sample::spread || transition_ > .065f) cancel();
        return true;
    }
    transition_ = 0;
    // Translate the centre independently of rotation. The panel never
    // orbits a distant wrist, and replaying the same sample adds no drift.
    const auto p = panelStart_.position, h = hand.position, start = handStart_.position;
    const XrVector3f next{p.x + (h.x-start.x), p.y + (h.y-start.y), p.z + (h.z-start.z)};
    const auto eye = in.head->position;
    const float depth = distance(eye, next);
    const auto q = handStart_.orientation;
    const auto delta = compose(hand.orientation, {-q.x, -q.y, -q.z, q.w});
    const auto r = compose(delta, panelStart_.orientation);
    // Keep the front face accessible and respect the normal depth limits.
    const float facing = (eye.x-next.x)*2*(r.x*r.z + r.w*r.y) +
                         (eye.y-next.y)*2*(r.y*r.z - r.w*r.x) +
                         (eye.z-next.z)*(1 - 2*(r.x*r.x + r.y*r.y));
    if (depth >= .55f && depth <= 5 && facing > .25f*depth) {
        target.position_ = next;
        target.orientation_ = r;
    }
    pointer_ = target.offset(0, 0, z);
    return true;
}

} // namespace ptb
