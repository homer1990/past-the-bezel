// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "orbit.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace ptb;
using Vec = XrVector3f;

void expect(bool pass, const char* message) {
    if (!pass) throw std::runtime_error(message);
}

bool near(Vec a, Vec b) {
    return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<.01f;
}

// Aim from a known position in either of the two outer stations' frames.
// The station normals face toward the centre line 1450 px ahead.
struct Station {
    Vec center;
    float c, s;
    explicit Station(int slot) {
        const float x = slot == 0 ? -417.f : 417.f;
        center = {x,slot == 0 ? 108.f : -47.f,(slot == 0 ? -48.f : 20.f)+x*x/3100};
        c = 1450/std::hypot(x,1450.f);
        s = -x/std::hypot(x,1450.f);
    }
    Vec point(float x, float y, float z) const {
        return {center.x+c*x+s*z,center.y+y,center.z-s*x+c*z};
    }
};

void edges(int slot, float sign) {
    OrbitScene scene;
    const Station f(slot);
    const Vec forward{-f.s,0,-f.c};
    scene.page(1u<<(slot*4));
    auto aim = [&](float x, float y, int previous = -1) {
        return scene.hit(f.point(sign*x,y,500),forward,previous);
    };
    const auto model = aim(79,0);
    expect(model && model->slot == slot, "Missed inner edge of model");
    const auto same = aim(79,0,slot);
    expect(same && near(same->point,model->point), "Retention changed true contact");
    expect(!aim(91,0) && !aim(91,0,7-slot), "Acquired model in release margin");
    const auto held = aim(91,0,slot);
    expect(held && held->slot==slot && held->x==model->x && held->y==model->y,
           "Lost model action on near miss");
    expect(near(held->point,f.point(sign*91,0,500-held->distance)) &&
           near(held->reference,f.point(sign*91,0,0)), "Retained model snapped off ray");
    expect(!aim(96,0,slot), "Unbounded model retention");

    const auto label = aim(126,-76);
    expect(label && label->slot==slot, "Missed nameplate");
    expect(!aim(139,-76) && !aim(139,-76,8), "Nameplate acquired outside bounds");
    const auto last = aim(139,-76,slot);
    expect(last && last->slot==slot && near(last->point,f.point(sign*139,-76,28)) &&
           near(last->reference,f.point(sign*139,-76,0)), "Nameplate lost its local depth");
    expect(!aim(144,-76,slot) && !aim(100,-113,slot), "Nameplate margin too large");
    expect(aim(100,-109,slot).has_value(), "Nameplate released on small vertical drift");

    const auto page = scene.layout();
    scene.page(0);
    expect(scene.layout()!=page && !aim(91,0,slot), "Removed model kept hover");
    scene.page(0xffffffffu);
    expect(!aim(139,-76,slot), "Modal layout retained an old station");
}

void projection() {
    OrbitScene scene;
    scene.page(1);
    const Station f(0);
    const Vec d{.6f*f.c-.8f*f.s,0,-.6f*f.s-.8f*f.c};
    // The rays hit the same local column at different depths. The lateral
    // drift is just two pixels as the pointer crosses onto the nameplate.
    const auto model = scene.hit(f.point(-375,-54,500),d);
    const auto label = scene.hit(f.point(-375,-56,500),d,0);
    expect(model && label && model->slot==0 && label->slot==0, "Lost model-to-label transition");
    expect(model->distance > label->distance+2 && near(label->point,f.point(-21,-56,28)),
           "Cursor failed to follow the nearer surface");
    expect(near(model->reference,f.point(0,-54,0)) && near(label->reference,f.point(0,-56,0)),
           "Curved surface motion leaked into the lateral poke measurement");
    const auto advance = scene.hit(f.point(-345,-54,460),d,0);
    expect(advance && near(advance->reference,model->reference), "Pushing along the ray moved reference");
}

void priority() {
    OrbitScene scene;
    constexpr Vec forward{0,0,-1};
    scene.page(0x87654321);
    // The header starts 65 px above the top row. A close miss on the
    // previous model must not cover an actual header control behind it.
    const auto header = scene.hit({-417,178,500},forward,0);
    expect(header && header->slot==-1 && header->x==223 && header->y==182 &&
           near(header->point,header->reference), "Model margin intercepted flat button");
    const auto neighbor = scene.hit({-139,23,500},forward,5);
    expect(neighbor && neighbor->slot==1, "Nearer release margin intercepted rear nameplate");
    scene.page(0xffffffffu);
    const auto prompt = scene.hit({0,-60,500},forward,1);
    expect(prompt && prompt->slot==-1 && near(prompt->point,prompt->reference),
           "Exit prompt inherited a model reference");
}
} // namespace

int main() {
    edges(0,-1);
    edges(7,1);
    projection();
    priority();
    std::cout << "PASS Orbit release margins, station references and hit precedence\n";
}
