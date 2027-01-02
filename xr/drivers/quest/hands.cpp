// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifdef XR_USE_PLATFORM_ANDROID
#include "hands.hpp"
#ifdef PTB_ORBIT
#include "workspace/arm.hpp"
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
#ifdef PTB_ORBIT
    joints = {};
    reach_ = {};
#endif
}

void Hands::read(Input& input, XrSpace local, XrTime time) {
    constexpr auto tracked = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT |
                             XR_SPACE_LOCATION_POSITION_TRACKED_BIT | XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
    constexpr auto system = XR_HAND_TRACKING_AIM_SYSTEM_GESTURE_BIT_FB | XR_HAND_TRACKING_AIM_MENU_PRESSED_BIT_FB;
    const XrHandJointsLocateInfoEXT info{XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT, nullptr, local, time};
#ifdef PTB_ORBIT
    joints = {};
    bool systemGesture = false;
#endif
    for (int i = 0; i < 2; ++i) {
        auto& hand = input.hands[i];
        auto& pinch = pinch_[i];
        if (hand.optical) hand = {};
#ifdef PTB_ORBIT
        hand.palmSample.reset();
        hand.legacyPalm.reset();
        hand.buttonPinch = false;
        hand.wipeKnuckle.reset();
        hand.trackingGap = false;
#endif
        if (hand.aim || !trackers_[i]) {
#ifdef PTB_ORBIT
            reach_[i].cancel();
#endif
            pinch = Pinch::blocked;
            continue;
        }

        std::array<XrHandJointLocationEXT, XR_HAND_JOINT_COUNT_EXT> located{};
        XrHandTrackingAimStateFB aim{};
        aim.type = XR_TYPE_HAND_TRACKING_AIM_STATE_FB;
        XrHandJointLocationsEXT locations{XR_TYPE_HAND_JOINT_LOCATIONS_EXT, &aim, XR_FALSE,
                                          XR_HAND_JOINT_COUNT_EXT, located.data()};
        const auto& palm = located[XR_HAND_JOINT_PALM_EXT];
        const auto result = locate_(trackers_[i], &info, &locations);
        if (result != XR_SUCCESS || !locations.isActive) {
#ifdef PTB_ORBIT
            reach_[i].cancel();
            hand.trackingGap = result == XR_SUCCESS && !(aim.status & system);
#endif
            pinch = Pinch::blocked;
            continue;
        }
#ifdef PTB_ORBIT
        joints[i] = located;
        systemGesture |= (aim.status & system) != 0;
#endif
        if (aim.status & system) {
            pinch = Pinch::blocked;
            continue;
        }

        const auto position = [&](int joint, bool inferred = false) -> std::optional<XrVector3f> {
            const auto& j = located[joint];
            const auto flags = XR_SPACE_LOCATION_POSITION_VALID_BIT |
                               (inferred ? 0 : XR_SPACE_LOCATION_POSITION_TRACKED_BIT);
            if ((j.locationFlags & flags) != flags) return {};
            const auto& p = j.pose.position;
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return {};
            return p;
        };
        const bool palmTracked = (palm.locationFlags & tracked) == tracked && valid(palm.pose);
#ifdef PTB_ORBIT
        // Keep the frame on tracked wrist and knuckles. The runtime can
        // still estimate curled fingertips when they disappear into a fist.
        if (const auto wrist = position(XR_HAND_JOINT_WRIST_EXT)) {
            constexpr int proximal[] = {XR_HAND_JOINT_INDEX_PROXIMAL_EXT, XR_HAND_JOINT_MIDDLE_PROXIMAL_EXT,
                                        XR_HAND_JOINT_RING_PROXIMAL_EXT, XR_HAND_JOINT_LITTLE_PROXIMAL_EXT};
            constexpr int tip[] = {XR_HAND_JOINT_INDEX_TIP_EXT, XR_HAND_JOINT_MIDDLE_TIP_EXT,
                                   XR_HAND_JOINT_RING_TIP_EXT, XR_HAND_JOINT_LITTLE_TIP_EXT};
            std::array<XrVector3f, 4> knuckles{};
            FingerTips tips{};
            bool complete = true;
            for (int f = 0; f < 4; ++f) {
                const auto k = position(proximal[f], f == 1 || f == 2);
                if (!k) {
                    complete = false;
                    continue;
                }
                knuckles[f] = *k;
                tips[f] = position(tip[f], true);
            }
            // Both rays of a two-finger swipe need tracked joints. Estimates
            // are still useful for the curled ring and little fingers.
            const bool middleTracked = position(proximal[1]) && position(tip[1]);
            const ReachSample::Thumb thumb{position(XR_HAND_JOINT_THUMB_METACARPAL_EXT,true),
                                            position(XR_HAND_JOINT_THUMB_TIP_EXT,true),
                                            position(XR_HAND_JOINT_THUMB_TIP_EXT).has_value()};
            hand.palmSample = reach_[i].update(*wrist, knuckles, tips, complete,
                                               position(tip[0]).has_value(), middleTracked,
                                               thumb,position(proximal[3],true));
            if (hand.palmSample && hand.palmSample->shape == Hand::PalmSample::spread) {
                const auto arm = input.head ? armAim(*input.head,i,*wrist) : std::nullopt;
                if (arm) hand.palmSample->aim = *arm;
                else hand.palmSample->shape = Hand::PalmSample::open;
            }
            if (complete) {
                // A fist can assert the runtime's index pinch bit before
                // the grip detector has even seen a target.
                int extended = 0;
                const auto fromWrist = [&](XrVector3f p) {
                    return std::hypot(p.x-wrist->x, p.y-wrist->y, p.z-wrist->z);
                };
                for (int f = 1; f < 4; ++f) {
                    if (tips[f] && fromWrist(*tips[f]) > 1.32f * fromWrist(knuckles[f])) ++extended;
                }
                constexpr auto competing = XR_HAND_TRACKING_AIM_MIDDLE_PINCHING_BIT_FB |
                    XR_HAND_TRACKING_AIM_RING_PINCHING_BIT_FB | XR_HAND_TRACKING_AIM_LITTLE_PINCHING_BIT_FB;
                const bool closing = hand.palmSample && hand.palmSample->shape == Hand::PalmSample::fist;
                hand.buttonPinch = !closing && extended >= 2 && !(aim.status & competing);
                if (palmTracked)
                    hand.legacyPalm = sampleLegacyPalm(palm.pose, *wrist, knuckles, tips);
                if (palmTracked && extended == 3 && position(tip[0]) &&
                    !(aim.status & (competing | XR_HAND_TRACKING_AIM_INDEX_PINCHING_BIT_FB))) {
                    if (fromWrist(*tips[0]) > 1.32f * fromWrist(knuckles[0]))
                        hand.wipeKnuckle = position(proximal[1]);
                }
            }
        } else reach_[i].cancel();
        hand.trackingGap = !hand.palmSample || hand.palmSample->shape == Hand::PalmSample::obscured;
#endif
        if (!palmTracked || !(aim.status & XR_HAND_TRACKING_AIM_VALID_BIT_FB) || !valid(aim.aimPose)) {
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
    if (systemGesture) {
        reach_ = {};
        for (auto& hand : input.hands) {
            hand.palmSample.reset();
            hand.legacyPalm.reset();
            hand.buttonPinch = false;
            hand.wipeKnuckle.reset();
            hand.trackingGap = false;
        }
    }
#endif
}

} // namespace ptb::detail
#endif
