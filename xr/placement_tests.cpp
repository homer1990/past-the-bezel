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

void atlas() {
    const auto pixels = ptb::hintAtlas();
    expect(pixels.size() == ptb::Panel::bytes, "Atlas extent");
    const auto alpha = [&](int x, int y) { return pixels[(y*ptb::Panel::width + x)*4 + 3]; };
    expect(alpha(32,224) == 0 && alpha(96,224) == 255, "Hover and grip must be distinct");
    expect(alpha(0,0) == 0 && alpha(640,48) && alpha(640,144) && !alpha(640,300), "Strip alignment");
}
} // namespace

int main() try {
    grabAndRelease();
    requireFreshGrip();
    adjustAndReset();
    atlas();
    std::cout << "Panel placement and controls passed.\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
