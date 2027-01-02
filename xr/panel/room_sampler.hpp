// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include "vulkan.hpp"
#include <memory>

namespace ptb::detail {

// The renderer owns the queue and its single in-flight fence. Keep the
// provider's images alive until the queue is idle and this sampler is gone.
class RoomSampler {
public:
    static constexpr std::uint32_t side = 64;
    RoomSampler();
    ~RoomSampler();
    RoomSampler(const RoomSampler&) = delete;
    RoomSampler& operator=(const RoomSampler&) = delete;

    void init(const XrGraphicsBindingVulkan2KHR& binding) noexcept;
    // Record outside a render pass, after waiting for the previous frame.
    // The acquired two-layer D16 image stays in SHADER_READ_ONLY_OPTIMAL.
    bool record(VkCommandBuffer command, VkImage image) noexcept;
    // Read after that submission's fence signals, before recording again.
    // Normalized depth, left eye then right, row zero nearest texture v=0.
    const float* values() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    XrGraphicsBindingVulkan2KHR binding_{};
};

} // namespace ptb::detail
