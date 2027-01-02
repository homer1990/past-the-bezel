// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <openxr/openxr.h>
#include <vulkan/vulkan.h>
#include <cstdint>
#include <optional>
#include <vector>

namespace ptb::detail {

// Borrowed for this frame only. The runtime supplies D16_UNORM layers
// (left, right) in SHADER_READ_ONLY_OPTIMAL on the session's Vulkan queue.
struct DepthFrame {
    VkImage image{};
    std::uint32_t width{}, height{};
    XrEnvironmentDepthImageMETA depth{};
};

class EnvironmentDepth final {
public:
    EnvironmentDepth() = default;
    ~EnvironmentDepth() { close(); }
    EnvironmentDepth(const EnvironmentDepth&) = delete;
    EnvironmentDepth& operator=(const EnvironmentDepth&) = delete;

    // Call only with XR_META_environment_depth enabled and permission granted.
    bool open(XrInstance instance, XrSystemId system, XrSession session, bool removeHands = true) noexcept;
    bool available() const noexcept { return chain_ && !failed_; }
    bool running() const noexcept { return running_ && !failed_; }
    void setRunning(bool enabled) noexcept;
    // Once between xrBeginFrame and xrEndFrame. No depth is reused on a miss.
    std::optional<DepthFrame> acquire(XrSpace space, XrTime displayTime) noexcept;
    // Retire all GPU work and views of the borrowed images before closing.
    void close() noexcept;

private:
    XrEnvironmentDepthProviderMETA provider_{};
    XrEnvironmentDepthSwapchainMETA chain_{};
    PFN_xrDestroyEnvironmentDepthProviderMETA destroy_{};
    PFN_xrDestroyEnvironmentDepthSwapchainMETA destroyChain_{};
    PFN_xrStartEnvironmentDepthProviderMETA start_{};
    PFN_xrStopEnvironmentDepthProviderMETA stop_{};
    PFN_xrAcquireEnvironmentDepthImageMETA acquire_{};
    std::vector<VkImage> images_;
    std::uint32_t width_{}, height_{};
    bool running_ = false, failed_ = false, received_ = false;
};

} // namespace ptb::detail
