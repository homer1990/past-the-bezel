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

    void point(float extension, float dip, float arm=0, float jitter=0, float lateral=0) {
        const float c = std::cos(yaw), s = std::sin(yaw), a = yaw + jitter;
        auto at = [&](float travel, float y) -> XrVector3f {
            return {lateral*c - travel*s, y, -.4f - travel*c - lateral*s};
        };
        const XrPosef aim{{0, std::sin(a/2), 0, std::cos(a/2)}, at(arm+extension, -.3f*dip)};
        const float ray = (distance-arm-extension)/std::cos(jitter);
        const XrVector3f contact{aim.position.x - ray*std::sin(a), aim.position.y, aim.position.z - ray*std::cos(a)};
        if (poke.update(side, aim, at(arm-.15f,-dip), contact, dt)) ++clicks;
    }
    void stroke(float start, float end, float seconds) {
        const int steps = int(std::ceil(seconds/dt));
        for (int i=1; i<=steps; ++i) {
            const float p = start + (end-start)*i/steps;
            point(.011f*p, .015f*p, 0, i%2 ? .009f : -.009f);
        }
    }
    void settle() { stroke(0,0,.16f); }
};

void repeated(int hz, int side, float range) {
    Hand h(hz, side, range);
    h.settle();
    h.stroke(0,1,.12f);
    h.stroke(1,1,.45f);
    h.stroke(1,.8f,.07f);
    h.stroke(.8f,1,.09f);
    expect(h.clicks == 1, "Held tap or small recoil repeated a press");
    for (int i=0; i<5; ++i) {
        h.stroke(1,0,.09f);
        h.stroke(0,1,.09f);
        expect(h.clicks == i+2, "Missed a repeated finger tap at a distance");
    }
}

void rejection(int hz) {
    Hand creep(hz,1), arm(hz,1), lift(hz,0), extension(hz,0), dip(hz,0), jump(hz,1),
         turn(hz,0), side(hz,0), rigid(hz,1);
    for (auto h : {&creep,&arm,&lift,&extension,&dip,&jump,&turn,&side,&rigid}) h->settle();
    creep.stroke(0,1,.8f);
    jump.point(.012f,.02f);
    jump.stroke(1,1,.14f);
    int steps = int(std::ceil(.12f*hz));
    for (int i=1; i<=steps; ++i) {
        float p = float(i)/steps;
        arm.point(0,0,.06f*p);
        lift.point(.012f*p,-.015f*p);
        extension.point(.012f*p,0);
        dip.point(0,.02f*p);
        turn.point(.012f*p,.014f*p,0,.23f*p);
        side.point(.012f*p,.014f*p,0,0,.08f*p);
        rigid.point(0,.022f*p,.026f*p);
    }
    for (auto h : {&creep,&arm,&lift,&extension,&dip,&jump,&turn,&side,&rigid})
        expect(!h->clicks, "Unexpected click from a rigid hand, isolated motion, drift or jump");

    Hand missed(hz,1), switched(hz,0);
    for (auto* h : {&missed,&switched}) {
        h->settle();
        h->stroke(0,.48f,.05f);
    }
    missed.poke.cancel();
    switched.side = 1;
    for (auto* h : {&missed,&switched}) {
        h->stroke(.48f,1,.06f);
        expect(!h->clicks, "Press continued after missing target or switching hands");
        h->settle();
        h->stroke(0,1,.12f);
        expect(h->clicks == 1, "Failed to settle after reacquisition");
    }
}
} // namespace

int main() {
    for (int hz : {30,60,72,90,120}) {
        repeated(hz, 0, .35f);
        repeated(hz, 1, 4.f);
        rejection(hz);
    }
    std::cout << "PASS finger and wrist taps, repeats, arm rejection, range and cancellation\n";
}
