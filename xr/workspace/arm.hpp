// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include "panel/placement.hpp"
#include <cmath>

namespace ptb {

// Hand tracking provides the wrist. Approximate the shoulder from headset
// yaw alone so looking up or tilting the head doesn't tilt the arm with it.
// The open hand selects the gesture. Its fingers never steer this ray.
inline std::optional<XrPosef> armAim(const XrPosef& head, int hand, XrVector3f wrist) {
    const auto q = head.orientation;
    const float x = 2*(q.x*q.z + q.w*q.y), z = 1 - 2*(q.x*q.x + q.y*q.y);
    const float horizontal = std::hypot(x,z);
    if (!(horizontal > .1f)) return {};
    const float side = hand == 0 ? -.17f : .17f;
    const XrVector3f shoulder{
        head.position.x + (side*z + .075f*x)/horizontal,
        head.position.y - .20f,
        head.position.z + (.075f*z - side*x)/horizontal
    };
    const float dx = wrist.x-shoulder.x, dy = wrist.y-shoulder.y, dz = wrist.z-shoulder.z;
    const float distance = std::hypot(dx,dy,dz);
    if (!(distance > .20f)) return {};
    const float w = distance - dz, norm = std::hypot(dx,dy,w);
    if (!(norm > .0001f)) return {};
    return XrPosef{{dy/norm,-dx/norm,0,w/norm},wrist};
}

} // namespace ptb
