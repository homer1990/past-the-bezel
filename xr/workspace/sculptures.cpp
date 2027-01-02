// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "orbit.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace ptb {
namespace {
// The miniatures are drawn in launcher pixels. Keep their lighting in the
// launcher frame so the enamel and edges stay legible in any room.
constexpr float pi = std::numbers::pi_v<float>;
using Color = unsigned;
constexpr Color ink = 0x182443, petrol = 0x126678, mint = 0x57efc3, ice = 0xe7fbff;
constexpr Color amber = 0xffb03c, coral = 0xff644c, plum = 0x714fc1, iris = 0xb69aff;

struct V {
    float x,y,z;
    V operator+(V v) const { return {x+v.x,y+v.y,z+v.z}; }
    V operator*(float f) const { return {x*f,y*f,z*f}; }
};
V unit(V v) { return v * (1.f / std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z)); }
V radial(float a) { return {std::cos(a),std::sin(a),0}; }

// Four quarter arcs, each sampled at five points including both endpoints.
struct Point { V xy, normal; };
Point roundedRect(float w, float h, float radius, int i) {
    const int k = i/5;
    V center{(k==0 || k==3 ? 1.f : -1.f)*(w/2-radius),
             (k<2 ? 1.f : -1.f)*(h/2-radius),0};
    const V n = radial(pi/2*(k+(i%5)/4.f));
    return {center+n*radius,n};
}

struct Form {
    std::vector<OrbitVertex>& mesh;
    V origin{}, x{1,0,0}, y{0,1,0}, z{0,0,1};

    V dir(V p) const { return x*p.x+y*p.y+z*p.z; }

    Form at(V center, float pitch=0, float yaw=0, float roll=0) const {
        const float s = std::sin(roll), c = std::cos(roll);
        V h = x*c+y*s, v = y*c+x*(-s);
        V right = h*std::cos(yaw)+z*(-std::sin(yaw));
        V front = z*std::cos(yaw)+h*std::sin(yaw);
        return {mesh,origin+dir(center),right,v*std::cos(pitch)+front*std::sin(pitch),
                front*std::cos(pitch)+v*(-std::sin(pitch))};
    }

    OrbitVertex vertex(V point, V normal, Color color) const {
        const V p = origin+dir(point), n = dir(normal);
        float diffuse = std::max(0.f,-.42f*n.x+.62f*n.y+.66f*n.z);
        float glint = std::max(0.f,-.29f*n.x+.42f*n.y+.86f*n.z);
        float light = .58f + .56f*diffuse + p.y*.0018f;
        float shine = .58f*std::pow(glint,25.f);
        float rim = .22f*std::max(0.f,.85f*n.x+.4f*n.y-.35f*n.z);
        auto channel = [&](int shift, float reflection) {
            return std::clamp(((color>>shift)&255)/255.f*light+shine+rim*reflection,0.f,1.f);
        };
        return {p.x,p.y,p.z,-1,0,channel(16,.25f),channel(8,.74f),channel(0,1)};
    }

    void quad(OrbitVertex a, OrbitVertex b, OrbitVertex c, OrbitVertex d) const {
        mesh.insert(mesh.end(),{a,b,c,a,c,d});
    }

    // A circular or rounded rectangular profile with a bevel on both faces.
    void block(Color color, float w, float h, float depth, float radius, float bevel) const {
        const bool circle = radius*2 == w && w == h;
        const int steps = circle ? 24 : 20;
        auto corner = [&](int i) -> Point {
            if (!circle) return roundedRect(w,h,radius,i);
            const V n = radial(2*pi*i/steps);
            return {n*radius,n};
        };
        constexpr float diagonal = .70710678f;
        const float edge = depth/2-bevel;
        for (int i=0; i<steps; ++i) {
            // On a capsule two straight sides disappear. A bevel that
            // consumes the full corner radius ends at a single point.
            const bool straight = !circle && i%5==4;
            if (straight && (i/5%2 ? h : w)==2*radius) continue;
            const auto a = corner(i), b = corner((i+1)%steps);
            auto ring = [&](Point pt, float side, float across, float out) {
                return vertex(pt.xy+pt.normal*((across-1)*bevel)+V{0,0,side*(edge+out*bevel)},
                              pt.normal*across+V{0,0,side*out},color);
            };
            if (edge > 0) quad(ring(a,-1,1,0),ring(b,-1,1,0),ring(b,1,1,0),ring(a,1,1,0));
            for (float side : {1.f,-1.f}) {
                auto p = ring(a,side,diagonal,diagonal), q = ring(b,side,diagonal,diagonal);
                auto u = ring(a,side,0,1), v = ring(b,side,0,1);
                quad(ring(a,side,1,0),ring(b,side,1,0),q,p);
                if (!straight && radius==bevel) mesh.insert(mesh.end(),{p,q,v});
                else {
                    quad(p,q,v,u);
                    if (2*bevel<std::min(w,h))
                        mesh.insert(mesh.end(),{u,v,vertex({0,0,side*depth/2},{0,0,side},color)});
                }
            }
        }
    }

    // Rounded hoops for handles, seams and the globe's wirework.
    void hoop(Color color, float r, float tube, int steps=24, float arc=2*pi) const {
        auto point = [&](int i, int j) {
            const V ray = radial(i*arc/steps), a = radial(j*pi/4);
            const V normal = ray*a.x+V{0,0,a.y};
            return vertex(ray*r+normal*tube,normal,color);
        };
        for (int i=0; i<steps; ++i)
            for (int j=0; j<8; ++j)
                quad(point(i,j),point(i+1,j),point(i+1,j+1),point(i,j+1));
    }

    void oval(Color color, float rx, float ry, float rz, int n=12) const {
        auto point = [&](int i, int j) {
            const V a = radial(i*2*pi/n), b = radial((j+.5f)*pi/(n/2)-pi/2);
            const V t{a.x*b.x,b.y,a.y*b.x};
            return vertex({rx*t.x,ry*t.y,rz*t.z},unit({t.x/rx,t.y/ry,t.z/rz}),color);
        };
        const int pole = n/2-1;
        for (int i=0; i<n; ++i) {
            for (int j=0; j<pole; ++j)
                quad(point(i,j),point(i+1,j),point(i+1,j+1),point(i,j+1));
            const V up{0,1,0}, down{0,-1,0};
            mesh.insert(mesh.end(),{vertex(up*ry,up,color),point(i,pole),point(i+1,pole),
                                    vertex(down*ry,down,color),point(i,0),point(i+1,0)});
        }
    }

    // A triangular prism pointing to the right.
    void triangle(Color color, float w, float h, float d) const {
        const V a{-w/2,-h/2,0}, b{w/2,0,0}, c{-w/2,h/2,0};
        const V front{0,0,1};
        for (float side : {1.f,-1.f}) {
            V n = front*side, offset = n*(d/2);
            mesh.insert(mesh.end(), {vertex(a+offset,n,color),vertex(b+offset,n,color),vertex(c+offset,n,color)});
        }
        auto edge = [&](V p,V q) {
            V n = unit({q.y-p.y,p.x-q.x,0}), f = front*(d/2);
            quad(vertex(p+f,n,color),vertex(q+f,n,color),vertex(q+f*(-1),n,color),vertex(p+f*(-1),n,color));
        };
        edge(a,b); edge(b,c); edge(c,a);
    }
};

void globe(Form root) {
    Form m = root.at({},-.14f,.10f,-.27f);
    m.oval(0x288ddf,38,38,38,24);
    for (int j=0; j<4; ++j)
        m.at({},0,pi/8+j*pi/4).hoop(0x83ffeb,38,1.9f);
    for (float y : {-19.f,0.f,19.f})
        m.at({0,y,0},pi/2).hoop(0x83ffeb,std::sqrt(38*38-y*y),2);
    m.at({0,0,0},1.26f,0,.62f).hoop(amber,46,2,36);
    m.at({39,27,6}).oval(0xffda73,6,6,6);
}

void folder(Form root) {
    Form m = root.at({0,-6,0},-.06f,.16f,.055f);
    m.at({0,0,-13}).block(0xd77423,92,60,8,7,3);
    m.at({-24,30,-13}).block(amber,40,19,8,6,3);
    m.at({0,-26,0}).block(0xee8521,88,10,31,5,3);
    m.at({-2,9,-7},0,0,.075f).block(0x9ce5df,77,59,4,4,1);
    auto paper = m.at({4,9,1},.08f,0,-.07f);
    paper.block(0xfff2d8,73,58,4,4,1);
    paper.at({-9,19,2}).block(0x7b8abc,39,4,2,2,1);
    paper.at({-1,11,2}).block(0x7b8abc,54,3,2,1.5f,1);
    auto cover = m.at({0,-7,15},.28f);
    cover.block(amber,94,49,9,8,4);
    cover.at({23,7,5}).block(0xffe7a9,26,8,2,4,1);
}

void gear(Form root) {
    Form m = root.at({},-.17f,-.21f,.1f);
    for (int i=0; i<8; ++i)
        m.at({},0,0,i*pi/4).at({0,36,0}).block(0x9987e8,19,19,19,4,3);
    m.block(iris,72,72,22,36,5);
    m.at({0,0,11}).block(plum,51,51,5,25.5f,2);
    m.at({0,0,15}).hoop(ice,20,3.8f);
    m.at({0,0,14}).block(ink,34,34,4,17,1.8f);
    m.at({0,0,17}).oval(mint,11,11,7,16);
}

void shop(Form root) {
    Form m = root.at({0,-8,0},-.15f,.23f,-.065f);
    m.at({0,0,0}).block(0xb33442,72,59,36,7,5);
    for (float sign : {-1.f,1.f}) {
        m.at({0,0,sign*17}).block(coral,81,62,7,6,3);
        m.at({0,32,sign*13}).hoop(0xffdb9c,17,3.5f,16,pi);
        for (float x : {-17.f,17.f})
            m.at({x,29,sign*13},pi/2).block(0xffdb9c,7,7,8,3.5f,1);
    }
    auto star = m.at({0,0,23});
    for (int i=0;i<4;i++) star.at({},0,0,i*pi/2).at({9,0,0}).triangle(0xfff3be,18,14,4);
    star.at({21,17,0},0,0,pi/4).block(ice,9,9,3,2,1);
}

void glove(Form root) {
    Form m = root.at({3,-6,0},-.06f,-.21f,-.11f);
    m.at({0,-7,0}).block(ice,56,48,21,15,7);
    m.at({0,-31,0}).block(petrol,48,14,24,5,4);
    m.at({0,-27,11}).block(mint,29,5,4,2.5f,2);
    m.at({0,-4,9}).block(petrol,24,24,6,12,2);
    m.at({0,-4,13}).block(mint,13,13,4,6.5f,1);
    auto thumb = m.at({-31,-1,5},.31f,-.08f,.75f);
    thumb.block(ice,16,39,16,8,7);
    thumb.at({0,11,6}).oval(mint,5,6,3);
    const float heights[] = {32,37,32,23};
    for (int i=0; i<4; ++i) {
        auto finger = m.at({(i-1.5f)*13.6f,12,0},.17f,0,(1.5f-i)*.112f);
        const float h = heights[i];
        finger.at({0,h/2,0}).block(ice,12,h,12,6,5);
        finger.at({0,h-6,5}).oval(mint,4,4,2,8);
    }
}

void downloads(Form root) {
    Form m = root.at({},-.18f,-.18f);
    auto tray = m.at({0,-34,0});
    tray.block(0x6773cc,89,13,42,6,5);
    for (float x : {-39.f,39.f})
        tray.at({x,7,0}).block(iris,12,25,42,6,5);
    tray.at({25,0,21}).oval(mint,3,3,2,8);
    m.at({0,23,0}).block(0x56eaba,25,45,21,5,5);
    m.at({0,-7,0},0,0,-pi/2).triangle(0x42d8ad,31,65,23);
}

void media(Form root) {
    Form m = root.at({0,-9,0},-.06f,.18f,-.07f);
    m.block(ink,85,58,22,6,5);
    m.at({0,-4,11}).block(0x41417f,76,43,4,4,1);
    m.at({2,-4,16}).triangle(0xff8a66,28,30,7);
    auto arm = m.at({-39,24,0},0,0,.29f).at({40,8,0});
    arm.block(ink,88,14,21,5,3);
    for (int i=-1; i<=2; ++i) {
        const float dx = i*17.f-4;
        arm.at({dx,0,10},0,0,.48f).block(ice,10,12,3,2,1);
        m.at({dx,23,11},0,0,-.48f).block(ice,10,12,3,2,1);
    }
    m.at({-34,28,11}).block(coral,14,20,7,4,3);
    m.at({-34,29,15}).oval(ice,3,3,2,8);
}

void beetle(Form root) {
    Form m = root.at({},-.13f,-.18f,.18f);
    m.at({0,21,-2}).oval(ink,18,16,13,16);
    for (float sign : {-1.f,1.f}) {
        m.at({sign*13,36,-4},0,0,-sign*.57f).block(ink,4,23,4,2,2);
        m.at({sign*19,42,-4}).oval(amber,4,4,4,8);
        m.at({sign*6,27,10}).oval(ice,3,4,2,8);
        for (int j=-1; j<=1; ++j)
            m.at({sign*32,-9+j*16.f,-4},0,0,sign*j*.62f).block(ink,22,6,6,3,3);
    }
    m.at({0,-8,-3}).oval(ink,32,32,20,20);
    for (float sign : {-1.f,1.f}) {
        auto wing = m.at({sign*16,-9,9},0,0,sign*.15f);
        wing.oval(coral,15,28,15,20);
        for (float y : {-12.f,10.f})
            wing.at({sign*y*.28f,y,13}).oval(ink,5,5,3,10);
    }
}

void app(Form m, bool xr, int slot) {
    const Color trim = xr ? iris : mint;
    m.block(xr ? plum : petrol,98,96,36,xr ? 41 : 23,10);
    m.at({0,0,14}).block(trim,96,94,10,xr ? 39 : 22,4);
    m.at({0,0,18}).block(ink,90,88,7,xr ? 36 : 20,3);
    for (float side : {-1.f,1.f})
        m.at({side*49,0,0},0,side*pi/2).block(trim,15,29,4,5,2);
    // Installed apps keep their own icon. Sample half a texel inside its
    // rectangle to avoid picking up another cell with bilinear filtering.
    auto decal = [&](V p) -> OrbitVertex {
        float u = .5f+p.x/74, v = .5f-p.y/74;
        float s = (144.5f+slot%4*304+u*79)/1280;
        float t = (206.5f+slot/4*170+v*79)/720;
        return {p.x,p.y,22,s,t,1,1,1};
    };
    // Even an opaque square icon should stay within the raised bezel.
    auto edge = [&](int i) { return decal(roundedRect(74,74,xr ? 22 : 10,i%20).xy); };
    for (int i=0; i<20; ++i)
        m.mesh.insert(m.mesh.end(),{decal({}),edge(i),edge(i+1)});
}
} // namespace

void sculpture(std::vector<OrbitVertex>& out, int kind, int slot) {
    Form m{out};
    switch (kind) { // SystemLinks order, then panel or immersive app.
    case 0: globe(m); break;
    case 1: folder(m); break;
    case 2: gear(m); break;
    case 3: shop(m); break;
    case 4: glove(m); break;
    case 5: downloads(m); break;
    case 6: media(m); break;
    case 7: beetle(m); break;
    case 8: case 9:
        if (slot>=0 && slot<8) app(m,kind==9,slot);
        break;
    }
}
} // namespace ptb
