// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "poke.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
void expect(bool pass, const char* message) {
    if (!pass) throw std::runtime_error(message);
}

struct Hand {
    ptb::Poke poke;
    float dt, yaw, distance, sensitivity = 1.f;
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
        if (poke.update(side, aim, at(arm-.15f,-dip), contact, dt, {}, false, {}, sensitivity)) ++clicks;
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

void sensitivity(int hz) {
    // Keep the index pointing forward while the hand tips, or bend the
    // index alone with the wrist fixed. Use the same curl gate as Reach.
    auto taps = [hz](float gain, float degrees, bool curl, bool fingerOnly=false) {
        ptb::Poke poke;
        int clicks = 0;
        const float dt = 1.f/hz;
        auto sample = [&](float t) {
            const float angle = degrees*.01745329252f*t;
            const float pitch = fingerOnly ? 0.f : angle;
            const float ray = pitch-angle;
            const XrVector3f k{0,.08f*std::sin(pitch),-.08f*std::cos(pitch)};
            const XrVector3f tip{0,k.y+.08f*std::sin(ray),k.z-.08f*std::cos(ray)};
            const XrPosef aim{{std::sin(ray/2),0,0,std::cos(ray/2)},tip};
            const XrVector3f hit{0,tip.y+std::sin(ray),tip.z-std::cos(ray)};
            if (poke.holdCurl(1,aim,{},k,dt,gain) && !poke.returning()) return;
            if (poke.update(1,aim,{},hit,dt,{},true,k,gain)) ++clicks;
        };
        const int n = int(std::ceil(.16f*hz));
        for (int i=0; i<=n; ++i) sample(curl ? 0.f : 1.f);
        if (curl) {
            for (int i=1; i<=n; ++i) sample(float(i)/n);
            sample(1);
            expect(!clicks, "Preparation clicked");
        }
        for (int i=n-1; i>=0; --i) sample(float(i)/n);
        for (int i=0; i<n; ++i) sample(0);
        return clicks;
    };
    expect(taps(2,6,false)==1 && !taps(1,6,false), "Light direct tap ignored sensitivity");
    expect(taps(1,8,false)==1 && !taps(.5f,8,false), "Firm direct tap ignored sensitivity");
    expect(taps(2,8,true)==1 && !taps(1,8,true), "Light curl ignored sensitivity");
    expect(taps(1,11,true)==1 && !taps(.5f,11,true), "Firm curl ignored sensitivity");
    expect(taps(2,13,true,true)==1 && !taps(1,13,true,true), "Finger-only curl ignored sensitivity");
    expect(!taps(2,3,false) && !taps(2,5,true) && !taps(100,3,false), "Small tremor clicked");

    Hand push(hz,0), dip(hz,1), jitter(hz,1);
    for (auto h : {&push,&dip,&jitter}) {
        h->sensitivity = 2;
        h->settle();
    }
    for (int i=0; i<hz; ++i) {
        const float t = std::min(1.f,6.f*i/hz);
        push.point(0,0,.03f*t);
        dip.point(0,.02f*t);
        const float noise = i%2 ? .001f : -.001f;
        jitter.point(noise,noise,0,noise);
    }
    expect(!push.clicks && !dip.clicks && !jitter.clicks, "Sensitive tap accepted isolated motion or noise");

    Hand light(hz,1), normal(hz,1), firm(hz,1);
    light.sensitivity = 2;
    firm.sensitivity = .5f;
    for (auto h : {&light,&normal,&firm}) {
        h->settle();
        h->stroke(0,.55f,.12f);
        h->stroke(.55f,0,.12f);
        h->stroke(0,.8f,.12f);
    }
    expect(light.clicks==2 && normal.clicks==1 && !firm.clicks, "Two-point tap sensitivity or rearm failed");
}
} // namespace

int main() {
    for (int hz : {30,60,72,90,120}) {
        repeated(hz, 0, .35f);
        repeated(hz, 1, 4.f);
        rejection(hz);
        sensitivity(hz);
    }
    std::cout << "PASS finger and wrist taps, repeats, arm rejection, range and cancellation\n";
}
