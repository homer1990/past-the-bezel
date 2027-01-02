// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include "panel/placement.hpp"
#ifdef PTB_ORBIT
#include "workspace/reach_sample.hpp"
#endif

namespace ptb::detail {

class Hands final {
public:
    Hands() = default;
    ~Hands();
    Hands(const Hands&) = delete;
    Hands& operator=(const Hands&) = delete;

    void open(XrInstance instance, XrSession session);
    void read(Input& input, XrSpace local, XrTime time);
    void cancel();
#ifdef PTB_ORBIT
    std::array<std::array<XrHandJointLocationEXT, XR_HAND_JOINT_COUNT_EXT>, 2> joints{};
#endif

private:
    enum class Pinch { blocked, ready, grabbing };
    std::array<Pinch, 2> pinch_{};
#ifdef PTB_ORBIT
    std::array<ReachSample, 2> reach_{};
#endif
    std::array<XrHandTrackerEXT, 2> trackers_{};
    PFN_xrDestroyHandTrackerEXT destroy_{};
    PFN_xrLocateHandJointsEXT locate_{};
    void close();
};

} // namespace ptb::detail
