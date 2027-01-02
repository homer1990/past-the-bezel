// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "panel/placement.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace {
using namespace ptb;
constexpr float radians = std::numbers::pi_v<float> / 180.f;

void check(float actual, float expected, const char* message) {
    if (!(std::abs(actual - expected) < .00001f)) throw std::runtime_error(message);
}

struct Pinch {
    Placement panel;
    Input input{};
    Hand& first = input.hands[0];
    Hand& other = input.hands[1];
    void frame() { panel.update(input, 1.f/90); }

    Pinch(Sensitivity::Key key, int percent, bool optical = true) {
        Sensitivity settings;
        settings.set(key,percent);
        panel.setSensitivity(settings);
        input.head = XrPosef{{0,0,0,1},{}};
        first.aim = panel.offset(0,0,1);
        first.palm = first.aim->position;
        first.optical = optical;
        first.grip = 0;
        frame();
        first.grip = 1;
        frame();
        if (!panel.grabbed()) throw std::runtime_error("Missed first grip");
    }

    void engage(float x, float y, Placement::Tool tool) {
        other.aim = panel.offset(x,y,1);
        other.palm = XrVector3f{.2f,0,-.5f};
        other.optical = true;
        other.grip = 0;
        frame();
        other.grip = 1;
        frame();
        frame();
        if (!panel.handle() || !panel.handle()->engaged || panel.handle()->tool != tool)
            throw std::runtime_error("Wrong second pinch tool");
        check(panel.width(),1.3f,"Pinch jumped on engagement");
        check(panel.pose().orientation.w,1,"Pinch rotated on engagement");
    }
};

void move(int percent, bool optical) {
    Pinch p(Sensitivity::pinchMove,percent,optical);
    const float gain = optical ? percent/100.f : 1;
    p.first.aim->position = {.1f,-.2f,-.45f};
    for (int i=0; i<10; ++i) p.frame();
    const auto position = p.panel.pose().position;
    check(position.x,.1f*gain,"Horizontal gain or drift");
    check(position.y,-.2f*gain,"Vertical gain");
    check(position.z,-1.5f+.05f*gain,"Depth gain");
}

void resize(int percent) {
    Pinch p(Sensitivity::pinchSize,percent);
    p.engage(.2f,0,Placement::Tool::size);
    for (float ratio : {1.25f, .8f, 1.f, 5.f, .1f}) {
        p.other.palm->x = .2f*ratio;
        p.frame();
        const float width = 1.3f*(1+(ratio-1)*percent/100.f);
        check(p.panel.width(),std::clamp(width,.45f,2.6f),"Size did not scale separation change");
    }
}

void tilt(int percent, bool pitch) {
    Pinch p(Sensitivity::pinchTilt,percent);
    if (pitch) p.engage(0,.3f,Placement::Tool::tiltX);
    else p.engage(.55f,0,Placement::Tool::tiltY);
    for (float travel : {.003f,.104f,.6f}) {
        p.other.palm->z = -.5f + travel;
        p.frame();
        const auto q = p.panel.pose().orientation;
        const float degrees = travel < .004f ? 0 : travel > .5f ? 75 : 30*percent/100.f;
        check(pitch ? q.x : -q.y,std::sin(.5f*degrees*radians),"Tilt gain or limit");
    }
}

void roll(int percent) {
    Pinch p(Sensitivity::pinchRoll,percent);
    p.engage(.56f,.31f,Placement::Tool::rotate);
    for (float degrees : {45.f, 179.f, 181.f, 270.f, 360.f, 355.f, 180.f, 90.f, 0.f}) {
        const float a = degrees*radians;
        p.other.aim->position.x = .56f*std::cos(a) - .31f*std::sin(a);
        p.other.aim->position.y = .56f*std::sin(a) + .31f*std::cos(a);
        p.frame();
        const auto q = p.panel.pose().orientation;
        check(2*q.z*q.w,std::sin(a*percent/100.f),"Roll jumped across 180 degrees");
        check(1-2*q.z*q.z,std::cos(a*percent/100.f),"Roll gain");
    }
}
} // namespace

int main() {
    for (int percent : {50,100,150,200}) {
        move(percent,true);
        move(percent,false);
        resize(percent);
        tilt(percent,false);
        tilt(percent,true);
        roll(percent);
    }
    std::cout << "PASS pinch motion, size, tilt, continuous roll and controller isolation\n";
}
