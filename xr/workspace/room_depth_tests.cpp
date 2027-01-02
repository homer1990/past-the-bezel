// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "room_depth.hpp"

#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace ptb;
constexpr XrPosef panel{{0,0,0,1},{0,0,-2}};
constexpr float infinity = std::numeric_limits<float>::infinity();
constexpr float nanValue = std::numeric_limits<float>::quiet_NaN();

void expect(bool pass, const char* message) {
    if (!pass) throw std::runtime_error(message);
}

float encode(const RoomDepth& room, float metres) {
    const float d = 1.f-room.nearZ/metres;
    return room.farZ>room.nearZ && std::isfinite(room.farZ)
        ? d*room.farZ/(room.farZ-room.nearZ) : d;
}

RoomDepth wall(float metres, float farZ = 8.f) {
    RoomDepth room{};
    room.nearZ = .1f;
    room.farZ = farZ;
    constexpr float angle = .785398163f;
    for (int eye=0; eye<2; ++eye) {
        room.views[eye] = {{{0,0,0,1},{eye ? .032f : -.032f,0,0}},
                           {-angle,angle,angle,-angle}};
    }
    room.samples.fill(encode(room,metres));
    return room;
}

void check(const RoomDepth& room, float expected, XrPosef pose=panel, XrVector3f head={}) {
    const auto hit = obstruction(room,pose,1.25f,head);
    expect(hit && hit->blocked==(expected<1) && std::abs(hit->scale-expected)<.001f,
           "Wrong obstruction or centre translation");
}

void projection() {
    for (float farZ : {8.f,0.f,-1.f,infinity}) {
        check(wall(1.4f,farZ),.64f); // 2 m -> 1.28 m
        check(wall(1.97f,farZ),1);
        check(wall(3.f,farZ),1);
        check(wall(.11f,farZ),0);
    }
    // Both eyes look along world -X from 10 cm ahead of the head. The
    // same wall is 1.3 m ahead of the cameras and 1.4 m ahead of the head.
    auto room = wall(1.3f);
    constexpr XrQuaternionf yaw{0,.70710678f,0,.70710678f};
    room.views[0].pose = {yaw,{2.9f,1,-1.968f}};
    room.views[1].pose = {yaw,{2.9f,1,-2.032f}};
    check(room,.64f,{yaw,{1,1,-2}},{3,1,-2});

    // A tilted panel extends through a wall even with a clear centre.
    // Translating the centre must account for the original edge depth.
    auto tilted = panel;
    tilted.orientation = {0,.38268343f,0,.92387953f};
    check(wall(2.06f), (2.06f-.12f-.625f*.70710678f)/2, tilted);
}

void coordinates() {
    auto room = wall(3.f);
    // The eye layers use different asymmetric frusta. Only their upper
    // outer quarters contain the wall. Row zero corresponds to angleUp.
    for (int eye=0; eye<2; ++eye) {
        auto& fov = room.views[eye].fov;
        fov.angleLeft = std::atan(eye ? -1.5f : -.5f);
        fov.angleRight = std::atan(eye ? .5f : 1.5f);
        fov.angleUp = std::atan(.65f);
        fov.angleDown = std::atan(-1.35f);
        for (int y=0; y<16; ++y)
            for (int x=0; x<32; ++x)
                room.samples[4096*eye+64*y+32*eye+x] = encode(room,1.4f);
    }
    auto above = panel;
    above.position.y = .7f;
    check(room,.64f,above);
    auto below = panel;
    below.position.y = -.7f;
    check(room,1,below);
    for (auto& view : room.views) std::swap(view.fov.angleUp,view.fov.angleDown);
    check(room,1,above);
}

void coverage() {
    for (float distance : {1.4f,3.f}) {
        auto room = wall(distance);
        // A small foreground patch must neither move a clear window
        // nor pull an obstructed one all the way up to the hand.
        for (int eye=0; eye<2; ++eye)
            for (int y=30; y<34; ++y)
                for (int x=30; x<34; ++x)
                    room.samples[4096*eye+y*64+x] = encode(room,.45f);
        check(room,distance<2 ? .64f : 1.f);
    }
    auto room = wall(1.4f);
    for (float right : {0.f,1.f,encode(room,3.f),encode(room,.5f)}) {
        std::fill(room.samples.begin()+4096,room.samples.end(),right);
        expect(!obstruction(room,panel,1.25f,{}), "Monocular or conflicting wall moved panel");
    }
    room = wall(1.4f);
    for (auto p : {XrVector3f{0,0,2},XrVector3f{2.25f,0,-2},XrVector3f{0,nanValue,-2}})
        expect(!obstruction(room,{panel.orientation,p},1.25f,{}), "Missing field of view treated as measured");
    expect(!obstruction(room,panel,.01f,{}), "Single texel counted as a wall");
}

void invalidInput() {
    auto room = wall(1.4f);
    auto unknown = [&] { return !obstruction(room,panel,1.25f,{}); };
    for (float d : {0.f,1.f,-.1f,1.1f,nanValue,infinity}) {
        room.samples.fill(d);
        expect(unknown(), "Invalid depth accepted");
    }
    room = wall(1.4f);
    for (float farZ : {room.nearZ,nanValue}) {
        room.farZ = farZ;
        expect(unknown(), "Invalid far plane accepted");
    }
    room = wall(1.4f);
    room.nearZ = 0;
    expect(unknown(), "Invalid near plane accepted");
    room = wall(1.4f);
    room.views[0].fov = {};
    expect(unknown(), "Empty FOV accepted");
    room = wall(1.4f);
    room.views[1].pose.orientation = {};
    expect(unknown(), "Missing camera orientation accepted");
    room = wall(1.4f);
    expect(!obstruction(room,panel,1.25f,{nanValue,0,0}), "Invalid head accepted");
    expect(!obstruction(room,panel,-1.f,{}), "Invalid panel width accepted");
}
} // namespace

int main() {
    projection();
    coordinates();
    coverage();
    invalidInput();
    std::cout << "PASS stereo environment depth, projection, clearance and missing coverage\n";
}
