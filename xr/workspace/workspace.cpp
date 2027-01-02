// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "workspace.hpp"

#include <algorithm>
#include <cmath>

namespace ptb {
namespace {
constexpr XrPosef origin{{0, 0, 0, 1}, {}};
float distance(XrVector3f a, XrVector3f b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

int pixel(float fraction, int extent) {
    return std::clamp(static_cast<int>(fraction * extent), 0, extent - 1);
}
} // namespace

void Workspace::cancel() {
#ifdef PTB_ORBIT
    palm_.cancel();
#endif
    board_.cancelGrab();
    media_.cancelGrab();
    watch_.reset();
    watchReady_ = false;
    reference_.reset();
}

void Workspace::setMediaShown(bool shown) {
    if (mediaShown_ == shown) return;
    cancel();
    mediaShown_ = shown;
    mediaFront_ = mediaActive_ = false;
    media_.paused_ = media_.requestedHome_ = false;
    initialized_ = false;
}

void Workspace::arrange(const XrPosef& head) {
#ifdef PTB_ORBIT
    palm_.cancel();
#endif
    board_.recenter(head);
    board_.width_ = 1.25f;
    media_.recenter(head);
    media_.requestedHome_ = false;
    if (mediaShown_) {
        // Leave the media strip visible between the two independent windows.
        board_.width_ = 1.08f;
        board_.position_.y -= 0.41f;
        media_.width_ = 1.12f;
        media_.position_.y += 0.37f;
    }
    reference_ = head.position;
    initialized_ = true;
    mediaActive_ = mediaFront_ = false;
}

// Move the board with the wearer's translation. Looking away never drags it
// over other work. A small lean is ignored. A grab always takes priority.
void Workspace::follow(XrVector3f head, float dt) {
    if (!following_ || board_.grabbed() || !reference_) {
        reference_ = head;
        return;
    }
    const float d = distance(head, *reference_);
    if (d <= 0.12f) return;
    const float fraction = (1.f - 0.12f / d) * (1.f - std::exp(-6.f * dt));
    auto shift = [&](float current, float& previous, float& position) {
        const float delta = (current - previous) * fraction;
        previous += delta;
        position += delta;
    };
    shift(head.x, reference_->x, board_.position_.x);
    shift(head.y, reference_->y, board_.position_.y);
    shift(head.z, reference_->z, board_.position_.z);
}

bool Workspace::recall(const Input& in) {
    // The marker is a single touch target, never a menu on a moving hand.
    const auto& left = in.hands[0];
    const auto& right = in.hands[1];
    watch_.reset();
    if (!in.head || !left.wrist || board_.grabbed() || media_.grabbed()) {
        watchReady_ = false;
        return false;
    }
    auto p = *left.wrist;
    p.y += 0.035f;
    const float reach = distance(p, in.head->position);
    if (reach < 0.20f || reach > 0.90f) {
        watchReady_ = false;
        return false;
    }
    watch_ = XrPosef{in.head->orientation, p};
    if (!right.indexTip) {
        watchReady_ = false;
        return false;
    }
    const float separation = distance(*right.indexTip, p);
    if (separation > 0.10f) watchReady_ = true;
    if (!watchReady_ || separation > 0.048f) return false;
    watchReady_ = false;
    // Summoning the launcher preserves any media already placed in the room.
    board_.recenter(*in.head);
    board_.width_ = 1.15f;
    media_.cancelGrab();
    reference_ = in.head->position;
    mediaActive_ = mediaFront_ = false;
    return true;
}

void Workspace::update(Input in, float dt, Launcher& launcher) {
    if (exiting_) return;
    dt = std::clamp(dt, 0.f, 0.05f);
    if (!initialized_ && in.head) arrange(*in.head);
#ifdef PTB_ORBIT
    if (palmEnabled_ && !board_.grabbed() && !media_.grabbed() &&
        palm_.update(in, dt, board_, mediaShown_ ? &media_ : nullptr, mediaFront_)) {
        mediaActive_ = palm_.mediaActive();
        if (palm_.holding()) mediaFront_ = mediaActive_;
        watch_.reset();
        watchReady_ = false;
        reference_.reset();
        return;
    }
#endif
    if (in.hands[0].center || in.hands[1].center) {
        if (in.head) arrange(*in.head);
        return;
    }
    if (recall(in)) return;
    if (in.head) follow(in.head->position, dt);
    else reference_.reset();

    // Exclusive capture. A second pinch belongs to the active grab even when
    // its ray also hits a launcher tile. At rest prefer the last raised window.
    Input boardInput = in, mediaInput = in;
    boardInput.toolbar = false;
    for (int i = 0; i < 2; ++i) {
        auto& b = boardInput.hands[i];
        auto& m = mediaInput.hands[i];
        b.pause = false;
        if (!b.aim || !mediaShown_ || board_.grabbed() || media_.grabbed()) continue;
        const bool onBoard = board_.hit(*b.aim, false).has_value();
        const bool onMedia = media_.hit(*m.aim, in.toolbar).has_value();
        if (onBoard && onMedia) {
            if (mediaFront_) b = {};
            else m = {};
        }
    }

    const bool captured = board_.grabbed();
    const bool movingMedia = media_.grabbed();
    if (!movingMedia) board_.update(boardInput, dt);
    else board_.cancelGrab();

    if (board_.grabbed()) {
        mediaActive_ = mediaFront_ = false;
        media_.cancelGrab();
        if (captured) return;
        const auto& hit = *board_.point_;
        const auto command = launcher.select(pixel(hit.u + .5f, 1280), pixel(.5f - hit.v, 720));
        if (command == Command::drag) return;
        board_.cancelGrab();
        switch (command) {
        case Command::toggleMedia:
            mediaShown_ = !mediaShown_;
            if (!mediaShown_) media_.paused_ = false;
            arrange(in.head.value_or(origin));
            break;
        case Command::recenter: arrange(in.head.value_or(origin)); break;
        case Command::toggleFollow:
            following_ = !following_;
            reference_.reset();
            break;
#ifdef PTB_ORBIT
        case Command::togglePalm:
            palm_.cancel();
            palmEnabled_ = !palmEnabled_;
            break;
#endif
        case Command::exit: exiting_ = true; break;
        default: break;
        }
        return;
    }
    if (!mediaShown_) return;
    if (captured) {
        media_.cancelGrab();
        return;
    }
    media_.update(mediaInput, dt);
    if (media_.requestedHome_) {
        mediaShown_ = false;
        media_.paused_ = false;
        arrange(in.head.value_or(origin));
        return;
    }
    if (media_.grabbed()) {
        mediaActive_ = mediaFront_ = true;
        board_.cancelGrab();
    } else {
        mediaActive_ = media_.cursor() && (mediaFront_ || !board_.cursor());
    }
}

} // namespace ptb
