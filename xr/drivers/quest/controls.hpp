// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include "panel/placement.hpp"

namespace ptb::detail {

std::optional<XrPosef> locateTracked(XrSpace space, XrSpace local, XrTime time);

class Controls {
public:
    Controls() = default;
    ~Controls();
    Controls(const Controls&) = delete;
    Controls& operator=(const Controls&) = delete;

    void open(XrInstance instance, XrSession session);
    std::optional<Input> read(XrSession session, XrSpace local, XrTime time) const;

private:
    XrActionSet set_{};
    XrAction aim_{}, grab_{}, stick_{}, center_{}, pause_{};
    XrPath hands_[2]{};
    XrSpace rays_[2]{};
};

} // namespace ptb::detail
