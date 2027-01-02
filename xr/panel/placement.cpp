// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "placement.hpp"
#ifdef PTB_ORBIT
#include "workspace/orbit.hpp"
#include <numbers>
#endif

#include <algorithm>
#include <cmath>

namespace ptb {
namespace {
constexpr float deadZone = 0.22f;
constexpr float nearest = 0.55f;
constexpr float farthest = 5.0f;

XrVector3f along(XrVector3f p, XrVector3f d, float t) {
    return {p.x + d.x*t, p.y + d.y*t, p.z + d.z*t};
}

float length(XrVector3f v) {
    return std::sqrt(v.x*v.x + v.y*v.y + v.z*v.z);
}

XrVector3f cross(XrVector3f a, XrVector3f b) {
    return {a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x};
}

XrQuaternionf inverse(XrQuaternionf q) {
    // All OpenXR pose orientations and composed rotations here are unit quaternions.
    return {-q.x, -q.y, -q.z, q.w};
}

XrQuaternionf compose(XrQuaternionf a, XrQuaternionf b) {
    const float x = a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y;
    const float y = a.w*b.y + a.y*b.w + a.z*b.x - a.x*b.z;
    const float z = a.w*b.z + a.z*b.w + a.x*b.y - a.y*b.x;
    const float w = a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z;
    const float norm = std::sqrt(x*x + y*y + z*z + w*w);
    return {x/norm, y/norm, z/norm, w/norm};
}

XrVector3f rotate(XrQuaternionf q, XrVector3f v) {
    const XrVector3f axis{q.x, q.y, q.z};
    const auto t = cross(axis, v);
    return along(along(v, t, 2*q.w), cross(axis, t), 2);
}

XrVector3f forward(XrQuaternionf q) {
    return rotate(q, {0, 0, -1});
}

XrVector3f rayPoint(const XrPosef& aim, float distance) {
    return along(aim.position, forward(aim.orientation), distance);
}

struct Projection { XrVector3f point; float distance; };

// Work in the panel's own axes, including after a roll. The corner drag
// may continue well beyond the bounds of the starting rectangle.
std::optional<Projection> project(const XrPosef& aim, XrVector3f centre, XrQuaternionf orientation) {
    const auto toPanel = inverse(orientation);
    const auto origin = rotate(toPanel, along(aim.position, centre, -1));
    const auto d = rotate(toPanel, forward(aim.orientation));
    if (d.z >= -0.001f || origin.z <= 0) return {};
    const float t = -origin.z / d.z;
    return Projection{along(origin, d, t), t};
}

Placement::Tool toolAt(float u, float v) {
    // The outer eighth of each dimension is a handle. Corners win ties.
    const bool side = std::abs(u) >= 0.375f;
    const bool end = std::abs(v) >= 0.375f;
    if (side && end) return Placement::Tool::rotate;
    if (side) return Placement::Tool::tiltY;
    if (end) return Placement::Tool::tiltX;
    return Placement::Tool::size;
}

float axis(float value) {
    const float amount = (std::abs(value) - deadZone) / (1 - deadZone);
    return std::copysign(std::clamp(amount, 0.f, 1.f), value);
}
} // namespace

XrPosef Placement::pose() const {
    return {orientation_, position_};
}

XrPosef Placement::offset(float x, float y, float z) const {
    return {orientation_, along(position_, rotate(orientation_, {x, y, z}), 1)};
}

std::optional<XrPosef> Placement::cursor() const {
    if (!point_) return {};
    if (grabbed()) return offset(0, 0, 0.002f);
#ifdef PTB_ORBIT
    if (point_->contact) {
        const auto p = *point_->contact;
        return offset(p.x, p.y, p.z + 0.002f);
    }
#endif
    return offset(point_->u * width_, point_->v * height(), 0.002f);
}

std::optional<Placement::Hit> Placement::hit(const XrPosef& aim, bool toolbar,
                                              [[maybe_unused]] int previousSlot,
                                              [[maybe_unused]] bool snap) const {
#ifdef PTB_ORBIT
    // Hidden windows offer only the frame. Never send input to the
    // invisible buttons or intercept a ray through the open centre.
    if (room_.outlined && !grabbed()) {
        const auto p = project(aim, position_, orientation_);
        if (!p) return {};
        const float u = p->point.x / width_, v = p->point.y / height();
        const float edge = std::max(std::abs(u)-.5f, (std::abs(v)-.5f)*9/16);
        if (std::abs(edge) > .038f) return {};
        return Hit{u,v,p->distance,Target::panel};
    }
    // Keep the full rectangular second-hand handles during a drag.
    if (orbit_ && !grabbed()) {
        const auto local = inverse(orientation_);
        const auto delta = rotate(local, along(aim.position, position_, -1));
        const float scale = width_ / 1280.f;
        const auto pick = orbit_->hit(along({}, delta, 1.f / scale),
                                      rotate(local, forward(aim.orientation)), previousSlot, snap);
        if (!pick) return {};
        Hit hit{(pick->x + .5f) / 1280 - .5f, .5f - (pick->y + .5f) / 720,
                   pick->distance * scale, Target::panel,
                   along({}, pick->point, scale), pick->slot, along({}, pick->reference, scale),
                   pick->control};
        if (pick->snapPoint) hit.snapPoint = along({}, *pick->snapPoint, scale);
        hit.assisted = pick->assisted;
        return hit;
    }
    if (snap && toolbar) {
        auto hit = flatHit(aim, true);
        if (hit && hit->target != Target::panel) {
            const float x = hit->target == Target::center ? 732 :
                            hit->target == Target::pause ? 946 : 1160;
            hit->snapPoint = XrVector3f{(x-640)*width_/1280, stripY(), 0};
        }
        return hit;
    }
#endif
    return flatHit(aim, toolbar);
}

std::optional<Placement::Hit> Placement::flatHit(const XrPosef& aim, bool toolbar) const {
    const auto sample = project(aim, position_, orientation_);
    if (!sample) return {};
    const auto [p, t] = *sample;
    const float u = p.x / width_, v = p.y / height();
    if (std::abs(u) > 0.5f) return {};
    if (std::abs(v) <= 0.5f) return Hit{u, v, t, Target::panel};
    if (!toolbar || std::abs(p.y - stripY()) > width_ * stripHeight/2) return {};
    const float x = (u + 0.5f) * 1280;
    if (x >= 630 && x < 834) return Hit{u, v, t, Target::center};
    if (x >= 844 && x < 1048) return Hit{u, v, t, Target::pause};
    if (x >= 1058 && x < 1262) return Hit{u, v, t, Target::home};
    return {};
}

void Placement::cancelGrab() {
    owner_ = -1;
    handle_.reset();
    point_.reset();
    armed_.fill(false);
}

#ifdef PTB_ORBIT
bool Placement::bringForward(XrVector3f head, bool keepRow) {
    const auto delta = along(position_,head,-1.f);
    // Never force a large panel right up against the wearer's face.
    const float range = std::hypot(delta.x,delta.y,delta.z);
    if (!(room_.scale > 0 && room_.scale < 1 && range*room_.scale >= .50f)) return false;
    auto next = along(head,delta,room_.scale);
    if (keepRow) next.y = position_.y;
    position_ = next;
    room_ = {};
    room_.initial = false;
    return true;
}
#endif

void Placement::recenter(const XrPosef& head) {
#ifdef PTB_ORBIT
    room_ = {};
#endif
    cancelGrab();
    const auto d = forward(head.orientation);
    const float yaw = d.x*d.x + d.z*d.z > 0.001f ? std::atan2(-d.x, -d.z) : 0;
    orientation_ = {0, std::sin(yaw/2), 0, std::cos(yaw/2)};
    position_ = along(head.position, forward(orientation_), 1.5f);
    width_ = 1.3f;
}

void Placement::adjust(XrVector2f stick, float dt, const std::optional<XrPosef>& head) {
    if (std::abs(stick.x) > std::abs(stick.y)) {
        width_ = std::clamp(width_ + axis(stick.x)*dt*0.9f, 0.45f, 2.6f);
        return;
    }
    const float travel = axis(stick.y)*dt*1.25f;
    if (travel == 0) return;
    if (grabbed()) {
        point_->distance = std::clamp(point_->distance + travel, nearest, farthest);
    } else if (head) {
        const auto d = along(position_, head->position, -1);
        const float distance = length(d);
        if (distance > 0.001f)
            position_ = along(head->position, d, std::clamp(distance + travel, nearest, farthest) / distance);
    }
}

void Placement::moveHands(const Input& input, bool secondPressed) {
    const auto& first = input.hands[owner_];
    const auto& other = input.hands[1 - owner_];
    if (!other.optical || !other.aim || !other.grip || !other.palm || !first.palm) {
        handle_.reset();
        return;
    }

    // Only a new pinch on the video can start a tool. A pinch that misses
    // cannot activate later by drifting over a corner or a toolbar button.
    if (*other.grip <= 0.35f || secondPressed) {
        handle_.reset();
        const auto target = hit(*other.aim, false);
        if (!target) return;
        const auto tool = toolAt(target->u, target->v);
        const auto separation = along(*other.palm, *first.palm, -1);
        if (tool == Tool::size && length(separation) < 0.08f) return;
        handle_ = Handle{tool, target->u, target->v, secondPressed};
        if (secondPressed) {
            startOrientation_ = orientation_;
            startSeparation_ = separation;
            startWidth_ = width_;
#ifdef PTB_ORBIT
            halfRoll_ = 0;
#endif
            const auto eye = input.head ? input.head->position : first.aim->position;
            const auto view = rotate(inverse(orientation_), along(eye, position_, -1));
            viewAngle_ = std::atan2(tool == Tool::tiltX ? -view.y : view.x, view.z);
        }
        return;
    }
    if (!handle_ || !handle_->engaged) return;

    const auto tool = handle_->tool;
    const auto separation = along(*other.palm, *first.palm, -1);
    if (tool == Tool::size) {
        float width = startWidth_ * length(separation) / length(startSeparation_);
#ifdef PTB_ORBIT
        // Amplify the change only. Engaging the handle must leave the size intact.
        width += (width - startWidth_) * (sensitivity_.gain(Sensitivity::pinchSize) - 1);
#endif
        width_ = std::clamp(width, 0.45f, 2.6f);
        return;
    }

    if (tool == Tool::rotate) {
        const auto sample = project(*other.aim, position_, startOrientation_);
        if (!sample) return;
        const auto& p = sample->point;
        if (std::hypot(p.x, p.y) < 0.04f * width_) {
            handle_.reset(); // A ray through the centre has no well-defined angle.
            return;
        }
        const float x = handle_->u * width_;
        const float y = handle_->v * height();
        float half = 0.5f * std::atan2(x*p.y - y*p.x, x*p.x + y*p.y);
#ifdef PTB_ORBIT
        // A fractional gain makes atan2's wrap visible. Pick the nearest
        // revolution to the last sample, still measuring from the initial ray.
        constexpr float pi = std::numbers::pi_v<float>;
        halfRoll_ = half + pi * std::round((halfRoll_ - half) / pi);
        half += halfRoll_ * (sensitivity_.gain(Sensitivity::pinchRoll) - 1);
#endif
        orientation_ = compose(startOrientation_, {0, 0, std::sin(half), std::cos(half)});
        return;
    }

    // Pulling towards the user brings the pinched edge forward. Subtract
    // common hand motion and ignore the first 4 mm of depth jitter.
    const auto delta = rotate(inverse(startOrientation_), along(separation, startSeparation_, -1));
    const float travel = std::copysign(std::max(std::abs(delta.z) - 0.004f, 0.f), delta.z);
    const bool pitch = tool == Tool::tiltX;
    const float direction = std::copysign(1.f, pitch ? handle_->v : -handle_->u);
    constexpr float radiansPerMetre = 5.23598776f; // 30 degrees per 10 cm
    constexpr float limit = 1.30899694f; // 75 degrees
    float angle = travel * radiansPerMetre * direction;
#ifdef PTB_ORBIT
    angle *= sensitivity_.gain(Sensitivity::pinchTilt);
#endif
    angle = std::clamp(angle, -limit, limit);
    // Keep repeated tilts from flipping the panel away from the starting view.
    const float half = 0.5f * std::clamp(angle, std::min(0.f, viewAngle_ - limit),
                                               std::max(0.f, viewAngle_ + limit));
    const float s = std::sin(half);
    orientation_ = compose(startOrientation_, {pitch ? s : 0.f, pitch ? 0.f : s, 0, std::cos(half)});
}

void Placement::update(const Input& input, float seconds) {
    const auto& hands = input.hands;
    if (hands[0].pause || hands[1].pause) paused_ = !paused_;
    if ((hands[0].center || hands[1].center) && input.head) {
        recenter(*input.head);
        return;
    }

    std::array<std::optional<Hit>, 2> hits;
    std::array<bool, 2> down{};
    const bool wasGrabbed = grabbed();
    int pressed = -1;
    for (int i = 0; i < 2; ++i) {
        const auto& hand = hands[i];
        if (hand.aim) hits[i] = hit(*hand.aim, input.toolbar);
        if (opticalSource_[i] != hand.optical || !hand.aim || !hand.grip) {
            opticalSource_[i] = hand.optical;
            armed_[i] = false;
            if (owner_ == i) owner_ = -1;
            handle_.reset();
        }
        if (!hand.aim || !hand.grip) continue;
        if (*hand.grip <= 0.35f) {
            armed_[i] = true;
            if (owner_ == i) owner_ = -1;
        } else if (*hand.grip >= 0.65f && armed_[i]) {
            if (hits[i]) pressed = i;
            armed_[i] = false;
            down[i] = true;
        }
    }

    int activeHand = preferred_;
    if (!grabbed()) {
        handle_.reset();
        if (wasGrabbed) pressed = -1; // A simultaneous release cannot hand the panel over.
        if (pressed >= 0) {
            preferred_ = pressed;
        } else {
            const int other = 1 - preferred_;
            const auto stick = hands[other].stick;
            if (hits[other] && (axis(stick.x) || axis(stick.y))) preferred_ = other;
#ifndef PTB_ORBIT
            else if (!hits[preferred_] && (hits[other] || !hands[preferred_].aim)) preferred_ = other;
#endif
        }
        activeHand = preferred_;
#ifdef PTB_ORBIT
        // A missed ray may expose the other hand for a frame. Only
        // explicit input changes which hand wins when both return.
        if (!hits[preferred_] && hits[1 - preferred_]) activeHand = 1 - preferred_;
        cursorHand_ = activeHand;
#endif
        if (hands[activeHand].aim) optical_ = hands[activeHand].optical;
        point_ = hits[activeHand];
        if (!point_) return;
        if (point_->target != Target::panel) {
            if (pressed < 0) return;
            if (point_->target == Target::center && input.head) recenter(*input.head);
            else if (point_->target == Target::pause) paused_ = !paused_;
            else if (point_->target == Target::home) requestedHome_ = true;
            return;
        }
        if (pressed >= 0) {
#ifdef PTB_ORBIT
            room_.initial = false;
#endif
            owner_ = pressed;
            const auto& hand = hands[owner_];
            grabCentre_ = position_;
            grabPoint_ = rayPoint(*hand.aim, point_->distance);
            if (!hand.optical) gripOffset_ = compose(inverse(hand.aim->orientation), orientation_);
        }
    }
    const auto& active = hands[activeHand];
    adjust(active.stick, std::clamp(seconds, 0.f, 0.05f), input.head);
    if (!grabbed()) {
        point_ = hit(*active.aim, input.toolbar);
        return;
    }

    // Translate by the first ray's displacement before sampling the other
    // hand. Only the stick can change the distance along that ray.
    const auto current = rayPoint(*active.aim, point_->distance);
    float gain = 1;
#ifdef PTB_ORBIT
    if (active.optical) gain = sensitivity_.gain(Sensitivity::pinchMove);
#endif
    position_ = along(grabCentre_, along(current, grabPoint_, -1), gain);
    if (active.optical) {
        moveHands(input, down[1 - owner_]);
    } else {
        orientation_ = compose(active.aim->orientation, gripOffset_);
    }
}

} // namespace ptb
