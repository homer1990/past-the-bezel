// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include "receiver.hpp"
#include <chrono>
#include <optional>

namespace ptb::relay {

// Status numbers are also used by RoomActivity.drawRelayStatus.
enum class View { hidden, waiting, offline, paused, inactive, failed, live };
class Presentation {
public:
    using Clock = std::chrono::steady_clock;
    Presentation(const std::string& files, Receiver::Decode decode) : files_(files), decode_(decode) {}
    void stop();
    View update(bool shown, bool foreground, bool paused, Clock::time_point now);
    bool changed() const { return view_ != submittedView_ || frame_ != submittedFrame_; }
    const std::vector<std::uint8_t>& pixels() const { return frame_->pixels; }
    void submitted();
private:
    std::string files_;
    Receiver::Decode decode_;
    std::optional<Receiver> receiver_;
    std::shared_ptr<const Frame> frame_, submittedFrame_;
    View view_ = View::hidden, submittedView_ = View::hidden;
    Clock::time_point expires_{};
};

} // namespace ptb::relay
