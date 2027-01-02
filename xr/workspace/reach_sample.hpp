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
    bool pointing_ = false, pairing_ = false;
    unsigned unfolding_ = 0;

    static Vec delta(Vec a, Vec b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
    static float length(Vec v) { return std::hypot(v.x,v.y,v.z); }
    static float dot(Vec a, Vec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
    static XrQuaternionf ray(Vec d) {
        const float w = length(d)-d.z;
        const float norm = std::hypot(d.x,d.y,w);
        return norm > 1e-6f ? XrQuaternionf{d.y/norm,-d.x/norm,0,w/norm}
                            : XrQuaternionf{1,0,0,0};
    }

    // Measure against this hand's length and width. A relaxed thumb
    // alongside the index is enough. A short curl or a thumb tucked
    // across the palm should not start a reach.
    static bool thumbOpen(Vec wrist, Vec index, Vec little, Vec base, Vec tip) {
        const auto across = delta(little,index);
        const float hand = length(delta(index,wrist));
        return length(delta(tip,base)) >= .55f*hand && length(delta(tip,wrist)) >= .8f*hand &&
               dot(delta(tip,index),across) <= .18f*dot(across,across);
    }

    // Both extended fingers steer the ray equally, even if the middle
    // finger is longer. Reject a V sign and fingers crossing at an angle.
    static std::optional<XrPosef> pairedAim(const std::array<Vec,4>& knuckles,
                                           const FingerTips& tips, bool continuing) {
        const auto a = *tips[0], b = *tips[1];
        const Vec u = delta(a,knuckles[0]), v = delta(b,knuckles[1]);
        const float m = length(u), n = length(v);
        if (!(m > .01f && n > .01f)) return {};
        const float cosine = dot(u,v)/(m*n);
        const float spacing = length(delta(knuckles[0],knuckles[1]));
        if (!(cosine >= (continuing ? .93f : .96f) && spacing > .005f &&
              length(delta(a,b)) <= (continuing ? 2.1f : 1.8f)*spacing)) return {};
        return XrPosef{ray({u.x/m+v.x/n,u.y/m+v.y/n,u.z/m+v.z/n}),
                       {(a.x+b.x)*.5f,(a.y+b.y)*.5f,(a.z+b.z)*.5f}};
    }

public:
    struct Thumb {
        std::optional<Vec> base, tip;
        bool tracked;
    };

    void cancel() { *this = {}; }

    // Omit a tip when either member of that knuckle/tip pair is missing.
    // The little knuckle remains the roll reference even if the ring
    // knuckle is missing or the little fingertip is hidden.
    std::optional<Sample> update(Vec wrist, const std::array<Vec,4>& knuckles,
                                 const FingerTips& tips, bool complete, bool indexTracked,
                                 bool middleTracked = true, Thumb thumb = {},
                                 std::optional<Vec> gripLittle = {}) {
        const bool continuing = pointing_;
        const unsigned unfolding = unfolding_;
        pointing_ = false;
        unfolding_ = 0;
        auto full = complete ? samplePalm(wrist, knuckles, tips) : std::nullopt;
        auto obscured = [&] {
            if (full) full->shape = Sample::obscured;
            return full;
        };
        auto distance = [&](Vec p) { return length(delta(p,wrist)); };
        // Only the thumb, index and middle close the grip. A single pinch
        // cannot satisfy both curls. Valid estimated tips are useful here
        // because curled fingers often disappear behind the palm.
        auto closedFinger = [&](int i) {
            const float size = distance(knuckles[i]);
            return tips[i] && size >= .025f && size <= .16f && distance(*tips[i]) < 1.20f*size;
        };
        if (closedFinger(0) && closedFinger(1)) {
            pairing_ = false;
            if (complete || tips[3]) gripLittle = knuckles[3];
            if (!gripLittle || distance(*gripLittle) > .16f) return {};
            if (!full) {
                const auto grip = palmGrip(wrist,knuckles[0],*gripLittle);
                if (!grip) return {};
                full = Sample{Sample::obscured,{},*grip};
            }
            if (!thumb.base || !thumb.tip || !std::isfinite(distance(*thumb.base)) ||
                !std::isfinite(distance(*thumb.tip))) return obscured();
            full->shape = unfolding || thumbOpen(wrist,knuckles[0],*gripLittle,*thumb.base,*thumb.tip)
                        ? Sample::open : Sample::fist;
            return full;
        }
        // A missing middle finger during a swipe must not become a poke.
        // Keep only the classification across the gap, never a stale pose.
        const bool pairTracked = full && tips[0] && tips[1] && tips[2] && tips[3] &&
                                 indexTracked && middleTracked;
        if (pairing_ && !pairTracked) return obscured();
        const bool wasPair = pairing_;
        pairing_ = false;
        // The general palm classifier can count other curled fingers.
        // Do not let them substitute for the middle in Reach.
        if (full && full->shape == Sample::fist) {
            full->shape = tips[1] ? Sample::open : Sample::obscured;
            return full;
        }
        if (!tips[0] || !indexTracked) return obscured();
        if (full && full->shape == Sample::spread) {
            if (!middleTracked || !thumb.tracked || !thumb.base || !thumb.tip ||
                !thumbOpen(wrist,knuckles[0],knuckles[3],*thumb.base,*thumb.tip))
                full->shape = Sample::open;
            return full;
        }
        // The ordinary point rule permits two bent fingers. Check for a
        // parallel index and middle before accepting a single-finger ray.
        const float extended = wasPair ? 1.30f : 1.36f;
        if (tips[1] && distance(*tips[0]) > extended*distance(knuckles[0]) &&
                       distance(*tips[1]) > extended*distance(knuckles[1])) {
            if (!pairTracked) return obscured();
            const float curled = wasPair ? 1.40f : 1.33f;
            if (distance(*tips[2]) < curled*distance(knuckles[2]) &&
                distance(*tips[3]) < curled*distance(knuckles[3])) {
                if (auto aim = pairedAim(knuckles, tips, wasPair)) {
                    pairing_ = true;
                    return Sample{Sample::pair, *aim, full->grip};
                }
                // While unfolding, the middle fingertip can still point down.
                // Keep a settled point for at most eight samples (67–133 ms
                // at 120–60 Hz), with no active ray. A V sign releases it.
                const Vec across = delta(knuckles[1],knuckles[0]);
                const float spread = dot(delta(*tips[1],*tips[0]),across);
                if ((continuing || unfolding) && unfolding < 8 &&
                    spread > 0 && spread <= 1.8f*dot(across,across)) {
                    unfolding_ = unfolding+1;
                    return Sample{Sample::curling, {}, full->grip};
                }
            }
            full->shape = Sample::open;
            return full;
        }
        if (full && full->shape == Sample::point) {
            pointing_ = true;
            full->indexKnuckle = knuckles[0];
            return full;
        }

        const float base = distance(knuckles[0]);
        if (!(base >= .025f)) return obscured();
        int known = 0, bent = 0;
        for (int i=1; i<4; ++i) {
            if (!tips[i]) continue;
            const float size = distance(knuckles[i]);
            if (!(size >= .025f)) continue;
            ++known;
            bent += distance(*tips[i]) < (continuing ? 1.40f : 1.33f) * size;
        }
        if (known < 2) return obscured();
        // A small variation around the original entry thresholds should
        // not switch a pointing hand back to the runtime pinch cursor.
        if (bent < 2 || !(distance(*tips[0]) > (continuing ? 1.27f : 1.36f) * base))
            return full;

        // Aim -Z down the index, even when e.g. the little knuckle (needed
        // for roll) is missing. Keep the true wrist for remote poke travel.
        const auto tip = *tips[0], k = knuckles[0];
        const Vec d = delta(tip,k);
        const float magnitude = length(d);
        if (!(magnitude > .01f && std::isfinite(magnitude))) return obscured();
        const XrPosef grip = full ? full->grip : XrPosef{{0,0,0,1},wrist};
        pointing_ = true;
        return Sample{Sample::point, {ray(d),tip}, grip, k};
    }
};

} // namespace ptb
