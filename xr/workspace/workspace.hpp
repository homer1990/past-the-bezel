// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include "panel/placement.hpp"

namespace ptb {

// Board content and app activation are supplied by the device driver.
// x,y refer to top-left-origin pixels on the launcher's 1280 × 720 surface.
enum class Command { drag, redraw, toggleMedia, recenter, exit, toggleFollow };
class Launcher {
public:
    virtual Command select(int x, int y) = 0;
    virtual ~Launcher() = default;
};

// OpenXR math types only. No loader, OS objects or vendor events are needed.
class Workspace {
public:
    void update(Input input, float seconds, Launcher& launcher);
    void cancel();
    const Placement& board() const { return board_; }
    const Placement& media() const { return media_; }
    const Placement& active() const { return mediaActive_ ? media_ : board_; }
    bool mediaShown() const { return mediaShown_; }
    bool mediaOnTop() const { return mediaFront_; }
    bool following() const { return following_; }
    bool exiting() const { return exiting_; }
    std::optional<XrPosef> watch() const { return watch_; }
private:
    Placement board_, media_;
    bool mediaShown_ = false, mediaFront_ = false, mediaActive_ = false;
    bool following_ = true, exiting_ = false, initialized_ = false;
    bool watchReady_ = false;
    std::optional<XrPosef> watch_;
    std::optional<XrVector3f> reference_;

    void arrange(const XrPosef& head);
    bool recall(const Input& input);
    void follow(XrVector3f head, float dt);
};
} // namespace ptb
