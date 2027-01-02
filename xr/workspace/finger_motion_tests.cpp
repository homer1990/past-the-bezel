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

enum class Motion { poke, dip, push, fist, extend, turn, gap };

struct Trial : Launcher {
    OrbitScene scene;
    Workspace workspace;
    ReachSample reach;
    Input input{};
    float dt, relaxed, initialPitch;
    int clicks = 0;

    Command select(int, int) override {
        if (workspace.hovered()!=1) throw std::runtime_error("Selection escaped slot 1");
        ++clicks;
        return Command::redraw;
    }

    Trial(int hz, float degrees) : dt(1.f/hz), relaxed(degrees*radians) {
        scene.page(0x87654321);
        workspace.setOrbit(&scene);
        input.head = XrPosef{{0,0,0,1},{}};
        workspace.update(input,dt,*this);
        const auto tip = finger(0,relaxed);
        initialPitch = std::atan2(-tip.y,-tip.z);
        stroke(Motion::poke,0,0,.2f);
        if (workspace.hovered()!=1 || clicks) throw std::runtime_error("Expected a quiet hover on slot 1");
    }

    void frame(Motion motion, float t) {
        // Aim the relaxed index at slot 1. In a poke, the wrist stays at
        // this exact position as the palm pitches down and the index opens.
        constexpr float scale = 1.25f/1280;
        Vec wrist{-139*scale,108*scale-.085f*std::sin(initialPitch),-.4f};
        float pitch = initialPitch*(1-t), curl = relaxed*(1-t), yaw = 0;
        switch (motion) {
        case Motion::dip: curl = relaxed; wrist.y -= .02f*t; break;
        case Motion::push: pitch = initialPitch; curl = relaxed; wrist.z -= .06f*t; break;
        case Motion::fist: curl = relaxed+(200*radians-relaxed)*t; break;
        case Motion::extend: pitch = initialPitch; break;
        case Motion::turn: yaw = 35*radians*t; break;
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
} // namespace

int main() {
    for (int hz : {60,72,90,120}) for (float degrees : {20.f,30.f}) {
        try { run(hz,degrees); }
        catch (const std::exception& e) {
            std::cerr << hz << " Hz, " << degrees << " degrees: " << e.what() << '\n';
            return 1;
        }
    }
    std::cout << "PASS fixed-bone Reach pokes, hold, rearm and rejection at four rates\n";
}
