// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "alignment.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace ptb;
using Sample = Hand::PalmSample;
constexpr XrPosef straight{{0,0,0,1}, {}};
constexpr XrVector3f target{0,0,-1.5f};

void check(bool ok) {
    if (!ok) throw std::runtime_error("Aim calibration failed");
}
Input biased() {
    Input in;
    in.head = straight;
    const XrPosef left{{0,std::sin(.045f),0,std::cos(.045f)}, {0,0,-.5f}};
    for (auto& h : in.hands) {
        h.optical = true;
        h.aim = left;
        h.palmSample = Sample{Sample::point, left, straight};
        h.legacyPalm = Sample{Sample::spread, left, straight};
    }
    return in;
}
} // namespace

int main() {
    for (int hand : {0, 1}) for (auto source : {AimAlignment::cursor, AimAlignment::finger, AimAlignment::palm}) {
        AimAlignment alignment;
        // Repeated calibration of a 5 degree left bias must never accumulate.
        for (int pass=0; pass<10; ++pass) {
            alignment.start(hand,source);
            for (int i=0; i<165; ++i) {
                auto in = biased();
                if (i==50) in.hands[hand] = {};
                alignment.update(in,.0125f,target);
                if (i==110) check(alignment.display()!=AimDisplay::aligned);
            }
            check(alignment.display()==AimDisplay::aligned);
            auto in = biased();
            check(!alignment.update(in,.0125f,target));
            auto& h = in.hands[hand];
            auto centered = [](XrPosef p) { return std::abs(p.orientation.y)<.00001f; };
            check(centered(*h.aim)==(source==AimAlignment::cursor));
            check(centered(h.palmSample->aim)==(source==AimAlignment::finger));
            check(centered(h.legacyPalm->aim)==(source==AimAlignment::palm));
            check(centered(h.palmSample->grip) && centered(h.legacyPalm->grip));
            const auto& other = in.hands[1-hand];
            check(!centered(*other.aim) && !centered(other.palmSample->aim) && !centered(other.legacyPalm->aim));
        }
        alignment.start(hand,source);
        for (int i=0; i<170; ++i) {
            auto in = biased();
            alignment.update(in,.05f,{1.f,0,-1.f});
        }
        check(alignment.display()==AimDisplay::expired);
        auto in = biased();
        alignment.update(in,.01f,target);
        auto& h = in.hands[hand];
        check(std::abs((source==AimAlignment::cursor ? *h.aim :
               source==AimAlignment::finger ? h.palmSample->aim : h.legacyPalm->aim).orientation.y)<.00001f);
    }
    std::cout << "PASS left bias, interrupted hold, independent hands and rays, repeat and timeout\n";
}
