// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace ptb::relay {

struct Frame {
    std::vector<std::uint8_t> pixels;
};

class Receiver {
public:
    using Decode = bool (*)(std::span<const std::uint8_t>, std::vector<std::uint8_t>&);

    // One foreground session. Destruction stops the reader and withdraws its ticket.
    Receiver(const std::string& filesDir, Decode decode);
    ~Receiver();
    Receiver(const Receiver&) = delete;
    Receiver& operator=(const Receiver&) = delete;

    // The latest image survives idle heartbeats. A null result requires covering
    // any previous image, even while the desktop window is paused.
    std::shared_ptr<const Frame> current() const;
    // Call only after successful XR submission of this exact image.
    void submitted(const std::shared_ptr<const Frame>& frame);

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace ptb::relay
