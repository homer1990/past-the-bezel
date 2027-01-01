// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "placement.hpp"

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
    return offset(point_->u * width_, point_->v * height(), 0.002f);
}

std::optional<Placement::Hit> Placement::hit(const XrPosef& aim, bool toolbar) const {
    // Intersect in panel coordinates. This works unchanged after pitch, yaw
    // and roll, and keeps the button hit regions aligned with the artwork.
    const auto toPanel = inverse(orientation_);
    const auto origin = rotate(toPanel, along(aim.position, position_, -1));
    const auto d = rotate(toPanel, forward(aim.orientation));
    if (d.z >= -0.001f || origin.z <= 0) return {};
    const float t = -origin.z / d.z;
    const auto p = along(origin, d, t);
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
    scaleRatio_ = 0;
    point_.reset();
    armed_.fill(false);
}

void Placement::recenter(const XrPosef& head) {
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

void Placement::scaleFromHands(const Input& input, bool secondPressed) {
    const auto& first = input.hands[owner_];
    const auto& second = input.hands[1 - owner_];
    if (!first.optical || !second.optical || !first.palm || !second.palm ||
        !second.aim || second.grip.value_or(0) <= 0.35f) {
        scaleRatio_ = 0;
        return;
    }
    const float distance = length(along(*first.palm, *second.palm, -1));
    if (secondPressed && distance >= 0.08f) scaleRatio_ = width_ / distance;
    if (scaleRatio_ > 0) width_ = std::clamp(scaleRatio_ * distance, 0.45f, 2.6f);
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
    int pressed = -1;
    for (int i = 0; i < 2; ++i) {
        const auto& hand = hands[i];
        if (hand.aim) hits[i] = hit(*hand.aim, input.toolbar);
        if (opticalSource_[i] != hand.optical || !hand.aim || !hand.grip) {
            opticalSource_[i] = hand.optical;
            armed_[i] = false;
            if (owner_ == i) owner_ = -1;
            scaleRatio_ = 0;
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

    if (!grabbed()) {
        scaleRatio_ = 0;
        if (pressed >= 0) {
            preferred_ = pressed;
        } else {
            const int other = 1 - preferred_;
            const auto stick = hands[other].stick;
            if ((!hits[preferred_] && (hits[other] || !hands[preferred_].aim)) ||
                (hits[other] && (axis(stick.x) || axis(stick.y)))) preferred_ = other;
        }
        if (hands[preferred_].aim) optical_ = hands[preferred_].optical;
        point_ = hits[preferred_];
        if (!point_) return;
        if (point_->target != Target::panel) {
            if (pressed < 0) return;
            if (point_->target == Target::center && input.head) recenter(*input.head);
            else if (point_->target == Target::pause) paused_ = !paused_;
            else if (point_->target == Target::home) requestedHome_ = true;
            return;
        }
        if (pressed >= 0) {
            owner_ = pressed;
            const auto& hand = hands[owner_];
            gripOffset_ = compose(inverse(hand.rotation.value_or(hand.aim->orientation)), orientation_);
        }
    }
    const auto& active = hands[preferred_];
    adjust(active.stick, std::clamp(seconds, 0.f, 0.05f), input.head);
    if (!grabbed()) {
        point_ = hit(*active.aim, input.toolbar);
        return;
    }

    // Apply the change since the grip began. Preserve the initial palm
    // offset so the same point stays under the ray.
    scaleFromHands(input, down[1 - owner_]);
    orientation_ = compose(active.rotation.value_or(active.aim->orientation), gripOffset_);
    position_ = along(active.aim->position, forward(active.aim->orientation), point_->distance);
    position_ = offset(-point_->u * width_, -point_->v * height(), 0).position;
}

} // namespace ptb
