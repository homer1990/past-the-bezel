// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "presentation.hpp"

#include <cstdio>
#include <exception>

namespace ptb::relay {

void Presentation::stop() {
    receiver_.reset();
    frame_.reset();
    submittedFrame_.reset();
    submittedView_ = view_ = View::hidden;
}

View Presentation::update(bool shown, bool foreground, bool paused, Clock::time_point now) {
    if (!shown || !foreground || paused) {
        const auto next = !shown ? View::hidden : !foreground ? View::inactive : View::paused;
        if (view_ != next) stop();
        return view_ = next;
    }
    if (!receiver_) {
        if (view_ == View::failed) return view_;
        try {
            receiver_.emplace(files_, decode_);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "Cannot start Relay receiver: %s\n", e.what());
            return view_ = View::failed;
        }
    }

    frame_ = receiver_->current();
    if (frame_) return view_ = View::live;
    if (view_ == View::live) {
        // Never show a disconnected desktop, including while a retry is pending.
        submittedFrame_.reset();
        expires_ = now + std::chrono::seconds(15);
        view_ = View::offline;
    }
    if (view_ == View::offline) {
        if (now >= expires_) stop();
        return view_;
    }
    return view_ = View::waiting;
}

void Presentation::submitted() {
    submittedView_ = view_;
    submittedFrame_ = frame_;
    if (receiver_ && frame_) receiver_->submitted(frame_);
}

} // namespace ptb::relay
