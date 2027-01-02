// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include "panel/placement.hpp"

namespace ptb {

// Shared with the Orbit header in RoomActivity. Each hand has independent
// angular corrections for the runtime cursor, index and open-palm rays.
enum class AimDisplay { idle, leftCursor, rightCursor, leftGesture, rightGesture, aligned, expired, confirmExit, tuning };

class AimAlignment {
public:
    enum Source { cursor, finger, palm };
    void start(int hand, Source source);
    void cancel();
    AimDisplay display() const { return display_; }
    // Consume frames while sampling. Otherwise correct fresh rays in-place.
    bool update(Input& in, float dt, XrVector3f target);

private:
    struct Offset { float yaw{}, pitch{}; };
    std::array<std::array<Offset, 3>, 2> offsets_{};
    AimDisplay display_ = AimDisplay::idle;
    int hand_ = -1;
    Source source_ = cursor;
    Offset anchor_{}, sum_{};
    float elapsed_{}, stable_{};
};

} // namespace ptb
