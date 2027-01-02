// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <android/asset_manager.h>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <mutex>
#include <span>
#include <thread>
#include <vector>

namespace ptb {

// A single outstanding frame. Only the worker touches the codec and reader.
// The XR thread may keep retrying the image until the upload succeeds.
class Motion {
public:
    explicit Motion(AAssetManager* assets);
    ~Motion();
    Motion(const Motion&) = delete;
    Motion& operator=(const Motion&) = delete;

    std::span<const std::uint8_t> poll(bool paused);
    void submitted();

private:
    void decode(AAssetManager* assets);
    std::mutex lock_;
    std::condition_variable wake_;
    bool stopping_ = false, requested_ = false, resetClock_ = false;
    bool ready_ = false, presented_ = false;
    std::exception_ptr failure_;
    std::vector<std::uint8_t> pixels_;
    std::thread worker_;
};

} // namespace ptb
