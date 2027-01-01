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

XrVector3f forward(XrQuaternionf q) {
    return {-2 * (q.x*q.z + q.w*q.y), 2 * (q.w*q.x - q.y*q.z), 2 * (q.x*q.x + q.y*q.y) - 1};
}

float heading(XrVector3f d, float fallback) {
    return d.x*d.x + d.z*d.z > 0.001f ? std::atan2(-d.x, -d.z) : fallback;
}

XrVector3f along(XrVector3f origin, XrVector3f d, float distance) {
    return {origin.x + d.x*distance, origin.y + d.y*distance, origin.z + d.z*distance};
}

float axis(float value) {
    const float amount = (std::abs(value) - deadZone) / (1 - deadZone);
    return std::copysign(std::clamp(amount, 0.f, 1.f), value);
}
} // namespace

XrPosef Placement::pose() const {
    return {{0, std::sin(yaw_/2), 0, std::cos(yaw_/2)}, position_};
}

XrPosef Placement::offset(float x, float y, float z) const {
    auto result = pose();
    result.position.x += x*std::cos(yaw_) + z*std::sin(yaw_);
    result.position.y += y;
    result.position.z += -x*std::sin(yaw_) + z*std::cos(yaw_);
    return result;
}

std::optional<XrPosef> Placement::cursor() const {
    if (!point_) return {};
    return offset(point_->u * width_, point_->v * height(), 0.002f);
}

std::optional<Placement::Hit> Placement::hit(const XrPosef& aim) const {
    auto d = forward(aim.orientation);
    const float c = std::cos(yaw_), s = std::sin(yaw_);
    const float approach = d.x*s + d.z*c;
    if (approach >= -0.001f) return {}; // Parallel or behind the panel.
    const float t = ((position_.x - aim.position.x)*s + (position_.z - aim.position.z)*c) / approach;
    if (t <= 0) return {};
    const auto p = along(aim.position, d, t);
    const float u = ((p.x - position_.x)*c - (p.z - position_.z)*s) / width_;
    const float v = (p.y - position_.y) / height();
    if (std::abs(u) > 0.5f || std::abs(v) > 0.5f) return {};
    return Hit{u, v, t};
}

void Placement::cancelGrab() {
    owner_ = -1;
    point_.reset();
    armed_.fill(false);
}

void Placement::adjust(XrVector2f stick, float dt, const std::optional<XrPosef>& head) {
    // Use the dominant axis so a slight diagonal cannot resize while pushing.
    if (std::abs(stick.x) > std::abs(stick.y)) {
        width_ = std::clamp(width_ + axis(stick.x)*dt*0.9f, 0.45f, 2.6f);
        return;
    }
    const float travel = axis(stick.y)*dt*1.25f;
    if (travel == 0) return;
    if (grabbed()) {
        point_->distance = std::clamp(point_->distance + travel, nearest, farthest);
    } else if (head) {
        const auto eye = head->position;
        const XrVector3f d{position_.x - eye.x, position_.y - eye.y, position_.z - eye.z};
        const float distance = std::sqrt(d.x*d.x + d.y*d.y + d.z*d.z);
        if (distance > 0.001f)
            position_ = along(eye, d, std::clamp(distance + travel, nearest, farthest) / distance);
    }
}

void Placement::update(const Input& input, float seconds) {
    const auto& hands = input.hands;
    if (hands[0].pause || hands[1].pause) paused_ = !paused_;
    if ((hands[0].center || hands[1].center) && input.head) {
        cancelGrab();
        yaw_ = heading(forward(input.head->orientation), 0);
        position_ = along(input.head->position, {-std::sin(yaw_), 0, -std::cos(yaw_)}, 1.5f);
        width_ = 1.3f;
        return;
    }

    std::array<std::optional<Hit>, 2> hits;
    int pressed = -1;
    for (int i = 0; i < 2; ++i) {
        const auto& hand = hands[i];
        if (hand.aim) hits[i] = hit(*hand.aim);
        if (!hand.aim || !hand.grip) {
            armed_[i] = false;
            if (owner_ == i) owner_ = -1;
        } else if (*hand.grip <= 0.35f) {
            armed_[i] = true;
            if (owner_ == i) owner_ = -1;
        } else if (*hand.grip >= 0.65f && armed_[i]) {
            if (hits[i]) pressed = i;
            armed_[i] = false;
        }
    }

    if (!grabbed()) {
        if (pressed >= 0) {
            preferred_ = owner_ = pressed;
            yawOffset_ = yaw_ - heading(forward(hands[owner_].aim->orientation), yaw_);
        } else {
            const int other = 1 - preferred_;
            const auto stick = hands[other].stick;
            if (!hits[preferred_] || (hits[other] && (axis(stick.x) || axis(stick.y)))) preferred_ = other;
        }
        point_ = hits[preferred_];
        if (!point_) return;
    }
    const auto& active = hands[preferred_];
    adjust(active.stick, std::clamp(seconds, 0.f, 0.05f), input.head);
    if (!grabbed()) {
        point_ = hit(*active.aim);
        return;
    }
    const auto d = forward(active.aim->orientation);
    yaw_ = yawOffset_ + heading(d, yaw_ - yawOffset_);
    position_ = along(active.aim->position, d, point_->distance);
    position_ = offset(-point_->u * width_, -point_->v * height(), 0).position;
}

} // namespace ptb
