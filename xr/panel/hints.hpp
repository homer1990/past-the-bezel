// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <cstdint>
#include <vector>

namespace ptb {

// Top-down 1280 × 720 sRGB RGBA with straight alpha. All strips are 1280 × 96.
// Controller strips start at y=0 and 96, hand strips at y=256 and 352 (Pause
// and Resume respectively). The grab guide starts at y=448.
// Primary cursors at (0,192) and (64,192) are 64 × 64. The transparent frame
// at (0,552) is 288 × 162. Secondary cursors are 240 × 72 with hotspot (36,36),
// at x=320,560,800,1040 (rotate, tilt X, tilt Y, size) and y=552,632 (hover, grab).
std::vector<std::uint8_t> hintAtlas(bool singleHand = false);

} // namespace ptb
