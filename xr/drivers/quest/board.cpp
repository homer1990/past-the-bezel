// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "board.hpp"
#include "panel/panel.hpp"
#include <stdexcept>

namespace ptb::detail {

void Board::require(bool ok, const char* message) {
    if (env_->ExceptionCheck()) {
        env_->ExceptionDescribe();
        env_->ExceptionClear();
        ok = false;
    }
    if (!ok) throw std::runtime_error(message);
}

void Board::open(void* vm, void* activity) {
    if (static_cast<JavaVM*>(vm)->GetEnv(reinterpret_cast<void**>(&env_), JNI_VERSION_1_6) != JNI_OK)
        throw std::runtime_error("Room requires an attached render thread");
    activity_ = static_cast<jobject>(activity);
    auto cls = env_->GetObjectClass(activity_);
    require(cls, "No Room activity");
    select_ = env_->GetMethodID(cls, "selectTile", "(II)I");
    require(select_, "No tile selector");
    changed_ = env_->GetMethodID(cls, "boardChanged", "()Z");
    require(changed_, "No board state");
    draw_ = env_->GetMethodID(cls, "drawBoard", "(Ljava/nio/ByteBuffer;ZZZ)V");
    require(draw_, "No board painter");
#ifdef PTB_ORBIT
    drawOrbit_ = env_->GetMethodID(cls, "drawOrbit", "(Ljava/nio/ByteBuffer;ZZZII)I");
    require(drawOrbit_, "No Orbit atlas painter");
    sensitivity_ = env_->GetMethodID(cls, "handSensitivity", "()[I");
    require(sensitivity_, "No hand sensitivity settings");
    readSensitivity();
#endif
#ifdef PTB_RELAY
    status_ = env_->GetMethodID(cls, "drawRelayStatus", "(Ljava/nio/ByteBuffer;I)V");
    require(status_, "No Relay status painter");
#endif
    env_->DeleteLocalRef(cls);
    pixels_.resize(Panel::bytes);
}

#ifdef PTB_RELAY
std::span<const std::uint8_t> Board::relayStatus(int status) {
    // Keep status pixels separate from the stereo atlas until both have been staged.
    auto bytes = env_->NewDirectByteBuffer(pixels_.data(), static_cast<jlong>(pixels_.size()));
    require(bytes, "Cannot map Relay status pixels");
    env_->CallVoidMethod(activity_, status_, bytes, status);
    env_->DeleteLocalRef(bytes);
    require(true, "Cannot draw Relay status");
    return pixels_;
}
#endif

#ifdef PTB_ORBIT
void Board::readSensitivity() {
    auto values = static_cast<jintArray>(env_->CallObjectMethod(activity_,sensitivity_));
    require(values, "Cannot read hand sensitivity");
    std::array<jint, Sensitivity::count> data{};
    const auto length = env_->GetArrayLength(values);
    if (length == Sensitivity::count)
        env_->GetIntArrayRegion(values,0,length,data.data());
    env_->DeleteLocalRef(values);
    require(length == Sensitivity::count, "Unexpected hand sensitivity count");
    for (int i=0; i<Sensitivity::count; ++i)
        settings_.set(static_cast<Sensitivity::Key>(i),data[i]);
}

bool Board::spatialDataAllowed() {
    auto cls = env_->GetObjectClass(activity_);
    auto method = cls ? env_->GetMethodID(cls,"spatialDataAllowed","()Z") : nullptr;
    if (cls) env_->DeleteLocalRef(cls);
    const bool allowed = method && env_->CallBooleanMethod(activity_,method);
    if (!env_->ExceptionCheck()) return allowed;
    env_->ExceptionClear();
    return false;
}
#endif

Command Board::select(int x, int y) {
    int code = env_->CallIntMethod(activity_, select_, x, y);
    require(code >= 0 && code <= static_cast<int>(orbit_ ? Command::adjustTuning : Command::toggleFollow),
            "Invalid Room command");
#ifdef PTB_ORBIT
    if (code == static_cast<int>(Command::adjustTuning)) readSensitivity();
#endif
    if (code) dirty_ = true;
    return static_cast<Command>(code);
}

std::span<const std::uint8_t> Board::changes(bool room, bool media, bool follow, XrTime time,
                                             bool orbit, GrabMode mode, AimDisplay aim) {
    if (time >= nextCheck_) {
        nextCheck_ = time + 200'000'000;
        if (env_->CallBooleanMethod(activity_, changed_)) dirty_ = true;
        require(true, "Cannot check board");
    }
    if (!dirty_ && room == room_ && media == media_ && follow == follow_ &&
        orbit == orbit_ && mode == mode_ && aim == aim_) return {};
#ifdef PTB_ORBIT
    if (orbit) stereo_.resize(4 * Panel::bytes);
    auto& buffer = orbit ? stereo_ : pixels_;
#else
    auto& buffer = pixels_;
#endif
    auto bytes = env_->NewDirectByteBuffer(buffer.data(), static_cast<jlong>(buffer.size()));
    require(bytes, "Cannot map board pixels");
#ifdef PTB_ORBIT
    if (orbit)
        page_ = static_cast<std::uint32_t>(env_->CallIntMethod(activity_, drawOrbit_, bytes, room, media, follow,
            static_cast<jint>(mode), static_cast<jint>(aim)));
    else
#endif
        env_->CallVoidMethod(activity_, draw_, bytes, room, media, follow);
    orbit_ = orbit;
    mode_ = mode;
    aim_ = aim;
    env_->DeleteLocalRef(bytes);
    require(true, "Cannot draw board");
    dirty_ = false;
    room_ = room;
    media_ = media;
    follow_ = follow;
    return buffer;
}

} // namespace ptb::detail
