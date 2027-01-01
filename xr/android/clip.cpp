// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "clip.hpp"

#include <media/NdkMediaFormat.h>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <unistd.h>

namespace ptb {

Clip::Clip(AAssetManager* assets, ANativeWindow* surface) {
    if (!assets || !surface || !extractor_) throw std::runtime_error("Cannot initialize video playback");
    auto* asset = AAssetManager_open(assets, "motion.mp4", AASSET_MODE_STREAMING);
    if (!asset) throw std::runtime_error("Missing motion.mp4");
    off64_t offset = 0, length = 0;
    const int fd = AAsset_openFileDescriptor64(asset, &offset, &length);
    AAsset_close(asset);
    if (fd < 0) throw std::runtime_error("Package motion.mp4 as an uncompressed asset");
    auto* extractor = extractor_.get();
    const auto status = AMediaExtractor_setDataSourceFd(extractor, fd, offset, length);
    close(fd);
    if (status != AMEDIA_OK || AMediaExtractor_getTrackCount(extractor) != 1)
        throw std::runtime_error("Expected one video track in motion.mp4");

    std::unique_ptr<AMediaFormat, decltype(&AMediaFormat_delete)> format{
        AMediaExtractor_getTrackFormat(extractor, 0), AMediaFormat_delete};
    const char* mime = nullptr;
    int32_t width = 0, height = 0;
    if (!format || !AMediaFormat_getString(format.get(), "mime", &mime) ||
        !mime || std::strcmp(mime, "video/avc") ||
        !AMediaFormat_getInt32(format.get(), "width", &width) || width != 1280 ||
        !AMediaFormat_getInt32(format.get(), "height", &height) || height != 720 ||
        AMediaExtractor_selectTrack(extractor, 0) != AMEDIA_OK)
        throw std::runtime_error("Expected a 1280 x 720 H.264 clip");

    // The extractor's format includes the AVC parameter sets, submitted automatically at start.
    codec_.reset(AMediaCodec_createDecoderByType(mime));
    if (!codec_ || AMediaCodec_configure(codec_.get(), format.get(), surface, nullptr, 0) != AMEDIA_OK ||
        AMediaCodec_start(codec_.get()) != AMEDIA_OK)
        throw std::runtime_error("Cannot start the H.264 surface decoder");
}

Clip::~Clip() {
    AMediaCodec_stop(codec_.get());
}

void Clip::feed() {
    auto* codec = codec_.get();
    auto* extractor = extractor_.get();
    const auto index = AMediaCodec_dequeueInputBuffer(codec, 0);
    if (index == AMEDIACODEC_INFO_TRY_AGAIN_LATER) return;
    if (index < 0) throw std::runtime_error("Decoder input failed");

    const auto size = AMediaExtractor_getSampleSize(extractor);
    if (size == -1) {
        if (AMediaCodec_queueInputBuffer(codec, index, 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != AMEDIA_OK)
            throw std::runtime_error("Cannot drain the video decoder");
        draining_ = true;
        return;
    }
    const auto pts = AMediaExtractor_getSampleTime(extractor);
    size_t capacity = 0;
    auto* data = AMediaCodec_getInputBuffer(codec, index, &capacity);
    if (!data || size <= 0 || static_cast<size_t>(size) > capacity || pts < 0 ||
        AMediaExtractor_readSampleData(extractor, data, capacity) != size ||
        AMediaCodec_queueInputBuffer(codec, index, 0, size, pts, 0) != AMEDIA_OK)
        throw std::runtime_error("Cannot queue the next video sample");
    AMediaExtractor_advance(extractor);
}

bool Clip::tick() {
    using namespace std::chrono_literals;
    const auto now = Clock::now();
    if (deadline_ == Clock::time_point{}) deadline_ = now + 3s;
    if (now >= deadline_) throw std::runtime_error("Video decoder stalled");

    // Bound the work per XR frame. Neither dequeue waits for the codec.
    if (!draining_) feed();
    if (now < nextFrame_) return false;
    AMediaCodecBufferInfo info{};
    const auto index = AMediaCodec_dequeueOutputBuffer(codec_.get(), &info, 0);
    if (index == AMEDIACODEC_INFO_TRY_AGAIN_LATER || index == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED ||
        index == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) return false;
    if (index < 0) throw std::runtime_error("Decoder output failed");

    // EOS may be attached to a real last picture or arrive in a separate empty buffer.
    const bool frame = info.size > 0 && !(info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG);
    if (AMediaCodec_releaseOutputBuffer(codec_.get(), index, frame) != AMEDIA_OK)
        throw std::runtime_error("Cannot release the decoded image");
    if (frame) {
        decoded_ = true;
        deadline_ = now + 3s;
        // Fixed-rate 30 fps asset. Keep the fractional display cadence without burst catch-up.
        constexpr auto period = 33333us;
        if (now - nextFrame_ >= period) nextFrame_ = now;
        nextFrame_ += period;
    }
    if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) {
        // Never flush before first output (that could discard the codec-specific data).
        // After a full drain the synchronous decoder retains it and accepts the initial IDR.
        if (!draining_ || !decoded_ || AMediaCodec_flush(codec_.get()) != AMEDIA_OK ||
            AMediaExtractor_seekTo(extractor_.get(), 0, AMEDIAEXTRACTOR_SEEK_PREVIOUS_SYNC) != AMEDIA_OK)
            throw std::runtime_error("Cannot restart the video loop");
        draining_ = decoded_ = false;
    }
    return frame;
}

} // namespace ptb
