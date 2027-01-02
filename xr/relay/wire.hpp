// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace ptb::relay {

// One ordered, view-only connection. The receiver speaks first. It sends
// magic and a per-launch ticket obtained independently via the debug app.
// Each size-prefixed JPEG requires an acknowledgement before the next write.
inline constexpr std::string_view magic = "PTB1";
inline constexpr std::size_t ticketSize = 32, maxFrame = 2*1024*1024;
inline constexpr char displayed = 'V', alive = 'K';

inline constexpr std::array<std::uint8_t, 4> length(std::uint32_t size) {
    return {std::uint8_t(size >> 24), std::uint8_t(size >> 16),
            std::uint8_t(size >> 8), std::uint8_t(size)};
}

inline constexpr std::uint32_t length(std::array<std::uint8_t, 4> bytes) {
    return (std::uint32_t(bytes[0]) << 24) | (std::uint32_t(bytes[1]) << 16) |
           (std::uint32_t(bytes[2]) << 8) | bytes[3];
}

} // namespace ptb::relay
