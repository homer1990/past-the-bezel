// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <cstdint>
#include <vector>

namespace ptb {

// A local orientation and aspect-ratio check, independent of screen capture.
std::vector<std::uint8_t> testCard();

} // namespace ptb
