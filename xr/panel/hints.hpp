// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <cstdint>
#include <vector>

namespace ptb {

// Top-down 1280 × 720 sRGB RGBA with straight alpha. The two 1280 × 96
// strips at y=0 and 96 say Pause and Resume. The 64 × 64 cursors at
// (0,192) and (64,192) indicate hover and grab.
std::vector<std::uint8_t> hintAtlas();

} // namespace ptb
