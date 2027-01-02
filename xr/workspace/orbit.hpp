// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>
#include <openxr/openxr.h>

namespace ptb {

// Board coordinates in pixels, right/up/out of the display. UVs refer to
// a 1280 by 720 atlas. A negative u selects a solid sRGB color.
struct OrbitVertex {
    float x, y, z, u, v, r, g, b;
};
void sculpture(std::vector<OrbitVertex>& out, int kind, int slot);

// Keep the app action in atlas pixels separate from the 3D cursor contact.
struct OrbitHit {
    int x, y, slot;
    float distance;
    XrVector3f point;
    // Same ray on the station's centre plane. Use this for lateral motion
    // across a curved miniature and its label, and point for the cursor.
    XrVector3f reference{};
    // Reach can show a stable target centre without moving the measured ray.
    int control = -1;
    std::optional<XrVector3f> snapPoint{};
    bool assisted = false;
};

class OrbitScene {
public:
    // Low nibble first, zero means empty, otherwise 1 + sculpture kind.
    void page(std::uint32_t layout);
    std::uint32_t layout() const { return layout_; }
    std::span<const OrbitVertex> changes(int hovered);
    // Only pass a previous slot for the same hand and page.
    std::optional<OrbitHit> hit(XrVector3f origin, XrVector3f direction, int previousSlot = -1,
                                bool snap = false) const;
private:
    int kind(int slot) const;
    std::uint32_t layout_ = 0;
    int hovered_ = -2;
    std::array<std::vector<OrbitVertex>, 8> models_;
    std::vector<OrbitVertex> vertices_;
};

} // namespace ptb
