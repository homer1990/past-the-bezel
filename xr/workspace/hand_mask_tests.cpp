// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "hand_mask.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace ptb;
using Hand = std::array<XrHandJointLocationEXT,XR_HAND_JOINT_COUNT_EXT>;
using Mesh = std::vector<OrbitVertex>;

void expect(bool pass, const char* message) {
    if (!pass) throw std::runtime_error(message);
}

Hand openHand(float side) {
    Hand joints{};
    auto place = [&](int i, float x, float y, float radius = 0) {
        joints[i].locationFlags = XR_SPACE_LOCATION_POSITION_VALID_BIT |
                                  XR_SPACE_LOCATION_POSITION_TRACKED_BIT;
        joints[i].pose.position = {x*side,y,-.55f};
        joints[i].radius = radius;
    };
    place(XR_HAND_JOINT_WRIST_EXT,0,0);
    place(XR_HAND_JOINT_PALM_EXT,0,.045f,.014f);
    for (int i=0; i<4; ++i) {
        place(XR_HAND_JOINT_THUMB_METACARPAL_EXT+i,.023f+.02f*i,.022f+.01f*i);
        for (int f=0; f<4; ++f)
            place(XR_HAND_JOINT_INDEX_PROXIMAL_EXT+5*f+i,(1.5f-f)*(.022f+i*.006f),.09f+i*.025f);
    }
    return joints;
}

// Orthographic sightline along -Z. Test the actual triangles, including
// the spaces between fingers where the launcher should still be visible.
bool covers(const Mesh& mesh, float x, float y) {
    auto edge = [&](const OrbitVertex& p, const OrbitVertex& q) {
        return (q.x-p.x)*(y-p.y)-(q.y-p.y)*(x-p.x);
    };
    for (size_t i=0; i<mesh.size(); i+=3) {
        const auto& a = mesh[i];
        const auto& b = mesh[i+1];
        const auto& c = mesh[i+2];
        const float u = edge(a,b), v = edge(b,c), w = edge(c,a);
        if (std::abs(u+v+w) < 1e-10f) continue;
        if ((u>=0 && v>=0 && w>=0) || (u<=0 && v<=0 && w<=0)) return true;
    }
    return false;
}

void silhouette() {
    Mesh mesh;
    const auto hand = openHand(1);
    appendHandMask(mesh,hand);
    expect(!mesh.empty() && mesh.size()%3==0 && mesh.size()<=3200, "Invalid hand mesh budget");
    for (auto v : mesh) {
        expect(v.u == -2 && std::abs(v.z+.55f)<.02f &&
               std::abs(v.x)<.10f && std::abs(v.y)<.18f, "Hand mask escaped LOCAL bounds");
    }
    expect(covers(mesh,0,.045f) && covers(mesh,-.024f,.025f), "Hole in palm");
    expect(covers(mesh,.037f,.043f) && covers(mesh,.081f,.051f), "Missing thumb or web");
    expect(covers(mesh,.060f,.167f) && covers(mesh,-.02f,.165f), "Missing fingertips");
    expect(!covers(mesh,.039f,.155f) && !covers(mesh,0,.14f), "Finger gaps covered");
    expect(!covers(mesh,.061f,.09f), "Thumb web extended to index tip");
    const auto before = mesh.size();
    appendHandMask(mesh,openHand(-1));
    expect(mesh.size()==before*2 && covers(mesh,-.081f,.051f) && covers(mesh,.081f,.051f),
           "Mirrored second hand overwrote the first");
}

void sideView() {
    auto hand = openHand(1);
    // Bend two index segments toward the eye. Seen from the side they
    // must meet the knuckle without filling the empty inside of the bend.
    hand[XR_HAND_JOINT_INDEX_DISTAL_EXT].pose.position = {.042f,.115f,-.525f};
    hand[XR_HAND_JOINT_INDEX_TIP_EXT].pose.position = {.042f,.115f,-.5f};
    Mesh mesh;
    appendHandMask(mesh,hand);
    expect(covers(mesh,.042f,.115f), "Hole in pointing fingertip");
    for (auto& v : mesh) v.x = v.z+.55f;
    expect(covers(mesh,.03f,.115f) && covers(mesh,0,.115f), "Gap in bent finger");
    expect(!covers(mesh,.03f,.09f), "Bent finger extended through empty space");
    expect(covers(mesh,.011f,.045f) && covers(mesh,-.011f,.045f),
           "Palm vanished edge-on");
}

void tracking() {
    Mesh mesh;
    appendHandMask(mesh,{});
    Hand hand = openHand(1);
    hand[XR_HAND_JOINT_WRIST_EXT].locationFlags = XR_SPACE_LOCATION_POSITION_VALID_BIT;
    appendHandMask(mesh,hand);
    expect(mesh.empty(), "Inactive or untracked hand left an occluder");

    hand = openHand(1);
    auto& tip = hand[XR_HAND_JOINT_INDEX_TIP_EXT];
    tip.radius = .010f;
    appendHandMask(mesh,hand);
    expect(covers(mesh,.060f,.174f), "Tracked fingertip radius was ignored");
    mesh.clear();
    tip.locationFlags = XR_SPACE_LOCATION_POSITION_VALID_BIT;
    hand[XR_HAND_JOINT_RING_INTERMEDIATE_EXT].pose.position.x = std::numeric_limits<float>::quiet_NaN();
    hand[XR_HAND_JOINT_THUMB_TIP_EXT].pose.position.x = 2;
    hand[XR_HAND_JOINT_PALM_EXT].radius = std::numeric_limits<float>::infinity();
    hand[XR_HAND_JOINT_MIDDLE_TIP_EXT].radius = 3;
    hand[XR_HAND_JOINT_LITTLE_DISTAL_EXT].pose.position =
        hand[XR_HAND_JOINT_LITTLE_INTERMEDIATE_EXT].pose.position;
    appendHandMask(mesh,hand);
    expect(!covers(mesh,.060f,.165f) && covers(mesh,.020f,.165f),
           "Partial loss hid the wrong finger");
    for (auto v : mesh) {
        expect(std::abs(v.x)<.1f && std::abs(v.y)<.18f && std::abs(v.z+.55f)<.02f,
               "Malformed joint produced a nonfinite or oversized mask");
    }
}
} // namespace

int main() {
    silhouette();
    sideView();
    tracking();
    std::cout << "PASS hand occlusion geometry and tracking loss\n";
}
