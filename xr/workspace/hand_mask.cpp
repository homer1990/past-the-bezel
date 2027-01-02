// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "hand_mask.hpp"

#include <algorithm>
#include <cmath>

namespace ptb {
namespace {
using Vec = XrVector3f;
using Mesh = std::vector<OrbitVertex>;
using Joints = std::array<XrHandJointLocationEXT, XR_HAND_JOINT_COUNT_EXT>;

Vec operator+(Vec a, Vec b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
Vec operator-(Vec a, Vec b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
Vec operator*(Vec v, float s) { return {v.x*s,v.y*s,v.z*s}; }
Vec cross(Vec a, Vec b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
float length(Vec v) { return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z); }

bool tracked(const XrHandJointLocationEXT& j) {
    constexpr auto flags = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_POSITION_TRACKED_BIT;
    if ((j.locationFlags & flags) != flags) return false;
    const auto p = j.pose.position;
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}

float radius(const XrHandJointLocationEXT& j, float fallback) {
    // A bad radius must not punch a large hole in the scene.
    return j.radius >= .004f && j.radius <= 1.65f*fallback ? j.radius : fallback;
}

OrbitVertex vertex(Vec p) { return {p.x,p.y,p.z,-2,0,0,0,0}; }

void quad(Mesh& out, Vec a, Vec b, Vec c, Vec d) {
    out.insert(out.end(), {vertex(a),vertex(b),vertex(c),vertex(a),vertex(c),vertex(d)});
}

// The rounded ends overlap at bent joints and close the silhouette when
// viewed along a pointing finger. The last cap ends one radius past its tip.
void bone(Mesh& out, Vec a, float ra, Vec b, float rb) {
    const float distance = length(b-a);
    if (!(distance > .002f && distance < .09f)) return;
    const Vec axis = (b-a)*(1/distance);
    const Vec side = cross(axis, std::abs(axis.y)<.8f ? Vec{0,1,0} : Vec{1,0,0});
    const Vec x = side*(1/length(side)), y = cross(axis,x);
    constexpr float s = .70710678f;
    const Vec ring[]{x,(x+y)*s,y,(y-x)*s,x*(-1),(x+y)*(-s),y*(-1),(x-y)*s,x};
    for (int i=0; i<8; ++i) {
        const Vec u = ring[i], v = ring[i+1];
        quad(out,a+u*ra,a+v*ra,b+v*rb,b+u*rb);
        auto cap = [&](Vec p, float r, Vec dir) {
            const Vec m = p+(u+dir)*(r*s), n = p+(v+dir)*(r*s);
            quad(out,p+u*r,p+v*r,n,m);
            out.insert(out.end(), {vertex(m),vertex(n),vertex(p+dir*r)});
        };
        cap(a,ra,axis*(-1));
        cap(b,rb,axis);
    }
}

// Join the wrist and knuckles with a closed volume. The thumb web reaches
// only to the base of the thumb, leaving the space between fingers clear.
void palm(Mesh& out, const Joints& joints, const std::array<bool, XR_HAND_JOINT_COUNT_EXT>& live) {
    constexpr int index = XR_HAND_JOINT_INDEX_PROXIMAL_EXT, little = XR_HAND_JOINT_LITTLE_PROXIMAL_EXT;
    constexpr int thumb = XR_HAND_JOINT_THUMB_PROXIMAL_EXT;
    if (!live[index] || !live[little]) return;
    const Vec w = joints[XR_HAND_JOINT_WRIST_EXT].pose.position;
    const Vec a = joints[index].pose.position, b = joints[little].pose.position;
    const Vec forward = (a+b)*.5f-w;
    const float span = length(a-b);
    const Vec normal = cross(a-b,forward);
    if (span < .025f || span > .105f || length(normal) < .001f ||
        length(a-w) > .145f || length(b-w) > .145f) return;
    const Vec n = normal*(1/length(normal));
    const Vec side = (a-b)*(1/span);
    const Vec middle = w+forward*.5f;
    const float thickness = live[XR_HAND_JOINT_PALM_EXT] ?
        radius(joints[XR_HAND_JOINT_PALM_EXT],.014f) : .014f;
    struct Edge { Vec p; float r; };
    std::array<Edge,8> rim{};
    int count = 0;
    const float wrist = radius(joints[XR_HAND_JOINT_WRIST_EXT],.017f);
    rim[count++] = {w+side*(span*.4f),wrist};
    if (live[thumb] && length(joints[thumb].pose.position-middle) < .10f) {
        rim[count++] = {joints[thumb].pose.position,radius(joints[thumb],.011f)};
        rim[count++] = {w*.35f+a*.65f+side*.008f,thickness};
    }
    rim[count++] = {a+side*radius(joints[index],.010f),.010f};
    for (int i : {XR_HAND_JOINT_MIDDLE_PROXIMAL_EXT,XR_HAND_JOINT_RING_PROXIMAL_EXT}) {
        if (live[i] && length(joints[i].pose.position-(a+b)*.5f) < .06f)
            rim[count++] = {joints[i].pose.position,radius(joints[i],.010f)};
    }
    rim[count++] = {b-side*radius(joints[little],.008f),.009f};
    rim[count++] = {w-side*(span*.4f),wrist};
    for (int i=0; i<count; ++i) {
        const auto p = rim[i], q = rim[(i+1)%count];
        quad(out,p.p+n*p.r,q.p+n*q.r,q.p-n*q.r,p.p-n*p.r);
        for (float sign : {-1.f,1.f}) {
            out.insert(out.end(), {vertex(middle+n*(sign*thickness)),
                                   vertex(p.p+n*(sign*p.r)),vertex(q.p+n*(sign*q.r))});
        }
    }
}
} // namespace

void appendHandMask(std::vector<OrbitVertex>& out, const Joints& joints) {
    const auto& wrist = joints[XR_HAND_JOINT_WRIST_EXT];
    if (!tracked(wrist)) return;
    std::array<bool,XR_HAND_JOINT_COUNT_EXT> live{};
    for (int i=0; i<XR_HAND_JOINT_COUNT_EXT; ++i) {
        live[i] = tracked(joints[i]) && length(joints[i].pose.position-wrist.pose.position) < .28f;
    }
    palm(out,joints,live);
    // Each OpenXR chain is contiguous, including the thumb's three bones
    // from its metacarpal. Never bridge a missing or untracked joint.
    for (int tip : {XR_HAND_JOINT_THUMB_TIP_EXT, XR_HAND_JOINT_INDEX_TIP_EXT,
                    XR_HAND_JOINT_MIDDLE_TIP_EXT, XR_HAND_JOINT_RING_TIP_EXT,
                    XR_HAND_JOINT_LITTLE_TIP_EXT}) {
        const float scale = tip==XR_HAND_JOINT_THUMB_TIP_EXT ? 1.2f :
                            tip==XR_HAND_JOINT_LITTLE_TIP_EXT ? .85f : 1.f;
        constexpr float fallback[]{.010f,.009f,.008f,.007f};
        for (int i=0; i<3; ++i) {
            const int j = tip-3+i;
            if (!live[j] || !live[j+1]) continue;
            bone(out,joints[j].pose.position,radius(joints[j],scale*fallback[i]),
                 joints[j+1].pose.position,radius(joints[j+1],scale*fallback[i+1]));
        }
    }
}
} // namespace ptb
