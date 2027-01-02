// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "reach_sample.hpp"
#include "poke.hpp"

#include <iostream>
#include <stdexcept>

namespace {
using namespace ptb;
using Sample = Hand::PalmSample;

void expect(bool pass, const char* message) {
    if (!pass) throw std::runtime_error(message);
}
bool near(float a, float b) { return std::abs(a-b) < .00001f; }

struct Skeleton {
    ReachSample reach;
    XrVector3f wrist{0,0,-.4f};
    std::array<XrVector3f,4> knuckles{};
    FingerTips tips{};

    void pose(float index, float others, float travel = 0) {
        wrist.z = -.4f-travel;
        for (int i=0; i<4; ++i) {
            const float length = i == 0 ? index : others;
            knuckles[i] = {.02f*i,0,wrist.z-.08f};
            tips[i] = XrVector3f{.02f*i*length,0,wrist.z-.08f*length};
        }
    }

    auto sample(bool complete = true, bool indexTracked = true) {
        return reach.update(wrist,knuckles,tips,complete,indexTracked);
    }
};

void hysteresis() {
    Skeleton h;
    h.pose(1.34f,1.35f);
    expect(h.sample()->shape != Sample::point, "Ambiguous hand entered Reach");
    h.pose(1.42f,1.28f);
    expect(h.sample()->shape == Sample::point, "Straight finger missed");
    for (int i=0; i<100; ++i) {
        h.pose(i%2 ? 1.34f : 1.38f, i%3 ? 1.32f : 1.35f);
        expect(h.sample()->shape == Sample::point, "Threshold jitter dropped the point");
    }
    h.reach.cancel();
    expect(h.sample()->shape != Sample::point, "Reset kept the previous point");
    h.pose(1.6f,.8f);
    h.sample();
    h.pose(1.6f,1.6f);
    expect(h.sample()->shape == Sample::open, "Open hand retained pointing");
    h.pose(.8f,.8f);
    expect(h.sample(true,false)->shape == Sample::fist, "Inferred curl lost the full grip");
    h.tips[0].reset();
    auto obscured = h.sample(true,false);
    expect(obscured && obscured->shape == Sample::obscured && near(obscured->grip.position.z,h.wrist.z),
           "Lost tip discarded a tracked grip frame");
}

void partial() {
    Skeleton h;
    h.pose(1.8f,.85f);
    h.tips[0]->x = .03f;
    auto full = h.sample();
    expect(full && full->shape == Sample::point, "Off-axis point missed");
    expect(h.sample(true,false)->shape == Sample::obscured, "Inferred index started a point");
    for (int i=1; i<4; ++i) {
        auto partial = h;
        partial.tips[i].reset();
        partial.knuckles[i] = {};
        auto p = partial.sample(false);
        expect(p && p->shape == Sample::point &&
               near(p->aim.orientation.y,full->aim.orientation.y) &&
               near(p->aim.orientation.w,full->aim.orientation.w) &&
               near(p->aim.position.x,h.tips[0]->x) && near(p->grip.position.z,h.wrist.z),
               "Missing nonessential knuckle changed the pointing ray");
        expect(!partial.sample(false,false), "Partial skeleton aimed without tracked index");
    }
    h.tips[3].reset();
    h.tips[2].reset();
    expect(!h.sample(false), "Point accepted without two bent fingers");
    h.pose(.8f,.8f);
    h.tips[3].reset();
    expect(!h.sample(false), "Incomplete knuckles initiated a grip");
}

void poke() {
    Skeleton h;
    Poke poke;
    int clicks = 0;
    for (int frame=0; frame<25; ++frame) {
        const float travel = frame <= 10 ? 0 : .001f*(frame-10);
        h.pose(1.72f+travel/.08f,.85f);
        h.wrist.y = -1.2f*travel;
        if (frame%2) {
            h.tips[3].reset();
            h.knuckles[3] = {};
        }
        const auto p = h.sample(frame%2 == 0);
        expect(p && p->shape == Sample::point, "Losing one knuckle interrupted a poke");
        if (poke.update(1,p->aim,p->grip.position,{0,0,-2.5f},1.f/90)) ++clicks;
    }
    expect(clicks == 1, "Raw wrist and fingertip failed a single remote poke");
}
} // namespace

int main() {
    hysteresis();
    partial();
    poke();
    std::cout << "PASS Reach hysteresis, partial skeleton, retained twist frame and remote poke\n";
}
