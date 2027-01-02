// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <array>

namespace ptb {

class Sensitivity {
public:
    // Wire order of the integer percentages in RoomActivity.handSensitivity().
    enum Key {
        smoothing, tap, wipe, reachMove, reachTilt, reachRoll, swipeTurn,
        palmMove, palmTurn, pinchMove, pinchSize, pinchTilt, pinchRoll, count
    };
    Sensitivity() { percent_.fill(100); }
    void set(Key k, int percent) {
        if (k >= 0 && k < count)
            percent_[k] = percent >= 50 && percent <= 200 && percent % 10 == 0 ? percent : 100;
    }
    float gain(Key k) const { return k >= 0 && k < count ? percent_[k] / 100.f : 1.f; }
private:
    std::array<int, count> percent_;
};

} // namespace ptb
