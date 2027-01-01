// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "capture.hpp"
#include "panel/card.hpp"
#include "panel/panel.hpp"
#include "selection.hpp"

#include <chrono>
#include <iostream>
#include <thread>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void selection() {
    using namespace ptb::detail;
    auto reject = [](const Streams& streams, uint requested = 2u) {
        try {
            selectedStream(streams, requested);
        } catch (const std::runtime_error&) {
            return;
        }
        throw std::runtime_error("Accepted invalid portal selection");
    };
    reject({});
    reject({{1, {{"source_type", 2u}}}, {2, {{"source_type", 2u}}}});
    reject({{0, {{"source_type", 2u}}}});
    reject({{UINT32_MAX, {{"source_type", 2u}}}});
    reject({{5, {}}});
    reject({{5, {{"source_type", 1u}}}});
    reject({{5, {{"source_type", 1u}}}}, 4u);
    reject({{5, {{"source_type", 4u}}}});
    reject({{5, {{"source_type", 2u}}}}, 4u);
    reject({{5, {{"source_type", "2"}}}});
    reject({{5, {{"source_type", 2u}, {"pipewire-serial", 0ull}}}});
    reject({{5, {{"source_type", 2u}, {"pipewire-serial", "1"}}}});
    const auto [node, serial] =
        selectedStream({{7, {{"source_type", 2u}, {"pipewire-serial", 9876543210ull}}}}, 2u);
    require(node == 7 && serial == 9876543210ull, "Lost 64-bit stream serial");
    require(selectedStream({{5, {{"source_type", 2u}}}}, 2u).second == 0, "Legacy window rejected");
    require(selectedStream({{6, {{"source_type", 4u}}}}, 4u).first == 6, "Virtual output rejected");
}

void card() {
    const auto image = ptb::testCard();
    require(image.size() == ptb::Panel::bytes, "Wrong test card size");
    const auto offset = [](int x, int y) { return (y * ptb::Panel::width + x) * 4; };
    const auto left = offset(160, 360), right = offset(1120, 360);
    require(image[left + 1] > image[left] && image[right] > image[right + 1], "Card reversed");
    require(image[offset(705, 330)] > image[offset(705, 390)], "Arrow upside down");
}

void video() {
    using namespace std::chrono_literals;
    ptb::Capture source(-1, 0);
    std::vector<std::uint8_t> frame;
    const auto deadline = std::chrono::steady_clock::now() + 4s;
    int count = 0;
    while (count < 3 && std::chrono::steady_clock::now() < deadline) {
        if (source.next(frame)) {
            require(frame.size() == ptb::Panel::bytes, "Wrong capture size");
            require(frame[0] > 180 && frame[1] > 180 && frame[2] > 180 && frame[3] == 255,
                    "Expected the white bar at the top left");
            ++count;
        } else {
            std::this_thread::sleep_for(5ms);
        }
    }
    require(count == 3, "Synthetic stream timed out");
}
} // namespace

int main() try {
    gst_init(nullptr, nullptr);
    selection();
    card();
    video();
    std::cout << "Portal selection, card orientation and synthetic video passed.\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
