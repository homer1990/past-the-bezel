// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "orbit.hpp"
#include "room_depth.hpp"
#include "workspace.hpp"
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
    RoomDepth depth{};
    int clicks = 0;
    explicit Fixture(bool media = false) {
        scene.page(0x87654321);
        space.setOrbit(&scene);
        input.head = XrPosef{{0,0,0,1},{}};
        space.setMediaShown(media);
        tick();
        depth.nearZ = .1f;
        for (auto& view : depth.views) view = {*input.head, {-.785f,.785f,.785f,-.785f}};
    }
    Command select(int, int) override { ++clicks; return Command::redraw; }
    void tick() { space.update(input,.0125f,*this); }
    void observe(float wall, int frames = 15) {
        if (wall) depth.samples.fill(1-.1f/wall);
        for (int i=0; i<frames; ++i) space.observeRoom(wall ? &depth : nullptr,.0125f);
    }
    void aim(const Placement& p, float u, float v, Sample::Shape shape, float tap = 0) {
        auto aim = p.offset(p.width()*u,p.height()*v,1.f-tap);
        auto wrist = p.offset(p.width()*u,p.height()*v-tap,1.15f);
        input.hands[1].palmSample = Sample{shape,aim,wrist};
        tick();
    }
};

void placement() {
    Fixture f(true);
    f.observe(1.1f,3);
    expect(f.space.board().pose().position.z == -1.5f,"One noisy reading moved the board");
    f.observe(1.1f);
    auto a = f.space.board().pose().position, b = f.space.media().pose().position;
    expect(std::abs(a.z+.98f)<.001f && std::abs(b.z+.98f)<.001f &&
           b.y-a.y>.77f && !f.space.boardOutline() && !f.space.mediaOutline(),
           "Windows failed to clear wall while keeping their rows");
    f.observe(.7f);
    expect(f.space.boardOutline() && f.space.mediaOutline() &&
           a.z==f.space.board().pose().position.z,"Placed windows chased an obstruction");
    f.observe(0,5);
    expect(f.space.mediaOutline(),"Transient missing data blinked the outlines");
    f.observe(0,28);
    expect(!f.space.boardOutline() && !f.space.mediaOutline(),"Lost depth left inaccessible windows");
    Fixture near;
    near.observe(.4f);
    expect(near.space.boardOutline() && near.space.board().pose().position.z == -1.5f,
           "Insufficient clearance pulled board into the viewer");
    near.observe(3);
    expect(!near.space.boardOutline(),"A clear window stayed hidden");
}

void rescue(bool movie) {
    Fixture f(movie);
    const auto& p = movie ? f.space.media() : f.space.board();
    auto outlined = [&] { return movie ? f.space.mediaOutline() : f.space.boardOutline(); };
    f.observe(3);
    f.observe(1.25f);
    expect(outlined(),"Missing rescue frame");
    for (int i=0; i<15; ++i) f.aim(p,0,0,Sample::point);
    expect(!f.space.palmPointer() && f.space.hovered()<0, "Empty centre stole an interaction");
    for (int i=0; i<24; ++i) f.aim(p,-.47f,.4f,Sample::point,std::max(0,i-15)*.0015f);
    expect(f.clicks==0 && !f.space.poked() && !p.paused() && !f.space.palmArmed(),
           "Hidden controls answered a tap or a point armed a grab");
    for (int i=0; i<20; ++i) f.aim(p,-.47f,.4f,Sample::spread);
    expect(f.space.palmArmed(),"Open-hand reach did not arm a rescue");
    f.aim(p,-.47f,.4f,Sample::fist);
    expect(!outlined() && f.space.palmHolding() && &f.space.active()==&p &&
           std::abs(p.pose().position.z+1.13f)<.001f, "Fist did not retrieve the outlined window");
    f.input.hands[1].palmSample->grip.position.x += .07f;
    f.tick();
    expect(p.pose().position.x>.069f,"Retrieved panel detached from the fist");
}

void hiddenButtons() {
    Fixture f;
    f.observe(3);
    f.observe(1.1f);
    auto& h = f.input.hands[1];
    h.optical = h.buttonPinch = true;
    h.aim = f.space.board().offset(-.3f,.30f,1);
    for (float grip : {0.f,1.f,0.f}) { h.grip = grip; f.tick(); }
    expect(f.clicks==0 && f.space.boardOutline(),"Pinch activated a hidden header button");
}
} // namespace
int main() {
    placement();
    rescue(false);
    rescue(true);
    hiddenButtons();
    std::cout << "PASS front placement, outline, hidden actions, depth loss and fist retrieval\n";
}
