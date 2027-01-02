// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include "vulkan.hpp"
#include "drivers/quest/environment_depth.hpp"
#include "workspace/orbit.hpp"
#include "workspace/room_depth.hpp"
#include <memory>

namespace ptb::detail {

// Optional per-frame geometry. Only media pixels persist across draws.
// All poses and mask vertices share the same OpenXR LOCAL metre coordinates.
struct OrbitLayers {
    std::span<const OrbitVertex> hands;
    const XrCompositionLayerQuad* media = nullptr;
    std::span<const std::uint8_t> pixels;
    std::span<const XrCompositionLayerQuad> hints;
    std::span<const std::uint8_t> hintPixels;
    bool mediaFront = false;
    const DepthFrame* depth = nullptr;
    bool outlineBoard = false;
    const XrCompositionLayerQuad* outlineMedia = nullptr;
};

// One stereo projection layer shares a depth buffer across all surfaces.
// Owns its swapchain, so destroy this object before the XR session and device.
class OrbitRenderer {
public:
    OrbitRenderer();
    ~OrbitRenderer();
    OrbitRenderer(const OrbitRenderer&) = delete;
    OrbitRenderer& operator=(const OrbitRenderer&) = delete;

    void open(const XrGraphicsBindingVulkan2KHR& binding, XrInstance instance,
              XrSystemId system, XrSession session, VkFormat format);
    // Empty spans keep the last mesh or texture. The result belongs to this
    // renderer until the next draw. A null result means no valid stereo view.
    const XrCompositionLayerProjection* draw(XrSpace local, XrTime time, XrPosef pose,
                                            float width, std::span<const OrbitVertex> vertices,
                                            std::span<const std::uint8_t> atlas,
                                            const OrbitLayers& layers = {});
    // Sampled by the preceding draw. Null on a skipped view, changed
    // reference space or a gap over 100 ms. Valid until the next draw.
    const RoomDepth* previousDepth() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace ptb::detail
