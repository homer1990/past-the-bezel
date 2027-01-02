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
constexpr float labelY = -76, labelZ = 28;
constexpr int labelWidth = 256, labelHeight = 42;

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

std::optional<OrbitHit> OrbitScene::hit(Vec eye, Vec d, int previousSlot) const {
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
        return best;
    }
    if (x>=8 && x<1272 && ((y>=4 && y<187) || (y>=527 && y<712)))
        best = OrbitHit{static_cast<int>(x),static_cast<int>(y),-1,t,flat,flat};
    auto stationHit = [&](int i, float margin) {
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
        if (std::abs(p.x+label*v.x) < labelWidth*.5f+margin &&
            std::abs(p.y+label*v.y-labelY) < labelHeight*.5f+margin) pick(label);
    };
    for (int i=0; i<8; ++i) stationHit(i,0);
    // A real contact anywhere on the page always wins, even if it is
    // farther away than the release margin around the previous station.
    if (!best && previousSlot >= 0 && previousSlot < 8) stationHit(previousSlot,14);
    return best;
}
} // namespace ptb
