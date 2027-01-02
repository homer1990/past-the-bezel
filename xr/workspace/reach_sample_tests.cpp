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
    std::optional<XrVector3f> thumbBase, thumbTip, gripLittle;
    bool thumbTracked = true;

    void pose(float index, float others, float travel = 0) {
        wrist.z = -.4f-travel;
        thumbBase = XrVector3f{-.025f,0,wrist.z-.02f};
        thumbTip = XrVector3f{.02f,0,wrist.z-.065f};
        for (int i=0; i<4; ++i) {
            const float length = i == 0 ? index : others;
            knuckles[i] = {.02f*i,0,wrist.z-.08f};
            tips[i] = XrVector3f{.02f*i*length,0,wrist.z-.08f*length};
        }
    }

    void extend(float side) {
        pose(1.9f,1.9f);
        for (int i=0; i<4; ++i)
            tips[i]->x = knuckles[i].x = (.02f*i-.03f)*side;
        thumbBase = XrVector3f{-.025f*side,0,-.42f};
        thumbTip = XrVector3f{-.043f*side,0,-.49f};
    }

    auto sample(bool complete = true, bool indexTracked = true, bool middleTracked = true) {
        return reach.update(wrist,knuckles,tips,complete,indexTracked,middleTracked,
                            {thumbBase,thumbTip,thumbTracked},gripLittle);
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
    h.knuckles[3] = {};
    expect(!h.sample(false), "Incomplete knuckles initiated a grip");
}

void extendedHand(float side) {
    Skeleton h;
    h.extend(side);
    const auto spread = h.sample();
    expect(spread && spread->shape == Sample::spread && !spread->indexKnuckle,
           "A relaxed extended thumb did not enable a whole-hand reach");
    expect(!h.sample(false), "Partial knuckles started a reach");
    expect(h.sample(true,false)->shape == Sample::obscured, "Inferred index started a reach");
    expect(h.sample(true,true,false)->shape != Sample::spread, "Inferred middle started a reach");
    h.thumbTracked = false;
    expect(h.sample()->shape == Sample::open, "Inferred thumb started a reach");
    h.thumbTracked = true;
    for (int i=0; i<4; ++i) {
        auto lost = h;
        lost.tips[i].reset();
        const auto frame = lost.sample();
        expect(!frame || frame->shape != Sample::spread, "Missing fingertip started a reach");
    }

    h.thumbTip->x = .01f*side;
    expect(h.sample()->shape == Sample::open, "Tucked thumb started a reach");
    h.thumbTip = XrVector3f{-.04f*side,0,-.44f};
    expect(h.sample()->shape == Sample::open, "Curled thumb started a reach");
    h.thumbTip.reset();
    expect(h.sample()->shape == Sample::open, "Missing thumb started a reach");
    h.thumbTip = XrVector3f{-.075f*side,0,-.46f};
    expect(h.sample()->shape == Sample::spread, "Splayed thumb failed to restore a reach");
    h.thumbBase.reset();
    expect(h.sample()->shape == Sample::open, "Missing thumb base started a reach");

    // A sideways palm with the thumb up and the shorter fingers relaxed.
    h.extend(side);
    for (int i=0; i<4; ++i) {
        h.knuckles[i] = {0,.03f-.02f*i,-.48f};
        h.tips[i] = {.01f*side,.045f-.03f*i,-.55f+.012f*i};
    }
    h.thumbBase = XrVector3f{0,.025f,-.42f};
    h.thumbTip = XrVector3f{0,.085f,-.454f};
    expect(h.sample()->shape == Sample::spread, "Sideways palm with thumb up missed a reach");
}

void threeDigitClosure(float side) {
    Skeleton h;
    h.extend(side);
    expect(h.sample()->shape == Sample::spread, "Open hand failed to start reach");
    const auto index = h.tips[0], middle = h.tips[1];
    h.tips[0] = XrVector3f{-.028f*side,-.015f,-.46f};
    h.tips[1] = XrVector3f{-.009f*side,-.018f,-.46f};
    expect(h.sample()->shape != Sample::fist, "Extended thumb closed a grip");
    h.thumbTip = XrVector3f{-.006f*side,-.025f,-.466f};
    const auto closed = h.sample();
    expect(closed && closed->shape == Sample::fist, "Ring and little had to curl to complete a grip");
    auto missing = h;
    missing.thumbTip.reset();
    expect(missing.sample()->shape == Sample::obscured, "Missing thumb started a grip");
    missing = h;
    missing.tips[1].reset();
    expect(missing.sample()->shape != Sample::fist, "Missing middle finger started a grip");
    auto pinch = h;
    pinch.tips[0] = index;
    expect(pinch.sample()->shape != Sample::fist, "Middle pinch grabbed");
    pinch = h;
    pinch.tips[1] = middle;
    expect(pinch.sample()->shape != Sample::fist, "Index pinch grabbed");
    pinch.tips[2] = pinch.tips[3] = h.tips[1];
    expect(pinch.sample()->shape != Sample::fist, "Other curled fingers substituted for middle");

    // Outside fingers can fold first and briefly look like a pair.
    auto changing = pinch;
    changing.tips[0] = index;
    expect(changing.sample()->shape == Sample::pair, "Pair transition setup failed");
    h.reach = changing.reach;
    h.tips[2].reset();
    h.tips[3].reset();
    expect(h.sample()->shape == Sample::fist, "Hidden ring and little tips lost the grip");
    h.thumbTracked = false;
    expect(h.sample(true,false,false)->shape == Sample::fist, "Inferred curl lost the grip");
    const auto q = closed->grip.orientation;
    h.gripLittle = h.knuckles[3];
    h.knuckles[2] = h.knuckles[3] = {};
    const auto partial = h.sample(false);
    expect(partial && partial->shape == Sample::fist, "Valid little knuckle did not sustain the grip");
    const auto r = partial->grip.orientation;
    expect(near(q.x,r.x) && near(q.y,r.y) && near(q.z,r.z) && near(q.w,r.w),
           "Losing the ring knuckle changed the wrist roll");
    h.gripLittle.reset();
    expect(!h.sample(false), "Missing roll reference invented a grip");
}

void pairedFingers(float side) {
    Skeleton h;
    h.pose(2.f,.85f);
    for (int i=0; i<4; ++i) {
        h.knuckles[i].x *= side;
        h.tips[i]->x *= side;
    }
    h.tips[0]->y = -.006f;
    const auto single = h.sample();
    expect(single && single->shape == Sample::point, "Index alone failed to point");

    // Opposite small deflections and unequal lengths should aim straight.
    const auto folded = h.tips[1];
    h.tips[1] = XrVector3f{.02f*side,.0072f,-.576f};
    const auto pair = h.sample();
    expect(pair && pair->shape == Sample::pair && !pair->indexKnuckle,
           "Middle extension did not replace the ordinary point");
    const auto& aim = pair->aim;
    expect(near(aim.position.x,.01f*side) && near(aim.position.y,.0006f) &&
           near(aim.position.z,-.568f) && near(aim.orientation.w,1.f) &&
           near(aim.orientation.x,0.f) && near(aim.orientation.y,0.f),
           "Pair lost its midpoint or favored the longer finger");
    const auto a = single->grip.orientation, b = pair->grip.orientation;
    expect(near(a.x,b.x) && near(a.y,b.y) && near(a.z,b.z) && near(a.w,b.w) &&
           near(pair->grip.position.z,h.wrist.z), "Pair changed the wrist frame");
    expect(sampleLegacyPalm({{0,0,0,1},{}},h.wrist,h.knuckles,h.tips)->shape == Sample::curling,
           "A pair armed the legacy grab");

    for (int i=0; i<4; ++i) {
        auto lost = h;
        lost.tips[i].reset();
        for (int frame=0; frame<10; ++frame)
            expect(lost.sample()->shape == Sample::obscured, "Missing tip changed a swipe to a point");
        lost.tips[i] = h.tips[i];
        expect(lost.sample()->shape == Sample::pair, "Pair never recovered after tracking loss");
    }
    expect(!h.sample(false), "Partial knuckles started a swipe");
    expect(h.sample(true,false)->shape == Sample::obscured, "Inferred index swiped");
    expect(h.sample(true,true,false)->shape == Sample::obscured, "Inferred middle swiped");
    h.reach.cancel();
    expect(h.sample(true,true,false)->shape == Sample::obscured, "Inferred middle initiated a swipe");
    expect(h.sample()->shape == Sample::pair, "Reacquisition failed");
    h.tips[1] = folded;
    expect(h.sample()->shape == Sample::point, "Folding the middle did not restore the pointer");
}

void rejectPairs() {
    Skeleton h;
    h.pose(2.f,.85f);
    h.tips[1] = XrVector3f{.055f,0,-.56f};
    expect(h.sample()->shape == Sample::open, "Spread V sign initiated a gesture");
    h.tips[1] = XrVector3f{-.012f,0,-.56f};
    expect(h.sample()->shape == Sample::open, "Crossed fingers initiated a gesture");
    h.tips[1] = XrVector3f{.02f,0,-.56f};
    expect(h.sample()->shape == Sample::pair, "Parallel fingers missed");
    h.tips[1]->x = .039f;
    expect(h.sample()->shape == Sample::pair, "Small spread interrupted an active swipe");
    h.reach.cancel();
    expect(h.sample()->shape == Sample::open, "Cancel retained the loose swipe threshold");
    h.pose(2.f,2.f);
    expect(h.sample()->shape == Sample::open, "An open palm swiped");
    h.pose(.9f,2.f);
    expect(h.sample()->shape == Sample::open, "A pinch posture swiped");
    h.pose(.8f,.8f);
    expect(h.sample()->shape == Sample::fist, "Fist confused with a swipe");
}

void unfoldMiddle() {
    Skeleton h;
    PalmGrab grab;
    Placement board;
    Input input{};
    input.head = XrPosef{{0,0,0,1},{}};
    auto frame = [&] {
        auto& hand = input.hands[1];
        hand.palmSample = h.sample();
        grab.update(input,1.f/90,board,nullptr,false);
        return hand.palmSample->shape;
    };
    auto settle = [&] {
        h.pose(2.f,.85f);
        for (int i=0; i<15; ++i) frame();
        expect(grab.armed() && grab.pointer(), "Initial point did not settle");
        h.tips[1] = XrVector3f{.02f,-.064f,-.528f};
    };
    settle();
    for (int i=0; i<5; ++i) {
        expect(frame() == Sample::curling && grab.armed() && !grab.holding(),
               "Half-raised middle finger dropped or grabbed the window");
        expect(!input.hands[1].palmSample->indexKnuckle, "A transition exposed a poke");
    }
    h.tips[1] = XrVector3f{.02f,0,-.56f};
    expect(frame() == Sample::pair && grab.swiping(), "Raising middle needed a second dwell");

    settle();
    for (int i=0; i<12; ++i) frame();
    expect(!grab.pointer() && grab.owner() < 0, "Held partial gesture left a stale aim");
    settle();
    frame();
    h.reach.cancel();
    expect(frame() == Sample::open && !grab.pointer(), "Cancel retained a transition");
    settle();
    h.tips[1] = XrVector3f{.055f,0,-.56f};
    expect(frame() == Sample::open && !grab.pointer(), "V sign retained the prior target");
    h.pose(.8f,.8f);
    frame();
    expect(!grab.holding(), "Fist after a V sign inherited capture");
    settle();
    frame();
    h.pose(.8f,.8f);
    frame();
    expect(!grab.holding() && !grab.pointer(), "Aborting a swipe made a fist grab");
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
    extendedHand(-1.f);
    extendedHand(1.f);
    threeDigitClosure(-1.f);
    threeDigitClosure(1.f);
    pairedFingers(-1.f);
    pairedFingers(1.f);
    rejectPairs();
    unfoldMiddle();
    poke();
    std::cout << "PASS Reach hysteresis, paired fingers, partial skeleton, twist frame and remote poke\n";
}
