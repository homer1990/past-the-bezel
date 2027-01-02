// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifdef XR_USE_PLATFORM_ANDROID
#include "hands.hpp"
#ifdef PTB_ORBIT
#include "workspace/palm.hpp"
#endif

#include <cmath>
#include <stdexcept>

namespace ptb::detail {
namespace {
template<typename T>
T load(XrInstance instance, const char* name) {
    PFN_xrVoidFunction function{};
    if (xrGetInstanceProcAddr(instance, name, &function) != XR_SUCCESS || !function)
        throw std::runtime_error("Hand tracking functions unavailable");
    return reinterpret_cast<T>(function);
}

bool valid(const XrPosef& pose) {
    const auto& p = pose.position;
    const auto& q = pose.orientation;
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
           std::abs(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w - 1.f) < 0.02f;
}
} // namespace

Hands::~Hands() {
    close();
}

void Hands::close() {
    for (auto& tracker : trackers_) {
        if (tracker) destroy_(tracker);
        tracker = XR_NULL_HANDLE;
    }
    cancel();
}

void Hands::open(XrInstance instance, XrSession session) {
    if (trackers_[0]) throw std::logic_error("Hand tracking already open");
    auto create = load<PFN_xrCreateHandTrackerEXT>(instance, "xrCreateHandTrackerEXT");
    destroy_ = load<PFN_xrDestroyHandTrackerEXT>(instance, "xrDestroyHandTrackerEXT");
    locate_ = load<PFN_xrLocateHandJointsEXT>(instance, "xrLocateHandJointsEXT");
    for (int i = 0; i < 2; ++i) {
        const XrHandTrackerCreateInfoEXT info{XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT, nullptr,
            i ? XR_HAND_RIGHT_EXT : XR_HAND_LEFT_EXT, XR_HAND_JOINT_SET_DEFAULT_EXT};
        const auto result = create(session, &info, &trackers_[i]);
        if (XR_FAILED(result)) trackers_[i] = XR_NULL_HANDLE;
        if (result != XR_SUCCESS || !trackers_[i]) {
            close();
            throw std::runtime_error("Cannot start hand tracking");
        }
    }
}

void Hands::cancel() {
    pinch_.fill(Pinch::blocked);
}

void Hands::read(Input& input, XrSpace local, XrTime time) {
    constexpr auto tracked = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT |
                             XR_SPACE_LOCATION_POSITION_TRACKED_BIT | XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
    constexpr auto system = XR_HAND_TRACKING_AIM_SYSTEM_GESTURE_BIT_FB | XR_HAND_TRACKING_AIM_MENU_PRESSED_BIT_FB;
    const XrHandJointsLocateInfoEXT info{XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT, nullptr, local, time};
#ifdef PTB_ORBIT
    bool systemGesture = false;
#endif
    for (int i = 0; i < 2; ++i) {
        auto& hand = input.hands[i];
        auto& pinch = pinch_[i];
        if (hand.optical) hand = {};
#ifdef PTB_ORBIT
        hand.palmSample.reset();
#endif
        if (hand.aim || !trackers_[i]) {
            pinch = Pinch::blocked;
            continue;
        }

        XrHandJointLocationEXT joints[XR_HAND_JOINT_COUNT_EXT]{};
        XrHandTrackingAimStateFB aim{};
        aim.type = XR_TYPE_HAND_TRACKING_AIM_STATE_FB;
        XrHandJointLocationsEXT locations{XR_TYPE_HAND_JOINT_LOCATIONS_EXT, &aim, XR_FALSE,
                                          XR_HAND_JOINT_COUNT_EXT, joints};
        const auto& palm = joints[XR_HAND_JOINT_PALM_EXT];
        if (locate_(trackers_[i], &info, &locations) != XR_SUCCESS || !locations.isActive) {
            pinch = Pinch::blocked;
            continue;
        }
#ifdef PTB_ORBIT
        systemGesture |= (aim.status & system) != 0;
#endif
        if ((aim.status & system) || (palm.locationFlags & tracked) != tracked || !valid(palm.pose)) {
            pinch = Pinch::blocked;
            continue;
        }

        const auto position = [&](int joint) -> std::optional<XrVector3f> {
            const auto& j = joints[joint];
            constexpr auto flags = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_POSITION_TRACKED_BIT;
            if ((j.locationFlags & flags) != flags) return {};
            const auto& p = j.pose.position;
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return {};
            return p;
        };
#ifdef PTB_ORBIT
        // A closed hand may have a fully tracked skeleton but no pinch ray.
        if (const auto wrist = position(XR_HAND_JOINT_WRIST_EXT)) {
            constexpr int proximal[] = {XR_HAND_JOINT_INDEX_PROXIMAL_EXT, XR_HAND_JOINT_MIDDLE_PROXIMAL_EXT,
                                        XR_HAND_JOINT_RING_PROXIMAL_EXT, XR_HAND_JOINT_LITTLE_PROXIMAL_EXT};
            constexpr int tip[] = {XR_HAND_JOINT_INDEX_TIP_EXT, XR_HAND_JOINT_MIDDLE_TIP_EXT,
                                   XR_HAND_JOINT_RING_TIP_EXT, XR_HAND_JOINT_LITTLE_TIP_EXT};
            std::array<XrVector3f, 4> knuckles{}, tips{};
            bool complete = true;
            for (int f = 0; f < 4; ++f) {
                const auto k = position(proximal[f]), t = position(tip[f]);
                if (!k || !t) {
                    complete = false;
                    break;
                }
                knuckles[f] = *k;
                tips[f] = *t;
            }
            if (complete) hand.palmSample = samplePalm(palm.pose, *wrist, knuckles, tips);
        }
#endif
        if (!(aim.status & XR_HAND_TRACKING_AIM_VALID_BIT_FB) || !valid(aim.aimPose)) {
            pinch = Pinch::blocked;
            continue;
        }
        hand.optical = true;
        hand.aim = aim.aimPose;
        hand.palm = palm.pose.position;
        hand.wrist = position(XR_HAND_JOINT_WRIST_EXT);
        hand.indexTip = position(XR_HAND_JOINT_INDEX_TIP_EXT);

        // One neutral sample arms both gestures. Never turn a held pinch
        // into a new command after tracking loss, focus changes or a menu.
        const bool index = aim.status & XR_HAND_TRACKING_AIM_INDEX_PINCHING_BIT_FB;
        const bool middle = aim.status & XR_HAND_TRACKING_AIM_MIDDLE_PINCHING_BIT_FB;
        if (!index && !middle) {
            pinch = Pinch::ready;
        } else if (pinch == Pinch::ready) {
            pinch = index ? Pinch::grabbing : Pinch::blocked;
            if (!index) hand.center = true;
        } else if (!index) {
            pinch = Pinch::blocked;
        }
        hand.grip = pinch == Pinch::grabbing ? 1.f : 0.f;
    }
#ifdef PTB_ORBIT
    if (systemGesture) for (auto& hand : input.hands) hand.palmSample.reset();
#endif
}

} // namespace ptb::detail
#endif
