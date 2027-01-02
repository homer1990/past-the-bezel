// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "orbit.hpp"
#include "workspace.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace ptb;
using Sample = Hand::PalmSample;
void expect(bool pass, const char* message) {
    if (!pass) throw std::runtime_error(message);
}

struct Fixture final : Launcher {
    OrbitScene scene;
    Workspace space;
    Input input;
    float dt;
    int id, clicks = 0;
    explicit Fixture(int side=1, int hz=90) : dt(1.f/hz), id(side) {
        scene.page(0x87654321);
        space.setOrbit(&scene);
        input.head = XrPosef{{0,0,0,1}, {}};
        tick();
    }
    Command select(int, int) override { ++clicks; return Command::redraw; }
    void tick() { space.update(input, dt, *this); }
    void sample(Sample::Shape shape, float x, float y, float push=0, float yaw=0) {
        auto aim = space.board().offset(x * 1.25f/1280, y * 1.25f/1280, 1.1f-.28f*push);
        aim.orientation = {0, std::sin(yaw/2), 0, std::cos(yaw/2)};
        auto wrist = aim;
        wrist.position.z += .14f+.28f*push;
        wrist.position.y -= .35f*push;
        input.hands[id] = {};
        input.hands[id].palmSample = Sample{shape, aim, wrist};
        tick();
    }
    void gap(int frames) {
        input.hands[id] = {};
        input.hands[id].trackingGap = true;
        for (int i=0; i<frames; ++i) tick();
    }
    void settle(float x=-139, float y=108) {
        for (int i=0; i*dt<.2f; ++i) sample(Sample::point,x,y);
    }
};

void jitter(int hand, int rate) {
    Fixture f(hand,rate);
    f.settle();
    const float centre = -139*1.25f/1280;
    float peak = 0;
    for (int i=0; i<rate*2; ++i) {
        f.sample(Sample::point,-139,108,0,i%2 ? .017f : -.017f);
        expect(f.space.hovered()==1 && f.space.palmPointer(), "Noisy pointer dropped model");
        peak = std::max(peak,std::abs(f.space.palmPointer()->position.x-centre));
    }
    expect(peak < .011f && !f.clicks, "One-degree noise remained amplified");
    f.sample(Sample::point,-139,108,0,-.238f);
    expect(f.space.hovered()==2, "Deliberate turn delayed by smoothing");
    f.sample(Sample::point,-139,108);
    expect(f.space.hovered()==1, "Rapid return delayed");
    f.settle();
    const int steps = int(std::ceil(.12f*rate));
    for (int i=0; i<=steps; ++i)
        f.sample(Sample::point,-139,108,.042f*i/steps,i%2 ? .013f : -.013f);
    expect(f.clicks==1, "Aiming filter ate the physical poke");
}

void tracking() {
    Fixture f;
    f.settle();
    const auto contact = f.space.palmPointer()->position;
    f.gap(5);
    expect(f.space.hovered()==1 && f.space.palmPointer()->position.x==contact.x,
           "Short dropout flashed the label or cursor");
    f.sample(Sample::fist,-139,108);
    expect(!f.space.palmHolding() && !f.clicks,"Blind closure acquired a window");
    f.settle();
    f.sample(Sample::point,-139,108,.021f);
    f.gap(2);
    f.sample(Sample::point,-139,108,.043f);
    expect(!f.clicks, "Tracking interruption completed an old poke");
    f.settle();
    f.sample(Sample::point,-139,108,.021f);
    f.space.update(f.input,.11f,f);
    f.sample(Sample::point,-139,108,.043f);
    expect(!f.clicks, "A long display interval completed a poke");
    for (int i=0; i<24; ++i) f.sample(Sample::spread,-139,108);
    f.sample(Sample::fist,-139,108);
    f.gap(4);
    expect(f.space.palmHolding(), "One missed knuckle released a held window");
    f.sample(Sample::fist,-20,108);
    expect(std::abs(f.space.board().pose().position.x)<.0001f, "Reacquisition teleported the window");
    f.sample(Sample::fist,0,108);
    expect(f.space.board().pose().position.x>.018f, "Held movement did not resume");
    f.gap(10);
    expect(!f.space.palmHolding() && !f.space.palmPointer(), "Long dropout retained capture");
    f.sample(Sample::fist,0,108);
    expect(!f.space.palmHolding(), "Long dropout recaptured a fist");
}

void edgesAndPanels() {
    Fixture f;
    f.settle(-139+76,108);
    for (int i=0; i<40; ++i) {
        f.sample(Sample::point,-139+(i%2 ? 85 : 79),108);
        expect(f.space.hovered()==1, "Boundary chatter lost the station");
    }
    f.sample(Sample::point,0,108);
    expect(f.space.hovered()==-1, "Sticky hover captured open space");
    f.sample(Sample::point,-139+85,108);
    expect(f.space.hovered()==1, "Nearby model failed to snap");
    f.sample(Sample::point,-139+112,108);
    expect(f.space.hovered()==-1, "Snap grabbed empty space");
    f.settle();
    f.scene.page(0x87654301);
    f.sample(Sample::point,-139,108);
    expect(f.space.hovered()==-1 && !f.space.palmPointer(), "Old page kept hover");
    f.space.setMediaShown(true);
    f.tick();
    for (int i=0; i<24; ++i) f.sample(Sample::spread,0,0);
    expect(f.space.palmArmed() && &f.space.active()==&f.space.board(), "Launcher not armed");
    f.sample(Sample::spread,0,799);
    expect(&f.space.active()==&f.space.media() && f.space.palmPointer() && !f.space.palmArmed(),
           "Panel change blanked the cursor or carried old dwell");
    f.sample(Sample::fist,0,799);
    expect(!f.space.palmHolding() && !f.clicks, "Quick crossing grabbed the wrong panel");
}

void snapButtons() {
    Fixture f;
    // Follow and Align cursor have a narrow gap in between. Snapping
    // may steady a dip over the gap, never over a different button.
    f.settle(442-640,305);
    const auto ring = f.space.palmPointer();
    expect(ring && std::abs(ring->position.x+280*1.25f/1280)<.0001f,
           "Reticle failed to snap to Follow");
    for (int i=1; i<=9; ++i) f.sample(Sample::point,442-640+i,305,.004f*i);
    expect(f.clicks==1,"Wrist dip over a narrow gutter lost the tap");
    f.settle(442-640,305);
    for (int i=1; i<=10; ++i) f.sample(Sample::point,(i<5 ? 442 : 473)-640,305,.004f*i);
    expect(f.clicks==1,"New control inherited a partial tap");
}
} // namespace

int main() {
    for (int rate : {30,60,72,90,120}) for (int hand : {0,1}) jitter(hand,rate);
    tracking();
    edgesAndPanels();
    snapButtons();
    std::cout << "PASS aim stability, controlled hand loss, edge hover and panel transitions\n";
}
