// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <cstdint>
#include <vector>
#include <gst/app/gstappsink.h>

namespace ptb {

class Capture {
public:
    // Takes ownership of the portal remote even if construction fails.
    // Only (-1, 0, 0) selects the synthetic test pattern.
    Capture(int fd, uint32_t node, uint64_t serial = 0);
    ~Capture() = default;
    Capture(const Capture&) = delete;
    Capture& operator=(const Capture&) = delete;

    // Poll for a new top-down, tightly packed 1280 x 720 RGBA frame.
    bool next(std::vector<uint8_t>& rgba);

private:
    struct Stream {
        int fd;
        GstElement* pipeline = nullptr;
        GstAppSink* sink = nullptr;
        ~Stream();
    } stream_;
};

} // namespace ptb
