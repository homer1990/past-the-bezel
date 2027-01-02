// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "workspace.hpp"
#ifdef PTB_ORBIT
#include "room_depth.hpp"
#endif

#include <algorithm>
#include <cmath>

namespace ptb {
namespace {
constexpr XrPosef origin{{0, 0, 0, 1}, {}};
float distance(XrVector3f a, XrVector3f b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

int pixel(float fraction, int extent) {
    return std::clamp(static_cast<int>(fraction * extent), 0, extent - 1);
}
} // namespace

void Workspace::cancel() {
#ifdef PTB_ORBIT
    confirming_ = tuning_ = false;
    alignment_.cancel();
#endif
    clearGestures();
}

void Workspace::clearGestures() {
#ifdef PTB_ORBIT
    palm_.cancel();
    pointing_ = {};
    clearWipe();
    poke_.cancel();
    flash_ = 0;
    taps_ = {};
#endif
    board_.cancelGrab();
    media_.cancelGrab();
    watch_.reset();
    watchReady_ = false;
    reference_.reset();
}

void Workspace::setMediaShown(bool shown) {
    if (mediaShown_ == shown) return;
    cancel();
    mediaShown_ = shown;
    mediaFront_ = mediaActive_ = false;
    media_.paused_ = media_.requestedHome_ = false;
    initialized_ = false;
}

void Workspace::arrange(const XrPosef& head) {
    cancel();
    board_.recenter(head);
    board_.width_ = 1.25f;
    media_.recenter(head);
    media_.requestedHome_ = false;
    if (mediaShown_) {
        // Leave the media strip visible between the two independent windows.
        board_.width_ = 1.08f;
        board_.position_.y -= 0.41f;
        media_.width_ = 1.12f;
        media_.position_.y += 0.37f;
    }
    reference_ = head.position;
    initialized_ = true;
    mediaActive_ = mediaFront_ = false;
}

// Move the board with the wearer's translation. Looking away never drags it
// over other work. A small lean is ignored. A grab always takes priority.
void Workspace::follow(XrVector3f head, float dt) {
    if (!following_ || board_.grabbed() || !reference_) {
        reference_ = head;
        return;
    }
    const float d = distance(head, *reference_);
    if (d <= 0.12f) return;
    const float fraction = (1.f - 0.12f / d) * (1.f - std::exp(-6.f * dt));
    auto shift = [&](float current, float& previous, float& position) {
        const float delta = (current - previous) * fraction;
        previous += delta;
        position += delta;
    };
    shift(head.x, reference_->x, board_.position_.x);
    shift(head.y, reference_->y, board_.position_.y);
    shift(head.z, reference_->z, board_.position_.z);
}

bool Workspace::recall(const Input& in) {
    // The marker is a single touch target, never a menu on a moving hand.
    const auto& left = in.hands[0];
    const auto& right = in.hands[1];
    watch_.reset();
    if (!in.head || !left.wrist || board_.grabbed() || media_.grabbed()) {
        watchReady_ = false;
        return false;
    }
    auto p = *left.wrist;
    p.y += 0.035f;
    const float reach = distance(p, in.head->position);
    if (reach < 0.20f || reach > 0.90f) {
        watchReady_ = false;
        return false;
    }
    watch_ = XrPosef{in.head->orientation, p};
    if (!right.indexTip) {
        watchReady_ = false;
        return false;
    }
    const float separation = distance(*right.indexTip, p);
    if (separation > 0.10f) watchReady_ = true;
    if (!watchReady_ || separation > 0.048f) return false;
    watchReady_ = false;
    // Summoning the launcher preserves any media already placed in the room.
    board_.recenter(*in.head);
    board_.width_ = 1.15f;
    media_.cancelGrab();
    reference_ = in.head->position;
    mediaActive_ = mediaFront_ = false;
    return true;
}

#ifdef PTB_ORBIT
void Workspace::observeRoom(const RoomDepth* depth, float dt) {
    // Use the head position at capture. An occasional unknown sample
    // must not toggle the frame. Never chase a hand or move a placed window.
    const float step = std::clamp(dt,0.f,.04f);
    XrVector3f head{};
    if (depth) {
        const auto l = depth->views[0].pose.position, r = depth->views[1].pose.position;
        head = {(l.x+r.x)/2,(l.y+r.y)/2,(l.z+r.z)/2};
    }
    auto observe = [&](Placement& panel, bool movie) {
        auto& state = panel.room_;
        const bool was = state.outlined;
        const bool held = panel.grabbed() || (palm_.holding() && palm_.mediaActive()==movie);
        bool moved = false;
        if (!passthrough_ || !board_.orbit_ || modal() ||
            (movie && !mediaShown_) || alignment_.display() != AimDisplay::idle) {
            state.outlined = false;
            state.blocked = state.clear = 0;
        } else if (auto wall = depth ? obstruction(*depth,panel.pose(),panel.width(),head) : std::nullopt) {
            state.missing = 0;
            if (wall->blocked) {
                state.clear = 0;
                state.scale = wall->scale;
                state.blocked += step;
                if (state.blocked >= .10f) {
                    if (state.initial && !held) moved = panel.bringForward(head,mediaShown_);
                    state.initial = false;
                    state.outlined = !moved;
                }
            } else {
                state.blocked = 0;
                state.clear += step;
                if (state.clear >= .10f) {
                    state.initial = state.outlined = false;
                    state.scale = 1;
                }
            }
        } else if ((state.missing += step) > .35f) {
            state.outlined = false;
            state.blocked = state.clear = 0;
        }
        if (was != state.outlined || moved) {
            // No old click, wipe or half-closed fist may cross the change.
            if (!held && !palm_.holding() && !board_.grabbed() && !media_.grabbed()) clearGestures();
        }
    };
    observe(board_,false);
    observe(media_,true);
}

// These modes reserve motion for the fist, starting before dwell. A
// provisional pinch becomes one UI click only on a clean release. A curl,
// loss of aim or a second pinching finger permanently vetoes that press.
void Workspace::buttonsOnly(Input& in) {
    for (int i=0; i<2; ++i) {
        auto& hand = in.hands[i];
        auto& tap = taps_[i];
        hand.stick = {};
        hand.center = false;
        hand.wrist.reset();
        if (!hand.optical || !hand.aim || !hand.grip) {
            tap = {};
            continue;
        }
        const bool down = *hand.grip > .35f;
        hand.grip = 0;
        if (!hand.buttonPinch) {
            tap = {};
        } else if (down) {
            if (tap.ready) tap.press = hand.aim;
            tap.ready = false;
        } else {
            if (tap.press) {
                hand.aim = tap.press;
                hand.grip = 1;
            }
            tap = {true, {}};
        }
    }
}
#endif

void Workspace::select(Launcher& launcher, const Input& in, int x, int y) {
    const auto action = launcher.select(x,y);
    if (action == Command::drag) {
#ifdef PTB_ORBIT
        if (mode_ != GrabMode::pinch || modal()) board_.cancelGrab();
#endif
        return;
    }
    if (board_.grabbed()) board_.cancelGrab();
#ifdef PTB_ORBIT
    if (action == Command::adjustTuning) {
        if (tuning_) setSensitivity(launcher.sensitivity());
        return;
    }
    if (tuning_ && action != Command::closeTuning) return;
#endif
    command(action,in);
}

void Workspace::command(Command action, const Input& in) {
    switch (action) {
    case Command::toggleMedia:
        mediaShown_ = !mediaShown_;
        if (!mediaShown_) media_.paused_ = false;
        arrange(in.head.value_or(origin));
        break;
    case Command::recenter:
#ifdef PTB_ORBIT
        alignment_ = {};
#endif
        arrange(in.head.value_or(origin));
        break;
    case Command::toggleFollow:
        following_ = !following_;
        reference_.reset();
        break;
#ifdef PTB_ORBIT
    case Command::alignGesture:
    case Command::alignCursor:
        cancel();
        alignment_.start(board_.preferred_, action == Command::alignCursor ? AimAlignment::cursor :
                 mode_ == GrabMode::reach ? AimAlignment::finger : AimAlignment::palm);
        break;
    case Command::openTuning:
        cancel();
        tuning_ = true;
        mediaActive_ = false;
        break;
    case Command::closeTuning:
    case Command::stay:
        cancel();
        break;
    case Command::togglePassthrough:
        passthrough_ = !passthrough_;
        break;
    case Command::togglePalm:
        cancel();
        following_ = false;
        mode_ = mode_ == GrabMode::pinch ? GrabMode::reach :
                mode_ == GrabMode::reach ? GrabMode::palm : GrabMode::pinch;
        break;
#endif
    case Command::exit:
#ifdef PTB_ORBIT
        if (mode_ == GrabMode::reach && !confirming_) {
            cancel();
            confirming_ = true;
            mediaActive_ = false;
            break;
        }
#endif
        exiting_ = true;
        break;
    default: break;
    }
}

#ifdef PTB_ORBIT
void Workspace::clearWipe() {
    wipe_.cancel();
    wipeHand_ = -1;
    wipePointer_.reset();
}

bool Workspace::wipe(const Input& in, float dt) {
    if (releasedHand_ >= 0 && !in.hands[releasedHand_].wipeKnuckle) releasedHand_ = -1;
    if (mode_ != GrabMode::reach || modal() || !in.head || releasedHand_ >= 0) {
        clearWipe();
        return false;
    }
    for (int id : {board_.preferred_, 1-board_.preferred_}) {
        if (wipe_.armed() && id != wipeHand_) continue;
        const auto& h = in.hands[id];
        const auto eye = in.head->position;
        if (!wipePose(h,eye)) continue;
        const auto& palm = h.legacyPalm->aim;
        const auto wrist = h.palmSample->grip.position;
        const auto p = palm.position;
        if (!wipe_.armed()) {
            // Choose the window visually covered by the open hand. Its
            // surface normal can point at an entirely different window.
            const float dx = p.x-eye.x, dy = p.y-eye.y, dz = p.z-eye.z;
            const float w = distance(p,eye)-dz;
            const float norm = std::hypot(dx,dy,w);
            if (!(norm > .001f)) continue;
            const XrPosef sight{{dy/norm,-dx/norm,0,w/norm},eye};
            auto board = boardOutline() ? std::nullopt : board_.hit(sight, false);
            if (!board && !boardOutline()) board = board_.flatHit(sight, false);
            const auto media = mediaShown_ && !mediaOutline() ? media_.hit(sight, false) : std::nullopt;
            if (!board && !media) continue;
            const bool movie = media && (!board || media->distance < board->distance ||
                               (media->distance == board->distance && mediaFront_));
            if (wipeHand_ != id || wipeMedia_ != movie) clearWipe();
            wipeHand_ = id;
            wipeMedia_ = movie;
            const auto& panel = movie ? media_ : board_;
            // Keep the growing indicator clear of the palm silhouette.
            wipePointer_ = panel.offset(0,panel.height()*.54f,.003f);
        }
        // Freeze the target as soon as the ring grows. A wipe may travel
        // across the other window or leave both rectangles before release.
        mediaActive_ = wipeMedia_;
        board_.cancelGrab();
        media_.cancelGrab();
        taps_ = {};
        reference_.reset();
        if (wipe_.update(id, palm, wrist, *h.wipeKnuckle, dt, settings_.gain(Sensitivity::wipe))) {
            releasedHand_ = id;
            board_.preferred_ = media_.preferred_ = id;
            if (wipeMedia_) command(Command::toggleMedia, in);
            else command(Command::exit, in);
        }
        return true;
    }
    clearWipe();
    return false;
}

void Workspace::point(const Input& in, float dt, Launcher& launcher) {
    // Measure the finger against its own wrist, independently of snap distance.
    const int hand = palm_.owner();
    if (mode_ != GrabMode::reach || hand < 0 || !palm_.pointer() || palm_.holding() || palm_.uncertain()) {
        poke_.cancel();
        return;
    }
    const auto& sample = in.hands[hand].palmSample;
    if (!sample || sample->shape != Hand::PalmSample::point) {
        poke_.cancel();
        return;
    }
    auto& surface = mediaActive_ ? media_ : board_;
    const auto& hit = surface.point_;
    if (surface.room_.outlined || !hit || (mediaActive_ && hit->target == Placement::Target::panel)) {
        poke_.cancel();
        return;
    }
    // Keep distinct button identities even when adjacent on the same bar.
    const int target = mediaActive_ ? 10 + static_cast<int>(hit->target) :
                       hit->control >= 0 ? 100 + hit->control : hit->slot;
    if (target != pokeTarget_) poke_.cancel();
    pokeTarget_ = target;
    const XrVector3f reference = hit->contact ? hit->reference :
        XrVector3f{hit->u*surface.width(), hit->v*surface.height(), 0};
    if (!poke_.update(hand, sample->aim, sample->grip.position, palm_.rawContact(),
                      dt, reference, hit->snapPoint.has_value(), sample->indexKnuckle,
                      settings_.gain(Sensitivity::tap))) return;
    board_.preferred_ = media_.preferred_ = hand;
    flash_ = .105f;
    if (!mediaActive_) {
        select(launcher, in, pixel(hit->u + .5f, 1280), pixel(.5f - hit->v, 720));
    } else if (hit->target == Placement::Target::pause) {
        media_.paused_ = !media_.paused_;
    } else if (hit->target == Placement::Target::center && in.head) {
        cancel();
        media_.recenter(*in.head);
    } else if (hit->target == Placement::Target::home) {
        mediaShown_ = media_.paused_ = false;
        arrange(in.head.value_or(origin));
    }
}
#endif

void Workspace::update(Input in, float dt, Launcher& launcher) {
    if (exiting_) return;
#ifdef PTB_ORBIT
    // A long rendering stall must not complete an old poke or close a
    // prompt that was just drawn, for example during an atlas upload.
    if (dt > .08f) clearGestures();
#endif
    dt = std::clamp(dt, 0.f, 0.05f);
    if (!initialized_ && in.head) arrange(*in.head);
#ifdef PTB_ORBIT
    flash_ = std::max(0.f, flash_ - dt);
    // Anchor the reference to the painted dot on the upper bar, including
    // after a board move, tilt or resize. No action escapes calibration.
    const auto dot = board_.offset(0, board_.width() * (360-55) / 1280.f, 0).position;
    if (alignment_.update(in, dt, dot)) return;
    if (modal()) {
        // Only a new point and poke, a button click or controller press
        // can answer. A fist cannot move the prompt or the hidden media.
        for (auto& h : in.hands) {
            h.center = false;
            h.stick = {};
            h.wrist.reset();
            h.legacyPalm.reset();
            if (h.palmSample && h.palmSample->shape != Hand::PalmSample::point)
                h.palmSample.reset();
        }
        reference_.reset();
    }
    if (mode_ == GrabMode::reach) pointing_.update(in, dt, settings_);
    if (mode_ != GrabMode::pinch) buttonsOnly(in);
    bool retainTap = false;
    if (mode_ == GrabMode::reach && palm_.owner() >= 0) {
        const auto& hand = in.hands[palm_.owner()];
        const auto& sample = hand.palmSample;
        // The finger temporarily points below the selected object while
        // cocking a tap. Preserve only a live, already snapped selection.
        if (in.head && !hand.trackingGap && sample && sample->shape == Hand::PalmSample::point &&
            sample->indexKnuckle && active().point_ && active().point_->snapPoint &&
            !active().room_.outlined && palm_.sameLayout(board_) &&
            poke_.holdCurl(palm_.owner(), sample->aim, sample->grip.position, *sample->indexKnuckle,
                           dt, settings_.gain(Sensitivity::tap))) {
            if (!poke_.returning()) return;
            // A filtered ray can trail the fingertip by more than the
            // entire height of a small button. Wait for the original hit
            // before resuming the ordinary frontmost-surface pick.
            const auto& prior = *active().point_;
            const auto now = active().hit(sample->aim,mediaActive_ && in.toolbar,prior.slot,true);
            if (!now || !now->snapPoint || now->target != prior.target ||
                now->slot != prior.slot || now->control != prior.control) return;
        }
        retainTap = sample && sample->shape == Hand::PalmSample::point &&
            poke_.retain(palm_.owner(), sample->aim, sample->grip.position, sample->indexKnuckle);
    }
    if (mode_ != GrabMode::pinch && !board_.grabbed() && !media_.grabbed() &&
        palm_.update(in, dt, board_, mediaShown_ && !modal() ? &media_ : nullptr,
                     mediaFront_, mode_ == GrabMode::palm, retainTap, settings_)) {
        clearWipe();
        taps_ = {};
        mediaActive_ = palm_.mediaActive();
        if (palm_.holding()) mediaFront_ = mediaActive_;
        watch_.reset();
        watchReady_ = false;
        reference_.reset();
        point(in, dt, launcher);
        return;
    }
    poke_.cancel();
    if (wipe(in, dt)) return;
    // An extended finger missing the launcher must not suddenly show a
    // different ray from that same hand a few centimetres to one side.
    if (mode_ == GrabMode::reach) {
        for (auto& h : in.hands)
            if (h.palmSample && (h.palmSample->shape == Hand::PalmSample::point ||
                                 h.palmSample->shape == Hand::PalmSample::spread ||
                                 h.palmSample->shape == Hand::PalmSample::pair)) h.aim.reset();
    }
#endif
    if (in.hands[0].center || in.hands[1].center) {
        if (in.head) arrange(*in.head);
        return;
    }
    if (recall(in)) return;
    if (in.head) follow(in.head->position, dt);
    else reference_.reset();

    // Exclusive capture. A second pinch belongs to the active grab even when
    // its ray also hits a launcher tile. At rest prefer the last raised window.
    Input boardInput = in, mediaInput = in;
    boardInput.toolbar = false;
#ifdef PTB_ORBIT
    const bool mediaInteractive = mediaShown_ && !modal();
#else
    const bool mediaInteractive = mediaShown_;
#endif
    for (int i = 0; i < 2; ++i) {
        auto& b = boardInput.hands[i];
        auto& m = mediaInput.hands[i];
        b.pause = false;
        if (!b.aim || !mediaInteractive || board_.grabbed() || media_.grabbed()) continue;
        const auto onBoard = board_.hit(*b.aim, false);
        const auto onMedia = media_.hit(*m.aim, in.toolbar);
        if (onBoard && onMedia) {
            bool front = mediaFront_;
#ifdef PTB_ORBIT
            // The stereo pass depth-tests the two surfaces. Match its visible target.
            if (board_.orbit_ && onBoard->distance != onMedia->distance)
                front = onMedia->distance < onBoard->distance;
#endif
            if (front) b = {};
            else m = {};
        }
    }

    const bool captured = board_.grabbed();
    const bool movingMedia = media_.grabbed();
    if (!movingMedia) board_.update(boardInput, dt);
    else board_.cancelGrab();

    if (board_.grabbed()) {
        mediaActive_ = mediaFront_ = false;
        media_.cancelGrab();
        if (captured) return;
#ifdef PTB_ORBIT
        if (boardOutline()) {
            if (mode_ != GrabMode::pinch) board_.cancelGrab();
            return;
        }
#endif
        const auto& hit = *board_.point_;
        select(launcher, in, pixel(hit.u + .5f, 1280), pixel(.5f - hit.v, 720));
        return;
    }
    if (!mediaInteractive) return;
    if (captured) {
        media_.cancelGrab();
        return;
    }
#ifdef PTB_ORBIT
    // Both surfaces share a preference, even if the last press was a
    // launcher command on an earlier frame.
    media_.preferred_ = board_.preferred_;
#endif
    media_.update(mediaInput, dt);
#ifdef PTB_ORBIT
    board_.preferred_ = media_.preferred_;
#endif
    if (media_.requestedHome_) {
        mediaShown_ = false;
        media_.paused_ = false;
        arrange(in.head.value_or(origin));
        return;
    }
#ifdef PTB_ORBIT
    if (mode_ != GrabMode::pinch && media_.grabbed()) {
        media_.cancelGrab();
        return;
    }
#endif
    if (media_.grabbed()) {
        mediaActive_ = mediaFront_ = true;
        board_.cancelGrab();
    } else {
        mediaActive_ = media_.point_ && (mediaFront_ || !board_.point_);
#ifdef PTB_ORBIT
        if (board_.point_ && media_.point_ && board_.cursorHand_ != media_.cursorHand_)
            mediaActive_ = media_.cursorHand_ == board_.preferred_;
#endif
    }
}

} // namespace ptb
