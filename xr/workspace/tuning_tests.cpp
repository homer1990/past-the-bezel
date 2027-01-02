// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "arm.hpp"
#include "orbit.hpp"
#include "reach_sample.hpp"
#include "workspace.hpp"
#include <iostream>
#include <stdexcept>

namespace {
using namespace ptb;
constexpr XrPosef origin{{0,0,0,1},{}};
constexpr std::uint32_t apps = 0x87654321;
constexpr std::uint32_t tuning = 0xfffffffbu;
using Sample = Hand::PalmSample;

void check(bool good, const char* message) {
    if (!good) throw std::runtime_error(message);
}

void levels() {
    Sensitivity s;
    for (int i=0; i<Sensitivity::count; ++i) {
        const auto key = static_cast<Sensitivity::Key>(i);
        check(s.gain(key) == 1, "Non-neutral default");
        for (int n : {50, 100, 160, 200}) {
            s.set(key,n);
            check(s.gain(key) == n/100.f, "Setting lost");
        }
        for (int n : {-1, 0, 40, 67, 199, 210}) {
            s.set(key,n);
            check(s.gain(key) == 1, "Invalid setting survived");
        }
    }
}

void targets() {
    OrbitScene scene;
    scene.page(apps);
    auto hit = [&](float x, float y) {
        return scene.hit({x-640,360-y,500},{0,0,-1},0,true);
    };
    std::array<bool,100> used{};
    auto button = [&](float x, float y) {
        const auto p = hit(x+10,y);
        check(p && p->slot == -1 && p->control >= 0 && p->control < 100 &&
              !used[p->control] && p->snapPoint && p->snapPoint->x == x-640 &&
              p->snapPoint->y == 360-y, "Missing or aliased tuning target");
        used[p->control] = true;
    };
    button(1140,563);
    constexpr int rows[] = {3,4,2,4};
    for (int tab=0; tab<4; ++tab) {
        scene.page(tuning+tab);
        check(scene.changes(-1).size()==6, "App geometry behind settings");
        button(895,59);
        button(1130,59);
        for (int i=0; i<4; ++i) button(184+304*i,163);
        for (int i=0; i<rows[tab]; ++i) {
            button(736,268+116*i);
            button(1168,268+116*i);
        }
        if (tab == 0) button(640,616);
        if (tab == 2) check(!hit(736,500)->snapPoint, "Invisible row captured a tap");
        for (auto h : {hit(184,265),hit(360,55),hit(952,268)})
            check(h && h->slot==-1 && !h->snapPoint, "Old target leaked into tuning");
    }
    scene.page(apps);
    check(scene.changes(-1).size()>6 && hit(223,252)->slot==0, "Lost app after tuning");
}

struct Test : Launcher {
    Workspace space;
    OrbitScene scene;
    Input in;
    Command action = Command::redraw;
    Sensitivity settings;
    int calls = 0;
    Test() {
        scene.page(apps);
        space.setOrbit(&scene);
        in.head = origin;
        tick();
    }
    void tick(int frames = 1) {
        for (int i=0; i<frames; ++i) space.update(in,.0125f,*this);
    }
    Command select(int, int) override { ++calls; return action; }
    Sensitivity sensitivity() const override { return settings; }
    void click(float x, float y, Command cmd) {
        const auto& board = space.board();
        auto& h = in.hands[1];
        h = {};
        action = cmd;
        h.aim = board.offset((x-640)*board.width()/1280,(360-y)*board.width()/1280,1);
        h.grip = 0;
        tick();
        h.grip = 1;
        const int before = calls;
        tick(4);
        check(calls==before+1, "One held press must dispatch exactly once");
        h = {};
        tick();
    }
};

void modal() {
    for (int switches=0; switches<3; ++switches) {
        Test t;
        t.space.setMediaShown(true);
        t.tick();
        for (int i=0; i<switches; ++i) t.click(1170,55,Command::togglePalm);
        auto mode = t.space.mode();
        t.click(1140,563,Command::openTuning);
        t.scene.page(tuning+1);
        check(t.space.tuning() && t.space.modal() && !t.space.confirming() &&
              t.space.aimDisplay()==AimDisplay::tuning, "Tuning did not open");
        auto& h = t.in.hands[1];
        h.center = true;
        const auto aim = t.space.board().offset(0,0,1);
        h.palmSample = h.legacyPalm = Sample{Sample::spread,aim,aim};
        t.tick(20);
        h.palmSample->shape = h.legacyPalm->shape = Sample::fist;
        t.tick(5);
        check(t.space.tuning() && !t.space.palmHolding() && !t.space.palmArmed(),
              "Grab or recenter escaped the modal");
        t.click(640,350,Command::drag);
        check(!t.space.board().grabbed(), "Blank space dragged settings");
        t.settings.set(Sensitivity::reachMove,200);
        t.click(1168,268,Command::adjustTuning);
        t.click(1130,59,Command::closeTuning);
        t.scene.page(apps);
        check(!t.space.modal() && !t.space.exiting() && t.space.mode()==mode &&
              t.space.mediaShown(), "Done changed workspace state");
        if (switches) continue;
        t.space.setMediaShown(false);
        t.tick();
        t.click(700,646,Command::recenter);
        const auto p = t.space.board().offset(0,0,1);
        h.palmSample = Sample{Sample::spread,p,p};
        t.tick(20);
        h.palmSample->shape = Sample::fist;
        t.tick();
        h.palmSample->grip.position.x += .05f;
        t.tick(40);
        check(std::abs(t.space.board().pose().position.x-.16f)<.002f,
              "Live sensitivity was lost on recenter");
    }
}

void armGrab(int hand) {
    Test t;
    auto& h = t.in.hands[hand];
    const float sign = hand ? 1.f : -1.f;
    const XrVector3f wrist{.17f*sign,-.20f,-.5f};
    auto aim = armAim(origin,hand,wrist);
    check(aim && aim->orientation.w == 1 && aim->position.z == -.5f,
          "Arm did not point along a straight reach");
    check(!armAim(origin,hand,{.17f*sign,-.20f,0}), "Hand at shoulder started a reach");
    const auto yaw = armAim({{0,.70710678f,0,.70710678f},{}},hand,{-.5f,-.20f,-.17f*sign});
    check(yaw && std::abs(yaw->orientation.y-.70710678f)<.001f, "Arm ignored headset yaw");

    ReachSample live;
    std::array<XrVector3f,4> bases{};
    FingerTips tips{};
    for (int i=0; i<4; ++i) {
        bases[i] = {wrist.x,wrist.y+.03f-.02f*i,wrist.z-.08f};
        tips[i] = XrVector3f{wrist.x,bases[i].y,wrist.z-.15f};
    }
    ReachSample::Thumb thumb{XrVector3f{wrist.x,wrist.y+.02f,wrist.z-.02f},
                             XrVector3f{wrist.x,wrist.y+.08f,wrist.z-.06f},true};
    h.palmSample = live.update(wrist,bases,tips,true,true,true,thumb);
    check(h.palmSample && h.palmSample->shape==Sample::spread, "Sideways reach missed");
    h.palmSample->aim = *aim;
    t.tick(16);
    check(t.space.reachReady() && t.space.palmArmed() && !t.calls, "Extended arm did not arm a grab");
    for (int i=0; i<2; ++i) tips[i]->z = wrist.z-.06f;
    thumb.tip = XrVector3f{wrist.x,wrist.y,wrist.z-.05f};
    h.palmSample = live.update(wrist,bases,tips,true,true,true,thumb);
    t.tick(3);
    check(t.space.palmHolding() && !t.space.reachReady() && !t.space.swiping() && !t.calls,
          "Three-finger close failed");
}
} // namespace

int main() {
    levels();
    targets();
    modal();
    armGrab(0);
    armGrab(1);
    std::cout << "PASS sensitivity, modal, arm aim and three-finger grab\n";
}
