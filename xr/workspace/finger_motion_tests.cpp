// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "orbit.hpp"
#include "reach_sample.hpp"
#include "workspace.hpp"

#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace {
using namespace ptb;
using Vec = XrVector3f;
constexpr float radians = std::numbers::pi_v<float>/180;

Vec operator+(Vec a, Vec b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
Vec segment(float length, float pitch) {
    return {0,length*std::sin(pitch),-length*std::cos(pitch)};
}

// Three fixed-length phalanges. Relative flexion is shared across the
// knuckle and the two finger joints. Straightening never stretches a bone.
Vec finger(float pitch, float curl) {
    return segment(.045f,pitch-.5f*curl) + segment(.025f,pitch-.8f*curl)
         + segment(.017f,pitch-curl);
}

enum class Motion { poke, dip, push, fist, extend, turn, gap, prepare, fingerOnly, divert };

struct Trial : Launcher {
    OrbitScene scene;
    Workspace workspace;
    ReachSample reach;
    Input input{};
    float dt, relaxed, initialPitch;
    bool follow;
    int clicks = 0;

    Command select(int x, int y) override {
        if (follow) {
            if (x != 360 || y < 22 || y > 88) throw std::runtime_error("Selection escaped Follow");
        } else if (workspace.hovered()!=1) throw std::runtime_error("Selection escaped slot 1");
        ++clicks;
        return follow ? Command::toggleFollow : Command::redraw;
    }

    Trial(int hz, float degrees, bool button=false) : dt(1.f/hz), relaxed(degrees*radians), follow(button) {
        scene.page(0x87654321);
        workspace.setOrbit(&scene);
        input.head = XrPosef{{0,0,0,1},{}};
        workspace.update(input,dt,*this);
        const auto tip = finger(0,relaxed);
        initialPitch = std::atan2(-tip.y,-tip.z);
        stroke(Motion::poke,0,0,.2f);
        if (!workspace.palmPointer() || (!follow && workspace.hovered()!=1) || clicks)
            throw std::runtime_error("Expected a quiet hover");
    }

    void frame(Motion motion, float t) {
        // Aim the relaxed index at slot 1. In a poke, the wrist stays at
        // this exact position as the palm pitches down and the index opens.
        constexpr float scale = 1.25f/1280;
        Vec wrist{(follow ? -280 : -139)*scale,(follow ? 305 : 108)*scale-.085f*std::sin(initialPitch),-.4f};
        float pitch = initialPitch*(1-t), curl = relaxed*(1-t), yaw = 0;
        switch (motion) {
        case Motion::dip: curl = relaxed; wrist.y -= .02f*t; break;
        case Motion::push: pitch = initialPitch; curl = relaxed; wrist.z -= .06f*t; break;
        case Motion::fist: curl = relaxed+(200*radians-relaxed)*t; break;
        case Motion::extend: pitch = initialPitch; break;
        case Motion::turn: yaw = 35*radians*t; break;
        case Motion::prepare:
        case Motion::fingerOnly:
        case Motion::divert:
            // From a straight point the hand lifts, but the curling index
            // sweeps the ray ~17 degrees down, well past the icon below.
            pitch = motion==Motion::fingerOnly ? 0 : 10*radians*t;
            curl = 40*radians*t;
            if (motion==Motion::divert) yaw = 35*radians*(1-t);
            break;
        case Motion::gap:
        case Motion::poke: break;
        }
        auto world = [&](Vec v) {
            return wrist+Vec{v.x*std::cos(yaw)-v.z*std::sin(yaw),v.y,
                             v.x*std::sin(yaw)+v.z*std::cos(yaw)};
        };
        std::array<Vec,4> knuckles;
        FingerTips tips{};
        for (int j=0; j<4; ++j) {
            const auto base = Vec{j*.02f,0,0}+segment(.085f,pitch);
            knuckles[j] = world(base);
            tips[j] = world(base+finger(pitch,j==0 ? curl : 200*radians));
        }
        const bool tracked = motion!=Motion::gap || t<.12f || t>.68f;
        if (!tracked) tips[0].reset();
        input.hands[1].palmSample = reach.update(wrist,knuckles,tips,true,tracked);
        workspace.update(input,dt,*this);
    }

    void stroke(Motion motion, float from=0, float to=1, float seconds=.14f) {
        const int steps = int(std::round(seconds/dt));
        for (int i=1; i<=steps; ++i) frame(motion,from+(to-from)*i/steps);
    }
};

void run(int hz, float degrees) {
    Trial trial(hz,degrees);
    trial.stroke(Motion::poke);
    if (trial.clicks!=1) throw std::runtime_error("Stationary wrist poke missed or duplicated");
    trial.stroke(Motion::poke,1,1,.3f);
    trial.stroke(Motion::poke,1,0);
    if (trial.clicks!=1) throw std::runtime_error("Hold or return repeated the click");
    trial.stroke(Motion::poke);
    if (trial.clicks!=2) throw std::runtime_error("Relaxed finger did not rearm the next poke");

    Trial crossed(hz,degrees);
    crossed.workspace.cancel();
    crossed.stroke(Motion::poke,0,0,.09f);
    crossed.stroke(Motion::poke);
    if (crossed.clicks) throw std::runtime_error("Briefly crossed target armed during a tap");

    auto rejectClick = [&](Motion motion, const char* message) {
        Trial reject(hz,degrees);
        reject.stroke(motion);
        reject.stroke(motion,1,1);
        if (reject.clicks) throw std::runtime_error(message);
    };
    rejectClick(Motion::dip, "Rigid wrist dip clicked");
    rejectClick(Motion::push, "Forward punch clicked");
    rejectClick(Motion::fist, "Closing a fist clicked");
    rejectClick(Motion::extend, "Index extension alone clicked");
    rejectClick(Motion::turn, "Sweeping across targets clicked");
    rejectClick(Motion::gap, "Stroke continued through lost index tracking");
}

void preparedPokes(int hz) {
    // The control is shorter than a sculpture. The filtered ray may
    // still be in the gutter when the index is already straight again.
    for (float seconds : {.08f,.14f,.25f}) {
        Trial button(hz,0,true);
        for (int i=1; i<=3; ++i) {
            button.stroke(Motion::prepare,0,1,seconds);
            button.stroke(Motion::prepare,1,0,seconds);
            button.stroke(Motion::prepare,0,0,.065f);
            if (button.clicks!=i || button.workspace.following()!=(i%2==1))
                throw std::runtime_error("Follow did not toggle once for each tap");
        }
    }
    for (float amplitude : {.35f,.60f,1.f}) for (float rest : {0.f,.04f,.2f}) {
        Trial trial(hz,0);
        for (int i=0; i<3; ++i) {
            trial.stroke(Motion::prepare,0,amplitude);
            trial.stroke(Motion::prepare,amplitude,amplitude,.08f);
            if (trial.clicks!=i) throw std::runtime_error("Preparation clicked before extension");
            if (trial.workspace.hovered()!=1) throw std::runtime_error("Curl lost its target");
            trial.stroke(Motion::prepare,amplitude,0);
            trial.stroke(Motion::prepare,0,0,rest);
            if (trial.clicks!=i+1) throw std::runtime_error("Curl and return missed or duplicated a poke");
        }
    }

    Trial still(hz,0);
    still.stroke(Motion::fingerOnly);
    still.stroke(Motion::fingerOnly,1,0);
    still.stroke(Motion::fingerOnly,0,0,.1f);
    if (still.clicks!=1) throw std::runtime_error("Missed finger-only flex and return");

    Trial spike(hz,0);
    spike.frame(Motion::prepare,1);
    spike.stroke(Motion::prepare,0,0,.2f);
    if (spike.clicks) throw std::runtime_error("A single bad sample caused a tap");

    Trial recoil(hz,0);
    recoil.stroke(Motion::prepare);
    recoil.stroke(Motion::prepare,1,0);
    recoil.frame(Motion::prepare,.4f);
    recoil.frame(Motion::prepare,.10f);
    recoil.frame(Motion::prepare,.26f);
    recoil.stroke(Motion::prepare,0,0,.2f);
    if (recoil.clicks!=1) throw std::runtime_error("Two isolated tracking spikes repeated a click");

    Trial lost(hz,0);
    lost.stroke(Motion::prepare);
    lost.frame(Motion::gap,.3f);
    lost.stroke(Motion::prepare,1,0);
    lost.stroke(Motion::prepare,0,0,.2f);
    if (lost.clicks) throw std::runtime_error("A tracking gap completed a pending tap");

    Trial timeout(hz,0);
    timeout.stroke(Motion::prepare);
    timeout.stroke(Motion::prepare,1,1,.95f);
    timeout.stroke(Motion::prepare,1,0);
    if (timeout.clicks || timeout.workspace.preparingTap())
        throw std::runtime_error("An expired preparation clicked");

    Trial change(hz,0);
    change.stroke(Motion::prepare);
    change.scene.page(0x87654311);
    change.stroke(Motion::prepare,1,0);
    if (change.clicks) throw std::runtime_error("Page change inherited a pending tap");

    Trial closed(hz,0);
    closed.stroke(Motion::prepare);
    closed.stroke(Motion::fist,.2f,1);
    closed.stroke(Motion::fist,1,0);
    if (closed.clicks) throw std::runtime_error("Fist triggered a tap");

    Trial diverted(hz,0);
    diverted.stroke(Motion::prepare);
    diverted.stroke(Motion::divert,1,0);
    diverted.stroke(Motion::divert,0,0,.2f);
    if (diverted.clicks) throw std::runtime_error("Turning away during extension clicked");
}
} // namespace

int main() {
    for (int hz : {60,72,90,120}) for (float degrees : {0.f,20.f,30.f}) {
        try {
            if (degrees==0) preparedPokes(hz);
            else run(hz,degrees);
        }
        catch (const std::exception& e) {
            std::cerr << hz << " Hz, " << degrees << " degrees: " << e.what() << '\n';
            return 1;
        }
    }
    std::cout << "PASS fixed-bone Reach pokes, hold, rearm and rejection at four rates\n";
}
