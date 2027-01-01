// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "panel/hints.hpp"
#include "panel/panel.hpp"
#include "panel/placement.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
constexpr XrPosef front{{0,0,0,1},{0,0,0}};
constexpr float step = 1.f / 90;

void expect(bool success, const char* message) {
    if (!success) throw std::runtime_error(message);
}

bool near(float a, float b) { return std::abs(a - b) < 0.0001f; }

bool near(XrVector3f a, XrVector3f b) {
    return near(a.x, b.x) && near(a.y, b.y) && near(a.z, b.z);
}

ptb::Input pointing() {
    ptb::Input input;
    input.head = front;
    input.hands[1].aim = front;
    input.hands[1].grip = 0;
    return input;
}

void grabAndRelease() {
    ptb::Placement panel;
    auto input = pointing();
    auto& hand = input.hands[1];
    hand.aim->position = {0.25f, 0.12f, -0.2f};
    panel.update(input, step);
    expect(panel.cursor() && near(panel.cursor()->position.x, 0.25f), "Missed off-centre target");
    hand.grip = 1;
    panel.update(input, step);
    expect(panel.grabbed() && near(panel.pose().position.x, 0), "Panel jumped on grab");
    hand.aim->position.x += 0.4f;
    hand.grip = 0.5f;
    panel.update(input, step);
    expect(panel.grabbed() && near(panel.pose().position.x, 0.4f), "Grip lost during motion");

    input.hands[0].aim = front;
    input.hands[0].grip = 0;
    panel.update(input, step);
    input.hands[0].grip = 1;
    hand.stick = {1, 0};
    panel.update(input, step);
    expect(near(panel.pose().position, {0.4f, 0, -1.5f}) && panel.width() > 1.3f &&
           panel.cursor() && near(panel.cursor()->position, {0.4f, 0, -1.498f}),
           "Other hand stole the grab or resizing moved the centre marker");
    const auto placed = panel.pose();
    hand.grip = 0;
    hand.stick = {};
    hand.aim->position.x = 2;
    panel.update(input, step);
    expect(!panel.grabbed() && near(panel.pose().position.x, placed.position.x),
           "Release moved the panel");
}

void angledGrab() {
    ptb::Placement panel;
    auto input = pointing();
    auto& hand = input.hands[1];
    // At 1.5 m along (-0.6, 0, -0.8), this ray hits (0.1, 0.2, -1.5).
    const XrPosef aim{{0, 0.31622777f, 0, 0.9486833f}, {1, 0.2f, -0.3f}};
    hand.aim = aim;
    panel.update(input, step);
    hand.grip = 1;
    panel.update(input, step);
    expect(panel.grabbed() && near(panel.pose().position, {0, 0, -1.5f}), "Angled grab snapped");
    hand.aim->orientation = front.orientation;
    panel.update(input, step);
    expect(near(panel.pose().position, {0.9f, 0, -1.8f}), "Ray motion lost the hit distance");
    hand.aim = aim;
    panel.update(input, step);
    expect(near(panel.pose().position, {0, 0, -1.5f}), "Round trip drifted");
    hand.stick = {0, 1};
    panel.update(input, step);
    const float travel = 1.25f * step;
    expect(near(panel.pose().position, {-0.6f * travel, 0, -1.5f - 0.8f * travel}),
           "Depth did not translate the centre along the ray");
}

void requireFreshGrip() {
    auto input = pointing();
    auto& hand = input.hands[1];
    ptb::Placement panel;
    hand.grip = 1;
    panel.update(input, step);
    expect(!panel.grabbed(), "Pre-held grip grabbed on launch");
    hand.grip = 0;
    panel.update(input, step);
    hand.aim->position.x = 1;
    hand.grip = 1;
    panel.update(input, step);
    expect(!panel.cursor(), "Miss reported as a hit");
    hand.aim = front;
    panel.update(input, step);
    expect(!panel.grabbed(), "A grip pressed away from the panel grabbed later");
    for (int reason = 0; reason < 3; ++reason) {
        hand.grip = 0;
        panel.update(input, step);
        hand.grip = 1;
        panel.update(input, step);
        expect(panel.grabbed(), "Fresh grip missed");
        if (reason == 0) panel.cancelGrab();
        if (reason == 1) hand.aim.reset();
        if (reason == 2) hand.grip.reset();
        panel.update(input, step);
        hand.aim = front;
        hand.grip = 1;
        panel.update(input, step);
        expect(!panel.grabbed(), "Focus or tracking recovery stole control");
    }
    hand.aim->orientation = {0, 1, 0, 0};
    panel.update(input, step);
    expect(!panel.cursor(), "Ray behind controller counted as a hit");
}

void adjustAndReset() {
    auto input = pointing();
    ptb::Placement panel;
    auto& hand = input.hands[1];
    auto apply = [&](float x, float y) {
        hand.stick = {x, y};
        for (int i = 0; i < 500; ++i) panel.update(input, step);
    };
    apply(0.1f, 0.15f);
    expect(near(panel.width(), 1.3f) && near(panel.pose().position.z, -1.5f), "Stick drift");
    apply(-1, 0.3f);
    expect(near(panel.width(), 0.45f) && near(panel.pose().position.z, -1.5f), "Unintended depth change");
    apply(1, 0);
    apply(0, 1);
    expect(near(panel.width(), 2.6f) && near(panel.height()/panel.width(), 9.f/16) &&
           near(panel.pose().position.z, -5), "Size or depth limit");
    apply(0, -1);
    expect(near(panel.pose().position.z, -0.55f), "Near limit");

    input.hands[0].center = true;
    input.hands[0].pause = true;
    input.head = XrPosef{{0, 0.70710678f, 0, 0.70710678f}, {1, 0.4f, 0}};
    panel.update(input, step);
    const auto p = panel.pose().position;
    expect(near(p.x, -0.5f) && near(p.y, 0.4f) && near(p.z, 0) && near(panel.width(), 1.3f),
           "Recenter ignored head yaw or height");
    expect(panel.paused(), "Pause ignored");
    panel.update(pointing(), step);
    expect(panel.paused() && near(panel.pose().position.x, p.x), "Panel followed the viewer");
    hand.pause = true;
    panel.update(input, step);
    expect(!panel.paused(), "Two simultaneous presses toggled twice");
}

void turnPanel() {
    ptb::Placement panel;
    auto input = pointing();
    auto& hand = input.hands[1];
    hand.aim->position = {0.2f, 0.11f, 0};
    panel.update(input, step);
    hand.grip = 1;
    panel.update(input, step);
    // Rotate x to y, y to z and z to x. Keep the ray endpoint still.
    hand.aim = XrPosef{{0.5f, 0.5f, 0.5f, 0.5f}, {1.7f, 0.11f, -1.5f}};
    panel.update(input, step);
    expect(near(panel.pose().position, {0, 0, -1.5f}), "Controller rotation moved the centre");
    const auto cursor = panel.cursor();
    expect(cursor && near(cursor->position, {0.002f, 0, -1.5f}), "Marker left the rotated centre");

    // Move the turned panel, then re-grab off-centre with a different wrist pose.
    hand.aim->position = {2, -0.09f, -1.35f};
    panel.update(input, step);
    const auto p = panel.pose().position;
    expect(near(p, {0.3f, -0.2f, -1.35f}), "Rotated grab moved in panel axes");
    hand.grip = 0;
    hand.aim = XrPosef{{0, 0.70710678f, 0, 0.70710678f}, {p.x + 1, p.y + 0.32f, p.z - 0.14f}};
    panel.update(input, step);
    expect(panel.cursor() && near(panel.cursor()->position, {p.x + 0.002f, p.y + 0.32f, p.z - 0.14f}),
           "Release did not restore the hit marker");
    hand.grip = 1;
    panel.update(input, step);
    expect(panel.grabbed() && near(panel.pose().orientation.w, 0.5f) &&
           near(panel.pose().position, p), "Re-grab snapped or missed");
    hand.grip = 0;
    hand.aim->position = {p.x + 1, p.y + 0.31f, p.z + panel.stripY()};
    panel.update(input, step);
    hand.grip = 1;
    panel.update(input, step);
    expect(panel.paused() && !panel.grabbed(), "Rotated pause button missed");

    // Controller aim supplies the wrist rotation when there is no palm.
    panel = {};
    input = pointing();
    panel.update(input, step);
    hand.grip = 1;
    panel.update(input, step);
    hand.aim->orientation = {0.2f, 0.3f, 0.1f, std::sqrt(0.86f)};
    panel.update(input, step);
    const auto q = panel.pose().orientation;
    expect(near(q.x, 0.2f) && near(q.y, 0.3f) && near(q.z, 0.1f), "Controller axes lost");
}

void resizeWithHands() {
    ptb::Placement panel;
    auto input = pointing();
    auto& right = input.hands[1];
    right.optical = true;
    right.aim->position = {0.32f, 0.2f, -0.25f};
    right.palm = XrVector3f{0.2f, 0, 0};
    auto& left = input.hands[0];
    left = right;
    left.palm->x = -0.2f;
    left.aim->position = {-0.2f, 0, 0}; // A second pinch in the interior selects size.
    panel.update(input, step);
    right.grip = 1;
    panel.update(input, step);
    left.grip = 1;
    panel.update(input, step);
    expect(panel.optical() && panel.grabbed() && near(panel.width(), 1.3f), "Pinch jumped");
    left.palm->x = -0.4f;
    panel.update(input, step);
    expect(near(panel.width(), 1.95f) && near(panel.pose().position, {0, 0, -1.5f}),
           "Two-hand resize changed the centre or size incorrectly");
    left.aim.reset();
    panel.update(input, step);
    left.palm->x = -0.8f;
    left.aim = front;
    panel.update(input, step);
    expect(near(panel.width(), 1.95f) && panel.grabbed(), "Stale second pinch");
    right.optical = false;
    panel.update(input, step);
    expect(!panel.grabbed(), "Controller inherited an optical grab");
    right.optical = true;
    right.center = true;
    panel.update(input, step);
    expect(!panel.grabbed() && near(panel.width(), 1.3f), "Hand recenter failed");
}

using Tool = ptb::Placement::Tool;

struct Pinches {
    ptb::Placement panel;
    ptb::Input input = pointing();
    ptb::Hand& first;
    ptb::Hand& second;

    explicit Pinches(int owner, float x = 0, float y = 0)
        : first(input.hands[owner]), second(input.hands[1 - owner]) {
        first.aim = second.aim = front;
        first.aim->position = {x, y, 0};
        first.optical = second.optical = true;
        first.palm = XrVector3f{-0.2f, 0, 0};
        second.palm = XrVector3f{0.2f, 0, 0};
        first.grip = second.grip = 0;
        tick();
        first.grip = 1;
        tick();
        expect(panel.grabbed(), "First pinch failed");
    }

    void tick() { panel.update(input, step); }

    void select(float u, float v, Tool expected) {
        second.grip = 0;
        second.aim = panel.offset(u * panel.width(), v * panel.height(), 1);
        tick();
        auto h = panel.handle();
        expect(h && h->tool == expected && !h->engaged, "Wrong hover tool");
        const auto before = panel.pose();
        second.grip = 1;
        tick();
        h = panel.handle();
        expect(h && h->tool == expected && h->engaged, "Wrong pinched tool");
        expect(near(panel.pose().orientation.w, before.orientation.w) &&
               near(panel.pose().position.z, before.position.z), "Second pinch jumped");
    }
};

void cornerRotation() {
    for (int owner : {0, 1}) {
        for (float dx : {-1.f, 1.f}) for (float dy : {-1.f, 1.f}) {
            Pinches g(owner, 0.16f, -0.07f);
            g.first.aim->orientation = {0, 0, 0.6f, 0.8f};
            g.tick();
            expect(near(g.panel.pose().orientation.w, 1), "Single pinch rotated the panel");
            g.select(0.44f * dx, 0.44f * dy, Tool::rotate);
            auto& tip = g.second.aim->position;
            // Quarter turn about the centre, beyond the starting bounds.
            tip = {-tip.y, tip.x, tip.z};
            g.second.palm->z += 0.1f;
            g.tick();
            auto q = g.panel.pose().orientation;
            expect(near(q.x, 0) && near(q.y, 0) && near(q.z, 0.70710678f) &&
                   near(q.w, 0.70710678f), "Corner failed to isolate rotation");
            expect(near(g.panel.pose().position, {0, 0, -1.5f}) &&
                   near(g.panel.width(), 1.3f), "Rotating a corner translated or resized");
            g.first.aim->position.x += 0.15f;
            tip.x += 0.15f;
            g.tick();
            expect(near(g.panel.pose().position, {0.15f, 0, -1.5f}) &&
                   near(g.panel.pose().orientation.z, q.z), "Arc used the old centre after a move");
            g.second.grip = 0;
            g.tick();
            expect(g.panel.grabbed() && near(g.panel.pose().orientation.z, q.z) &&
                   near(g.panel.cursor()->position.x, 0.15f), "Rotation jumped on release");

            // A side after a roll still tilts about the panel-local Y axis.
            g.select(0.45f, 0, Tool::tiltY);
            g.second.palm->z += 0.104f;
            g.tick();
            const auto edge = g.panel.offset(0.65f, 0, 0).position;
            expect(near(edge.z, -1.5f + 0.65f*0.5f) &&
                   near(g.panel.pose().position, {0.15f, 0, -1.5f}), "Tilt lost local axes or centre");
        }
    }
}

void edgeTilt() {
    for (float sign : {-1.f, 1.f}) for (bool pitch : {true, false}) {
        Pinches g(0, 0.2f, -0.15f);
        const auto tool = pitch ? Tool::tiltX : Tool::tiltY;
        g.select(pitch ? 0 : sign*0.45f, pitch ? sign*0.45f : 0, tool);
        g.second.aim = front;
        g.first.palm->z += 0.06f;
        g.second.palm->z += 0.063f;
        g.tick();
        expect(near(g.panel.pose().orientation.w, 1), "Common motion or jitter changed tilt");
        g.second.palm->z = g.first.palm->z + 0.104f;
        for (int i = 0; i < 50; ++i) g.tick();
        auto q = g.panel.pose().orientation;
        expect(g.panel.handle() && g.panel.handle()->tool == tool &&
               near(q.x, pitch ? sign*0.258819f : 0) && near(q.y, pitch ? 0 : -sign*0.258819f) &&
               near(q.z, 0) && near(g.panel.width(), 1.3f), "Edge changed tool, angle or size");
        g.second.palm->z -= 0.208f;
        g.tick();
        expect(near(g.panel.pose().orientation.x, -q.x) && near(g.panel.pose().orientation.y, -q.y),
               "Push did not reverse pull");
        g.second.palm->z += 1;
        g.tick();
        expect(near(g.panel.pose().orientation.w, 0.79335334f) &&
               near(g.panel.pose().position, {0, 0, -1.5f}), "Tilt limit ignored the centre");
        g.second.aim.reset();
        g.tick();
        g.second.aim = front;
        g.second.palm->z = 0;
        g.tick();
        expect(!g.panel.handle() && near(g.panel.pose().orientation.w, 0.79335334f),
               "Tracking recovery resumed a held pinch");
    }
}

void crossCentre() {
    // A corner can be close to the first pinch. Only the centre is singular.
    Pinches g(1, 0.57f, 0.31f);
    g.select(0.44f, 0.44f, Tool::rotate);
    g.second.aim = front;
    g.tick();
    expect(!g.panel.handle() && g.panel.grabbed(), "Crossing the centre did not cancel roll");
    g.second.aim->position = {-0.57f, -0.31f, 0};
    g.tick();
    expect(!g.panel.handle() && near(g.panel.pose().orientation.w, 1),
           "Roll resumed without a fresh pinch");
}

void missedPinch() {
    Pinches g(1);
    for (auto point : {XrVector3f{1, 0, 0}, XrVector3f{0.52f, g.panel.stripY(), 0}}) {
        g.second.aim->position = point;
        g.second.grip = 0;
        g.tick();
        g.second.grip = 1;
        g.tick();
        g.second.aim = front;
        g.second.palm->x += 0.1f;
        g.tick();
        expect(!g.panel.handle() && !g.panel.requestedHome() && near(g.panel.width(), 1.3f),
               "Missed second pinch acted on the panel");
    }
    g.select(0.45f, 0.45f, Tool::rotate);
    g.first.grip = 0;
    g.tick();
    expect(!g.panel.grabbed() && !g.panel.handle(), "Secondary inherited the grab");
    g.first.grip = 1;
    g.tick();
    expect(g.panel.grabbed() && !g.panel.handle(), "Held pinch reactivated on a new grab");
    g.select(0.45f, 0, Tool::tiltY);
    g.panel.cancelGrab();
    g.tick();
    expect(!g.panel.grabbed() && !g.panel.handle(), "Focus loss retained a tool");
}

void toolbar() {
    ptb::Placement panel;
    auto input = pointing();
    auto& hand = input.hands[1];
    auto press = [&](float pixel) {
        hand.aim = panel.offset((pixel/1280 - 0.5f) * panel.width(), panel.stripY(), 1);
        hand.grip = 0;
        panel.update(input, step);
        hand.grip = 1;
        panel.update(input, step);
        panel.update(input, step);
        expect(!panel.grabbed(), "Button turned into a drag");
    };
    input.toolbar = false;
    press(1160);
    input.toolbar = true;
    press(1053);
    expect(!panel.requestedHome() && !panel.paused(), "Invisible button activated");
    press(940);
    expect(panel.paused(), "Pause did not latch");
    press(940);
    expect(!panel.paused(), "Resume failed");
    input.head->position.y = 0.7f;
    press(730);
    expect(near(panel.pose().position.y, 0.7f), "Center button failed");
    press(1160);
    expect(panel.requestedHome(), "Home button failed");
}

void atlas() {
    const auto pixels = ptb::hintAtlas();
    expect(pixels.size() == ptb::Panel::bytes, "Atlas extent");
    const auto alpha = [&](int x, int y) { return pixels[(y*ptb::Panel::width + x)*4 + 3]; };
    expect(alpha(32,224) == 0 && alpha(96,224) == 255, "Hover and grip must be distinct");
    expect(alpha(0,0) == 0 && alpha(640,48) && alpha(640,144) &&
           alpha(640,304) && alpha(640,400) && alpha(640,496) && !alpha(640,550), "Strip alignment");
    expect(alpha(3,555) && !alpha(144,633), "Frame hides panel");
    for (int x : {320, 560, 800, 1040}) {
        for (int y : {552, 632})
            expect(alpha(x + 36, y + 13) && alpha(x + 100, y + 36), "Missing tool ring or label");
    }
}
} // namespace

int main() try {
    grabAndRelease();
    angledGrab();
    requireFreshGrip();
    adjustAndReset();
    turnPanel();
    resizeWithHands();
    cornerRotation();
    edgeTilt();
    crossCentre();
    missedPinch();
    toolbar();
    atlas();
    std::cout << "Panel placement and controls passed.\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
