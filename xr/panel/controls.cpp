// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#ifdef XR_USE_PLATFORM_ANDROID
#include "controls.hpp"
#include "vulkan.hpp"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace ptb::detail {

Controls::~Controls() {
    for (auto space : rays_) if (space) xrDestroySpace(space);
    if (view_) xrDestroySpace(view_);
    if (set_) xrDestroyActionSet(set_); // Also destroys the actions it owns.
}

void Controls::open(XrInstance instance, XrSession session) {
    auto path = [instance](const std::string& value) {
        XrPath result{};
        check(xrStringToPath(instance, value.c_str(), &result), "Resolve controller path");
        return result;
    };
    const std::string users[] = {"/user/hand/left", "/user/hand/right"};
    for (int i = 0; i < 2; ++i) hands_[i] = path(users[i]);

    XrActionSetCreateInfo setInfo{XR_TYPE_ACTION_SET_CREATE_INFO};
    std::strcpy(setInfo.actionSetName, "panel");
    std::strcpy(setInfo.localizedActionSetName, "Panel controls");
    check(xrCreateActionSet(instance, &setInfo, &set_), "Create panel controls");
    auto action = [this](const char* name, const char* label, XrActionType type) {
        XrActionCreateInfo info{XR_TYPE_ACTION_CREATE_INFO};
        std::snprintf(info.actionName, sizeof(info.actionName), "%s", name);
        std::snprintf(info.localizedActionName, sizeof(info.localizedActionName), "%s", label);
        info.actionType = type;
        info.countSubactionPaths = 2;
        info.subactionPaths = hands_;
        XrAction result{};
        check(xrCreateAction(set_, &info, &result), "Create controller action");
        return result;
    };
    aim_ = action("aim", "Point at panel", XR_ACTION_TYPE_POSE_INPUT);
    grab_ = action("grab", "Move panel", XR_ACTION_TYPE_FLOAT_INPUT);
    stick_ = action("stick", "Change size or depth", XR_ACTION_TYPE_VECTOR2F_INPUT);
    center_ = action("center", "Recenter panel", XR_ACTION_TYPE_BOOLEAN_INPUT);
    pause_ = action("pause", "Pause or resume", XR_ACTION_TYPE_BOOLEAN_INPUT);

    std::vector<XrActionSuggestedBinding> bindings;
    for (int i = 0; i < 2; ++i) {
        const auto prefix = users[i] + "/input/";
        bindings.push_back({aim_, path(prefix + "aim/pose")});
        bindings.push_back({grab_, path(prefix + "squeeze/value")});
        bindings.push_back({stick_, path(prefix + "thumbstick")});
        bindings.push_back({center_, path(prefix + (i ? "a/click" : "x/click"))});
        bindings.push_back({pause_, path(prefix + (i ? "b/click" : "y/click"))});
    }
    XrInteractionProfileSuggestedBinding profile{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
    profile.interactionProfile = path("/interaction_profiles/oculus/touch_controller");
    profile.countSuggestedBindings = static_cast<std::uint32_t>(bindings.size());
    profile.suggestedBindings = bindings.data();
    check(xrSuggestInteractionProfileBindings(instance, &profile), "Bind Touch controllers");

    XrReferenceSpaceCreateInfo view{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    view.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    view.poseInReferenceSpace.orientation.w = 1;
    check(xrCreateReferenceSpace(session, &view, &view_), "Create viewer space");
    for (int i = 0; i < 2; ++i) {
        XrActionSpaceCreateInfo ray{XR_TYPE_ACTION_SPACE_CREATE_INFO};
        ray.action = aim_;
        ray.subactionPath = hands_[i];
        ray.poseInActionSpace.orientation.w = 1;
        check(xrCreateActionSpace(session, &ray, &rays_[i]), "Create pointer space");
    }
    XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    attach.countActionSets = 1;
    attach.actionSets = &set_;
    check(xrAttachSessionActionSets(session, &attach), "Attach panel controls");
}

std::optional<Input> Controls::read(XrSession session, XrSpace local, XrTime time) const {
    XrActiveActionSet active{set_, XR_NULL_PATH};
    XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};
    sync.countActiveActionSets = 1;
    sync.activeActionSets = &active;
    if (xrSyncActions(session, &sync) != XR_SUCCESS) return {};

    auto locate = [local, time](XrSpace space) -> std::optional<XrPosef> {
        XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
        constexpr auto tracked = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT |
                                 XR_SPACE_LOCATION_POSITION_TRACKED_BIT | XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
        if (xrLocateSpace(space, local, time, &location) != XR_SUCCESS ||
            (location.locationFlags & tracked) != tracked) return {};
        return location.pose;
    };

    Input input;
    input.head = locate(view_);
    for (int i = 0; i < 2; ++i) {
        auto& hand = input.hands[i];
        XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO};
        get.subactionPath = hands_[i];
        auto pressed = [&](XrAction action) {
            XrActionStateBoolean state{XR_TYPE_ACTION_STATE_BOOLEAN};
            get.action = action;
            return xrGetActionStateBoolean(session, &get, &state) == XR_SUCCESS &&
                   state.isActive && state.changedSinceLastSync && state.currentState;
        };
        hand.center = pressed(center_);
        hand.pause = pressed(pause_);

        XrActionStatePose pose{XR_TYPE_ACTION_STATE_POSE};
        get.action = aim_;
        if (xrGetActionStatePose(session, &get, &pose) != XR_SUCCESS || !pose.isActive) continue;
        hand.aim = locate(rays_[i]);
        if (!hand.aim) continue;
        XrActionStateFloat grip{XR_TYPE_ACTION_STATE_FLOAT};
        get.action = grab_;
        if (xrGetActionStateFloat(session, &get, &grip) == XR_SUCCESS && grip.isActive)
            hand.grip = grip.currentState;
        XrActionStateVector2f stick{XR_TYPE_ACTION_STATE_VECTOR2F};
        get.action = stick_;
        if (xrGetActionStateVector2f(session, &get, &stick) == XR_SUCCESS && stick.isActive)
            hand.stick = stick.currentState;
    }
    return input;
}

} // namespace ptb::detail
#endif
