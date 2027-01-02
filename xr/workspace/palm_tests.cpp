// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "palm.hpp"
#ifdef PTB_ORBIT
#include "orbit.hpp"
#include "workspace.hpp"
#endif

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace ptb;
using Sample = Hand::PalmSample;
constexpr XrPosef origin{{0, 0, 0, 1}, {}};
constexpr XrPosef aim{{0, 0, 0, 1}, {.15f, .05f, -.4f}};

void expect(bool result, const char* message) {
    if (!result) throw std::runtime_error(message);
}
bool near(float a, float b) { return std::abs(a-b) < .0001f; }

void shapes() {
    // The back of this raised hand faces the wearer (+Z).
    const XrPosef palm{{.707107f, 0, 0, .707107f}, {0, .04f, 0}};
    const std::array<XrVector3f, 4> base{{
        {-.03f,.085f,0}, {-.01f,.09f,0}, {.01f,.085f,0}, {.03f,.08f,0}
    }};
    std::array<XrVector3f, 4> tips{{
        {-.05f,.16f,0}, {-.02f,.18f,0}, {.02f,.17f,0}, {.05f,.14f,0}
    }};
    const auto sample = samplePalm(palm, {}, base, tips);
    expect(sample && sample->shape == Sample::spread, "Extended fingers missed");
    expect(near(sample->aim.orientation.w, 1), "Palm normal is not the forward axis");
    for (auto& tip : tips) tip.x *= .55f;
    expect(samplePalm(palm, {}, base, tips)->shape == Sample::curling, "Unspread fingers armed");
    for (int i = 0; i < 4; ++i) {
        tips[i].y = .05f;
        tips[i].z = -.025f;
        const auto shape = samplePalm(palm, {}, base, tips)->shape;
        expect(shape == (i == 3 ? Sample::fist : Sample::curling), "Partial closure misclassified");
    }
    expect(!samplePalm(palm, {}, {}, tips), "Degenerate hand accepted");
}

struct Fixture {
    Input in;
    PalmGrab grab;
    Placement board, media;

    Fixture() { in.head = origin; }
    bool frame(Sample::Shape shape, XrPosef pose = aim, int id = 1, bool front = false) {
        in.hands[id].palmSample = Sample{pose, shape};
        return grab.update(in, .025f, board, &media, front);
    }
    void arm(int id = 1, bool front = false) {
        for (int i = 0; i < 9; ++i)
            expect(frame(Sample::spread, aim, id, front), "Open aim leaked through to pinches");
        expect(grab.pointer() && !grab.holding(), "No ready pointer after dwell");
    }
};

void motion() {
    Fixture f;
    f.arm();
    f.in.hands[1].center = f.in.hands[1].pause = true;
    f.in.hands[1].grip = 1;
    expect(f.frame(Sample::curling) && !f.grab.holding(), "Partial close leaked or grabbed");
    expect(f.frame(Sample::fist) && f.grab.holding(), "Fist did not take control");
    expect(!f.grab.mediaActive(), "Grab ignored board in front");
    constexpr float s = .38268343f, c = .92387953f;
    XrPosef hand = aim;
    for (auto q : {XrQuaternionf{s,0,0,c}, XrQuaternionf{0,s,0,c}, XrQuaternionf{0,0,s,c}}) {
        hand.orientation = q;
        for (int i = 0; i < 90; ++i)
            expect(f.frame(Sample::fist, hand), "Rotation leaked input");
        const auto p = f.board.pose();
        expect(near(p.position.x, 0) && near(p.position.y, 0) && near(p.position.z, -1.5f),
               "Wrist rotation moved the centre");
        expect(near(p.orientation.x, q.x) && near(p.orientation.y, q.y) && near(p.orientation.z, q.z),
               "Wrong orientation or rotation drift");
    }
    hand.position = {.22f,.01f,-.5f};
    f.frame(Sample::fist, hand);
    const auto p = f.board.pose().position;
    expect(near(p.x,.07f) && near(p.y,-.04f) && near(p.z,-1.6f), "Translation not relative to fist");
    expect(f.frame(Sample::spread) && !f.grab.holding() && !f.grab.pointer(), "Opening failed to release");
    expect(near(f.board.pose().position.x,p.x), "Release snapped panel back");
    expect(!f.board.grabbed() && !f.board.paused(), "Pinch actions escaped capture");
}

void cancellation() {
    Fixture f;
    f.frame(Sample::fist);
    expect(!f.grab.holding(), "Pre-held fist captured");
    f.frame(Sample::spread);
    f.frame(Sample::fist);
    expect(!f.grab.holding(), "Grab without dwell");
    f.arm();
    for (int i = 0; i < 25; ++i) f.frame(Sample::curling);
    f.frame(Sample::fist);
    expect(!f.grab.holding(), "Expired dwell captured");
    f.arm();
    auto miss = aim;
    miss.position.y = f.media.stripY();
    f.frame(Sample::fist, miss);
    expect(!f.grab.holding(), "Fist captured toolbar");
    f.in.hands[1] = {};
    f.arm(0, true);
    f.frame(Sample::fist, aim, 0);
    expect(f.grab.holding() && f.grab.mediaActive(), "Left hand failed to capture front media");
    f.in.hands[0] = {};
    expect(f.grab.update(f.in,.02f,f.board,&f.media,true), "Tracking loss leaked a click");
    f.frame(Sample::fist, aim, 0);
    expect(!f.grab.holding(), "Tracking reacquisition recaptured");
    f.arm();
    f.frame(Sample::fist);
    f.in.head.reset();
    expect(f.frame(Sample::fist) && !f.grab.holding(), "Head loss did not cancel");
    f.in.head = origin;
    f.arm();
    f.frame(Sample::fist);
    f.grab.cancel();
    f.frame(Sample::fist);
    expect(!f.grab.holding(), "Focus loss retained grab");
    f.in.hands = {};
    expect(!f.grab.update(f.in,.02f,f.board,nullptr,false), "Ordinary controls blocked");
    auto& left = f.in.hands[0];
    left.aim = aim;
    left.grip = 0;
    f.board.update(f.in,.02f);
    left.grip = 1;
    f.board.update(f.in,.02f);
    expect(f.board.grabbed() && !f.frame(Sample::spread) && f.board.grabbed(),
           "Palm stole a live grab from another hand");
}

#ifdef PTB_ORBIT
void controls() {
    struct Terminal : Launcher {
        int calls{};
        Command select(int, int) override { ++calls; return Command::togglePalm; }
    } terminal;
    OrbitScene scene;
    Workspace space;
    space.setOrbit(&scene);
    Input in;
    in.head = origin;
    auto& hand = in.hands[1];
    hand.optical = true;
    auto step = [&] { space.update(in, .025f, terminal); };
    auto toggle = [&] {
        hand.aim = space.board().offset(0, .24f, 1);
        hand.grip = 0;
        step();
        hand.grip = 1;
        step();
        hand.grip = 0;
        step();
    };
    expect(!space.palmEnabled(), "Palm enabled by default");
    toggle();
    expect(space.palmEnabled(), "Pinch failed to enable palm");
    // The palm points through a gap while the pinch ray targets a button.
    hand.palmSample = Sample{aim, Sample::spread};
    for (int i = 0; i < 10; ++i) step();
    expect(space.palmPointer().has_value(), "Launcher gaps blocked palm capture");
    hand.palmSample->shape = Sample::fist;
    hand.center = true;
    hand.grip = 1;
    step();
    expect(space.palmHolding(), "Closing fist leaked a recenter");
    hand.center = false;
    hand.palmSample->aim.position.x += .1f;
    step();
    expect(near(space.board().pose().position.x, .1f), "Live workspace lost the palm");
    hand.palmSample.reset();
    step();
    step();
    expect(!space.palmHolding() && terminal.calls == 1, "Held pinch escaped after tracking loss");
    toggle();
    expect(!space.palmEnabled() && terminal.calls == 2, "Pinch failed to disable palm");
}
#endif
} // namespace

int main() {
    shapes();
    motion();
    cancellation();
#ifdef PTB_ORBIT
    controls();
#endif
    std::cout << "PASS palm shape, dwell, orientation, translation, release and cancellation\n";
}
