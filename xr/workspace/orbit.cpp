// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "orbit.hpp"

#include <algorithm>
#include <cmath>

namespace ptb {
namespace {
using Vec = XrVector3f;
using Mesh = std::vector<OrbitVertex>;
// All app-kind nibbles are 0..10. The full-screen modal uses no app slots.
constexpr std::uint32_t exitPrompt = 0xffffffffu;
constexpr std::uint32_t firstTuning = 0xfffffffbu; // Four pages, every nibble > 10.
constexpr int tuningRows[] = {3,4,2,4};
constexpr float labelY = -76, labelZ = 28;
constexpr int labelWidth = 256, labelHeight = 42;

// Match the rounded targets drawn by RoomActivity for Reach, including
// the gutters. The optional Close panels button is only known to the
// painter, so keep ordinary ray dispatch there. Arrows always have a
// target and the painter decides whether the page can change.
struct Control {
    int x, y, w, h, r;
    bool contains(int px, int py) const {
        const int dx = px - std::clamp(px, x+r, x+w-r);
        const int dy = py - std::clamp(py, y+r, y+h-r);
        return dx*dx + dy*dy <= r*r;
    }
};
constexpr Control controls[] = {
    {272,22,176,66,22}, {462,22,174,66,22}, {648,22,174,66,22},
    {838,29,250,52,26}, {1100,22,140,66,22},
    {40,110,179,66,20}, {231,110,148,66,20}, {391,110,164,66,20}, {567,110,125,66,20},
    {934,110,88,66,20}, {1152,110,88,66,20},
    {201,536,120,54,18}, {331,536,120,54,18},
    {40,598,440,96,24}, {496,598,408,96,24}, {920,598,320,96,24},
    {1040,536,200,54,18},
};
constexpr Control prompt[] = {{302,376,326,100,26}, {652,376,326,100,26}};

void snapControl(OrbitHit& hit, std::span<const Control> buttons, int id = 0) {
    for (const auto& b : buttons) {
        if (b.contains(hit.x, hit.y)) {
            hit.control = id;
            hit.snapPoint = Vec{b.x + b.w*.5f - 640, 360 - b.y - b.h*.5f, 0};
            return;
        }
        ++id;
    }
}

void snapTuning(OrbitHit& hit, int tab) {
    std::array<Control,14> buttons{{{786,20,218,78,22}, {1020,20,220,78,22}}};
    int n = 2;
    for (int i=0; i<4; ++i) buttons[n++] = {40+i*304,124,288,78,20};
    for (int i=0; i<tuningRows[tab]; ++i)
        for (int x : {676,1108}) buttons[n++] = {x,227+i*116,120,82,19};
    if (tab == 0) buttons[n++] = {40,565,1200,102,22};
    // Include the tab in the identity. A press never straddles two pages.
    snapControl(hit,std::span(buttons).first(n),std::size(controls)+std::size(prompt)+14*tab);
}

// The outside stations face inwards. Front and back rows have different
// depths. Both drawing and picking use these exact same frames.
struct Frame {
    Vec center;
    float c, s;
    Vec local(Vec v) const { return {c*v.x - s*v.z, v.y, s*v.x + c*v.z}; }
    Vec point(Vec v) const {
        return {center.x + c*v.x + s*v.z, center.y + v.y, center.z - s*v.x + c*v.z};
    }
};

Frame station(int i) {
    const float x = (i%4 - 1.5f)*278;
    const float angle = -std::atan(x/1450);
    return {{x, i<4 ? 108.f : -47.f, (i<4 ? -48.f : 20.f) + x*x/3100},
            std::cos(angle), std::sin(angle)};
}

void decal(Mesh& out, const Frame& frame, Vec center, int u, int v, int width, int height) {
    for (int corner : {0, 2, 1, 1, 2, 3}) {
        int dx = (corner%2)*width, dy = (corner/2)*height;
        auto p = frame.point({center.x + dx - width*.5f, center.y - dy + height*.5f, center.z});
        out.push_back({p.x, p.y, p.z, (u+dx)/1280.f, (v+dy)/720.f, 1, 1, 1});
    }
}

// Shallow, bevelled saucers under the floating models. The luminous rim
// and the lift are visual feedback only. They never move the hit volume.
void stand(Mesh& out, const Frame& frame, bool active) {
    const Vec edge = active ? Vec{.41f,1,.82f} : Vec{.32f,.63f,.78f};
    const Vec dark{.06f,.11f,.21f};
    auto vertex = [&](float angle, float radius, float height, Vec color) {
        const auto p = frame.point({radius*std::cos(angle), height, .68f*radius*std::sin(angle)});
        return OrbitVertex{p.x,p.y,p.z,-1,0,color.x,color.y,color.z};
    };
    constexpr int n = 40;
    for (int i = 0; i < n; ++i) {
        float a = i*6.2831853f/n, b = (i+1)*6.2831853f/n;
        auto band = [&](float r, float y, Vec color, float r2, float y2, Vec color2) {
            auto p = vertex(a,r,y,color), q = vertex(b,r,y,color);
            auto u = vertex(a,r2,y2,color2), v = vertex(b,r2,y2,color2);
            if (r>0) out.insert(out.end(), {p,q,u});
            out.insert(out.end(), {u,q,v});
        };
        band(0,-50,dark, 65,-50,{.14f,.22f,.33f});
        band(65,-50,edge, 72,-52,edge);
        band(72,-52,edge, 65,-59,dark);
        out.insert(out.end(), {vertex(a,65,-59,dark),vertex(b,65,-59,dark),vertex(a,0,-59,dark)});
    }
}
} // namespace

int OrbitScene::kind(int slot) const {
    int code = (layout_ >> (4*slot)) & 15;
    return code <= 10 ? code-1 : -1;
}

void OrbitScene::page(std::uint32_t layout) {
    if (layout_ == layout) return;
    auto old = layout_;
    layout_ = layout;
    for (int i = 0; i < 8; ++i) {
        if (!(((layout ^ old) >> (4*i)) & 15)) continue;
        models_[i].clear();
        if (kind(i) >= 0) sculpture(models_[i], kind(i), i);
    }
    hovered_ = -2;
}

std::span<const OrbitVertex> OrbitScene::changes(int hovered) {
    if (hovered_ == hovered) return {};
    hovered_ = hovered;
    vertices_.clear();
    const Frame flat{{},1,0};
    if (layout_ == exitPrompt) {
        decal(vertices_,flat,{},256,200,768,320);
        return vertices_;
    }
    if (layout_ >= firstTuning) {
        decal(vertices_,flat,{},0,0,1280,720);
        return vertices_;
    }
    decal(vertices_,flat,{0,266,0},0,0,1280,188);
    decal(vertices_,flat,{0,-256,0},0,512,1280,208);
    if (!layout_) decal(vertices_,flat,{0,10,0},80,308,1120,84);
    for (int i = 0; i < 8; ++i) {
        if (kind(i) < 0) continue;
        const auto frame = station(i);
        stand(vertices_,frame,i==hovered);
        for (auto v : models_[i]) {
            auto p = frame.point({v.x, v.y + (i==hovered ? 7 : 0), v.z});
            v.x = p.x;
            v.y = p.y;
            v.z = p.z;
            vertices_.push_back(v);
        }
        decal(vertices_,frame,{0,labelY,labelZ},56+i%4*304,291+i/4*170,labelWidth,labelHeight);
    }
    return vertices_;
}

std::optional<OrbitHit> OrbitScene::hit(Vec eye, Vec d, int previousSlot, bool snap) const {
    if (!(eye.z > 0 && d.z < -.001f)) return {};
    std::optional<OrbitHit> best;
    auto at = [&](float t) -> Vec {
        return {eye.x+t*d.x,eye.y+t*d.y,eye.z+t*d.z};
    };
    const float t = -eye.z/d.z;
    const auto flat = at(t);
    const float x = 640 + flat.x, y = 360 - flat.y;
    if (layout_ == exitPrompt) {
        if (x>=256 && x<1024 && y>=200 && y<520)
            best = OrbitHit{static_cast<int>(x),static_cast<int>(y),-1,t,flat,flat};
        if (best && snap) snapControl(*best,prompt,std::size(controls));
        return best;
    }
    if (layout_ >= firstTuning) {
        if (x>=8 && x<1272 && y>=4 && y<712)
            best = OrbitHit{static_cast<int>(x),static_cast<int>(y),-1,t,flat,flat};
        if (best && snap) snapTuning(*best,layout_-firstTuning);
        return best;
    }
    if (x>=8 && x<1272 && ((y>=4 && y<187) || (y>=527 && y<712)))
        best = OrbitHit{static_cast<int>(x),static_cast<int>(y),-1,t,flat,flat};
    auto stationHit = [&](int i, float margin, float labelMargin) {
        if (kind(i)<0) return;
        const auto f = station(i);
        const auto p = f.local({eye.x-f.center.x, eye.y-f.center.y, eye.z-f.center.z});
        const auto v = f.local(d);
        auto pick = [&](float depth) {
            if (!(depth > 0) || (best && best->distance <= depth)) return;
            // A grazing ray may touch a model without ever crossing the
            // centre plane in front of the hand. Project normally in that case.
            const float plane = std::abs(v.z) > .001f ? -p.z/v.z : -1;
            const float r = plane > 0 ? plane : depth;
            const auto reference = f.point({p.x+r*v.x,p.y+r*v.y,0});
            best = OrbitHit{184+i%4*304,246+i/4*170,i,depth,at(depth),reference};
            if (snap) {
                best->snapPoint = f.point({0,0,58});
                best->assisted = margin > 0;
            }
        };
        // One forgiving ellipsoid per miniature, plus the nameplate. Empty
        // space between stations remains transparent to both eyes and hands.
        auto scale = [margin](Vec q) -> Vec {
            return {q.x/(80+margin),q.y/(62+margin),q.z/(58+margin)};
        };
        const Vec a = scale(p), b = scale(v);
        const float A = b.x*b.x+b.y*b.y+b.z*b.z;
        const float B = a.x*b.x+a.y*b.y+a.z*b.z;
        const float C = a.x*a.x+a.y*a.y+a.z*a.z-1;
        const float disc = B*B-A*C;
        // In the release margin keep tangent depth, so leaving the rounded
        // edge doesn't abruptly pull the cursor onto a larger front surface.
        if (disc>=0) pick(margin ? -B/A : (-B-std::sqrt(disc))/A);
        if (v.z >= -.001f) return;
        const float label = (labelZ-p.z)/v.z;
        if (std::abs(p.x+label*v.x) < labelWidth*.5f+labelMargin &&
            std::abs(p.y+label*v.y-labelY) < labelHeight*.5f+labelMargin) pick(label);
    };
    for (int i=0; i<8; ++i) stationHit(i,0,0);
    // Prefer every real contact over a near miss, including a different
    // model's label or a control behind the old station.
    if (best) {
        if (snap && best->slot < 0) snapControl(*best,controls);
        return best;
    }
    if (previousSlot >= 0 && previousSlot < 8)
        stationHit(previousSlot,snap ? 23 : 14,14);
    // Leave room between adjacent nameplates. Acquisition is deliberately
    // narrower than release so small reversals do not chatter at the edge.
    if (!best && snap)
        for (int i=0; i<8; ++i) stationHit(i,13,7);
    return best;
}
} // namespace ptb
