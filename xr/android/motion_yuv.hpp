// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <algorithm>
#include <cstdint>
#include <span>

namespace ptb::motion {

// Android supplies one descriptor per plane even when U and V share storage.
struct Plane {
    std::span<const std::uint8_t> data;
    int row, step;

    bool covers(int width, int height) const {
        if (row <= 0 || step <= 0) return false;
        // The last row need not include its alignment padding.
        const auto used = std::uint64_t(width - 1) * step + 1;
        return used <= std::uint64_t(row) && (std::uint64_t(height - 1) * row + used) <= data.size();
    }
};

// The bundled motion.mp4 has BT.709 limited-range YUV420 samples. Convert
// each chroma pair once for the four pixels that share it. No XR work here.
template<int width, int height>
bool convert(Plane y, Plane u, Plane v, std::span<std::uint8_t> out) {
    static_assert(width > 0 && height > 0 && width % 2 == 0 && height % 2 == 0);
    if (out.size() != std::size_t(width) * height * 4 ||
        y.step != 1 || !y.covers(width, height) ||
        !u.covers(width/2, height/2) || !v.covers(width/2, height/2)) return false;
    auto channel = [](int scaled) { return std::uint8_t(std::clamp(scaled >> 8, 0, 255)); };
    for (int j = 0; j < height; j += 2) {
        const auto* luma = y.data.data() + std::size_t(j)*y.row;
        const auto* cb = u.data.data() + std::size_t(j/2)*u.row;
        const auto* cr = v.data.data() + std::size_t(j/2)*v.row;
        auto* rgba = out.data() + std::size_t(j)*width*4;
        for (int x = 0; x < width; x += 2) {
            const int a = cb[(x/2)*u.step] - 128, b = cr[(x/2)*v.step] - 128;
            const int r = 459*b, g = -55*a - 136*b, blue = 541*a;
            for (int dy = 0; dy < 2; ++dy) {
                for (int dx = 0; dx < 2; ++dx) {
                    const int value = 298*(luma[dy*y.row + x + dx] - 16) + 128;
                    auto* pixel = rgba + (dy*width + x + dx)*4;
                    pixel[0] = channel(value + r);
                    pixel[1] = channel(value + g);
                    pixel[2] = channel(value + blue);
                    pixel[3] = 255;
                }
            }
        }
    }
    return true;
}

} // namespace ptb::motion
