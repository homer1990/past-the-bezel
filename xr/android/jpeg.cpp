// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

#include "jpeg.hpp"
#include "panel/panel.hpp"
#include "relay/wire.hpp"

#include <android/bitmap.h>
#include <android/imagedecoder.h>
#include <memory>
#include <string_view>

namespace ptb::relay {

bool decodeJpeg(std::span<const std::uint8_t> jpeg, std::vector<std::uint8_t>& rgba) {
    if (jpeg.size() < 4 || jpeg.size() > maxFrame || jpeg[0] != 0xff || jpeg[1] != 0xd8 ||
        jpeg[jpeg.size()-2] != 0xff || jpeg.back() != 0xd9) return false;

    AImageDecoder* raw = nullptr;
    if (AImageDecoder_createFromBuffer(jpeg.data(), jpeg.size(), &raw) != ANDROID_IMAGE_DECODER_SUCCESS)
        return false;
    std::unique_ptr<AImageDecoder, decltype(&AImageDecoder_delete)> decoder(raw, AImageDecoder_delete);
    const auto* info = AImageDecoder_getHeaderInfo(raw);
    if (std::string_view(AImageDecoderHeaderInfo_getMimeType(info)) != "image/jpeg" ||
        AImageDecoderHeaderInfo_getWidth(info) != Panel::width ||
        AImageDecoderHeaderInfo_getHeight(info) != Panel::height ||
        AImageDecoder_setAndroidBitmapFormat(raw, ANDROID_BITMAP_FORMAT_RGBA_8888) != ANDROID_IMAGE_DECODER_SUCCESS)
        return false;

    rgba.resize(Panel::bytes);
    return AImageDecoder_decodeImage(raw, rgba.data(), Panel::width * 4, rgba.size()) ==
           ANDROID_IMAGE_DECODER_SUCCESS;
}

} // namespace ptb::relay
