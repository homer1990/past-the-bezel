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
    expect(near(panel.cursor()->position.x, 0.65f) && panel.width() > 1.3f,
           "Other hand stole the grab or resizing slipped under the pointer");
    const auto placed = panel.pose();
    hand.grip = 0;
    hand.stick = {};
    hand.aim->position.x = 2;
    panel.update(input, step);
    expect(!panel.grabbed() && near(panel.pose().position.x, placed.position.x),
           "Release moved the panel");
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
    hand.optical = true;
    hand.rotation = front.orientation;
    panel.update(input, step);
    hand.grip = 1;
    panel.update(input, step);
    // Rotate x to y, y to z and z to x. Keep the optical ray fixed.
    hand.rotation = XrQuaternionf{0.5f, 0.5f, 0.5f, 0.5f};
    panel.update(input, step);
    const auto p = panel.pose().position;
    expect(near(p.x, 0.2f) && near(p.y, -0.09f) && near(p.z, -1.61f), "Pivot slipped");
    const auto cursor = panel.cursor();
    expect(cursor && near(cursor->position.x, 0.202f) && near(cursor->position.y, 0.11f) &&
           near(cursor->position.z, -1.5f), "Reticle left the rotated panel");

    // Re-grab from its new front with the wrist in a different pose.
    hand.grip = 0;
    hand.rotation = front.orientation;
    hand.aim = XrPosef{panel.pose().orientation, {p.x + 1, p.y, p.z}};
    panel.update(input, step);
    hand.grip = 1;
    panel.update(input, step);
    expect(panel.grabbed() && near(panel.pose().orientation.w, 0.5f) &&
           near(panel.pose().position.z, p.z), "Re-grab snapped or missed");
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
    right.palm = XrVector3f{0.2f, 0, 0};
    auto& left = input.hands[0];
    left = right;
    left.palm->x = -0.2f;
    left.aim->position.x = -1; // Only the first pinch needs to hit the panel.
    panel.update(input, step);
    right.grip = 1;
    panel.update(input, step);
    left.grip = 1;
    panel.update(input, step);
    expect(panel.optical() && panel.grabbed() && near(panel.width(), 1.3f), "Pinch jumped");
    left.palm->x = -0.4f;
    panel.update(input, step);
    expect(near(panel.width(), 1.95f), "Two-hand resize failed");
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
           alpha(640,304) && alpha(640,400) && !alpha(640,550), "Strip alignment");
}
} // namespace

int main() try {
    grabAndRelease();
    requireFreshGrip();
    adjustAndReset();
    turnPanel();
    resizeWithHands();
    toolbar();
    atlas();
    std::cout << "Panel placement and controls passed.\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
