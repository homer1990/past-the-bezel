// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#define XR_USE_GRAPHICS_API_VULKAN
#ifdef XR_USE_PLATFORM_ANDROID
#include <jni.h>
#endif
#include <vulkan/vulkan.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>

namespace ptb::detail {

inline void check(XrResult result, const char* operation) {
    if (XR_FAILED(result) || result == XR_SESSION_LOSS_PENDING || result == XR_TIMEOUT_EXPIRED)
        throw std::runtime_error(std::string(operation) + " (OpenXR " + std::to_string(result) + ")");
}

// The runtime chooses the GPU. Keep one staging buffer and one command
// buffer for this single-panel experiment. No window system or shaders.
class Vulkan {
public:
    Vulkan() = default;
    ~Vulkan();
    Vulkan(const Vulkan&) = delete;
    Vulkan& operator=(const Vulkan&) = delete;

    XrGraphicsBindingVulkan2KHR open(XrInstance xr, XrSystemId system);
    void upload(VkImage image, VkFormat format, std::span<const std::uint8_t> rgba);
    void drain() const;

private:
    VkInstance instance{};
    VkDevice device{};
    VkQueue queue{};
    VkCommandPool pool{};
    VkCommandBuffer command{};
    VkBuffer staging{};
    VkDeviceMemory memory{};
    void* mapped{};

    void allocate(VkPhysicalDevice gpu, std::uint32_t family);
};

} // namespace ptb::detail
