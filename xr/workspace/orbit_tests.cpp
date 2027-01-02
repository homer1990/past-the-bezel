// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "orbit.hpp"
#include "workspace.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace ptb;
constexpr XrVector3f forward{0,0,-1};
constexpr std::uint32_t shortcuts = 0x87654321;

void expect(bool result, const char* message) {
    if (!result) throw std::runtime_error(message);
}

void models() {
    std::vector<OrbitVertex> mesh;
    for (int kind=0; kind<10; ++kind) {
        int slot = kind<8 ? kind : kind==8 ? 0 : 7;
        mesh.clear();
        sculpture(mesh,kind,slot);
        expect(!mesh.empty() && mesh.size()%3==0, "Missing model triangles");
        float front = 0, back = 0;
        bool textured = false;
        for (auto v : mesh) {
            expect(std::abs(v.x)<=60 && std::abs(v.y)<=50 && std::abs(v.z)<=46,
                   "Model escaped station bounds");
            for (float c : {v.r,v.g,v.b}) expect(c>=0 && c<=1, "Invalid tint");
            front = std::max(front,v.z);
            back = std::min(back,v.z);
            if (v.u<0) continue;
            textured = true;
            float x = 1280*v.u-(144+slot%4*304), y = 720*v.v-(206+slot/4*170);
            expect(x>0 && x<80 && y>0 && y<80, "Icon samples outside its atlas cell");
        }
        expect(textured==(kind>=8), "Wrong model texture source");
        expect(front>10 && back<-10, "Flat model");
    }
}

void pageAndHover() {
    OrbitScene scene;
    expect(!scene.changes(-1).empty(), "Empty page chrome missing");
    scene.page(shortcuts);
    auto idle = scene.changes(-1);
    auto peak = [](auto vertices) {
        float y = 0;
        for (auto v : vertices) if (v.u<0 && v.x<-300) y = std::max(y,v.y);
        return y;
    };
    const float top = peak(idle);
    const auto count = idle.size();
    scene.page(shortcuts);
    expect(scene.changes(-1).empty(), "Identical page rebuilt");
    auto before = scene.hit({-417,108,500},forward);
    auto active = scene.changes(0);
    auto after = scene.hit({-417,108,500},forward);
    expect(active.size()==count && peak(active)>top, "Hover failed to lift the model");
    expect(before && after && before->distance==after->distance, "Hover moved the hit target");
    expect(scene.changes(0).empty(), "Steady hover rebuilt the scene");
    expect(peak(scene.changes(-1))==top, "Model stayed raised after hover ended");

    scene.page(0xa0000009);
    auto apps = scene.changes(-1);
    expect(!apps.empty() && apps.size()<count, "Page change left stale geometry");
    expect(!scene.hit({-139,108,500},forward), "Removed slot still clickable");
    scene.page(0);
    expect(!scene.changes(-1).empty() && !scene.hit({-417,108,500},forward), "Failed to clear page");
}

void picking() {
    OrbitScene scene;
    scene.page(shortcuts);
    for (int i=0; i<8; ++i) {
        float x = (i%4-1.5f)*278, y = i<4 ? 108 : -47;
        auto model = scene.hit({x,y,500},forward);
        auto label = scene.hit({x+75,y-76,500},forward);
        expect(model && model->slot==i && model->x==184+i%4*304 && model->y==246+i/4*170,
               "Model dispatched the wrong atlas action");
        expect(label && label->slot==i && label->x==model->x && label->y==model->y,
               "Nameplate and model disagree");
        expect(model->point.z>label->point.z && std::abs(model->point.z+model->distance-500)<.01f,
               "Contact depth lost");
    }
    expect(!scene.hit({0,108,500},forward), "Gap swallowed a ray");
    expect(!scene.hit({-417,108,-500},{0,0,1}), "Back of launcher took focus");
    auto header = scene.hit({-40,300,500},forward);
    expect(header && header->slot==-1 && header->x==600 && header->y==60, "Header pixel mismatch");

    // The slanted ray reaches the last model before the flat footer.
    constexpr XrVector3f eye{417.5f,494.5f,510}, down{0,-.8f,-.6f};
    auto first = scene.hit(eye,down);
    scene.page(0);
    auto footer = scene.hit(eye,down);
    expect(footer && footer->slot==-1 && footer->x==1057 && footer->y==545, "Footer pixel mismatch");
    expect(first && first->slot==7 && first->distance<footer->distance, "Farther contact won");
}

void snapping() {
    OrbitScene scene;
    scene.page(shortcuts);
    auto aim = [&](float x, float y, int previous=-1) {
        return scene.hit({x,y,500},forward,previous,true);
    };
    auto same = [](XrVector3f a, XrVector3f b) {
        return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<.01f;
    };
    for (int i=0; i<8; ++i) {
        const float x = (i%4-1.5f)*278, y = i<4 ? 108 : -47;
        const auto strict = scene.hit({x+32,y,500},forward);
        const auto model = aim(x+32,y);
        const auto label = aim(x+75,y-76);
        expect(strict && !strict->snapPoint && model && model->slot==i && !model->assisted &&
               model->snapPoint && model->control==-1 && same(strict->point,model->point) &&
               same(strict->reference,model->reference), "Snap altered real model contact");
        expect(label && label->slot==i && label->snapPoint && !label->assisted &&
               same(*model->snapPoint,*label->snapPoint) && model->snapPoint->z>label->point.z,
               "Model and nameplate did not share a front marker");
    }
    const auto near = aim(-139+85,108);
    const auto held = aim(-139+98,108,1);
    expect(near && near->slot==1 && near->assisted && near->snapPoint &&
           held && held->slot==1 && held->assisted && held->snapPoint &&
           same(*near->snapPoint,*held->snapPoint), "Missing acquisition or release margin");
    expect(!aim(-139+98,108) && !aim(-139+106,108,1) && !aim(0,108),
           "Snap captured empty space");
    const auto neighbor = aim(-139,23,5);
    expect(neighbor && neighbor->slot==1 && !neighbor->assisted, "Snap stole a direct hit");
    scene.page(0x87654301);
    expect(!aim(-139,108,1), "Empty slot kept a snap target");

    std::array<bool,100> used{};
    auto control = [&](float x, float y) {
        const auto hit = aim(x-640+12,360-y);
        expect(hit && hit->slot==-1 && hit->control>=0 && hit->control<100 &&
               !used[hit->control] && hit->snapPoint && !hit->assisted &&
               same(*hit->snapPoint,{x-640,360-y,0}) && same(hit->point,hit->reference) &&
               hit->x==static_cast<int>(x+12) && hit->y==static_cast<int>(y),
               "Control identity, dispatched pixel or marker incorrect");
        used[hit->control] = true;
    };
    for (float x : {360,549,735,963,1170}) control(x,55);
    for (float x : {129.5f,305.f,473.f,629.5f,978.f,1196.f}) control(x,143);
    for (float x : {261,391,1140}) control(x,563);
    for (float x : {260,700,1080}) control(x,646);
    auto blank = [&](float x, float y) {
        const auto hit = aim(x-640,360-y);
        return hit && hit->slot==-1 && hit->control==-1 && !hit->snapPoint;
    };
    expect(blank(640,55) && blank(1100,22) && blank(817,143), "Gutter or hidden button snapped");
    scene.page(0xffffffffu);
    control(465,426);
    control(815,426);
    expect(blank(640,426) && blank(653,377) && blank(640,275), "Exit prompt expanded its actions");
}

void distantButtons() {
    struct Actions : Launcher {
        Command action = Command::redraw;
        int calls{}, x{}, y{};
        Command select(int u, int v) override {
            ++calls;
            x = u;
            y = v;
            return action;
        }
    } actions;
    using Sample = Hand::PalmSample;
    OrbitScene scene;
    scene.page(shortcuts);
    Workspace space;
    space.setOrbit(&scene);
    Input in;
    in.head = XrPosef{{0,0,0,1}, {}};
    auto& h = in.hands[0];
    h.optical = true;
    h.grip = 0;
    auto tick = [&] { space.update(in,.0125f,actions); };
    tick();
    auto ray = space.board().offset(-417*space.board().width()/1280,108*space.board().width()/1280,1.1f);
    auto point = [&](float travel, int frames = 1) {
        auto aim = ray;
        aim.position.z -= .30f*travel;
        auto wrist = ray;
        wrist.position.y -= .4f*travel;
        wrist.position.z += .16f;
        h.palmSample = Sample{Sample::point, aim, wrist};
        for (int i=0; i<frames; ++i) tick();
    };
    auto push = [&] {
        for (int i=1; i<=8; ++i) point(.005f*i);
    };
    auto retract = [&] {
        for (int i=7; i>=0; --i) point(.005f*i);
    };
    point(0,20);
    expect(!actions.calls && space.hovered()==0, "Hover failed to identify the sculpture");
    for (int i=1; i<=6; ++i) {
        push();
        expect(space.poked() && actions.calls==i && actions.x==184 && actions.y==246, "Repeated remote poke missed");
        point(.04f,16);
        expect(!space.poked() && actions.calls==i, "Held poke auto-repeated");
        retract();
    }
    h.grip = 1;
    h.palmSample->shape = Sample::fist;
    tick();
    expect(!space.palmHolding() && actions.calls==6, "Index point armed a grab or fired a remote button");
    h.grip = 0;
    h.palmSample->shape = Sample::spread;
    for (int i=0; i<20; ++i) tick();
    h.palmSample->shape = Sample::fist;
    tick();
    expect(space.palmHolding() && actions.calls==6, "Open reach did not capture the panel");
    h = {};
    tick();
    const float top = space.board().width() * (360-55) / 1280;
    ray = space.board().offset(.09f,top,1);
    actions.action = Command::alignGesture;
    point(0,22);
    push();
    expect(space.aimDisplay()==AimDisplay::leftGesture, "Poke did not select left alignment");
    ray = space.board().offset(-.07f,top,1);
    point(0,145);
    expect(space.aimDisplay()==AimDisplay::aligned && actions.calls==7, "Gesture leaked while aligning");
    expect(space.palmPointer() && std::abs(space.palmPointer()->position.x)<.001f, "Left bias survived alignment");
    h = {};
    tick();
    space.setMediaShown(true);
    tick();
    ray = space.media().offset((946-640)*space.media().width()/1280,space.media().stripY(),1);
    point(0,18);
    push();
    expect(space.media().paused() && !space.palmArmed(), "Poke failed to pause");
    retract();
    push();
    expect(!space.media().paused() && actions.calls==7, "Second poke failed to resume");
}

void closeWithPalm() {
    struct Actions : Launcher {
        int calls{};
        Command select(int x, int y) override {
            ++calls;
            expect(y>=376 && y<476, "Press missed popup");
            return x < 640 ? Command::stay : Command::exit;
        }
    } actions;
    using Sample = Hand::PalmSample;
    OrbitScene scene;
    scene.page(shortcuts);
    Workspace space;
    space.setOrbit(&scene);
    space.setMediaShown(true);
    Input in;
    in.head = XrPosef{{0,0,0,1}, {}};
    auto& h = in.hands[1];
    auto tick = [&] { space.update(in,.0125f,actions); };
    tick();
    auto spread = [&](float y) {
        // The wrist tilts down. Its normal would hit the launcher even
        // while the hand visually covers the movie.
        const XrPosef palm{{-.19f,0,0,.9817841f}, {0,y,-.55f}};
        const XrPosef wrist{{0,0,0,1}, {0,y-.05f,-.55f}};
        h.legacyPalm = Sample{Sample::spread,palm,palm};
        h.palmSample = Sample{Sample::spread,palm,wrist};
        h.wipeKnuckle = XrVector3f{0,y+.04f,-.55f};
        tick();
    };
    auto swipe = [&](float start) {
        for (int i=0; i<15; ++i) spread(start);
        expect(space.palmArmed(), "Missing wipe preview");
        for (int i=1; i<=25; ++i) spread(start-i*.009f);
    };
    auto release = [&] { h = {}; tick(); };
    auto choose = [&](float x) {
        scene.page(0xffffffffu);
        expect(scene.changes(-1).size()==6, "Exit prompt left launcher models visible");
        expect(!scene.hit({0,280,1000},forward), "Header active behind exit prompt");
        for (int i=0; i<=25; ++i) {
            const float scale = space.board().width()/1280;
            const auto travel = std::max(0,i-15)*.0014f;
            const auto pose = space.board().offset(x*scale,-66*scale,1.f-travel);
            const auto wrist = space.board().offset(x*scale,-66*scale-travel,1.15f);
            h.palmSample = Sample{Sample::point,pose,wrist};
            tick();
        }
        release();
    };
    // Finish beyond the lower edge of Motion. A continuing open hand
    // must not start a second wipe on the newly exposed launcher.
    swipe(.16f);
    expect(!space.mediaShown() && !space.confirming() && !space.exiting(), "Media wipe closed the app");
    for (int i=0; i<20; ++i) spread(0);
    expect(!space.palmArmed(), "Continuous wipe rearmed on the launcher");
    release();
    swipe(.09f);
    expect(space.confirming() && !space.exiting(), "Wipe skipped exit confirmation");
    release();
    choose(-175);
    expect(!space.confirming() && !space.exiting() && actions.calls==1, "Stay did not restore the board");
    scene.page(shortcuts);
    swipe(.09f);
    release();
    choose(175);
    expect(space.exiting() && actions.calls==2, "Exit did not close the app");
}

void rotatedLauncher() {
    struct Actions : Launcher {
        int calls = 0, x = 0, y = 0;
        Command select(int u, int v) override {
            ++calls;
            x = u;
            y = v;
            if (x > 1100 && y < 100) return Command::togglePalm;
            return y < 100 ? Command::drag : Command::redraw;
        }
    } actions;
    OrbitScene scene;
    scene.page(shortcuts);
    Workspace space;
    space.setOrbit(&scene);
    Input in;
    in.head = XrPosef{{0,0,0,1}, {}};
    auto& ray = in.hands[1];
    const auto& board = space.board();
    auto step = [&](float grip) {
        ray.grip = grip;
        space.update(in, .016f, actions);
    };
    step(0);
    ray.aim = board.offset(0,.29f,1);
    step(0);
    step(1);
    expect(!board.grabbed(), "A second movement gesture started in Reach");
    ray.aim = board.offset(.51f,.29f,1);
    for (int i=0; i<2; ++i) {
        step(0);
        step(1);
    }
    expect(space.mode()==GrabMode::pinch, "Cannot explicitly restore pinch mode");
    actions.calls = 0;
    ray.aim = board.offset(0,.29f,1);
    step(0);
    step(1);
    expect(board.grabbed(), "Header did not start a drag");
    ray.aim->orientation = {0,0,.3826834f,.9238795f};
    step(1);
    step(0);
    expect(!board.grabbed() && board.pose().orientation.z>.38f, "Controller roll failed");
    float px = board.width()/1280;
    ray.aim = board.offset(417*px,-47*px,1);
    step(0);
    auto cursor = board.cursor();
    expect(space.hovered()==7 && cursor && cursor->position.z>board.pose().position.z+.1f,
           "Rolled launcher lost its 3D cursor");
    step(1);
    step(1);
    expect(actions.calls==2 && actions.x==1096 && actions.y==416, "Bad dispatch after roll");
    space.setOrbit(nullptr);
    ray.aim = board.offset(0,0,1);
    step(0);
    step(1);
    expect(actions.calls==3 && space.hovered()==-1, "Flat fallback kept sculpture picking");
}
} // namespace

int main() {
    models();
    pageAndHover();
    picking();
    snapping();
    rotatedLauncher();
    distantButtons();
    closeWithPalm();
    std::cout << "Orbit tests passed\n";
}
