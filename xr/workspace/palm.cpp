// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "palm.hpp"
#include "alignment.hpp"
#include "orbit.hpp"
#include "wipe.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace ptb {
namespace {
using Sample = Hand::PalmSample;
using Vec = XrVector3f;
constexpr Vec forward{0, 0, -1};

Vec subtract(Vec a, Vec b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
float length(Vec v) { return std::hypot(v.x, v.y, v.z); }
Vec unit(Vec v) {
    const auto n = length(v);
    return {v.x/n, v.y/n, v.z/n};
}
float dot(Vec a, Vec b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
Vec cross(Vec a, Vec b) {
    return {a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x};
}

XrQuaternionf inverse(XrQuaternionf q) { return {-q.x, -q.y, -q.z, q.w}; }

XrQuaternionf normalized(float x, float y, float z, float w) {
    const float norm = std::sqrt(x*x + y*y + z*z + w*w);
    return {x/norm, y/norm, z/norm, w/norm};
}

XrQuaternionf compose(XrQuaternionf a, XrQuaternionf b) {
    return normalized(a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
                      a.w*b.y + a.y*b.w + a.z*b.x - a.x*b.z,
                      a.w*b.z + a.z*b.w + a.x*b.y - a.y*b.x,
                      a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z);
}

Vec rotate(XrQuaternionf q, Vec v) {
    const Vec axis{q.x,q.y,q.z};
    const auto a = cross(axis, v), b = cross(axis, a);
    return {v.x + 2*(q.w*a.x+b.x), v.y + 2*(q.w*a.y+b.y), v.z + 2*(q.w*a.z+b.z)};
}

// Shortest rotation between two unit vectors.
XrQuaternionf align(Vec from, Vec to) {
    const float w = 1 + dot(from, to);
    if (w < .000001f) {
        const auto axis = unit(cross(from, std::abs(from.x) < .9f ? Vec{1,0,0} : Vec{0,1,0}));
        return {axis.x, axis.y, axis.z, 0};
    }
    const auto axis = cross(from, to);
    return normalized(axis.x, axis.y, axis.z, w);
}

// Dampen tracking noise only while holding. A deliberate turn can arrive
// immediately even when the wrist is still, and vice versa.
XrPosef followGrip(XrPosef previous, XrPosef current, float dt) {
    const float decay = std::exp(-dt/.04f);
    auto weight = [decay](float distance, float noise) {
        return 1.f - decay*std::clamp((4.f-distance/noise)/3.f, 0.f, 1.f);
    };
    const auto p = previous.position, d = subtract(current.position, p);
    const float move = weight(length(d), .002f);
    const auto q = previous.orientation, r = current.orientation;
    const auto turn = compose(r, inverse(q));
    // The vector part has length sin(angle/2). Filter below ~1.5 degrees
    // and interpolate on the short arc even when the runtime flips signs.
    const float t = weight(length({turn.x, turn.y, turn.z}), .0131f);
    const float u = turn.w < 0 ? -t : t;
    return {normalized((1-t)*q.x+u*r.x, (1-t)*q.y+u*r.y, (1-t)*q.z+u*r.z, (1-t)*q.w+u*r.w),
            {p.x+move*d.x, p.y+move*d.y, p.z+move*d.z}};
}
} // namespace

std::optional<XrPosef> palmGrip(Vec wrist, Vec index, Vec little) {
    // Orientation comes from the rigid part of the hand. Curling the index
    // finger moves its aim ray, but never changes the frame used for a twist.
    const auto a = subtract(index, wrist), b = subtract(little, wrist);
    if (!(length(a) >= .025f && length(b) >= .025f)) return {};
    const Vec along{a.x+b.x, a.y+b.y, a.z+b.z};
    if (length(along) < .05f) return {};
    const auto swing = align(forward, unit(along));
    const auto across = rotate(inverse(swing), subtract(b,a));
    if (std::hypot(across.x, across.y) < .02f) return {};
    const float half = .5f * std::atan2(across.y, across.x);
    const auto frame = compose(swing, {0, 0, std::sin(half), std::cos(half)});
    return XrPosef{frame,wrist};
}

std::optional<Sample> samplePalm(Vec wrist, const std::array<Vec, 4>& knuckles,
                                  const FingerTips& tips) {
    const auto grip = palmGrip(wrist,knuckles[0],knuckles[3]);
    if (!grip) return {};
    Sample sample{Sample::curling, {}, *grip};

    // Normalize separately for each finger. The driver also checks thumb
    // extension before handing an open Reach pose to the workspace.
    int bent = 0, straight = 0, known = 0;
    std::array<float,4> reaches{};
    for (int i = 0; i < 4; ++i) {
        const float base = length(subtract(knuckles[i], wrist));
        if (base < .025f) return {};
        if (!tips[i]) continue;
        const float reach = length(subtract(*tips[i], wrist)) / base;
        reaches[i] = reach;
        if (i != 0) {
            ++known;
            bent += reach < 1.33f;
            straight += reach > 1.4f;
        }
    }
    const auto [index,middle,ring,little] = reaches;
    // Let the shorter outside fingers relax. Keep at least one beyond
    // the two-finger swipe's folded threshold. No finger spacing or palm
    // orientation is required, so a sideways, thumb-up reach works too.
    if (index > 1.36f && middle > 1.36f && ring > 1.26f && little > 1.26f &&
        std::max(ring,little) >= 1.33f) {
        // Aim along the fingers from their centroid. The separate legacy
        // Palm mode still aims perpendicular to the palm.
        Vec center{}, direction{};
        for (int i=0; i<4; ++i) {
            const auto tip = *tips[i], d = unit(subtract(tip,knuckles[i]));
            center = {center.x+.25f*tip.x,center.y+.25f*tip.y,center.z+.25f*tip.z};
            direction = {direction.x+d.x,direction.y+d.y,direction.z+d.z};
        }
        if (length(direction) < 2.f) return {};
        sample.aim = {align(forward,unit(direction)),center};
        sample.shape = Sample::spread;
    } else if (index > 1.36f && bent >= 2) {
        const auto ray = subtract(*tips[0], knuckles[0]);
        sample.aim = {align(forward, unit(ray)), *tips[0]};
        sample.shape = Sample::point;
    } else if (index > 1.36f || straight >= 2) {
        sample.shape = Sample::open;
    } else if (!tips[0] || known < 2) {
        sample.shape = Sample::obscured;
    } else if (index < 1.20f && bent >= 2) {
        sample.shape = Sample::fist;
    }
    return sample;
}

std::optional<Sample> sampleLegacyPalm(XrPosef palm, Vec wrist,
                                        const std::array<Vec, 4>& knuckles, const FingerTips& tips) {
    // Aim with an open palm without requiring every finger to spread.
    // Once closing, three curled fingers suffice even if a tip disappears.
    if (length(subtract(knuckles[0], knuckles[3])) < .02f) return {};
    int extended = 0, bent = 0, known = 0;
    for (int i = 0; i < 4; ++i) {
        const float base = length(subtract(knuckles[i], wrist));
        if (base < .025f) return {};
        if (!tips[i]) continue;
        ++known;
        const float reach = length(subtract(*tips[i], wrist)) / base;
        extended += reach > 1.32f;
        bent += reach < 1.2f;
    }

    // Aim out of the palm (-Y) and use the same pose for motion.
    constexpr float s = .70710678f;
    palm.orientation = compose(palm.orientation, {-s, 0, 0, s});
    return Sample{extended >= 3 ? Sample::spread : bent >= 3 ? Sample::fist :
                  known < 3 ? Sample::obscured : Sample::curling, palm, palm};
}

void PointingFilter::update(Input& input, float dt, const Sensitivity& settings) {
    for (int i=0; i<2; ++i) {
        auto& sample = input.hands[i].palmSample;
        auto& last = previous_[i];
        const bool spread = sample && sample->shape == Sample::spread;
        if (!sample || (!spread && sample->shape != Sample::point) || dt <= 0 || dt > .05f) {
            last.reset();
            continue;
        }
        auto& q = sample->aim.orientation;
        const auto d = rotate(q, forward);
        if (!last || spread_[i] != spread) {
            spread_[i] = spread;
            last = d;
            continue;
        }
        // At long range, even tiny aiming noise spans a large part of
        // an icon. Follow deliberate turns immediately and settle at rest.
        const Vec delta = subtract(d, *last);
        const float turn = std::clamp((length(delta)-.035f)/.10f, 0.f, 1.f);
        const float tau = .045f*settings.gain(Sensitivity::smoothing);
        const float weight = 1.f - (1.f-turn)*std::exp(-dt/tau);
        last = unit({last->x+weight*delta.x, last->y+weight*delta.y, last->z+weight*delta.z});
        q = align(forward, *last);
    }
}

bool PalmGrab::sameLayout(const Placement& board) const {
    return layout_ == (board.orbit_ ? board.orbit_->layout() : 0u);
}

void PalmGrab::startSwipe(Placement& target, Vec tip, const XrPosef& head) {
    paired_ = holding_ = true;
    swipeStart_ = swipeTip_ = tip;
    swipeView_ = head.orientation;
    panelStart_ = target.pose();
    target.room_.initial = false;
    target.cancelGrab();
    pointer_ = target.offset(0,0,.003f);
}

void PalmGrab::swipe(Placement& target, Vec tip, Vec eye, float dt, float gain) {
    // Measure both fingertips' midpoint in the view axes at capture. A
    // head turn cannot steer the panel. Ignore depth and tiny movements.
    const auto step = subtract(tip,swipeTip_);
    const float weight = 1.f-std::exp(-dt/.023f);
    swipeTip_ = {swipeTip_.x+step.x*weight, swipeTip_.y+step.y*weight, swipeTip_.z+step.z*weight};
    const auto d = rotate(inverse(swipeView_),subtract(swipeTip_,swipeStart_));
    const float travel = std::hypot(d.x,d.y);
    const float angle = std::clamp((travel-.008f)*8.f*gain,0.f,1.22f);
    // Turn the visible face toward the swipe. Always recompute from the
    // original pose, so moving back to the starting point undoes the turn.
    const float scale = travel > 0 ? std::sin(angle/2)/travel : 0;
    const auto axis = rotate(swipeView_,{-d.y*scale,d.x*scale,0});
    const auto q = compose({axis.x,axis.y,axis.z,std::cos(angle/2)},panelStart_.orientation);
    const auto toward = subtract(panelStart_.position,eye);
    if (dot(toward,rotate(q,forward)) > .10f*length(toward)) target.orientation_ = q;
    pointer_ = target.offset(0,0,.003f);
}

void PalmGrab::turn(Placement& target, XrQuaternionf delta, Vec eye, const Sensitivity& settings) {
    auto turn = legacy_ ? delta : compose(compose(align_, delta), inverse(align_));
    auto base = panelStart_.orientation;
    const float tilt = settings.gain(legacy_ ? Sensitivity::palmTurn : Sensitivity::reachTilt);
    const float roll = settings.gain(legacy_ ? Sensitivity::palmTurn : Sensitivity::reachRoll);
    if (tilt != 1 || roll != 1) {
        // Decompose the hand delta into swing and twist about the original
        // panel normal. Neither axis depends on the previous rendered pose.
        const Vec normal = rotate(base,forward);
        const float twist = dot({turn.x,turn.y,turn.z},normal);
        const float scalar = turn.w;
        if (std::hypot(twist,scalar) < 1e-5f) return; // Undefined roll at 180° tilt.
        if (tilt != 1) {
            const auto q = normalized(normal.x*twist,normal.y*twist,normal.z*twist,scalar);
            const auto swing = compose(turn,inverse(q));
            const float size = length({swing.x,swing.y,swing.z});
            const float half = std::atan2(size,swing.w)*tilt;
            // A gain above unity must not wrap through the hidden side.
            if (half >= std::numbers::pi_v<float>/2) return;
            const float scale = size > 1e-6f ? std::sin(half)/size : tilt;
            turn = compose({swing.x*scale,swing.y*scale,swing.z*scale,std::cos(half)},q);
        }
        if (roll != 1) {
            // q and -q differ by pi in half-angle. Choose the equivalent
            // reading closest to the last one, even across a wrist half-turn.
            constexpr float pi = std::numbers::pi_v<float>;
            const float measured = std::atan2(twist,scalar);
            halfRoll_ = measured + pi*std::round((halfRoll_-measured)/pi);
            // Apply just the extra roll to the starting panel so changing
            // roll sensitivity cannot steer the surface normal.
            const float extra = halfRoll_*(roll-1)*(legacy_ ? 1.f : 2.f);
            const float s = std::sin(extra);
            base = compose({normal.x*s,normal.y*s,normal.z*s,std::cos(extra)},base);
        }
    }
    // At unity these are the original one (Palm) or two (Reach) rotations.
    const auto halfway = compose(turn,base);
    const auto result = legacy_ ? halfway : compose(turn,halfway);
    const auto toPanel = subtract(target.position_,eye);
    const float minimum = .05f*length(toPanel);
    auto visible = [&](XrQuaternionf q) { return dot(toPanel,rotate(q,forward)) > minimum; };
    if (visible(result) && (legacy_ || visible(halfway))) target.orientation_ = result;
}

bool PalmGrab::update(const Input& in, float dt, Placement& board, Placement* media,
                      bool mediaFront, bool legacy, bool retainTap, const Sensitivity& settings) {
    dt = std::clamp(dt, 0.f, .05f);
    auto ready = [legacy](Sample::Shape shape) {
        return shape == Sample::spread || (!legacy && shape == Sample::point);
    };
    auto sampleFor = [legacy](const Hand& hand) -> const std::optional<Sample>& {
        return legacy ? hand.legacyPalm : hand.palmSample;
    };
    auto clear = [&] {
        board.cancelGrab();
        if (media) media->cancelGrab();
    };
    auto release = [&] {
        clear();
        cancel();
        return true;
    };
    // Missing optical data can freeze the last visual contact briefly.
    // Never use it to start or advance a gesture. Explicit cancellation,
    // a system gesture or a lost head pose still clears the hand immediately.
    const auto layout = board.orbit_ ? board.orbit_->layout() : 0u;
    if (owner_ >= 0) {
        const auto& h = in.hands[owner_];
        const auto& s = sampleFor(h);
        if (!in.head || (media_ && !media) || legacy_ != legacy) return release();
        if ((!holding_ || paired_) && !media_ && layout != layout_) return release();
        if (h.trackingGap && (!s || ((!holding_ || paired_) && s->shape == Sample::obscured))) {
            gap_ += dt;
            if (gap_ > .08f) return release();
            return true;
        }
        if (!s) return release();
        if (paired_ && s->shape != Sample::pair) return release();
        if (swiping()) {
            auto& target = media_ ? *media : board;
            if (target.room_.outlined) return release();
            if (gap_ > 0) startSwipe(target,s->aim.position,*in.head);
            else swipe(target,s->aim.position,in.head->position,dt,settings.gain(Sensitivity::swipeTurn));
            gap_ = 0;
            return true;
        }
        if (gap_ > 0) {
            // Resume motion at the frozen pose. Avoid applying travel
            // from the missing frames or grabbing with an unseen fist.
            if (holding_) {
                filteredGrip_ = handStart_ = s->grip;
                panelStart_ = (media_ ? *media : board).pose();
                halfRoll_ = 0;
            } else if (s->shape != (spread_ ? Sample::spread : Sample::point)) return release();
            gap_ = 0;
        }
        if (!holding_ && !legacy && canGrab()) {
            if (wipePose(h,in.head->position)) return release();
            // Fingers close at different speeds. A fleeting partial hand,
            // point or pair must not poke, rotate, or retarget the window.
            if (s->shape != Sample::spread && s->shape != Sample::fist) {
                clear();
                transition_ += dt;
                const bool pointing = s->shape == Sample::point || s->shape == Sample::pair;
                if (transition_ > (pointing ? .12f : .30f)) return release();
                return true;
            }
        }
    }

    auto preview = [&](int id) {
        const auto& h = in.hands[id];
        const auto& s = sampleFor(h);
        if (!s || h.center || h.grip.value_or(0) > .35f) return false;
        const bool pair = !legacy && s->shape == Sample::pair;
        const bool spread = s->shape == Sample::spread;
        if (!pair && !ready(s->shape)) return false;
        if (spread && !legacy && wipePose(h,in.head->position)) return false;
        auto aim = s->aim;
        if (pair) {
            // Upright fingers can cover the window visually even when
            // the knuckle-to-tip direction points at the ceiling.
            const auto sight = subtract(aim.position,in.head->position);
            if (!(length(sight) > .10f)) return false;
            if (dot(rotate(aim.orientation,forward),unit(sight)) < .65f)
                aim = {align(forward,unit(sight)),in.head->position};
        }
        const int last = owner_ == id && layout == layout_ ? slot_ : -1;
        const bool point = s->shape == Sample::point;
        const auto onMedia = media ? media->hit(aim, in.toolbar && point, -1, point) : std::nullopt;
        const auto onBoard = board.hit(aim, false, onMedia ? -1 : last, point);
        // A visible surface wins over empty space between the models.
        const bool movie = onMedia && (!onBoard || onBoard->assisted || onMedia->distance < onBoard->distance ||
                                      (onMedia->distance == onBoard->distance && mediaFront));
        const auto& hit = movie ? onMedia : onBoard;
        if (retainTap && owner_ == id && layout == layout_ && (!hit ||
            (movie == media_ && !hit->snapPoint && hit->target == Placement::Target::panel))) {
            const auto& prior = (media_ ? *media : board).point_;
            if (prior && prior->snapPoint) return true;
        }
        const auto contact = hit || board.room_.outlined ? hit : board.flatHit(aim, false);
        if (!contact) return false;
        auto& target = movie ? *media : board;
        if (pair && target.room_.outlined) return false;
        clear();
        if (owner_ != id || media_ != movie || layout_ != layout || paired_ != pair || spread_ != spread ||
            (pair && length(subtract(s->aim.position,swipeStart_)) > .016f)) {
            dwell_ = 0;
            if (pair) swipeStart_ = s->aim.position;
        }
        paired_ = pair;
        spread_ = spread;
        owner_ = id;
        media_ = movie;
        legacy_ = legacy;
        transition_ = 0;
        layout_ = layout;
        slot_ = hit ? hit->slot : -1;
        if (contact->target == Placement::Target::panel) dwell_ += dt;
        else dwell_ = 0;
        // This is the only pick for this frame. Hover, cursor and poke
        // share its exact 3D contact and window-relative reference.
        target.point_ = point || legacy ? hit : std::nullopt;
        target.optical_ = true;
        const auto o = aim.position;
        const auto d = rotate(aim.orientation, forward);
        const float t = std::max(0.f, contact->distance-.003f);
        rawContact_ = {o.x+t*d.x, o.y+t*d.y, o.z+t*d.z};
        pointer_ = XrPosef{target.pose().orientation, rawContact_};
        if (contact->snapPoint) {
            const auto p = *contact->snapPoint;
            pointer_ = target.offset(p.x, p.y, p.z+.003f);
        }
        if (pair && armed()) {
            startSwipe(target,s->aim.position,*in.head);
            board.preferred_ = id;
            if (media) media->preferred_ = id;
        }
        return true;
    };
    const int preferred = board.preferred_;
    if (owner_ < 0) {
        if (!in.head || board.grabbed() || (media && media->grabbed())) return false;
        return preview(preferred) || preview(1-preferred);
    }
    const auto& sample = sampleFor(in.hands[owner_]);
    if (!holding_ && !legacy && sample->shape == Sample::pair) {
        // Raising the middle finger changes the ray. Preserve a window
        // already indicated by a settled single point through that change.
        auto& target = media_ ? *media : board;
        if (!paired_ && !spread_ && armed() && pointer_ && !target.room_.outlined) {
            startSwipe(target,sample->aim.position,*in.head);
            board.preferred_ = owner_;
            if (media) media->preferred_ = owner_;
            return true;
        }
        if (preview(owner_)) return true;
        return release();
    }
    if (!holding_ && ready(sample->shape)) {
        // Re-evaluate the closest surface until closure begins. Hand
        // preference only changes on an actual action.
        if (owner_ != preferred && preview(preferred)) return true;
        if (preview(owner_)) return true;
        clear();
        transition_ += dt;
        pointer_.reset();
        slot_ = -1;
        if (!armed() || transition_ > .25f) cancel();
        return true;
    }
    clear();
    auto& target = media_ ? *media : board;
    const auto& hand = sample->grip;
    if (!holding_) {
        // Latch the last pointed target. A finger curling into a fist
        // inevitably points away from it, sometimes through another panel.
        transition_ += dt;
        if (!armed() || sample->shape == Sample::open || transition_ > .8f) {
            cancel();
            return true;
        }
        if (sample->shape != Sample::fist) return true;
        if (!canGrab()) return release();
        if (target.room_.outlined) target.bringForward(in.head->position);
        target.room_.initial = false;
        filteredGrip_ = handStart_ = hand;
        panelStart_ = target.pose();
        halfRoll_ = 0;
        if (!legacy)
            align_ = align(rotate(hand.orientation, forward), rotate(panelStart_.orientation, forward));
        transition_ = 0;
        holding_ = true;
        board.preferred_ = owner_;
        if (media) media->preferred_ = owner_;
    }

    if (sample->shape == Sample::obscured) {
        // Brief fingertip occlusion is common mid-twist. Keep using the
        // tracked wrist and knuckles, but never start a grab on this alone.
        transition_ += dt;
        if (transition_ > .30f) {
            cancel();
            return true;
        }
    } else if (sample->shape != Sample::fist) {
        transition_ += dt;
        if (sample->shape != Sample::curling || transition_ > .18f) cancel();
        return true;
    } else {
        transition_ = 0;
    }

    // Apply gain once to displacement from the grab pose. Rotation stays
    // about the panel centre. Original Palm uses the raw pose at 100%.
    if (!legacy) filteredGrip_ = followGrip(filteredGrip_, hand, dt);
    const auto& grip = legacy ? hand : filteredGrip_;
    const float gain = legacy ? settings.gain(Sensitivity::palmMove) :
                               1.6f*settings.gain(Sensitivity::reachMove);
    const auto p = panelStart_.position, d = subtract(grip.position, handStart_.position);
    const Vec next{p.x+gain*d.x, p.y+gain*d.y, p.z+gain*d.z};
    const auto eye = in.head->position;
    const float depth = length(subtract(eye, next));
    // Keep the front face accessible and respect the normal depth limits.
    // A depth limit never freezes wrist rotation, and an extreme tilt
    // never freezes translation. Keep just enough front face to grab again.
    if (depth >= .35f && depth <= 5) target.position_ = next;
    turn(target,compose(grip.orientation, inverse(handStart_.orientation)),eye,settings);
    // A closed hand has no pointing ray. The coral marker indicates
    // the centre of rotation until a fresh aim is measured.
    pointer_ = target.offset(0, 0, .003f);
    return true;
}

void AimAlignment::cancel() {
    hand_ = -1;
    display_ = AimDisplay::idle;
    elapsed_ = stable_ = 0;
    sum_ = {};
}

void AimAlignment::start(int hand, Source source) {
    cancel();
    hand_ = hand;
    source_ = source;
    display_ = source == cursor ? (hand ? AimDisplay::rightCursor : AimDisplay::leftCursor)
                                : (hand ? AimDisplay::rightGesture : AimDisplay::leftGesture);
}

bool AimAlignment::update(Input& in, float dt, Vec target) {
    // All angles are measured relative to the wearer's current view.
    // Replacing a correction from fresh, unmodified samples avoids feedback.
    auto angles = [](Vec v) {
        return Offset{std::atan2(v.x, -v.z), std::atan2(v.y, std::hypot(v.x, v.z))};
    };
    auto ray = [](Hand& h, Source source) -> XrPosef* {
        if (source == cursor) return h.optical && h.aim ? &*h.aim : nullptr;
        auto& sample = source == finger ? h.palmSample : h.legacyPalm;
        return sample && sample->shape == (source == finger ? Sample::point : Sample::spread)
            ? &sample->aim : nullptr;
    };
    const auto view = in.head ? in.head->orientation : XrQuaternionf{0,0,0,1};
    const auto local = inverse(view);
    if (hand_ < 0) {
        if (display_ != AimDisplay::idle && (elapsed_ += dt) > 2.f) cancel();
        if (!in.head) return false;
        for (int i=0; i<2; ++i) {
            for (auto source : {cursor, finger, palm}) {
                const auto offset = offsets_[i][source];
                if (!offset.yaw && !offset.pitch) continue;
                auto* pose = ray(in.hands[i], source);
                if (!pose) continue;
                const auto d = rotate(pose->orientation, forward);
                const auto a = angles(rotate(local, d));
                const float y = a.yaw + offset.yaw;
                const float p = std::clamp(a.pitch + offset.pitch, -1.57f, 1.57f);
                const Vec corrected{std::sin(y)*std::cos(p), std::sin(p), -std::cos(y)*std::cos(p)};
                pose->orientation = compose(align(unit(d), rotate(view, corrected)), pose->orientation);
            }
        }
        return false;
    }

    elapsed_ += dt;
    if (elapsed_ > 8) {
        cancel();
        display_ = AimDisplay::expired;
        return true;
    }
    const auto& hand = in.hands[hand_];
    const auto* pose = ray(in.hands[hand_], source_);
    if (!in.head || elapsed_ < .55f || !pose || hand.grip.value_or(0) > .35f) {
        stable_ = 0;
        return true;
    }
    const auto goal = rotate(local, subtract(target, pose->position));
    const auto want = angles(goal), actual = angles(rotate(local, rotate(pose->orientation, forward)));
    const Offset error{want.yaw - actual.yaw, want.pitch - actual.pitch};
    // Reject a sideways ray, a new target or a moving hand. Require a
    // continuous second of aim. A timeout preserves the last good setting.
    if (goal.z > -.10f || std::hypot(error.yaw, error.pitch) > .21f) {
        stable_ = 0;
        return true;
    }
    if (!stable_ || std::hypot(error.yaw-anchor_.yaw, error.pitch-anchor_.pitch) > .035f) {
        stable_ = 0;
        sum_ = {};
        anchor_ = error;
    }
    stable_ += dt;
    sum_.yaw += error.yaw * dt;
    sum_.pitch += error.pitch * dt;
    if (stable_ >= 1.f) {
        offsets_[hand_][source_] = {sum_.yaw/stable_, sum_.pitch/stable_};
        cancel();
        display_ = AimDisplay::aligned;
    }
    return true;
}

} // namespace ptb
