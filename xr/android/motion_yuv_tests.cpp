// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "motion_yuv.hpp"

#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

int main() {
    using namespace ptb::motion;
    // Black, white, red and blue in 2×2 blocks. Padded rows, with
    // the final plane ending immediately after the final sample.
    std::uint8_t luma[] = {16,16,235,235,0,0, 16,16,235,235,0,0,
                          63,63,32,32,0,0, 63,63,32,32};
    std::uint8_t u[]{128,128,0, 102,240}, v[]{128,128,0, 240,118};
    std::uint8_t vu[]{128,128,128,128,0,0, 240,102,118,240};
    std::array<std::uint8_t, 64> planar{}, interleaved{};
    const Plane y{luma,6,1};
    if (!convert<4,4>(y, {u,3,1}, {v,3,1}, planar) ||
        !convert<4,4>(y, {{vu+1,9},6,2}, {{vu,9},6,2}, interleaved) ||
        planar != interleaved)
        throw std::runtime_error("YUV layout mismatch");
    const int colors[][4] = {{0,0,0,255}, {255,255,255,255}, {255,0,0,255}, {0,0,255,255}};
    for (int i = 0; i < 16; ++i) {
        const auto& expected = colors[(i/8)*2 + (i%4)/2];
        for (int c = 0; c < 4; ++c)
            if (std::abs(planar[i*4+c] - expected[c]) > 1)
                throw std::runtime_error("Wrong BT.709 pixel");
    }
    if (convert<4,4>(y, {{vu+1,8},6,2}, {{vu,9},6,2}, planar) ||
        convert<4,4>(y, {u,-1,1}, {v,3,1}, planar) ||
        convert<4,4>(y, {u,3,0}, {v,3,1}, planar) ||
        convert<4,4>({luma,3,1}, {u,3,1}, {v,3,1}, planar) ||
        convert<4,4>(y, {u,3,1}, {v,3,1}, std::span(planar).first(63)))
        throw std::runtime_error("Invalid plane or output was accepted");
    std::cout << "PASS Motion BT.709, padded planar and interleaved chroma, plane bounds\n";
}
