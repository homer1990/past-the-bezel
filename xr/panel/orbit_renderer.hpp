// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include "vulkan.hpp"
#include "workspace/orbit.hpp"
#include <memory>

namespace ptb::detail {

// One stereo projection layer contains all the launcher's solid geometry.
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
                                            std::span<const std::uint8_t> atlas);
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace ptb::detail
