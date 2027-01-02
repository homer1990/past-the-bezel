// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#pragma once

#include "panel/placement.hpp"
#include "alignment.hpp"
#ifdef PTB_ORBIT
#include "palm.hpp"
#include "poke.hpp"
#include "wipe.hpp"
#endif

namespace ptb {
struct RoomDepth;

// Board content and app activation are supplied by the device driver.
// x,y refer to top-left-origin pixels on the launcher's 1280 × 720 surface.
enum class Command { drag, redraw, toggleMedia, recenter, exit, toggleFollow, togglePalm, togglePassthrough,
                     alignCursor, alignGesture, stay, openTuning, closeTuning, adjustTuning };
enum class GrabMode { pinch, reach, palm };
class Launcher {
public:
    virtual Command select(int x, int y) = 0;
#ifdef PTB_ORBIT
    virtual Sensitivity sensitivity() const { return {}; }
#endif
    virtual ~Launcher() = default;
};

// OpenXR math types only. No loader, OS objects or vendor events are needed.
class Workspace {
public:
    void update(Input input, float seconds, Launcher& launcher);
    void cancel();
    // External sources may open a panel on startup or retire it on expiry.
    void setMediaShown(bool shown);
    const Placement& board() const { return board_; }
    const Placement& media() const { return media_; }
    const Placement& active() const { return mediaActive_ ? media_ : board_; }
    bool mediaShown() const { return mediaShown_; }
    bool mediaOnTop() const { return mediaFront_; }
    bool following() const { return following_; }
    bool exiting() const { return exiting_; }
    std::optional<XrPosef> watch() const { return watch_; }
#ifdef PTB_ORBIT
    void setOrbit(const OrbitScene* scene) {
        cancel();
        board_.orbit_ = scene;
        if (scene) following_ = false;
        passthrough_ = true;
        mode_ = scene ? GrabMode::reach : GrabMode::pinch;
    }
    int hovered() const {
        return !mediaActive_ && !board_.grabbed() && board_.point_ ? board_.point_->slot : -1;
    }
    bool passthrough() const { return passthrough_; }
    void observeRoom(const RoomDepth* depth, float seconds);
    bool boardOutline() const { return board_.room_.outlined; }
    bool mediaOutline() const { return mediaShown_ && media_.room_.outlined; }
    bool confirming() const { return confirming_; }
    bool tuning() const { return tuning_; }
    bool modal() const { return confirming_ || tuning_; }
    AimDisplay aimDisplay() const {
        return tuning_ ? AimDisplay::tuning : confirming_ ? AimDisplay::confirmExit : alignment_.display();
    }
    void setSensitivity(const Sensitivity& settings) {
        settings_ = settings;
        board_.setSensitivity(settings);
        media_.setSensitivity(settings);
    }
    GrabMode mode() const { return mode_; }
    bool palmArmed() const { return wipe_.armed() || (!modal() && palm_.canGrab()); }
    bool reachReady() const {
        return mode_ == GrabMode::reach && !modal() && palm_.canGrab() && !palm_.holding() &&
               !palm_.uncertain() && palm_.pointer().has_value();
    }
    bool poked() const { return flash_ > 0; }
    bool trackingGap() const { return palm_.uncertain(); }
    bool palmHolding() const { return palm_.holding(); }
    bool swiping() const { return palm_.swiping(); }
    bool preparingTap() const { return poke_.preparing(); }
    std::optional<XrPosef> palmPointer() const { return wipePointer_ ? wipePointer_ : palm_.pointer(); }
#endif
private:
#ifdef PTB_ORBIT
    struct Tap {
        bool ready = false;
        std::optional<XrPosef> press;
    };
    std::array<Tap, 2> taps_{};
    void buttonsOnly(Input& in);
    PalmGrab palm_;
    PointingFilter pointing_;
    AimAlignment alignment_;
    Wipe wipe_;
    bool wipeMedia_ = false, confirming_ = false, tuning_ = false;
    Sensitivity settings_;
    int wipeHand_ = -1, releasedHand_ = -1;
    std::optional<XrPosef> wipePointer_;
    void clearWipe();
    bool wipe(const Input& in, float dt);
    Poke poke_;
    int pokeTarget_ = -1;
    float flash_ = 0;
    void point(const Input& in, float dt, Launcher& launcher);
    GrabMode mode_ = GrabMode::pinch;
    bool passthrough_ = true;
#endif
    Placement board_, media_;
    bool mediaShown_ = false, mediaFront_ = false, mediaActive_ = false;
    bool following_ = true, exiting_ = false, initialized_ = false;
    bool watchReady_ = false;
    std::optional<XrPosef> watch_;
    std::optional<XrVector3f> reference_;

    void clearGestures();
    void select(Launcher& launcher, const Input& in, int x, int y);
    void command(Command action, const Input& in);
    void arrange(const XrPosef& head);
    bool recall(const Input& input);
    void follow(XrVector3f head, float dt);
};
} // namespace ptb
