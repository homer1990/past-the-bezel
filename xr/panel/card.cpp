// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "card.hpp"
#include "panel.hpp"

#include <array>
#include <cmath>

namespace ptb {

std::vector<std::uint8_t> testCard() {
    using Color = std::array<std::uint8_t, 4>;
    constexpr Color paper{235, 244, 249, 255}, mint{88, 229, 193, 255};
    constexpr Color coral{255, 118, 94, 255}, grid{42, 63, 84, 255};
    constexpr Color ink{13, 23, 38, 255};
    constexpr int w = Panel::width, h = Panel::height;
    std::vector<std::uint8_t> pixels(Panel::bytes);
    // A circular target on a square 80 px grid. A bright arrow should point
    // up. The left marker is a mint square, the right a coral diamond.
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const int dx = std::abs(x - w/2), dy = std::abs(y - h/2);
            const int r2 = dx*dx + dy*dy;
            Color color = dx % 80 <= 1 || dy % 80 <= 1 ? grid : ink;
            if (dx >= w/2 - 8 || dy >= h/2 - 8) color = paper;
            if (r2 >= 234*234 && r2 <= 240*240) color = mint;
            if ((y >= 232 && y <= 344 && dx <= y - 232) ||
                (dx <= 24 && y >= 344 && y < 480)) color = paper;
            if (std::abs(x - 160) <= 48 && dy <= 48) color = mint;
            if (std::abs(x - (w - 160)) + dy <= 68) color = coral;
            for (int channel = 0; channel < 4; ++channel)
                pixels[(y*w + x)*4 + channel] = color[channel];
        }
    }
    return pixels;
}

} // namespace ptb
