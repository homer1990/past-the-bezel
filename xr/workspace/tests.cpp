// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "workspace.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace ptb;

void expect(bool result, const char* message) {
    if (!result) throw std::runtime_error(message);
}

struct FakeTerminal : Launcher {
    Command next = Command::drag;
    int x{}, y{}, count{};
    Command select(int u, int v) override {
        ++count;
        x = u;
        y = v;
        return next;
    }
};

struct Fixture {
    Workspace scene;
    FakeTerminal terminal;
    Input input;
    Hand& right = input.hands[1];

    Fixture() {
        input.head = XrPosef{{0,0,0,1}, {}};
        right.grip = 0;
        frame();
    }
    void frame() { scene.update(input, 1.f / 90, terminal); }

    void aim(const Placement& target, int x, int y) {
        right.aim = target.offset(((x + .5f) / 1280 - .5f) * target.width(),
                                  (.5f - (y + .5f) / 720) * target.height(), 1);
    }
    void grip(float amount) {
        right.grip = amount;
        frame();
    }
    void press(Command command, int x, int y) {
        terminal.next = command;
        aim(scene.board(), x, y);
        const auto count = terminal.count;
        grip(0);
        grip(1);
        frame();
        frame();
        expect(terminal.count == count + 1, "A pinch must activate exactly one target");
        expect(terminal.x == x && terminal.y == y, "Wrong tile coordinate");
        grip(0);
    }
};

void focusAndCapture() {
    Fixture f;
    f.aim(f.scene.board(), 620, 55);
    f.grip(1);
    expect(!f.scene.board().grabbed(), "Opening with grip held launched a tile");
    f.grip(0);
    f.grip(1);
    expect(f.scene.board().grabbed(), "Cannot grab launcher");
    f.right.aim->position.x += .25f;
    f.frame();
    expect(std::abs(f.scene.board().pose().position.x - .25f) < .001f, "Board jumped");
    f.scene.cancel();
    f.frame();
    expect(!f.scene.board().grabbed(), "Grip survived focus loss");
    f.press(Command::toggleMedia, 240, 630);
    expect(f.scene.mediaShown(), "Media missing");
    f.aim(f.scene.media(), 600, 300);
    f.grip(0);
    f.grip(1);
    expect(f.scene.media().grabbed() && f.scene.mediaOnTop(), "Media could not take focus");
    int count = f.terminal.count;
    auto& left = f.input.hands[0];
    left.aim = f.scene.board().pose();
    left.aim->position.z += 1;
    left.grip = 0;
    f.frame();
    left.grip = 1;
    f.frame();
    expect(f.terminal.count == count, "Second hand activated an app during manipulation");
    f.grip(0);
    f.frame();
    expect(f.terminal.count == count, "A held grip switched windows");
    left = {};
    f.press(Command::toggleMedia, 240, 630);
    expect(!f.scene.mediaShown(), "Media was not hidden");
    f.press(Command::exit, 1080, 620);
    expect(f.scene.exiting(), "Exit ignored");
}

void followAndRecall() {
    Fixture f;
    f.input.head->position.x = .08f;
    f.frame();
    expect(f.scene.board().pose().position.x == 0, "Board drifted during a lean");
    f.input.head->position.x = .75f;
    for (int i = 0; i < 100; ++i) f.frame();
    expect(f.scene.board().pose().position.x > .6f, "Board failed to follow");
    f.press(Command::toggleFollow, 360, 55);
    float x = f.scene.board().pose().position.x;
    f.input.head->position.x = 0;
    for (int i = 0; i < 100; ++i) f.frame();
    expect(!f.scene.following() && f.scene.board().pose().position.x == x, "Disabled follow moved");
    f.input.hands[0].wrist = XrVector3f{-.17f, -.24f, -.38f};
    f.right.indexTip = XrVector3f{-.17f, -.21f, -.38f};
    f.frame();
    expect(f.scene.watch() && f.scene.board().pose().position.x == x, "Reacquisition recalled board");
    f.right.indexTip->x += .25f;
    f.frame();
    f.right.indexTip = f.scene.watch()->position;
    f.frame();
    expect(f.scene.board().pose().position.x == 0, "Wrist recall failed");
    f.input.head->position.x = .2f;
    f.frame();
    expect(f.scene.board().pose().position.x == 0, "Held touch recalled twice");
}
} // namespace

int main() {
    focusAndCapture();
    followAndRecall();
    std::cout << "PASS workspace capture, launch, follow, focus and wrist recall\n";
}
