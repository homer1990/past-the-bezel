// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "orbit.hpp"
#include "reach_sample.hpp"
#include "workspace.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace ptb;
using Vec = XrVector3f;
using Sample = Hand::PalmSample;
void expect(bool pass, const char* message) {
    if (!pass) throw std::runtime_error(message);
}

struct Trial : Launcher {
    Workspace space;
    OrbitScene scene;
    ReachSample reach;
    Input input{};
    float dt;
    int side;
    Vec center{};
    const Placement& target;
    Command select(int, int) override { throw std::runtime_error("Swipe clicked a control"); }
    Trial(int hz, int hand, bool movie = false) :
        dt(1.f/hz), side(hand), target(movie ? space.media() : space.board()) {
        scene.page(0x87654321);
        space.setOrbit(&scene);
        space.setMediaShown(movie);
        input.head = XrPosef{{0,0,0,1},{}};
        space.update(input,dt,*this);
        center = target.pose().position;
    }
    void tick(float seconds = 0) {
        for (int i=0; i==0 || i*dt<seconds; ++i) {
            space.update(input,dt,*this);
            const auto p = target.pose().position;
            expect(p.x==center.x && p.y==center.y && p.z==center.z, "Swipe translated panel");
            expect(!space.poked() && !space.confirming() && !space.media().paused(), "Swipe leaked an action");
        }
    }
    void pair(float x, float y, float duration=.22f, bool upright=false, bool tracked=true) {
        // Physically distinct knuckles and tips on both hands. The two
        // extended fingers straddle the intended fingertip midpoint.
        const float spacing = side==1 ? .02f : -.02f;
        const Vec wrist{x-.5f*spacing, y-(upright ? .16f : 0.f), upright ? -.52f : -.36f};
        std::array<Vec,4> base{};
        FingerTips tips{};
        for (int j=0; j<4; ++j) {
            auto along = [&](float distance) {
                return Vec{wrist.x+j*spacing, wrist.y+(upright ? distance : 0),
                           wrist.z-(upright ? 0 : distance)};
            };
            base[j] = along(.08f);
            tips[j] = along(j < 2 ? .16f : .07f);
        }
        auto& hand = input.hands[side];
        hand = {};
        hand.palmSample = reach.update(wrist,base,tips,true,true,tracked);
        hand.trackingGap = !tracked;
        tick(duration);
    }
    void point() {
        auto aim = target.offset(-.13f,.10f,1);
        auto& hand = input.hands[side];
        hand = {};
        hand.palmSample = Sample{Sample::point,aim,aim};
        tick(.2f);
    }
};

void axes(int rate,int hand) {
    Trial t(rate,hand);
    t.pair(0,0);
    expect(t.space.swiping() && t.space.palmPointer(), "No capture on settled pair");
    auto q = [&] { return t.target.pose().orientation; };
    t.pair(.004f,.003f);
    expect(q().w==1,"Small tremor rotated panel");
    t.input.head->orientation = {0,.6f,0,.8f};
    t.pair(.07f,0);
    expect(q().y>.24f && q().y<.25f && std::abs(q().x)<.001f, "Right swipe or frozen view frame failed");
    t.pair(-.07f,0);
    expect(q().y<-.24f, "Left swipe did not reverse yaw");
    t.pair(0,.07f);
    expect(q().x<-.24f && std::abs(q().y)<.001f, "Up swipe did not tilt up");
    t.pair(0,-.07f);
    expect(q().x>.24f, "Down swipe did not tilt down");
    t.pair(0,0);
    expect(q().w==1, "Returning to the start left drift");
    t.pair(.42f,0);
    expect(q().y>.54f && q().y<.58f, "Large swipe exceeded front limit");
    const auto final = q();
    t.point();
    expect(!t.space.palmHolding() && q().y==final.y, "Release moved panel");
}

void transfer() {
    Trial t(90,1,true);
    t.point();
    expect(t.space.palmPointer() && !t.space.palmArmed() && &t.space.active()==&t.space.media(),
           "Media point missed or gave a fist ownership");
    // The pair is now pointing at the launcher. Continue on the first panel.
    t.pair(0,-.41f,0);
    expect(t.space.swiping() && t.space.mediaOnTop(), "Lost indicated panel on second finger");
    t.pair(.06f,-.41f);
    const auto before = t.target.pose().orientation;
    expect(before.y>.18f && t.space.board().pose().orientation.w==1, "Wrong panel rotated");
    t.pair(0,0,.04f,false,false);
    expect(t.space.swiping() && t.space.trackingGap(), "Brief joint loss dropped capture");
    t.pair(-.2f,0);
    expect(std::abs(t.target.pose().orientation.y-before.y)<.0001f, "Gap introduced a rotation jump");
    t.pair(0,0,.15f,false,false);
    expect(!t.space.swiping() && !t.space.palmPointer(), "Long dropout retained capture");
}

void sensitivity() {
    for (int percent : {50,100,150,200}) {
        Trial t(90,1);
        Sensitivity s;
        s.set(Sensitivity::swipeTurn,percent);
        s.set(Sensitivity::reachTilt,50);
        s.set(Sensitivity::reachRoll,200);
        t.space.setSensitivity(s);
        t.pair(0,0);
        t.pair(.007f,0);
        expect(t.target.pose().orientation.w==1, "Swipe sensitivity removed the dead zone");
        t.pair(.058f,0,.4f);
        const float expected = std::sin(.2f*percent/100);
        expect(std::abs(t.target.pose().orientation.y-expected)<.0001f, "Wrong horizontal swipe gain");
        t.pair(0,-.058f,.4f);
        expect(std::abs(t.target.pose().orientation.x-expected)<.0001f, "Wrong vertical swipe gain");
        t.pair(0,0);
        expect(t.target.pose().orientation.w==1, "Scaled swipe left drift");
    }
}

void upright() {
    Trial t(90,0);
    t.pair(.7f,0,.16f,true);
    expect(!t.space.swiping(), "A pair away from the board captured it");
    t.pair(0,0,.04f,true);
    expect(!t.space.swiping(), "Passing hand captured panel");
    t.pair(0,0,.15f,true);
    expect(t.space.swiping(), "Upright pair missed projected panel");
    t.pair(.06f,0,.2f,true);
    expect(t.target.pose().orientation.y>.18f, "Upright swipe failed");
    t.input.hands[0].palmSample->shape = Sample::fist;
    t.tick(.2f);
    expect(!t.space.palmHolding(), "Fist inherited pair capture");
}
} // namespace

int main() {
    for (int hz : {60,72,90,120}) for (int hand : {0,1}) axes(hz,hand);
    transfer();
    sensitivity();
    upright();
    std::cout << "PASS two-finger turns, tilt, handoff, depth, release and tracking recovery\n";
}
