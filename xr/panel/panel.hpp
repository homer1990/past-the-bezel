// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace ptb {

// One top-down sRGB panel in the runtime's local space. The caller owns
// the source, platform event loop and permission to show this content.
class Panel {
public:
    static constexpr int width = 1280, height = 720;
    static constexpr std::size_t bytes = width * height * 4;

#ifdef XR_USE_PLATFORM_ANDROID
    Panel(void* vm, void* activity);
#ifdef PTB_RELAY
    void startRelay(const char* filesDir);
#endif
    // The producer must stop before closeSurface() or panel destruction.
    // The returned Android Surface belongs to the runtime.
    bool visible() const;
    void setResumed(bool resumed);
    bool paused() const;
    bool requestedHome() const;
    void* openSurface();
    void closeSurface() noexcept;
    void presentSurface();
#else
    Panel();
#endif
    ~Panel();
    Panel(const Panel&) = delete;
    Panel& operator=(const Panel&) = delete;

    enum class State { waiting, running, finished };
    // On waiting, stop any active producers before calling poll again.
    // On finished, stop all producers and destroy the panel immediately.
    State poll();
    // Call once per running frame. An empty span keeps the last image.
    // Returns true if the supplied pixels were uploaded. Retry skipped frames.
    bool present(std::span<const std::uint8_t> rgba = {});

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace ptb
