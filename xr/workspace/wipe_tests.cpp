// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "wipe.hpp"

#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void expect(bool pass, const char* message) {
    if (!pass) throw std::runtime_error(message);
}

struct Gesture {
    ptb::Wipe wipe;
    float dt, sensitivity = 1.f;
    int hand, closes = 0, frames = 0;
    Gesture(int hz, int side) : dt(1.f/hz), hand(side) {}

    void sample(float palm, float wrist, float knuckle, float x=0, float z=0, float roll=0) {
        const float side = hand ? 1.f : -1.f;
        const float sign = (++frames % 2) ? 1.f : -1.f;
        auto point = [&](float y) { return XrVector3f{side*.25f+x,y,-.55f+z}; };
        XrPosef aim{{0,0,sign*std::sin(.5f*roll),sign*std::cos(.5f*roll)},point(.15f-palm)};
        if (wipe.update(hand,aim,point(.10f-wrist),point(.19f-knuckle),dt,sensitivity)) ++closes;
    }

    void stroke(float start, float end, float seconds) {
        int n = int(std::ceil(seconds/dt));
        for (int i=1; i<=n; ++i) {
            const float p = start + (end-start)*i/n;
            sample(p,p,p);
        }
    }
    void settle() {
        stroke(0,0,.2f);
        expect(wipe.armed() && !closes, "Quiet palm failed to arm");
    }
};

void deliberate(int hz, int side) {
    Gesture g(hz,side);
    g.settle();
    g.stroke(0,0,1.2f);
    const int n = int(std::ceil(.4f/g.dt));
    for (int i=1; i<=n; ++i) {
        float t = float(i)/n;
        g.sample(.22f*t,.21f*t,.23f*t,.04f*t,-.025f*t,.16f*t);
        if (!g.closes) expect(g.wipe.armed(), "Downward stroke dropped its target");
        else expect(t*.22f >= .18f, "Closed before reaching the threshold");
    }
    expect(g.closes == 1 && !g.wipe.armed(), "Expected one downward close");
}

void reject(int hz) {
    Gesture moving(hz,0), lowering(hz,1), sideways(hz,0), depth(hz,1), rotated(hz,0),
            fixedWrist(hz,1), fixedKnuckle(hz,0), jump(hz,1), reversal(hz,0);
    moving.stroke(0,.25f,.35f);
    expect(!moving.closes, "Motion already underway triggered close");
    for (auto g : {&lowering,&sideways,&depth,&rotated,&fixedWrist,&fixedKnuckle,&jump,&reversal})
        g->settle();
    lowering.stroke(0,.25f,1.5f);
    jump.sample(.20f,.20f,.20f);
    jump.stroke(.20f,.20f,.25f);
    reversal.stroke(0,.13f,.13f);
    reversal.stroke(.13f,.05f,.08f);
    reversal.stroke(.05f,.22f,.17f);
    const int n = int(std::ceil(.35f/lowering.dt));
    for (int i=1; i<=n; ++i) {
        float d = .23f*i/n;
        sideways.sample(d,d,d,d);
        depth.sample(d,d,d,0,d);
        rotated.sample(d,d,d,0,0,6*d);
        fixedWrist.sample(d,0,d);
        fixedKnuckle.sample(d,d,0);
    }
    for (auto g : {&lowering,&sideways,&depth,&rotated,&fixedWrist,&fixedKnuckle,&jump,&reversal})
        expect(!g->closes, "Unintentional motion closed a panel");
}

void interrupted() {
    Gesture switched(90,1), lost(90,1), invalid(90,0), stalled(90,0);
    for (auto g : {&switched,&lost,&invalid,&stalled}) {
        g->settle();
        g->stroke(0,.12f,.18f);
    }
    switched.hand = 0;
    lost.wipe.cancel();
    invalid.sample(.12f,.12f,std::numeric_limits<float>::quiet_NaN());
    stalled.dt = .2f;
    stalled.sample(.12f,.12f,.12f);
    stalled.dt = 1.f/90;
    for (auto g : {&switched,&lost,&invalid,&stalled}) {
        g->stroke(.12f,.23f,.16f);
        expect(!g->closes, "A new gesture inherited an interrupted stroke");
        g->stroke(.23f,.23f,.2f);
        g->stroke(.23f,.45f,.34f);
        expect(g->closes == 1, "Failed to rearm after interruption");
    }
}

void sensitivity(int hz) {
    auto closes = [hz](float gain, float distance, float lag=0.f) {
        Gesture g(hz,1);
        g.sensitivity = gain;
        g.settle();
        const int n = int(std::ceil(.3f*hz));
        for (int i=1; i<=n; ++i) {
            const float t = float(i)/n;
            g.sample(distance*t,(distance-lag)*t,distance*t);
        }
        return g.closes;
    };
    expect(closes(2,.14f)==1 && !closes(1,.14f), "Short wipe ignored sensitivity");
    expect(closes(1,.21f)==1 && !closes(.5f,.21f) && closes(.5f,.27f)==1,
           "Long wipe ignored sensitivity");
    expect(!closes(2,.14f,.035f), "Sensitive wipe skipped wrist confirmation");
    expect(!closes(100,.10f) && !closes(std::numeric_limits<float>::quiet_NaN(),.14f),
           "Invalid sensitivity allowed a short wipe");
    Gesture jitter(hz,0);
    jitter.sensitivity = 2;
    jitter.settle();
    for (int i=0; i<hz; ++i) {
        const float y = i%2 ? .006f : -.006f;
        jitter.sample(y,y,y);
    }
    expect(!jitter.closes && jitter.wipe.armed(), "Palm jitter disturbed a steady hold");
}
} // namespace

int main() {
    for (int hz : {30,60,72,90,120}) {
        deliberate(hz,0);
        deliberate(hz,1);
        reject(hz);
        sensitivity(hz);
    }
    interrupted();
    std::cout << "PASS downward wipe, both hands, frame rates, rejection and reacquisition\n";
}
