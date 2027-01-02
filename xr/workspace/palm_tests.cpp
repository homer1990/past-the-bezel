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
    const std::array<XrVector3f, 4> base{{
        {-.03f,0,-.085f}, {-.01f,0,-.09f}, {.01f,0,-.085f}, {.03f,0,-.08f}
    }};
    FingerTips tips{};
    for (int i = 0; i < 4; ++i) tips[i] = XrVector3f{base[i].x,0,-.17f};
    expect(samplePalm({}, base, tips)->shape == Sample::open, "An open hand armed Reach");
    tips[3]->z = -.05f;
    expect(samplePalm({}, base, tips)->shape == Sample::open, "One bent finger armed Reach");
    tips[2]->z = -.05f;
    const auto sample = samplePalm({}, base, tips);
    expect(sample && sample->shape == Sample::point, "Index reach missed");
    expect(near(sample->aim.orientation.w, 1) && near(sample->aim.position.x,-.03f),
           "Aim did not follow the pointing finger");
    tips[0]->z = -.11f;
    expect(samplePalm({}, base, tips)->shape == Sample::curling, "Partial closure grabbed");
    tips[0]->z = -.05f;
    tips[1].reset();
    expect(samplePalm({}, base, tips)->shape == Sample::fist, "One missing fingertip broke a fist");
    tips[0].reset();
    expect(samplePalm({}, base, tips)->shape == Sample::obscured, "Missing index initiated a grip");
    expect(!samplePalm({}, {}, tips), "Degenerate hand accepted");
}

struct Fixture {
    Input in;
    PalmGrab grab;
    Placement board, media;

    Fixture() { in.head = origin; }
    bool frame(Sample::Shape shape, XrPosef pose = aim, int id = 1, bool front = false) {
        in.hands[id].palmSample = Sample{shape, pose, pose};
        return grab.update(in, .025f, board, &media, front);
    }
    void arm(int id = 1, bool front = false) {
        for (int i = 0; i < 9; ++i)
            expect(frame(Sample::point, aim, id, front), "Reach leaked through to pinches");
        expect(grab.pointer() && grab.armed() && !grab.holding(), "No ready pointer after dwell");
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
    // A 22.5-degree wrist turn should give 45 degrees on each axis.
    constexpr float s = .19509032f, c = .98078528f;
    XrPosef hand = aim;
    for (auto q : {XrQuaternionf{s,0,0,c}, XrQuaternionf{0,s,0,c}, XrQuaternionf{0,0,s,c}}) {
        hand.orientation = q;
        for (int i = 0; i < 90; ++i)
            expect(f.frame(Sample::fist, hand), "Rotation leaked input");
        const auto p = f.board.pose();
        expect(near(p.position.x, 0) && near(p.position.y, 0) && near(p.position.z, -1.5f),
               "Wrist rotation moved the centre");
        expect(near(p.orientation.x, 2*c*q.x) && near(p.orientation.y, 2*c*q.y) &&
               near(p.orientation.z, 2*c*q.z) && near(p.orientation.w, .92387953f),
               "Wrong amplified orientation or rotation drift");
    }
    hand.position = {.22f,.01f,-.5f};
    for (int i=0; i<90; ++i) f.frame(Sample::fist, hand);
    const auto p = f.board.pose().position;
    expect(near(p.x,.112f) && near(p.y,-.064f) && near(p.z,-1.66f), "Wrong translation gain or drift");
    expect(f.frame(Sample::open) && !f.grab.holding() && !f.grab.pointer(), "Opening failed to release");
    expect(near(f.board.pose().position.x,p.x), "Release snapped panel back");
    expect(!f.board.grabbed() && !f.board.paused(), "Pinch actions escaped capture");
}

void heldStability() {
    Fixture f;
    f.arm();
    f.frame(Sample::fist);
    auto hand = aim;
    hand.position.x += .05f;
    hand.orientation = {0,0,std::sin(.2f),std::cos(.2f)};
    f.frame(Sample::fist, hand);
    // Resting jitter after a deliberate motion must not get amplified.
    for (int i=0; i<80; ++i) {
        const float side = i%2 ? 1.f : -1.f;
        auto noisy = hand;
        noisy.position.x += side*.001f;
        const float half = .2f+side*.008f;
        noisy.orientation = {0,0,side*std::sin(half),side*std::cos(half)};
        f.frame(Sample::fist, noisy);
        const auto p = f.board.pose();
        expect(std::abs(p.position.x-.08f)<.001f &&
               std::abs(p.orientation.z-std::sin(.4f))<.008f, "Held jitter amplified");
    }
    // A half-turn of the hand should bring the panel through a full turn.
    for (int i=16; i<=20; ++i) {
        const float half = i*.08726646f;
        hand.orientation = {0,0,std::sin(half),std::cos(half)};
        f.frame(Sample::fist, hand);
        const auto right = f.board.offset(1,0,0).position;
        expect(near(right.x-f.board.pose().position.x,std::cos(4*half)) &&
               near(right.y,std::sin(4*half)), "Roll wrapped at half turn");
    }
    hand = aim;
    hand.position.z += .75f;
    hand.orientation = {0,0,std::sin(.2f),std::cos(.2f)};
    f.frame(Sample::fist, hand);
    expect(near(f.board.pose().position.z,-1.5f) && near(f.board.pose().orientation.z,std::sin(.4f)),
           "Gain bypassed near limit or blocked free rotation");
    hand = aim;
    hand.position.x += .1f;
    hand.orientation = {std::sin(.5f),0,0,std::cos(.5f)};
    f.frame(Sample::fist, hand);
    expect(near(f.board.pose().position.x,.16f) && near(f.board.pose().orientation.z,std::sin(.4f)),
           "Extreme tilt hid the panel or prevented translation");
    hand.orientation = {std::sin(1.3f),0,0,std::cos(1.3f)};
    f.frame(Sample::fist, hand);
    expect(near(f.board.pose().orientation.z,std::sin(.4f)), "Tilt flipped across the hidden side");
}

void twist() {
    for (int id : {0, 1}) {
        Fixture f;
        const float side = id ? 1.f : -1.f;
        const XrVector3f wrist{side*.15f,0,-.4f};
        // Point straight at the panel, with the hand itself 37 degrees off
        // axis. The wrist stays fixed as the knuckle line turns a quarter turn.
        auto frame = [&](float angle, bool point, bool hideIndex = false) {
            std::array<XrVector3f,4> base{};
            FingerTips tips{};
            auto joint = [&](float along, float across) {
                const float x = across*std::cos(angle), y = across*std::sin(angle);
                return XrVector3f{wrist.x+.8f*x+.6f*along, y, wrist.z+.6f*x-.8f*along};
            };
            for (int i = 0; i < 4; ++i) {
                const float x = (i-1.5f)*.02f*side;
                base[i] = joint(.08f, x);
                tips[i] = joint(.05f, x);
            }
            if (point) tips[0] = XrVector3f{base[0].x, base[0].y, base[0].z-.08f};
            if (hideIndex) tips[0].reset();
            f.in.hands[id].palmSample = samplePalm(wrist,base,tips);
            return f.grab.update(f.in,.025f,f.board,nullptr,false);
        };
        for (int i=0; i<10; ++i) expect(frame(0,true), "Pointing ray missed the panel");
        expect(f.grab.armed(), "Finger did not arm");
        auto away = aim;
        away.position.x = 2;
        expect(f.frame(Sample::point, away, id) && f.grab.armed(), "Closure lost the latched target");
        expect(f.frame(Sample::curling, away, id), "Closure looked for a new target");
        expect(frame(0,false) && f.grab.holding(), "Fist lost the pointed panel");
        constexpr float rightAngle = 1.57079633f;
        for (int i=1; i<=10; ++i) {
            expect(frame(i*rightAngle/10, false, i>=5 && i<=7) && f.grab.holding(),
                   "Brief loss of index tip dropped twist");
            const auto pose = f.board.pose();
            expect(near(pose.position.x,0) && near(pose.position.y,0) && near(pose.position.z,-1.5f),
                   "Wrist roll translated the panel");
            expect(near(pose.orientation.x,0) && near(pose.orientation.y,0),
                   "Off-axis twist leaked into tilt");
            const auto right = f.board.offset(1,0,0).position;
            expect(near(right.x,std::cos(i*rightAngle/5)) && near(right.y,std::sin(i*rightAngle/5)),
                   "Incorrect knuckle roll");
        }
        expect(frame(rightAngle,true) && !f.grab.holding(), "Extending index failed to release");
    }
}

void cursorAlignment() {
    Fixture f;
    f.in.head = origin;
    for (int cycle = 0; cycle < 100; ++cycle) {
        const int id = cycle % 2;
        auto& hand = f.in.hands[id];
        const float side = id ? 1.f : -1.f;
        const float half = side * .17f;
        const XrPosef ray{{0,std::sin(half),0,std::cos(half)}, {side*.24f,0,-.4f}};
        auto step = [&] { return f.grab.update(f.in, .025f, f.board, nullptr, false); };
        for (int t = 0; t < 90; ++t) {
            hand.palmSample = Sample{Sample::point, ray, aim};
            const float x = side*.24f + .07f*std::sin(.1f*t);
            hand.palmSample->aim.position.x = x;
            expect(step() && f.grab.pointer(), "Lost oblique pointer");
            const auto cursor = f.grab.pointer()->position;
            expect(near(cursor.x-x, std::tan(2*half)*(cursor.z+.4f)) &&
                   near(cursor.z,-1.5f+.003f*std::cos(2*half)),
                   "Pointer drifted away from the latest ray or its surface");
        }
        hand.palmSample->shape = Sample::fist;
        expect(step() && f.grab.holding(), "Repeated closure lost target");
        hand = {};
        expect(step() && !f.grab.pointer(), "Old pointer survived hand loss");
    }
}

void originalPalm() {
    const std::array<XrVector3f,4> base{{
        {-.03f,.085f,0}, {-.01f,.09f,0}, {.01f,.085f,0}, {.03f,.08f,0}
    }};
    FingerTips tips{};
    for (int i = 0; i < 4; ++i) tips[i] = XrVector3f{base[i].x,.17f,0};
    constexpr float s = .70710678f;
    XrPosef palm{{s,0,0,s}, {0,0,-.4f}};
    expect(sampleLegacyPalm(palm,{},base,tips)->shape == Sample::spread,
           "Natural open hand did not arm Palm");
    for (auto& tip : tips) tip->x *= 1.6f;
    const auto spread = sampleLegacyPalm(palm,{},base,tips);
    expect(spread && spread->shape == Sample::spread && near(spread->aim.orientation.w,1),
           "Original palm normal or spread changed");

    Fixture f;
    auto& hand = f.in.hands[0];
    auto step = [&] { return f.grab.update(f.in, .025f, f.board, nullptr, false, true); };
    hand.legacyPalm = spread;
    expect(!f.grab.update(f.in,.025f,f.board,nullptr,false), "Reach consumed open palm");
    expect(step() && f.grab.pointer() && !f.grab.armed(), "Missing palm preview");
    for (int i=0; i<8; ++i) step();
    expect(f.grab.armed() && f.grab.pointer(), "Palm did not arm");
    // Close with the palm normal off-axis, then apply a 90 degree world roll.
    // The wrist stays fixed. Only the palm position should drive translation.
    const float x = std::sin(.87f), w = std::cos(.87f);
    palm.orientation = {x,0,0,w};
    for (int i=0; i<4; ++i) {
        tips[i]->y = .05f;
        tips[i]->z = -.025f;
        hand.legacyPalm = sampleLegacyPalm(palm,{},base,tips);
        expect(step() && f.grab.holding() == (i >= 2), "Palm fist threshold changed");
    }
    palm.position.x += .07f;
    palm.orientation = {s*x,s*x,s*w,s*w};
    hand.legacyPalm = sampleLegacyPalm(palm,{},base,tips);
    expect(step() && f.grab.holding(), "Palm lost a held twist");
    const auto p = f.board.pose();
    expect(near(p.position.x,.07f) && near(p.position.y,0) && near(p.position.z,-1.5f),
           "Original palm translation changed");
    expect(near(p.orientation.x,0) && near(p.orientation.y,0) &&
           near(p.orientation.z,s) && near(p.orientation.w,s), "Palm remapped the raw pose delta");
    tips[2].reset();
    hand.legacyPalm = sampleLegacyPalm(palm,{},base,tips);
    expect(hand.legacyPalm && step() && f.grab.holding(), "Palm dropped a partially hidden fist");
    hand.legacyPalm.reset();
    expect(step() && !f.grab.holding(), "Lost hand retained a grab");
    hand.legacyPalm = Sample{Sample::fist, aim, aim};
    expect(!step() && !f.grab.holding(), "Pre-held fist recaptured Palm");
}

void overlaps() {
    Fixture f;
    f.arm();
    f.frame(Sample::fist);
    auto farther = aim;
    farther.position.z -= .2f;
    f.frame(Sample::fist, farther);
    f.frame(Sample::open);
    f.arm();
    expect(f.grab.mediaActive(), "More distant board intercepted nearer media");
    f.frame(Sample::fist);
    farther.position.z -= .2f;
    f.frame(Sample::fist, farther);
    f.frame(Sample::open);
    f.arm(1, true);
    expect(!f.grab.mediaActive(), "More distant media intercepted nearer board");
}

void cancellation() {
    Fixture f;
    f.frame(Sample::fist);
    expect(!f.grab.holding(), "Pre-held fist captured");
    f.frame(Sample::point);
    expect(f.grab.pointer() && !f.grab.armed(), "Missing immediate aim feedback");
    f.frame(Sample::fist);
    expect(!f.grab.holding(), "Grab without dwell");
    f.arm();
    for (int i = 0; i < 35; ++i) f.frame(Sample::curling);
    f.frame(Sample::fist);
    expect(!f.grab.holding(), "Expired dwell captured");
    f.arm();
    auto miss = aim;
    miss.position.y = f.media.stripY();
    for (int i=0;i<12;++i) f.frame(Sample::point, miss);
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
    for (int i=0;i<14;++i) f.frame(Sample::obscured);
    expect(!f.grab.holding(), "Lost fingers sustained a grip indefinitely");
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
    expect(f.board.grabbed() && !f.frame(Sample::point) && f.board.grabbed(),
           "Palm stole a live grab from another hand");
}

#ifdef PTB_ORBIT
void handPreference() {
    Placement panel;
    Input in;
    in.head = origin;
    for (int i=0; i<2; ++i) {
        auto& hand = in.hands[i];
        hand.optical = true;
        hand.aim = panel.offset(i ? .2f : -.2f, 0, 1);
        hand.grip = 0;
    }
    auto step = [&](int expected) {
        panel.update(in, .025f);
        const auto cursor = panel.cursor();
        if (expected < 0) expect(!cursor, "Blank frame retained a cursor");
        else expect(cursor && near(cursor->position.x, expected ? .2f : -.2f),
                    "A temporary miss changed the preferred hand");
    };
    step(1);
    for (int id : {0, 1, 0, 1}) {
        auto& hand = in.hands[id];
        hand.grip = 1;
        panel.update(in, .025f);
        expect(panel.grabbed(), "Other hand could not take control");
        hand.grip = 0;
        step(id);
        const auto both = in.hands;
        hand.aim->position.x = 2;
        step(1-id);
        in.hands = both;
        step(id);
        hand = {};
        step(1-id);
        in.hands = both;
        step(id);
        in.hands = {};
        step(-1);
        in.hands = both;
        step(id);
    }
}

void palmButtonHandoff() {
    struct Terminal : Launcher {
        int calls{}, x{};
        Command select(int u, int) override {
            x = u;
            return ++calls == 1 ? Command::togglePalm : Command::redraw;
        }
    } terminal;
    OrbitScene scene;
    Workspace space;
    space.setOrbit(&scene);
    Input in;
    in.head = origin;
    auto step = [&] { space.update(in, .025f, terminal); };
    auto button = [&](int id) {
        const int before = terminal.calls;
        step();
        in.hands[id].grip = 1;
        step();
        in.hands[id].grip = 0;
        step();
        expect(terminal.calls == before+1 && (terminal.x > 640) == (id == 1),
               "Button press went to the wrong hand");
    };
    for (int i=0; i<2; ++i) {
        auto& hand = in.hands[i];
        hand.optical = hand.buttonPinch = true;
        hand.aim = space.board().offset(i ? .2f : -.2f, .24f, 1);
        hand.grip = 0;
    }
    button(1);
    expect(space.mode() == GrabMode::palm, "Could not enter Palm");
    auto& left = in.hands[0];
    auto& right = in.hands[1];
    left.legacyPalm = Sample{Sample::spread, *left.aim, *left.aim};
    for (int i=0; i<10; ++i) step();
    left.legacyPalm->shape = Sample::fist;
    step();
    expect(space.palmHolding(), "Left palm could not take control");
    left.legacyPalm->shape = Sample::spread;
    step();
    expect(!space.palmHolding(), "Palm did not release");
    right.legacyPalm = Sample{Sample::spread, *right.aim, *right.aim};
    step();
    expect(space.palmPointer() && space.palmPointer()->position.x < 0,
           "Both palms visible after a left grip preferred the right");
    const auto sample = left.legacyPalm;
    left.legacyPalm.reset();
    step();
    step();
    expect(space.palmPointer() && space.palmPointer()->position.x > 0, "Missing palm fallback");
    left.legacyPalm = sample;
    step();
    expect(space.palmPointer() && space.palmPointer()->position.x < 0 && !space.palmArmed(),
           "Returning hand lost its cursor or inherited dwell");
    left.legacyPalm.reset();
    right.legacyPalm.reset();
    step();
    step();
    expect(space.board().cursor() && space.board().cursor()->position.x < 0,
           "Palm preference did not carry over to button aiming");
    button(0);
    button(1);
    space.setMediaShown(true);
    step();
    left.aim = space.board().offset(-.2f,.24f,1);
    right.aim = space.media().offset(.2f,0,1);
    step();
    expect(&space.active() == &space.media(), "Idle hand on launcher stole the media cursor");
    button(0);
    step();
    expect(&space.active() == &space.board(), "Launcher press did not restore its cursor");
}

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
        hand.buttonPinch = true;
        hand.aim = space.board().offset(0, .24f, 1);
        hand.grip = 0;
        step();
        hand.grip = 1;
        step();
        hand.grip = 0;
        step();
    };
    expect(space.mode() == GrabMode::reach && !space.following(), "Reach should start in isolation");
    hand.aim = space.board().offset(0,.24f,1);
    // Bad aim and a missed dwell: the index pinch leads the other fingers.
    // Neither an immediate click nor a delayed click may escape the curl.
    hand.grip = 0;
    hand.buttonPinch = true;
    step();
    hand.grip = 1;
    step();
    expect(!terminal.calls, "Click fired before release");
    hand.buttonPinch = false;
    hand.center = true;
    hand.palmSample = Sample{Sample::fist, aim, aim};
    in.head->position.x = .27f;
    step();
    hand.center = false;
    hand.grip = 0;
    hand.buttonPinch = true;
    hand.palmSample.reset();
    step();
    expect(!terminal.calls && !space.board().grabbed() && near(space.board().pose().position.x,0),
           "Unarmed fist clicked, dragged or recentered");
    in.head = origin;
    hand.palmSample = Sample{Sample::point, aim, aim};
    step();
    hand.buttonPinch = false;
    hand.grip = 1;
    hand.palmSample->shape = Sample::fist;
    step();
    expect(!space.palmHolding() && !terminal.calls, "Closing too early became a click");
    hand.grip = 0;
    // The index points through a gap while the pinch ray targets a button.
    hand.palmSample = Sample{Sample::point, aim, aim};
    for (int i = 0; i < 10; ++i) step();
    expect(space.palmPointer().has_value(), "Launcher gaps blocked palm capture");
    hand.palmSample->shape = Sample::fist;
    hand.center = true;
    hand.grip = 1;
    step();
    expect(space.palmHolding(), "Closing fist leaked a recenter");
    hand.center = false;
    hand.palmSample->grip.position.x += .1f;
    step();
    expect(near(space.board().pose().position.x, .16f), "Live workspace lost the fist gain");
    hand.palmSample.reset();
    step();
    step();
    expect(!space.palmHolding() && terminal.calls == 0, "Held pinch escaped after tracking loss");
    toggle();
    expect(space.mode() == GrabMode::palm && terminal.calls == 1, "Cannot switch to palm");
    // A palm-normal ray may leave the panel while the fist closes.
    hand.buttonPinch = false;
    hand.legacyPalm = Sample{Sample::spread, aim, aim};
    for (int i=0; i<10; ++i) step();
    hand.legacyPalm->shape = Sample::fist;
    hand.legacyPalm->aim.position.y += 1;
    hand.grip = 1;
    step();
    expect(space.palmHolding() && terminal.calls == 1, "Palm closure lost target or clicked");
    hand.legacyPalm.reset();
    step();
    toggle();
    expect(space.mode() == GrabMode::pinch && terminal.calls == 2, "Cannot return to pinch");
}
#endif
} // namespace

int main() {
    shapes();
    motion();
    heldStability();
    twist();
    originalPalm();
    cursorAlignment();
    overlaps();
    cancellation();
#ifdef PTB_ORBIT
    handPreference();
    palmButtonHandoff();
    controls();
#endif
    std::cout << "PASS reach, dwell, off-axis twist, tilt, overlap, translation, release and cancellation\n";
}
