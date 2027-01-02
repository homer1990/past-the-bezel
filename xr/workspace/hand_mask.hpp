// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include "orbit.hpp"

namespace ptb {

// Append one hand from the current tracking frame. Positions stay in
// OpenXR LOCAL metres. u == -2 marks transparent, depth-writing triangles.
void appendHandMask(std::vector<OrbitVertex>& out,
                    const std::array<XrHandJointLocationEXT, XR_HAND_JOINT_COUNT_EXT>& joints);

} // namespace ptb
