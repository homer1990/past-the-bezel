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
void rotatedLauncher() {
    struct Actions : Launcher {
        int calls = 0, x = 0, y = 0;
        Command select(int u, int v) override {
            ++calls;
            x = u;
            y = v;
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
    rotatedLauncher();
    std::cout << "Orbit tests passed\n";
}
