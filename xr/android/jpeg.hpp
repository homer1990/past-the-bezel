// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace ptb::relay {
bool decodeJpeg(std::span<const std::uint8_t> jpeg, std::vector<std::uint8_t>& rgba);
} // namespace ptb::relay
