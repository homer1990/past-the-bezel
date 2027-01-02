// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include <openxr/openxr.h>

namespace ptb::detail {

// One session-owned reconstruction layer. Only the compositor sees room images.
class Passthrough final {
public:
    Passthrough() = default;
    ~Passthrough() { close(); }
    Passthrough(const Passthrough&) = delete;
    Passthrough& operator=(const Passthrough&) = delete;

    void open(XrInstance instance, XrSystemId system, XrSession session);
    void setRunning(bool enabled) noexcept;
    void event(const XrEventDataBuffer& event) noexcept;
    void close() noexcept;

    // Submit first, ahead of the opaque panels, only on renderable frames.
    const XrCompositionLayerPassthroughFB* layer() const noexcept {
        return running_ && !interrupted_ ? &composition_ : nullptr;
    }

private:
    void create(XrSession session);

    PFN_xrCreatePassthroughFB create_{};
    PFN_xrDestroyPassthroughFB destroy_{};
    PFN_xrPassthroughStartFB start_{};
    PFN_xrPassthroughPauseFB pause_{};
    PFN_xrCreatePassthroughLayerFB createLayer_{};
    PFN_xrDestroyPassthroughLayerFB destroyLayer_{};
    PFN_xrPassthroughLayerResumeFB resumeLayer_{};
    PFN_xrPassthroughLayerPauseFB pauseLayer_{};

    XrSession session_{};
    XrPassthroughFB feature_{};
    XrCompositionLayerPassthroughFB composition_{XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_FB, nullptr,
        XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT, XR_NULL_HANDLE, XR_NULL_HANDLE};
    bool requested_ = false, running_ = false, interrupted_ = false;
};

} // namespace ptb::detail
