// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <openxr/openxr.h>
#include <vector>

namespace ptb::detail {

struct Extensions {
    bool hands = false, room = false;
#ifdef PTB_ORBIT
    bool depth = false;
#endif
    void append(std::vector<const char*>& names, const auto& supports) {
        hands = supports(XR_EXT_HAND_TRACKING_EXTENSION_NAME) &&
                supports(XR_FB_HAND_TRACKING_AIM_EXTENSION_NAME);
        if (hands) {
            names.push_back(XR_EXT_HAND_TRACKING_EXTENSION_NAME);
            names.push_back(XR_FB_HAND_TRACKING_AIM_EXTENSION_NAME);
        }
#ifdef PTB_ROOM
        room = supports(XR_FB_PASSTHROUGH_EXTENSION_NAME);
        if (room) names.push_back(XR_FB_PASSTHROUGH_EXTENSION_NAME);
#ifdef PTB_ORBIT
        depth = room && supports(XR_META_ENVIRONMENT_DEPTH_EXTENSION_NAME);
        if (depth) names.push_back(XR_META_ENVIRONMENT_DEPTH_EXTENSION_NAME);
#endif
#endif
    }
};
} // namespace ptb::detail
