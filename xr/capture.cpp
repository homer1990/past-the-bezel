// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "capture.hpp"

#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <string>
#include <unistd.h>
#include <gst/video/video.h>

namespace ptb {

Capture::Stream::~Stream() {
    if (pipeline) gst_element_set_state(pipeline, GST_STATE_NULL);
    if (sink) gst_object_unref(sink);
    if (pipeline) gst_object_unref(pipeline);
    // pipewiresrc duplicates the fd when opening its core.
    if (fd >= 0) close(fd);
}

Capture::Capture(int fd, uint32_t node, uint64_t serial) : stream_{fd} {
    std::string source;
    if (fd == -1 && node == 0 && serial == 0) {
        source = "videotestsrc is-live=true";
    } else {
        if (fd < 0 || (!serial && (!node || node > INT32_MAX)))
            throw std::runtime_error("Missing or invalid portal stream");
        // The portal's serial is an object identity. The legacy path property
        // takes a numeric node ID instead. Never retry with an untargeted source.
        source = "pipewiresrc fd=" + std::to_string(fd);
        source += serial ? " target-object=" + std::to_string(serial)
                         : " path=" + std::to_string(node);
        source += " stream-properties=\"props,node.dont-fallback=true,node.dont-move=true\""
                  " on-disconnect=error";
    }

    const auto description = source +
        " ! videoconvertscale add-borders=true"
        " ! video/x-raw,format=RGBA,width=1280,height=720,pixel-aspect-ratio=1/1"
        " ! appsink name=frames sync=false max-buffers=1 drop=true"
        " enable-last-sample=false wait-on-eos=false";
    g_autoptr(GError) error = nullptr;
    stream_.pipeline = gst_parse_launch_full(description.c_str(), nullptr,
                                            GST_PARSE_FLAG_FATAL_ERRORS, &error);
    if (error || !stream_.pipeline)
        throw std::runtime_error(error ? error->message : "Cannot build capture pipeline");
    stream_.sink = GST_APP_SINK(gst_bin_get_by_name(GST_BIN(stream_.pipeline), "frames"));
    if (!stream_.sink || gst_element_set_state(stream_.pipeline, GST_STATE_PLAYING)
                             == GST_STATE_CHANGE_FAILURE)
        throw std::runtime_error("Cannot start capture pipeline");
}

bool Capture::next(std::vector<uint8_t>& rgba) {
    g_autoptr(GstBus) bus = gst_element_get_bus(stream_.pipeline);
    g_autoptr(GstMessage) message = gst_bus_pop_filtered(
        bus, static_cast<GstMessageType>(GST_MESSAGE_ERROR | GST_MESSAGE_EOS));
    if (message) {
        if (GST_MESSAGE_TYPE(message) == GST_MESSAGE_EOS)
            throw std::runtime_error("Capture stream ended");
        g_autoptr(GError) error = nullptr;
        gst_message_parse_error(message, &error, nullptr);
        throw std::runtime_error(error->message);
    }

    g_autoptr(GstSample) sample = gst_app_sink_try_pull_sample(stream_.sink, 0);
    if (!sample) return false;

    constexpr int width = 1280, height = 720, row = width * 4;
    GstVideoInfo info;
    auto* caps = gst_sample_get_caps(sample);
    auto* buffer = gst_sample_get_buffer(sample);
    if (buffer && (GST_BUFFER_FLAG_IS_SET(buffer, GST_BUFFER_FLAG_CORRUPTED) ||
                   GST_BUFFER_FLAG_IS_SET(buffer, GST_BUFFER_FLAG_GAP))) return false;
    if (!caps || !buffer || !gst_video_info_from_caps(&info, caps) ||
        GST_VIDEO_INFO_FORMAT(&info) != GST_VIDEO_FORMAT_RGBA ||
        info.width != width || info.height != height)
        throw std::runtime_error("Unexpected capture format");

    // Mapping also honors per-buffer GstVideoMeta offsets and signed strides.
    rgba.resize(row * height);
    GstVideoFrame frame{};
    if (!gst_video_frame_map(&frame, &info, buffer, GST_MAP_READ))
        throw std::runtime_error("Cannot map captured video");
    const std::ptrdiff_t stride = GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0);
    const auto* data = static_cast<const uint8_t*>(GST_VIDEO_FRAME_PLANE_DATA(&frame, 0));
    if (!data || (stride > -row && stride < row)) {
        gst_video_frame_unmap(&frame);
        throw std::runtime_error("Invalid capture stride");
    }
    for (int y = 0; y < height; ++y)
        std::memcpy(rgba.data() + y * row, data + y * stride, row);
    gst_video_frame_unmap(&frame);
    return true;
}

} // namespace ptb
