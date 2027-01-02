// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <openxr/openxr.h>
#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <optional>

namespace ptb {

struct DepthView {
    XrPosef pose;
    XrFovf fov;
};

struct RoomDepth {
    std::array<DepthView,2> views;
    float nearZ, farZ;
    // Two 64 x 64 Vulkan depth layers in left, right order. Row zero is the top.
    std::array<float,8192> samples;
};

struct Obstruction {
    bool blocked;
    float scale; // Scale the head-to-centre vector only, preserving size and pose axes.
};

namespace room_depth {
using Vec = XrVector3f;

inline Vec delta(Vec a, Vec b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
inline Vec cross(Vec a, Vec b) {
    return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
}
inline Vec rotate(XrQuaternionf q, Vec p) {
    const Vec axis{q.x,q.y,q.z};
    const auto a = cross(axis,p), b = cross(axis,a);
    return {p.x+2*(q.w*a.x+b.x), p.y+2*(q.w*a.y+b.y), p.z+2*(q.w*a.z+b.z)};
}
inline bool valid(XrPosef pose) {
    const auto p = pose.position;
    const auto q = pose.orientation;
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
           std::abs(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w - 1) < .001f;
}

struct Camera {
    Vec centre, across, up;
    float left, right, top, bottom, travel, farEdge;

    // Mirrors XrSwapchainImageVulkanKHR and XrFovf. Use the actual signed
    // FOV spans so asymmetric and flipped depth views both project correctly.
    bool set(const DepthView& view, Vec panel, Vec horizontal, Vec vertical, Vec motion) {
        if (!valid(view.pose)) return false;
        const auto q = view.pose.orientation;
        const XrQuaternionf inverse{-q.x,-q.y,-q.z,q.w};
        centre = rotate(inverse,delta(panel,view.pose.position));
        across = rotate(inverse,horizontal);
        up = rotate(inverse,vertical);
        travel = -rotate(inverse,motion).z;
        farEdge = -centre.z + .5f*(std::abs(across.z) + std::abs(up.z));
        const auto& f = view.fov;
        for (auto a : {f.angleLeft,f.angleRight,f.angleUp,f.angleDown})
            if (!(std::abs(a) < 1.57079633f)) return false;
        left = std::tan(f.angleLeft);
        right = std::tan(f.angleRight);
        top = std::tan(f.angleUp);
        bottom = std::tan(f.angleDown);
        return std::isfinite(travel) && std::isfinite(farEdge) && travel > .01f &&
               std::abs(right-left) > .001f && std::abs(top-bottom) > .001f;
    }

    struct Probe { int pixel; float gap, shift; };
    std::optional<Probe> sample(const RoomDepth& room, int eye, float x, float y, float invFar) const {
        const float z = -(centre.z + x*across.z + y*up.z);
        if (!(z > room.nearZ && std::isfinite(z))) return {};
        const float u = ((centre.x + x*across.x + y*up.x)/z - left)/(right-left);
        const float v = (top - (centre.y + x*across.y + y*up.y)/z)/(top-bottom);
        if (!(u>=0 && u<1 && v>=0 && v<1)) return {};
        const int px = static_cast<int>(v*64)*64 + static_cast<int>(u*64);
        const float d = room.samples[4096*eye+px];
        // Ignore clipped / cleared texels. XR_META_environment_depth gives
        // perspective depth along camera -Z, not range along a unit ray.
        if (!(d>0 && d<1)) return {};
        const float depth = 1.f/((1.f-d)/room.nearZ + d*invFar);
        if (!std::isfinite(depth)) return {};
        // Test the actual point for occlusion, but allow room for the
        // entire tilted rectangle when translating it in front of a wall.
        return Probe{px,z-depth,(farEdge+.12f-depth)/travel};
    }
};
} // namespace room_depth

// All poses and the head point must share the acquisition's reference space.
// Unknown coverage is distinct from a measured, unobstructed panel.
inline std::optional<Obstruction> obstruction(const RoomDepth& room, XrPosef panel,
                                              float width, XrVector3f head) {
    if (!(room.nearZ > 0 && std::isfinite(room.nearZ)) ||
        std::isnan(room.farZ) || room.farZ == room.nearZ ||
        !(width > 0 && std::isfinite(width)) || !room_depth::valid(panel)) return {};
    const float invFar = room.farZ < room.nearZ ? 0.f : 1.f/room.farZ;
    const auto motion = room_depth::delta(panel.position,head);
    const auto across = room_depth::rotate(panel.orientation,{width,0,0});
    const auto up = room_depth::rotate(panel.orientation,{0,width*9/16,0});
    std::array<room_depth::Camera,2> cameras;
    for (int i=0; i<2; ++i)
        if (!cameras[i].set(room.views[i],panel.position,across,up,motion)) return {};

    constexpr int cols = 9, rows = 5, count = cols*rows;
    std::array<std::bitset<4096>,2> pixels{};
    std::array<float,count> scales{};
    int observed = 0, blocked = 0;
    for (int j=0; j<rows; ++j) for (int i=0; i<cols; ++i) {
        const float x = (i+.5f)/cols-.5f, y = (j+.5f)/rows-.5f;
        const auto l = cameras[0].sample(room,0,x,y,invFar);
        const auto r = cameras[1].sample(room,1,x,y,invFar);
        if (!l || !r) continue;
        // At depth discontinuities the eyes may disagree about foreground.
        // Use the shift along the *same* head-to-panel vector in both views.
        const float a = l->gap/cameras[0].travel, b = r->gap/cameras[1].travel;
        if (std::max(l->gap,r->gap) > .05f &&
            std::abs(a-b)*std::min(cameras[0].travel,cameras[1].travel) > .1f) continue;
        pixels[0].set(l->pixel);
        pixels[1].set(r->pixel);
        ++observed;
        if (std::min(l->gap,r->gap) <= .05f) continue;
        scales[blocked++] = std::clamp(1.f-.5f*(l->shift+r->shift),0.f,1.f);
    }
    // Require a majority of the panel and enough independent texels. A
    // small patch or a few stray hand samples cannot move the whole panel.
    if (observed < 25 || pixels[0].count()<12 || pixels[1].count()<12) return {};
    if (blocked < count/3) return Obstruction{false,1.f};
    // Ignore isolated nearer outliers even when a broad wall is present.
    std::sort(scales.begin(),scales.begin()+blocked);
    return Obstruction{true,scales[observed/5]};
}

} // namespace ptb
