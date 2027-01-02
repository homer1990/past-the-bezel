// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "poke.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
void expect(bool pass, const char* message) {
    if (!pass) throw std::runtime_error(message);
}

struct Hand {
    ptb::Poke poke;
    float dt, yaw, distance;
    int side, clicks = 0;

    Hand(int hz, int hand, float range = 1.f)
        : dt(1.f/hz), yaw(hand ? .75f : -.75f), distance(range), side(hand) {}

    void point(float tip, float wrist, float lateral = 0, float jitter = 0) {
        const float c = std::cos(yaw), s = std::sin(yaw), a = yaw + jitter;
        auto at = [&](float travel) -> XrVector3f {
            return {lateral*c - travel*s, .08f, -.4f - travel*c - lateral*s};
        };
        const XrPosef aim{{0, std::sin(a/2), 0, std::cos(a/2)}, at(tip)};
        // Intersect a panel perpendicular to the original pointing direction.
        const float ray = (distance-tip)/std::cos(jitter);
        const XrVector3f contact{aim.position.x - ray*std::sin(a), .08f, aim.position.z - ray*std::cos(a)};
        if (poke.update(side, aim, at(wrist-.17f), contact, dt)) ++clicks;
    }
    void stroke(float start, float end, float seconds, float jitter = 0) {
        const int steps = int(std::ceil(seconds/dt));
        for (int i=1; i<=steps; ++i) {
            const float p = start + (end-start)*i/steps;
            point(p, p, 0, i%2 ? jitter : -jitter);
        }
    }
    void settle() { stroke(0,0,.16f); }
};

void repeated(int hz, int side, float range) {
    Hand h(hz, side, range);
    h.settle();
    h.stroke(0,.048f,.13f,.012f);
    h.stroke(.048f,.051f,.4f);
    h.stroke(.051f,.043f,.07f);
    h.stroke(.043f,.062f,.09f);
    expect(h.clicks == 1, "Overshoot, hold or small recoil repeated a press");
    for (int i=0; i<5; ++i) {
        h.stroke(.062f,.040f,.075f,.012f);
        h.stroke(.040f,.062f,.075f,.012f);
        expect(h.clicks == i+2, "Missed a short repeat at a distance");
    }
}

void rejection() {
    Hand creep(90,1);
    creep.settle();
    creep.stroke(0,.09f,2);
    expect(!creep.clicks, "Slow reach fired");

    Hand lateral(90,0), curl(90,0), bend(90,0), jump(90,1);
    for (auto* h : {&lateral,&curl,&bend,&jump}) h->settle();
    for (int i=0; i<14; ++i) {
        const float d = .003f*i;
        lateral.point(d,d,d);
        curl.point(-d,d);
        bend.point(d,0);
        jump.point(d,d,0,.18f);
    }
    expect(!lateral.clicks && !curl.clicks && !bend.clicks && !jump.clicks,
           "Sideways travel, curling, finger extension or aim jump fired");

    Hand missed(90,1), switched(90,0);
    for (auto* h : {&missed,&switched}) {
        h->settle();
        h->stroke(0,.022f,.07f);
    }
    missed.poke.cancel();
    switched.side = 1;
    for (auto* h : {&missed,&switched}) {
        h->stroke(.022f,.055f,.1f);
        expect(!h->clicks, "Press continued after missing target or switching hands");
        h->stroke(.055f,.055f,.18f);
        h->stroke(.055f,.095f,.12f);
        expect(h->clicks == 1, "Failed to settle after reacquisition");
    }
}
} // namespace

int main() {
    for (int hz : {30,60,72,90,120}) {
        repeated(hz, 0, .35f);
        repeated(hz, 1, 4.f);
    }
    rejection();
    std::cout << "PASS Reach poke, rapid repeats, range, jitter, both hands and cancellation\n";
}
