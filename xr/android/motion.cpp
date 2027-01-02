// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "motion.hpp"
#include "motion_yuv.hpp"
#include "clip.hpp"
#include "panel/panel.hpp"

#include <media/NdkImageReader.h>
#include <chrono>
#include <memory>
#include <stdexcept>

namespace ptb {
namespace {

motion::Plane plane(const AImage* image, int index) {
    std::uint8_t* data{};
    int length{};
    std::int32_t row{}, step{};
    if (AImage_getPlaneData(image, index, &data, &length) != AMEDIA_OK || !data || length <= 0 ||
        AImage_getPlaneRowStride(image, index, &row) != AMEDIA_OK ||
        AImage_getPlanePixelStride(image, index, &step) != AMEDIA_OK)
        throw std::runtime_error("Cannot read decoder image plane");
    return {{data, std::size_t(length)}, row, step};
}

bool receive(AImageReader* reader, std::span<std::uint8_t> pixels) {
    AImage* raw{};
    const auto status = AImageReader_acquireLatestImage(reader, &raw);
    if (status == AMEDIA_IMGREADER_NO_BUFFER_AVAILABLE) return false;
    if (status != AMEDIA_OK || !raw) throw std::runtime_error("Cannot acquire decoder image");
    std::unique_ptr<AImage, decltype(&AImage_delete)> image(raw, AImage_delete);
    std::int32_t format{};
    AImageCropRect crop{};
    if (AImage_getFormat(raw, &format) != AMEDIA_OK || format != AIMAGE_FORMAT_YUV_420_888 ||
        AImage_getCropRect(raw, &crop) != AMEDIA_OK || crop.left || crop.top ||
        crop.right != Panel::width || crop.bottom != Panel::height ||
        !motion::convert<Panel::width, Panel::height>(plane(raw, 0), plane(raw, 1), plane(raw, 2), pixels))
        throw std::runtime_error("Unsupported decoder image layout");
    return true;
}

} // namespace

Motion::Motion(AAssetManager* assets) : worker_([this, assets] {
    try {
        decode(assets);
    } catch (...) {
        std::lock_guard guard(lock_);
        failure_ = std::current_exception();
    }
}) {}

Motion::~Motion() {
    {
        std::lock_guard guard(lock_);
        stopping_ = true;
    }
    wake_.notify_one();
    worker_.join();
}

std::span<const std::uint8_t> Motion::poll(bool paused) {
    std::lock_guard guard(lock_);
    if (failure_) std::rethrow_exception(failure_);
    if (paused && presented_) {
        resetClock_ = true;
        return {};
    }
    if (ready_) return pixels_;
    if (!requested_) {
        requested_ = true;
        wake_.notify_one();
    }
    return {};
}

void Motion::submitted() {
    std::lock_guard guard(lock_);
    ready_ = false;
    presented_ = true;
}

void Motion::decode(AAssetManager* assets) {
    using namespace std::chrono_literals;
    using Clock = std::chrono::steady_clock;
    AImageReader* raw{};
    if (AImageReader_new(Panel::width, Panel::height, AIMAGE_FORMAT_YUV_420_888, 2, &raw) != AMEDIA_OK || !raw)
        throw std::runtime_error("Cannot create Motion image reader");
    std::unique_ptr<AImageReader, decltype(&AImageReader_delete)> reader(raw, AImageReader_delete);
    // The reader owns this window. Shut down the decoder before deleting it.
    ANativeWindow* window{};
    if (AImageReader_getWindow(raw, &window) != AMEDIA_OK || !window)
        throw std::runtime_error("Missing Motion decoder window");
    Clip clip(assets, window);
    pixels_.resize(Panel::bytes);
    auto deadline = Clock::now() + 3s;
    std::unique_lock guard(lock_);
    for (;;) {
        wake_.wait(guard, [&]{ return stopping_ || requested_; });
        if (stopping_) return;
        if (resetClock_) {
            clip.pause();
            deadline = Clock::now() + 3s;
            resetClock_ = false;
        }
        guard.unlock();
        // Queue release and image arrival are asynchronous. Check the
        // reader even if the decoder didn't release a new buffer this tick.
        clip.tick();
        const bool available = receive(raw, pixels_);
        if (available) deadline = Clock::now() + 3s;
        else if (Clock::now() >= deadline) throw std::runtime_error("Motion image reader stalled");
        guard.lock();
        ready_ = available;
        requested_ = false;
    }
}

} // namespace ptb
